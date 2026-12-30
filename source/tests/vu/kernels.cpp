// SPDX-License-Identifier: GPL-3.0-or-later
#include "checks.hpp"
#include "numeric/ps2float.hpp"
#include "simd/kernels.hpp"
#include "vu/program_registry.hpp"

#include <array>
#include <random>
#include <xmmintrin.h>

namespace {
using namespace t5::simd;

void expect(const std::string &label, const Vec4 &actual, std::uint16_t mac, const Vec4 &want, std::uint16_t flags) {
    for (unsigned i = 0; i < 4; ++i) check(label + "." + "xyzw"[i], actual.w[i], want.w[i]);
    check(label + ".mac", mac, flags);
}

// docs/ESPECIFICACION_NUMERICA.md. Exponent 255 is finite. MAC nibbles
// from high to low are overflow, underflow, sign, zero, each in xyzw order.
void examples(const KernelTable &t, const std::string &label) {
    Vec4 d{};
    std::uint16_t mac = 0;
    // -0 + -0, tiny positive difference, 2^128 + 2^128, one alignment guard bit.
    Vec4 a{{0x80000000, 0x00800001, 0x7f800000, 0x3f800000}};
    Vec4 b{{0x80000000, 0x80800000, 0x7f800000, 0xb3800001}};
    const Vec4 sum{{0x80000000, 0, 0x7fffffff, 0x3f7fffff}};
    t.vu_add(&d, &mac, &a, &b, 1);
    expect(label + "/add", d, mac, sum, 0x248c);
    for (auto &x : b.w) x ^= 0x80000000;
    d = {};
    mac = 0;
    t.vu_sub(&d, &mac, &a, &b, 1);
    expect(label + "/sub", d, mac, sum, 0x248c);

    // A denormal input is signed zero. A nonzero product below 2^-126 also
    // yields signed zero, but only the latter sets U. W loses a low product bit.
    a = {{0x80000001, 0x80800000, 0x7f800000, 0x3f800001}};
    b = {{0x3f800000, 0x3f000000, 0x40000000, 0x3f800001}};
    t.vu_mul(&d, &mac, &a, &b, 1);
    expect(label + "/mul", d, mac, {{0x80000000, 0x80000000, 0x7fffffff, 0x3f800002}}, 0x24cc);
    // MADD truncates and clamps before adding. Z and W cancel exactly,
    // and only the final addition contributes MAC bits.
    const Vec4 acc{{0x80000000, 0, 0xffffffff, 0xbf800002}};
    t.vu_madd(&d, &mac, &acc, &a, &b, 1);
    expect(label + "/madd", d, mac, {{0x80000000, 0, 0, 0}}, 0x008f);
}

// src/vu is a content and ISA lookup, with no instruction executor of its own.
// Give it a small test program with a real implementation for each kernel table.
constexpr std::size_t capacity = 19;
}

namespace t5::vu {
struct State {
    std::array<simd::Vec4, capacity> reg, b, acc;
    std::array<std::uint16_t, capacity> mac;
    std::size_t count;
};
}

namespace {
// Each entry overwrites an operand. The next entry consumes that result.
template <const KernelTable &(*Table)()>
void step(t5::vu::State &state, std::uint32_t entry) {
    const auto &t = Table();
    auto &[reg, b, acc, mac, count] = state;
    const VuBinary binary[] = {t.vu_add, t.vu_sub, t.vu_mul};
    if (entry < 3) binary[entry](reg.data(), mac.data(), reg.data(), b.data(), count);
    else t.vu_madd(reg.data(), mac.data(), acc.data(), reg.data(), b.data(), count);
}

// Compare even the scalar batch loop with individual integer operations.
// Only the first n rows may change, including when n is zero.
void reference(t5::vu::State &s, unsigned op) {
    using namespace t5::num;
    for (std::size_t i = 0; i < s.count; ++i) {
        s.mac[i] = 0;
        for (unsigned lane = 0; lane < 4; ++lane) {
            const auto a = s.reg[i].w[lane], b = s.b[i].w[lane];
            const Result result = op == 0 ? add(a, b) : op == 1 ? sub(a, b) :
                                  op == 2 ? mul(a, b) : madd(s.acc[i].w[lane], a, b);
            s.reg[i].w[lane] = result.bits;
            for (unsigned bit = 0; bit < 4; ++bit)
                if (result.flags & (1u << bit)) s.mac[i] |= static_cast<std::uint16_t>(1u << (4 * bit + 3 - lane));
        }
    }
}

void chains(const KernelTable &table, const std::string &label) {
    using namespace t5::vu;
    constexpr std::uint8_t code[] = {0, 1, 2, 3}, other[] = {0, 1, 2, 0};
    const auto key = content_hash(code);
    // A deliberate collision precedes the matching program.
    const ProgramDesc programs[] = {
        {key, other, {step<scalar_table>}},
        {key, code, {step<scalar_table>, step<sse41_table>, step<avx2_table>}},
    };
    const ProgramRegistry registry(programs, table.isa);
    const auto run = registry.resolve(code);
    check(label + "/resolve", run == programs[1].variant[static_cast<int>(table.isa)], 1);
    check(label + "/miss", registry.resolve(other) == nullptr, 1);
    if (!run) return;

    std::mt19937 bits(0x58001973u);
    // Include a zero length, odd tails and untouched sentinels at and after n.
    for (unsigned round = 0; round < 64; ++round) {
        State ref{};
        ref.count = round % (capacity - 1);
        for (auto *v : {&ref.reg, &ref.b, &ref.acc})
            for (auto &word : *v)
                for (auto &x : word.w) x = static_cast<std::uint32_t>(bits());
        ref.mac.fill(0xa55a);
        State got = ref;
        for (auto op : code) {
            reference(ref, op);
            run(got, op);
            const auto prefix = label + "/round" + std::to_string(round) + "/op" + std::to_string(op) + "/";
            for (std::size_t i = 0; i < capacity; ++i)
                expect(prefix + std::to_string(i), got.reg[i], got.mac[i], ref.reg[i], ref.mac[i]);
        }
    }
}
}

void kernel_tests() {
    using namespace t5::simd;
    const auto cpu = detect();
    const auto saved = _mm_getcsr();
    for (Isa isa : {Isa::Scalar, Isa::Sse41, Isa::Avx2}) {
        const auto *table = table_for(isa, cpu);
        check(std::string("kernel/available/") + name(isa), table != nullptr, cpu.usable(isa));
        if (!table) continue;
        for (unsigned mode = 0; mode < 8; ++mode) {
            // All four rounding modes, with and without DAZ and FTZ.
            _mm_setcsr((saved & ~0xe040u) | ((mode & 3u) << 13) | ((mode & 4u) ? 0x8040u : 0u));
            const auto label = std::string("kernel/") + name(isa) + "/mode" + std::to_string(mode);
            examples(*table, label);
            chains(*table, label);
        }
    }
    _mm_setcsr(saved);
}
