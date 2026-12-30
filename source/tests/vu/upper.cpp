// SPDX-License-Identifier: GPL-3.0-or-later
#include "cases.hpp"

#include <array>
#include <string>

namespace vt {
namespace {

// Small integers make every intermediate exact, even on a PS2. Use integer
// arithmetic as the oracle so it shares no FP helper with either backend.
using Lanes = std::array<int, 4>;
constexpr Lanes s{2, -3, 5, -7}, t{-4, 1, -2, 4}, acc{11, -13, 17, -19};
constexpr Lanes old{23, -29, 31, -37};
constexpr int imm = 3, quotient = -6;
u32 word(int n) { return bits(static_cast<float>(n)); }

// The alternate encoding replaces Fd with the function index and targets
// ACC. MAX and MINI have neither an accumulator form nor a Q form.
struct Family {
    const char *name;
    unsigned vec, bc, i, q;
    int (*result)(int, int, int);
};
constexpr Family families[] = {
    {"ADD",  0x28, 0x00, 0x22, 0x20, [](int x, int y, int)   { return x + y; }},
    {"SUB",  0x2c, 0x04, 0x26, 0x24, [](int x, int y, int)   { return x - y; }},
    {"MUL",  0x2a, 0x18, 0x1e, 0x1c, [](int x, int y, int)   { return x * y; }},
    {"MADD", 0x29, 0x08, 0x23, 0x21, [](int x, int y, int a) { return a + x * y; }},
    {"MSUB", 0x2d, 0x0c, 0x27, 0x25, [](int x, int y, int a) { return a - x * y; }},
    {"MAX",  0x2b, 0x10, 0x1d, 0,    [](int x, int y, int)   { return x > y ? x : y; }},
    {"MINI", 0x2f, 0x14, 0x1f, 0,    [](int x, int y, int)   { return x < y ? x : y; }},
};

constexpr unsigned special(unsigned index) { return 0x3cu | (index & 3u) | ((index >> 2) << 6); }

Case &start(Cases &cases, const std::string &name) {
    Case &c = cases.emplace_back();
    c.name = "upper/" + name;
    auto &r = c.initial.r;
    for (int n = 0; n < 4; ++n) {
        r.vf[1].w[n] = word(s[n]);
        r.vf[2].w[n] = word(t[n]);
        r.vf[3].w[n] = word(old[n]);
        r.acc.w[n] = word(acc[n]);
    }
    r.i = word(imm);
    r.q = word(quotient);
    r.mac = 0x41;
    r.status = 0xc3;
    r.vi[1] = 0xffff;
    r.vi[2] = 0xdead;
    return c;
}

void expect(const char *label, const ps2::Reg128 &reg, Lanes expected) {
    for (int n = 0; n < 4; ++n)
        check(std::string(label) + "." + "xyzw"[n], reg.w[n], word(expected[n]));
}

// FMAND vi2,vi1 four cycles after issue makes MAC observable on VU1.
void read_mac(Case &c) {
    for (int k = 0; k < 3; ++k) c.emit();
    c.emit((0x1au << 25) | (2u << 16) | (1u << 11));
    c.end();
}

void arithmetic(Cases &cases, const Family &f, bool to_acc) {
    const std::string name = std::string(f.name) + (to_acc ? "A" : "");
    const auto form = [&](const std::string &suffix, unsigned fn, Lanes rhs) {
        Case &c = start(cases, name + suffix);
        const unsigned opcode = to_acc ? special(fn) : (3u << 6) | fn;
        const unsigned ft = suffix == "i" || suffix == "q" ? 0 : 2;
        c.emit(NOP, (15u << 21) | (ft << 16) | (1u << 11) | opcode);
        read_mac(c);
        Lanes result{};
        unsigned mac = 0;
        for (int n = 0; n < 4; ++n) {
            result[n] = f.result(s[n], rhs[n], acc[n]);
            if (result[n] == 0) mac |= 8u >> n;
            if (result[n] < 0) mac |= 0x80u >> n;
        }
        // MIN/MAX leave flags intact. For arithmetic, current Z/S are
        // replaced and the two previously set sticky bits survive.
        if (!f.q) mac = c.initial.r.mac;
        const unsigned status = 0xc0u | ((mac & 15) ? 1u : 0u) | ((mac & 0xf0) ? 2u : 0u);
        c.verify = [=](const State &out, int) {
            expect("vf3", out.r.vf[3], to_acc ? old : result);
            expect("acc", out.r.acc, to_acc ? result : acc);
            check("mac", out.r.mac, mac);
            check("status", out.r.status, status);
            check("FMAND", out.r.vi[2], mac);
        };
    };
    form("", f.vec, t);
    for (unsigned n = 0; n < 4; ++n)
        form(std::string(1, "xyzw"[n]), f.bc + n, {t[n], t[n], t[n], t[n]});
    form("i", f.i, {imm, imm, imm, imm});
    if (f.q) form("q", f.q, {quotient, quotient, quotient, quotient});
}

} // namespace

void upper(Cases &cases) {
    for (const auto &f : families) {
        arithmetic(cases, f, false);
        if (f.q) arithmetic(cases, f, true);
    }

    // ADDx vf2,vf1,vf2x reads the original x for every lane even when
    // writing x. Bit 3 selects x. Inactive lanes retain their old data
    // and contribute no bits to MAC, including the empty mask.
    for (unsigned d = 0; d < 16; ++d) {
        Case &c = start(cases, "ADDx alias mask " + std::to_string(d));
        c.emit(NOP, (d << 21) | (2u << 16) | (1u << 11) | (2u << 6));
        read_mac(c);
        c.verify = [d](const State &out, int) {
            Lanes result = t;
            for (int n = 0; n < 4; ++n)
                if (d & (8u >> n)) result[n] = s[n] + t[0];
            expect("vf2", out.r.vf[2], result);
            const unsigned mac = (d & 0xdu) << 4; // -2, -7, 1, -11
            check("FMAND", out.r.vi[2], mac);
            check("mac", out.r.mac, mac);
            check("status", out.r.status, 0xc0u | (mac ? 2u : 0u));
        };
    }
    {
        // OPMULA forms the cyclic products sy*tz, sz*tx, sx*ty in ACC.
        // OPMSUB reverses the operands here to finish s cross t, in place.
        // Neither instruction touches w.
        Case &c = start(cases, "OPMULA OPMSUB");
        c.emit(NOP, (14u << 21) | (2u << 16) | (1u << 11) | special(0x2e));
        c.emit(NOP, (14u << 21) | (1u << 16) | (2u << 11) | (1u << 6) | 0x2eu);
        read_mac(c);
        c.verify = [](const State &out, int) {
            expect("acc", out.r.acc, {6, -20, 2, -19});
            expect("vf1", out.r.vf[1], {1, -16, -10, -7});
            check("FMAND", out.r.vi[2], 0x60);
        };
    }
    {
        // vf0 discards writes but the arithmetic still sets MAC.
        Case &c = start(cases, "SUB vf0");
        c.emit(NOP, (15u << 21) | (1u << 16) | (1u << 11) | 0x2cu);
        read_mac(c);
        c.verify = [](const State &out, int) {
            expect("vf0", out.r.vf[0], {0, 0, 0, 1});
            check("FMAND", out.r.vi[2], 15u);
        };
    }
    {
        // The I bit loads a literal after its paired upper consumes old I.
        Case &c = start(cases, "ADDi paired literal");
        c.emit(word(-1), 0x80000000u | (15u << 21) | (1u << 11) | (3u << 6) | 0x22u);
        c.emit(NOP, (15u << 21) | (1u << 11) | (1u << 6) | 0x22u);
        c.end();
        c.verify = [](const State &out, int) {
            expect("vf3", out.r.vf[3], {5, 0, 8, -4});
            expect("vf1", out.r.vf[1], {1, -4, 4, -8});
            check("I", out.r.i, word(-1));
        };
    }
}

} // namespace vt
