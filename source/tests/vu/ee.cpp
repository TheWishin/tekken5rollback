// SPDX-License-Identifier: GPL-3.0-or-later
// COP2 from an ELF containing only synthetic single-instruction routines.
#include "checks.hpp"
#include "ee_cases.hpp"
#include "hw.hpp"
#include "ps2/system.hpp"
#include "vu_micro.hpp"

#include <array>
#include <cstdio>
#include <cstring>
#include <format>

namespace ps2 {
// Same internal EE fallback entry point as dispatch.cpp.
void interpret(Cpu &, std::uint32_t, std::uint32_t);
}

namespace {
using namespace ps2;

constexpr unsigned kText = 0x100000, kData = 0x200;

void prepare(unsigned offset) {
    Cpu &c = g_cpu;
    c = {};
    c.pc = kText;
    c.budget = 100;
    c.r[31].w[0] = 0x200000;
    c.r[4] = {.w = {0xfedcba98, 0x01234567, 0x87654321, 0x89abcdef}};
    auto &v = c.vu0;
    v.vf[0].w[3] = 0x3f800000;
    v.vf[1] = {.w = {0x3fc00000, 0xc0800035, 0x41100000, 0xbf800000}};
    v.vf[2] = {.w = {0x40000000, 0x3f000000, 0x40800000, 0xc0000000}};
    v.vf[3] = c.r[4];
    v.acc = {.w = {0x40400000, 0x41000000, 0xc0000000, 0x3f800000}};
    v.q = 0x3f400000;
    v.i = 0x41800000;
    v.r = 0x400011;
    v.vi[1] = 0xfffe;
    v.vi[2] = 5;
    v.status = 0x55a;
    v.mac = 0x1234;
    v.clip = 0xabcdef;
    v.cmsar0 = 7;
    v.tpc = 0x20;
    std::memset(g_vu0_mem, 0xa5, sizeof g_vu0_mem);
    std::memset(g_ram + kData, 0x22, 16);
    // No absolute targets. Reuse the interpreter PC for each routine to keep
    // its one-time fallback diagnostic to a single line.
    const unsigned length = (ee_words[offset] >> 21) == 0x248 ? 5 : 3;
    std::memcpy(g_ram + kText, ee_words + offset, length * 4);
}

void compare(const std::string &name, const Cpu &ref) {
    const auto &v = g_cpu.vu0, &r = ref.vu0;
    for (int i = 0; i < 32; ++i) {
        for (int half = 0; half < 2; ++half) {
            check(std::format("{} vf{}[{}]", name, i, half), v.vf[i].d[half], r.vf[i].d[half]);
            check(std::format("{} r{}[{}]", name, i, half), g_cpu.r[i].d[half], ref.r[i].d[half]);
        }
    }
    for (int i = 0; i < 16; ++i)
        check(std::format("{} vi{}", name, i), v.vi[i], r.vi[i]);
    for (int i = 0; i < 2; ++i) check(name + " acc", v.acc.d[i], r.acc.d[i]);
    check(name + " I", v.i, r.i);
    check(name + " Q", v.q, r.q);
    check(name + " P", v.p, r.p);
    check(name + " R", v.r, r.r);
    check(name + " status", v.status, r.status);
    check(name + " MAC", v.mac, r.mac);
    check(name + " clip", v.clip, r.clip);
    check(name + " CMSAR0", v.cmsar0, r.cmsar0);
    check(name + " TPC", v.tpc, r.tpc);
    check(name + " budget", g_cpu.budget, ref.budget);
    check(name + " return", g_cpu.pc, 0x200000);
    check(name + " interpreter return", ref.pc, 0x200000);
}

// Additional fixed oracles for state outside the arithmetic helper tests.
void expected(unsigned word) {
    const auto &c = g_cpu;
    const auto &v = c.vu0;
    if (word == 0x4a0203fe) check("VILWR empty mask", v.vi[2], 5);
    switch (word >> 21) {
    case 0x241: // QMFC2 and QMTC2 copy both halves, including the upper 64 bits.
        check("QMFC2 low", c.r[4].d[0], 0xc08000353fc00000ull);
        check("QMFC2 high", c.r[4].d[1], 0xbf80000041100000ull);
        break;
    case 0x245:
        check("QMTC2 low", v.vf[1].d[0], 0x01234567fedcba98ull);
        check("QMTC2 high", v.vf[1].d[1], 0x89abcdef87654321ull);
        break;
    case 0x242: // CFC2 writes a sign-extended 32-bit word, preserving the high half.
        check("CFC2 high", c.r[4].d[1], 0x89abcdef87654321ull);
        if (((word >> 11) & 31) == 1) check("CFC2 VI", c.r[4].d[0], 0xfffe);
        break;
    case 0x246:
        switch ((word >> 11) & 31) {
        case 0: check("CTC2 VI0", v.vi[0], 0); break;
        case 1: check("CTC2 VI1", v.vi[1], 0xba98); break;
        case 16: check("CTC2 sticky", v.status, (0xba98 & 0xfc0) | (0x55a & 63)); break;
        case 17: check("CTC2 MAC", v.mac, 0xfedcba98); break;
        case 18: check("CTC2 clip", v.clip, 0xdcba98); break;
        case 20: check("CTC2 R", v.r, 0x5cba98); break;
        case 21: check("CTC2 I", v.i, 0xfedcba98); break;
        case 22: check("CTC2 Q", v.q, 0xfedcba98); break;
        case 27: check("CTC2 CMSAR0", v.cmsar0, 0xba98); break;
        }
        break;
    case 0x248: // This engine completes VU0 synchronously. Only BC2TL annuls the slot.
        check("BC2 delay", c.r[6].w[0], ((word >> 16) & 3) != 3);
        check("BC2 fall-through", c.r[7].w[0], (word >> 16) & 1);
        break;
    case 0x6c0: check("LQC2 alignment", v.vf[1].w[3], 0x22222222); break;
    case 0x7c0: check("SQC2 alignment", ld32(kData + 4), 0xc0800035); break;
    }
    if ((word >> 25) != 0x25) return;
    switch (word & 63) {
    case 0x30: check("VIADD wrap", v.vi[3], 3); break;
    case 0x31: check("VISUB wrap", v.vi[3], 0xfff9); break;
    case 0x32: check("VIADDI -3", v.vi[2], 0xfffb); break;
    case 0x34: check("VIAND", v.vi[3], 4); break;
    case 0x35: check("VIOR", v.vi[3], 0xffff); break;
    case 0x38: check("VCALLMS immediate", v.i, 3); break;
    case 0x39: check("VCALLMSR CMSAR0", v.i, 7); break;
    }
}
}

