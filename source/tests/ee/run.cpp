#include "cases.hpp"
#include "units.hpp"
// Use the interpreter's file-local simple() directly for straight-line code.
// Branches run through the full fetch loop and real delay-slot handling.
#include "interp.cpp"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>

namespace ee {
enum class Path { translated, interpreted, helper };

bool run(const Case& x, Path path, std::ofstream& trace) {
    State s = x.in;
    active = &s;
    s.c.pc = x.pc;
    s.c.budget = 100;
    std::memcpy(g_ram + ram_addr, s.ram.data(), s.ram.size());
    std::memcpy(vu0_data(), s.vmem.data(), s.vmem.size());
    const bool control = recomp::has_delay_slot(x.op) || x.op == Op::Eret;
    switch (path) {
    case Path::translated:
        gen::unit_0000(s.c, gen::entries_0000[(x.pc - base)/4], 0);
        break;
    case Path::interpreted:
        if (control) {
            st32(x.pc, x.word);
            st32(x.pc + 4, x.delay);
            ps2::g_reported.insert(x.pc); // suppress "untranslated code" diagnostics
            interpret(s.c, 0, 0);
        } else {
            ps2::simple(s.c, recomp::decode(x.word, x.pc));
        }
        break;
    case Path::helper: x.helper(s); break;
    }
    active = nullptr;
    std::memcpy(s.ram.data(), g_ram + ram_addr, s.ram.size());
    std::memcpy(s.vmem.data(), vu0_data(), s.vmem.size());

    // Serialize fields individually. C++ object padding is not guest state.
    bool ok = true;
    auto field = [&](const char* name, const auto& got, const auto& want, bool check = true) {
        trace.write(reinterpret_cast<const char*>(&got), sizeof got);
        if (!check || !std::memcmp(&got, &want, sizeof got)) return;
        auto a = reinterpret_cast<const unsigned char*>(&got);
        auto b = reinterpret_cast<const unsigned char*>(&want);
        size_t i = 0;
        while (a[i] == b[i]) ++i;
        i &= ~size_t(3);
        u32 actual = 0, expected = 0;
        std::memcpy(&actual, a+i, std::min<size_t>(4,sizeof got-i));
        std::memcpy(&expected, b+i, std::min<size_t>(4,sizeof got-i));
        const char* paths[] = {"translated", "interpreted", "helper"};
        std::fprintf(stderr, "%s %08x %s %s %s+%zu got %08x expected %08x\n",
                     recomp::name(x.op), x.word, x.label.c_str(), paths[int(path)], name, i, actual, expected);
        ok = false;
    };
#define CHECK(f) field(#f, s.f, x.out.f)
    field("word", x.word, x.word);
    field("path", path, path);
    field("pc", s.c.pc, x.out.c.pc, control);
    field("budget", s.c.budget, x.out.c.budget, false);
    CHECK(c.r);
    for (int i = 0; i < 4; ++i) {
        bool defined = !x.ignoreOddHL || !(i & 1);
        field("hi", s.c.hi.w[i], x.out.c.hi.w[i], defined);
        field("lo", s.c.lo.w[i], x.out.c.lo.w[i], defined);
    }
    CHECK(c.sa);
    CHECK(c.base);
    CHECK(c.f);
    CHECK(c.facc);
    field("raw FCR31", s.c.fcr31, x.out.c.fcr31, false);
    field("FCR31", s.c.fcr31 & x.fcrMask, x.out.c.fcr31 & x.fcrMask);
    CHECK(c.cop0);
    CHECK(c.vu0.vf);
    CHECK(c.vu0.acc);
    CHECK(c.vu0.vi);
    CHECK(c.vu0.q);
    CHECK(c.vu0.p);
    CHECK(c.vu0.i);
    CHECK(c.vu0.r);
    CHECK(c.vu0.mac);
    CHECK(c.vu0.status);
    CHECK(c.vu0.clip);
    CHECK(c.vu0.cmsar0);
    CHECK(c.vu0.tpc);
    CHECK(ram);
    CHECK(vmem);
    CHECK(event);
    CHECK(arg);
#undef CHECK
    return ok;
}
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    std::ofstream trace(argv[1], std::ios::binary);
    const auto tests = ee::vectors();
    unsigned failed = 0, helpers = 0;
    for (const auto& x : tests) {
        failed += !ee::run(x, ee::Path::translated, trace);
        failed += !ee::run(x, ee::Path::interpreted, trace);
        if (x.helper) {
            ++helpers;
            failed += !ee::run(x, ee::Path::helper, trace);
        }
    }
    trace.close();
    std::printf("%u opcodes, %zu translated, %zu interpreted, %u helper checks, %u failures\n",
        unsigned(recomp::Op::Count)-1, tests.size(), tests.size(), helpers, failed);
    return failed || !trace ? 1 : 0;
}
