#include "cases.hpp"

namespace ee {
namespace {
using enum Op;

constexpr u32 cop(u32 fmt, u32 ft, u32 fs, u32 fd = 0, u32 fn = 0) {
    return (0x11u << 26) | R(fmt, ft, fs, fd, fn);
}

void transfers(Cases& cases) {
    struct Word { u32 bits; u64 extended; };
    constexpr Word words[] = {{0x80000001, 0xffffffff80000001ull}, {0x7fffffff, 0x7fffffff}, {0, 0}};
    for (auto [bits, wide] : words) {
        for (u32 rt : {7u, 0u}) {
            auto& read = cases.add(Mfc1, "F0 raw word", cop(0, rt, 0));
            read.in.c.f[0] = bits;
            read.in.c.r[7] = {{0xfeedface12345678ull, 0xabcdef0123456789ull}};
            read.expect();
            if (rt) read.out.c.r[rt].d[0] = wide;
            read.helper = [rt](State& s) {
                if (rt) set32(s.c.r[rt], s.c.f[0]);
            };

            auto& write = cases.add(Mtc1, "overwrite F0", cop(4, rt, 0));
            write.in.c.f[0] = 0xdeadbeef;
            write.in.c.r[7] = {{0x13579bdf00000000ull | bits, 0x1122334455667788ull}};
            write.expect();
            write.out.c.f[0] = rt ? bits : 0u;
        }
    }
    for (u32 flags : {0x01000001u, 0x0183c079u}) {
        for (u32 rt : {3u, 0u}) {
            auto& read = cases.add(Cfc1, "read FCR31", cop(2, rt, 31));
            read.in.c.fcr31 = flags;
            read.in.c.r[3] = {{~0ull, ~0ull}};
            read.expect();
            if (rt) read.out.c.r[rt].d[0] = flags;
            read.helper = [rt](State& s) {
                const auto v = cfc1(s.c, 31);
                if (rt) set32(s.c.r[rt], v);
            };
        }
        auto& write = cases.add(Ctc1, "replace FCR31 flags", cop(6, 3, 31));
        write.in.c.r[3].d[0] = 0xaaaaaaaa00000000ull | flags;
        write.in.c.fcr31 = flags ^ 0x0083c078;
        write.expect();
        write.out.c.fcr31 = flags;
        write.helper = [](State& s) { ctc1(s.c, 31, s.c.r[3].w[0]); };
    }
}

struct Unary { Op op; u32 fn, src, expected; const char* label; };
constexpr Unary unary[] = {
    {AbsS, 5, 0x80000000, 0,          "-0"},
    {AbsS, 5, 0xff800001, 0x7f800001, "extended exponent"},
    {AbsS, 5, 0x80000001, 1,          "keep fraction"},
    {MovS, 6, 0xffffffff, 0xffffffff, "most negative finite"},
    {MovS, 6, 0x80000000, 0x80000000, "-0"},
    {MovS, 6, 0x007fffff, 0x007fffff, "raw exponent zero"},
    {NegS, 7, 0,          0x80000000, "+0"},
    {NegS, 7, 0x80000001, 1,          "keep fraction"},
    {NegS, 7, 0x7fffffff, 0xffffffff, "most positive finite"},
    {CvtWS, 36, 0x3ff00000, 1,          "+1.875"},
    {CvtWS, 36, 0xbff00000, 0xffffffff, "-1.875"},
    {CvtWS, 36, 0x807fffff, 0,          "negative exponent zero"},
    {CvtWS, 36, 0x4effffff, 0x7fffff80, "2^31 - 128"},
    {CvtWS, 36, 0x4f000000, 0x7fffffff, "2^31 saturates"},
    {CvtWS, 36, 0xcf000000, 0x80000000, "-2^31"},
    {CvtWS, 36, 0xff800000, 0x80000000, "-2^128 saturates"},
    {CvtWS, 36, 0x7fffffff, 0x7fffffff, "positive extended exponent"},
    {CvtSW, 32, 0,          0,          "zero"},
    {CvtSW, 32, 0xffffffff, 0xbf800000, "minus one"},
    {CvtSW, 32, 0x01000003, 0x4b800001, "2^24 + 3 truncates"},
    {CvtSW, 32, 0xfefffffd, 0xcb800001, "-(2^24 + 3) truncates"},
    {CvtSW, 32, 0x7fffffff, 0x4effffff, "discard low seven ones"},
    {CvtSW, 32, 0x80000000, 0xcf000000, "-2^31"},
};

struct Pair {
    u32 a, b, maximum, minimum;
    bool equal, less, less_equal;
    const char* label;
};
constexpr Pair pairs[] = {
    {0xbf800000, 0xc0000000, 0xbf800000, 0xc0000000, false, false, false, "-1 > -2"},
    {0x40000000, 0x40000000, 0x40000000, 0x40000000, true,  false, true,  "2 == 2"},
    {0x80000000, 0,          0,          0x80000000, true,  false, true,  "-0, +0"},
    {0,          0x80000000, 0,          0x80000000, true,  false, true,  "+0, -0"},
    {0x007fffff, 0x80000001, 0x007fffff, 0x80000001, true,  false, true,  "exponent zero"},
    {0xff800000, 0x7f800000, 0x7f800000, 0xff800000, false, true,  true,  "-2^128 < 2^128"},
    {0x7f800000, 0x7fffffff, 0x7fffffff, 0x7f800000, false, true,  true,  "extended fractions"},
    {0x7fffffff, 0x7fffffff, 0x7fffffff, 0x7fffffff, true,  false, true,  "extended equality"},
};
} // namespace

void cop1(Cases& cases) {
    transfers(cases);
    for (const auto& row : unary) {
        for (u32 fd : {0u, 5u}) {
            auto& t = cases.add(row.op, row.label, cop(row.op == CvtSW ? 20 : 16, 0, 5, fd, row.fn));
            t.in.c.f[0] = 0x12345678;
            t.in.c.f[5] = row.src;
            t.expect();
            t.out.c.f[fd] = row.expected;
            if (row.op == CvtWS)
                t.helper = [fd](State& s) { s.c.f[fd] = fp::cvt_w_s(s.c.f[5]); };
            if (row.op == CvtSW)
                t.helper = [fd](State& s) { s.c.f[fd] = fp::cvt_s_w(s.c.f[5]); };
        }
    }
    for (const auto& row : pairs) {
        for (Op op : {MaxS, MinS}) {
            for (u32 fd : {0u, 5u, 6u}) {
                auto& t = cases.add(op, row.label, cop(16, 6, 5, fd, op == MaxS ? 40 : 41));
                t.in.c.f[0] = 0x12345678;
                t.in.c.f[5] = row.a;
                t.in.c.f[6] = row.b;
                t.expect();
                t.out.c.f[fd] = op == MaxS ? row.maximum : row.minimum;
                t.helper = [op, fd](State& s) {
                    auto& f = s.c.f;
                    f[fd] = op == MaxS ? fp::max(f[5], f[6]) : fp::min(f[5], f[6]);
                };
            }
        }
        struct Predicate { Op op; u32 fn; bool expected; };
        const Predicate predicates[] = {{CF, 48, false}, {CEq, 50, row.equal},
                                        {CLt, 52, row.less}, {CLe, 54, row.less_equal}};
        for (const auto p : predicates) {
            auto& t = cases.add(p.op, row.label, cop(16, 6, 5, 0, p.fn));
            t.in.c.f[5] = row.a;
            t.in.c.f[6] = row.b;
            t.in.c.fcr31 = p.expected ? 0x01000079 : 0x01800079;
            t.expect();
            t.out.c.fcr31 = p.expected ? 0x01800079 : 0x01000079;
            t.helper = [op = p.op](State& s) {
                const auto a = fp::key(s.c.f[5]), b = fp::key(s.c.f[6]);
                fpu_compare(s.c, (op == CEq && a == b) || (op == CLt && a < b) || (op == CLe && a <= b));
            };
        }
    }
}
} // namespace ee
