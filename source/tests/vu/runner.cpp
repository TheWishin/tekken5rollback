// SPDX-License-Identifier: GPL-3.0-or-later
#include "cases.hpp"
// Compile the real interpreter here to access the engine's dry GIF trace,
// fallback capture and fast interpreter without adding production test hooks.
#include "vu_micro.cpp"
#ifdef HAVE_VU0
#include "ps2/vu0_ops.hpp"
void register_generated_vu0();
#if __has_include("vu0_programs.hpp")
#include "vu0_programs.hpp"
#define NATIVE_VU0_DISPATCH
#else
// With a separate --vu0 checkout, only its translator and operations header
// are needed. Keep the interpreter and all other engine code from this tree.
namespace ps2::vu0 {
static std::unordered_map<std::uint64_t, ProgramFn> functions;
void register_programs(const Program *p, std::uint32_t count) {
    for (unsigned i = 0; i < count; ++i)
        if (!p[i].entry) functions[p[i].image] = p[i].function;
}
[[noreturn]] void broken(std::uint32_t pc) {
    std::fprintf(stderr, "unexpected VU0 exit at %04x\n", pc);
    std::abort();
}
void leave() { broken(~0u); }
}
#endif
#endif
void register_generated_vu();
void kernel_tests();
void macro_tests();
void ee_tests();

namespace {
std::string context;
unsigned checks, failures;
std::uint64_t digest = 0xcbf29ce484222325ull;
std::FILE *trace;
void record(const void *data, size_t n) {
    if (trace && std::fwrite(data, 1, n, trace) != n) std::abort();
    const auto *p = static_cast<const unsigned char *>(data);
    for (size_t i = 0; i < n; ++i) digest = (digest ^ p[i]) * 0x100000001b3ull;
}
}
void check(const std::string &label, std::uint64_t actual, std::uint64_t expected) {
    ++checks;
    record(&actual, sizeof actual);
    if (actual != expected && ++failures <= 80)
        std::fprintf(stderr, "%s %s got %llx expected %llx\n", context.c_str(), label.c_str(),
                     static_cast<unsigned long long>(actual), static_cast<unsigned long long>(expected));
}

