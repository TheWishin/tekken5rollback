// SPDX-License-Identifier: GPL-3.0-or-later
#include "cases.hpp"

namespace vt {
namespace {
using Words = std::array<u32, 4>;

void put(ps2::Reg128 &r, Words words) {
    for (unsigned i = 0; i < 4; ++i) r.w[i] = words[i];
}

void expect(const ps2::Reg128 &r, Words words) {
    constexpr const char *names[] = {"x", "y", "z", "w"};
    for (unsigned i = 0; i < 4; ++i) check(names[i], r.w[i], words[i]);
}

// Extended upper op, Fs = vf1. These operations preserve MAC and STATUS.
void unary(Cases &cases, std::string name, u32 index, Words src, Words result, u32 mask = 15, u32 ft = 2) {
    Case &c = cases.emplace_back();
    c.name = std::move(name);
    auto &r = c.initial.r;
    r.mac = 0x48;
    r.status = 0xc3;
    put(r.vf[1], src);
    c.emit(NOP, mask << 21 | ft << 16 | 1u << 11 | (index >> 2) << 6 | 0x3c | (index & 3));
    c.end();
    c.verify = [=](const State &s, int) {
        expect(s.r.vf[ft], result);
        check("MAC", s.r.mac, 0x48);
        check("STATUS", s.r.status, 0xc3);
    };
}

// docs/ESPECIFICACION_NUMERICA.md describes the PS2 model, and calls out
// VU1's faster host binary32 path. Record the differences explicitly so a
// host arithmetic change cannot silently pass by affecting both backends.
Case &binary(Cases &cases, std::string name, u32 op, Words a, Words b, Words exact, Words fast) {
    Case &c = cases.emplace_back();
    c.name = std::move(name);
    put(c.initial.r.vf[1], a);
    put(c.initial.r.vf[2], b);
    c.emit(NOP, 15u << 21 | 2u << 16 | 1u << 11 | 3u << 6 | op);
    c.end();
    c.verify = [=](const State &s, int) { expect(s.r.vf[3], s.exact ? exact : fast); };
    return c;
}
}

void floats(Cases &cases) {
    // ABS is a sign-bit operation even for exponent 0 and 255.
    const Words raw{0x80000000, 0x80000001, 0xffffffff, 0xbfc00000};
    unary(cases, "ABS raw", 0x1d, raw, {0, 1, 0x7fffffff, 0x3fc00000});
    unary(cases, "ABS.xz in place", 0x1d, raw, {0, raw[1], 0x7fffffff, raw[3]}, 10, 1);

    constexpr unsigned fractions[]{0, 4, 12, 15};
    for (unsigned i = 0; i < 4; ++i) {
        const unsigned n = fractions[i], bias = n << 23;
        const std::string suffix = std::to_string(n);
        // ±(1 + 1/32 + 1/65536) and ±the predecessor of 1, scaled
        // by 2^n and truncated toward zero on both sides.
        const u32 a = (1u << n) + ((1u << n) >> 5), b = (1u << n) - 1;
        unary(cases, "FTOI" + suffix + " fraction", 0x14 + i,
              {0x3f840080, 0xbf840080, 0x3f7fffff, 0xbf7fffff}, {a, 0u - a, b, 0u - b});
        // Neighbours just inside and on the signed 32-bit boundary.
        unary(cases, "FTOI" + suffix + " limits", 0x14 + i,
              {0x4effffff - bias, 0xceffffff - bias, 0x4f000000 - bias, 0xcf000000 - bias},
              {0x7fffff80, 0x80000080, 0x7fffffff, 0x80000000});
        unary(cases, "FTOI" + suffix + " extreme exponents", 0x14 + i,
              {0x007fffff, 0x807fffff, 0x7f800000, 0xffffffff}, {0, 0, 0x7fffffff, 0x80000000});
        // 2^24 + 3 lies halfway between representable integers. Rounding to
        // nearest-even would select 2^24 + 4. Truncation selects 2^24 + 2.
        unary(cases, "ITOF" + suffix + " cut", 0x10 + i,
              {0x01000003, 0xfefffffd, 0x7fffffff, 0x80000000},
              {0x4b800001 - bias, 0xcb800001 - bias, 0x4effffff - bias, 0xcf000000 - bias});
        unary(cases, "ITOF" + suffix + " in place", 0x10 + i, {1, 0xffffffff, 0, 3},
              {0x3f800000 - bias, 0xbf800000 - bias, 0, 3}, 14, 1);
    }

    constexpr u32 one = 0x3f800000, half = 0x3f000000, neg = 0x80000000;
    constexpr Words zeros{0, neg, 0, neg};
    binary(cases, "ADD signed zeros and cancellation", 0x28,
           {one, neg, neg, 0x807fffff}, {one | neg, neg, 0, neg}, zeros, zeros);
    binary(cases, "MUL flush inputs", 0x2a, {1, neg | 1, 0x007fffff, 0x807fffff},
           {0x7f000000, 0x7f000000, 0x40000000, 0x40000000}, zeros, zeros);
    // The first lane is the one-guard-bit example in the numeric spec.
    // Lanes z/w add 1.5 ulps, distinguishing truncation from nearest-even.
    binary(cases, "ADD guard and cut", 0x28, {one, one, one, one | neg},
           {0xb3800001, 0xb3000000, 0x34400000, 0xb4400000},
           {0x3f7fffff, one, 0x3f800001, 0xbf800001},
           {0x3f7fffff, one, 0x3f800002, 0xbf800002});
    // The PS2 represents exponent 255 as finite. VU1 fin() replaces all
    // such operands with signed 0x7f7fffff before multiplication.
    binary(cases, "MUL exponent 255", 0x2a, {0x7f800000, 0xff800000, 0x7fffffff, 0xffffffff},
           {half, half, half, half}, {0x7f000000, 0xff000000, 0x7f7fffff, 0xff7fffff},
           {0x7effffff, 0xfeffffff, 0x7effffff, 0xfeffffff});
    // Subtract 1.5 from (1 + 2^-23) * 1.5. A fused result would be
    // 0x34400000. Both paths round the product before adding ACC.
    auto &madd = binary(cases, "MADD separate product", 0x29,
                        {one + 1, (one + 1) | neg, one, one},
                        {0x3fc00000, 0x3fc00000, one, one},
                        {0x34000000, 0xb4000000, 0, 0}, {0x34800000, 0xb4800000, 0, 0});
    put(madd.initial.r.acc, {0xbfc00000, 0x3fc00000, one | neg, one | neg});

    // Runtime compatibility probe. The micro flag helpers derive O from
    // a saturated magnitude of 0x7fffffff and cannot distinguish underflow
    // from a zero input. The numeric spec instead gives U+Z on z/w and O
    // on x/y (MAC 0xc353). Keep this discrepancy visible pending hardware data.
    auto &c = cases.emplace_back();
    c.name = "MUL overflow and underflow flags";
    put(c.initial.r.vf[1], {0x7f7fffff, 0xff7fffff, 0x00800000, 0x80800000});
    put(c.initial.r.vf[2], {0x40800000, 0x40800000, half, half});
    c.initial.r.vi[1] = 0xffff;
    c.emit(NOP, 15u << 21 | 2u << 16 | 1u << 11 | 3u << 6 | 0x2a);
    for (int i = 0; i < 3; ++i) c.emit();
    c.emit(0x1au << 25 | 2u << 16 | 1u << 11); // FMAND vi2, vi1
    c.end();
    c.verify = [](const State &s, int) {
        const u32 max = s.exact ? 0x7fffffffu : 0x7f7fffffu;
        expect(s.r.vf[3], {max, max | 0x80000000, 0, 0x80000000});
        check("FMAND", s.r.vi[2], s.exact ? 0xc053 : 0x53);
        check("STATUS", s.r.status, s.exact ? 0x2cb : 0xc3);
    };
}
}