void ee_tests() {
    // Two tiny VU0 subroutines. Each returns its own entry index via LOI.
    std::memset(g_vu0_code, 0, sizeof g_vu0_code);
    for (unsigned pc : {3u, 7u}) {
        const unsigned ops[] = {pc, 0xc00002ff, 0x8000033c, 0x2ff};
        std::memcpy(g_vu0_code + 8 * pc, ops, sizeof ops);
    }
    vu::code_changed(0);
    for (unsigned offset : ee_entries) {
        const auto name = std::format("COP2 {:08x}", ee_words[offset]);
        const auto entry = gen::entries_0000[offset];
        check(name + " translated", entry != 0, 1);
        if (!entry) continue;
        prepare(offset);
        interpret(g_cpu, 0, 0);
        const Cpu ref = g_cpu;
        std::array<std::uint8_t, sizeof g_vu0_mem> mem;
        std::memcpy(mem.data(), g_vu0_mem, mem.size());
        Reg128 ram;
        ld128(kData, ram);

        prepare(offset);
        gen::unit_0000(g_cpu, entry, 0);
        compare(name, ref);
        check(name + " VU memory", std::memcmp(mem.data(), g_vu0_mem, mem.size()) == 0, 1);
        check(name + " EE memory", std::memcmp(&ram, g_ram + kData, 16) == 0, 1);
        expected(ee_words[offset]);
    }
    std::printf("EE COP2: %zu translated entries vs interpreter\n", std::size(ee_entries));
}