namespace vt {
namespace {
using namespace ps2;
#ifdef NATIVE_VU0_DISPATCH
void native_vu0(Vu0Regs &, std::uint8_t *) {
    const auto before = vu0::counts();
    vu0::call(0);
    check("VU0 compiled call", vu0::counts().translated - before.translated, 1);
    check("VU0 interpreter fallback", vu0::counts().interpreted, before.interpreted);
}
#endif
struct Run {
    State state;
    std::vector<vu::KickRecord> packets;
};
Run execute(const Case &c, int unit, vu::ProgramFn fn, bool exact = false) {
    Run out;
    auto u = vu::unit_of(unit);
    *u.regs = c.initial.r;
    std::memcpy(u.data, c.initial.mem.data(), u.data_qwords * 16);
    vu::set_tops(unit, c.initial.top, c.initial.itop);
    vu::code_changed(unit);
    vu::g_reference_dry = true;
    vu::g_kick_trace = &out.packets;
    if (fn) {
        std::int64_t escape = -1;
        vu::g_capture = &escape;
        fn(*u.regs, u.data);
        vu::g_capture = nullptr;
        check("no interpreter escape", escape == -1, true);
    } else if (unit && !exact) vu::run_fast(1, 0);
#ifdef NATIVE_VU0_DISPATCH
    else vu::run_reference(unit, 0);
#else
    else vu::run(unit, 0);
#endif
    vu::g_kick_trace = nullptr;
    vu::g_reference_dry = false;
    auto &s = out.state;
    s.exact = !unit || exact;
    s.r = *u.regs;
    std::memcpy(s.mem.data(), u.data, u.data_qwords * 16);
    for (const auto &packet : out.packets) {
        s.kicks.push_back(packet.qwords);
        record(&packet.address, sizeof packet.address);
        record(&packet.qwords, sizeof packet.qwords);
        record(&packet.hash, sizeof packet.hash);
    }
    // Serialize architectural fields only. Never include structure padding.
    const auto &r = s.r;
    record(r.vf, sizeof r.vf);
    record(&r.acc, sizeof r.acc);
    record(r.vi, sizeof r.vi);
    for (u32 v : {r.q,r.p,r.i,r.r,r.mac,r.status,r.clip,r.cmsar0,r.tpc}) record(&v, sizeof v);
    record(s.mem.data(), u.data_qwords * 16);
    if (c.verify) c.verify(s, unit);
    return out;
}
void compare(const Run &a, const Run &b) {
    auto &x = a.state.r, &y = b.state.r;
    for (int i = 0; i < 32; ++i)
        for (int k = 0; k < 4; ++k)
            check(std::format("vf{}.{}", i, "xyzw"[k]), x.vf[i].w[k], y.vf[i].w[k]);
    for (int i = 0; i < 4; ++i) check("acc", x.acc.w[i], y.acc.w[i]);
    for (int i = 0; i < 16; ++i) check("vi" + std::to_string(i), x.vi[i], y.vi[i]);
    check("q", x.q, y.q);
    check("p", x.p, y.p);
    check("i", x.i, y.i);
    check("r", x.r, y.r);
    check("mac", x.mac, y.mac);
    check("status", x.status, y.status);
    check("clip", x.clip, y.clip);
    check("cmsar0", x.cmsar0, y.cmsar0);
    check("tpc", x.tpc, y.tpc);
    check("GIF packets", a.packets == b.packets, true);
    const auto &lhs = a.state.mem, &rhs = b.state.mem;
    const auto diff = std::mismatch(lhs.begin(), lhs.end(), rhs.begin());
    check("memory", diff.first == lhs.end(), true);
    if (diff.first != lhs.end())
        check("memory word " + std::to_string(diff.first - lhs.begin()), *diff.first, *diff.second);
}
}
void micro_tests() {
    register_generated_vu();
#ifdef HAVE_VU0
    register_generated_vu0();
#endif
    const auto cases = corpus();
    for (int unit : {0, 1}) {
        unsigned directed = 0, generated = 0, translated = 0, different = 0;
        for (const auto &c : cases) {
            if (!(c.units & (1 << unit))) continue;
            if (c.verify) ++directed;
            else ++generated;
            context = std::format("VU{} {} interpreter", unit, c.name);
            const auto key = encode(c, unit, vu::unit_of(unit).code);
            const auto ref = execute(c, unit, nullptr);
            if (unit) {
                context = "VU1 exact " + c.name;
                const auto exact = execute(c, unit, nullptr, true);
                const auto &a = exact.state.r, &b = ref.state.r;
                if (std::memcmp(a.vf, b.vf, sizeof a.vf) || std::memcmp(&a.acc, &b.acc, sizeof a.acc))
                    ++different;
            }
            vu::ProgramFn fn = nullptr;
            if (unit) fn = vu::g_programs[key];
#ifdef HAVE_VU0
            else {
                // --vu0 rejects register jumps. Still run the directed oracles.
                if (std::any_of(c.code.begin(), c.code.end(), [](Pair p) {
                    return !(p.hi >> 31) && vu::is_jump_register(p.lo);
                })) continue;
#ifdef NATIVE_VU0_DISPATCH
                fn = native_vu0;
#else
                fn = vu0::functions[key];
#endif
            }
#else
            else continue;
#endif
            context = std::format("VU{} {} translated", unit, c.name);
            check("registered", fn != nullptr, true);
            if (!fn) continue;
            ++translated;
            compare(execute(c, unit, fn), ref);
        }
        std::printf("VU%d directed=%u random=%u translated=%u interpreter-only=%u\n",
                    unit, directed, generated, translated, directed + generated - translated);
        if (unit) std::printf("VU1 exact vs host-float VF/ACC differences=%u\n", different);
    }
}
}
int main(int argc, char **argv) {
#if defined(__AVX2__)
    std::puts("ISA=avx2");
#elif defined(__SSE4_1__) && !defined(__AVX__)
    std::puts("ISA=sse41");
#else
#error Unsupported VU test ISA
#endif
    // Select the scalar interpreter through run(). The host-float comparison
    // calls run_fast() explicitly, independently of runtime dispatch options.
#ifdef _WIN32
    _putenv_s("PS2_VU_EXACT", "1");
#else
    setenv("PS2_VU_EXACT", "1", 1);
#endif
    if (argc > 2 || (argc == 2 && !(trace = std::fopen(argv[1], "wb")))) return 2;
    context = "SIMD";
    kernel_tests();
    context = "macro";
    macro_tests();
    context = "EE";
    ee_tests();
    vt::micro_tests();
    if (trace && std::fclose(trace)) return 2;
    std::printf("checks=%u failures=%u digest=%016llx\n", checks, failures, static_cast<unsigned long long>(digest));
    return failures != 0;
}
