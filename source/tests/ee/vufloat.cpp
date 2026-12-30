#include "cases.hpp"

#include <algorithm>
#include <bit>

namespace ee {
namespace {
using enum Op;

constexpr u32 macro(u32 mask, u32 ft, u32 fs, u32 fd, u32 fn) {
    return 0x4a000000u | R(mask, ft, fs, fd, fn);
}

constexpr u32 bits(int n) { return std::bit_cast<u32>(float(n)); }
Reg128 lanes(u32 x, u32 y, u32 z, u32 w) {
    Reg128 r{};
    r.w[0] = x;
    r.w[1] = y;
    r.w[2] = z;
    r.w[3] = w;
    return r;
}

// Small integer vectors. Every product and intermediate is exactly representable.
enum class Kind { add, sub, mul, madd, msub, max, mini };
enum class Source { vf, bc, i, q };
struct Arithmetic {
    Op op;
    Kind kind;
    Source src;
    u32 code;  // function for VF destinations, SPECIAL2 subopcode for ACC
    void (*vf)(Vu0Regs&, unsigned, unsigned, unsigned, unsigned);
    void (*acc)(Vu0Regs&, unsigned, unsigned, unsigned) = nullptr;
};

constexpr Arithmetic table[] = {
    {Vadd, Kind::add, Source::vf, 0x28, vu::add},
    {Vsub, Kind::sub, Source::vf, 0x2c, vu::sub},
    {Vmul, Kind::mul, Source::vf, 0x2a, vu::mul},
    {Vmadd, Kind::madd, Source::vf, 0x29, vu::madd},
    {Vmsub, Kind::msub, Source::vf, 0x2d, vu::msub},
    {Vmax, Kind::max, Source::vf, 0x2b, vu::max},
    {Vmini, Kind::mini, Source::vf, 0x2f, vu::mini},
    {Vaddbc, Kind::add, Source::bc, 0x00, vu::addbc},
    {Vsubbc, Kind::sub, Source::bc, 0x04, vu::subbc},
    {Vmulbc, Kind::mul, Source::bc, 0x18, vu::mulbc},
    {Vmaddbc, Kind::madd, Source::bc, 0x08, vu::maddbc},
    {Vmsubbc, Kind::msub, Source::bc, 0x0c, vu::msubbc},
    {Vmaxbc, Kind::max, Source::bc, 0x10, vu::maxbc},
    {Vminibc, Kind::mini, Source::bc, 0x14, vu::minibc},
    {Vaddi, Kind::add, Source::i, 0x22, vu::addbc},
    {Vsubi, Kind::sub, Source::i, 0x26, vu::subbc},
    {Vmuli, Kind::mul, Source::i, 0x1e, vu::mulbc},
    {Vmaddi, Kind::madd, Source::i, 0x23, vu::maddbc},
    {Vmsubi, Kind::msub, Source::i, 0x27, vu::msubbc},
    {Vmaxi, Kind::max, Source::i, 0x1d, vu::maxbc},
    {Vminii, Kind::mini, Source::i, 0x1f, vu::minibc},
    {Vaddq, Kind::add, Source::q, 0x20, vu::addbc},
    {Vsubq, Kind::sub, Source::q, 0x24, vu::subbc},
    {Vmulq, Kind::mul, Source::q, 0x1c, vu::mulbc},
    {Vmaddq, Kind::madd, Source::q, 0x21, vu::maddbc},
    {Vmsubq, Kind::msub, Source::q, 0x25, vu::msubbc},
    {Vadda, Kind::add, Source::vf, 0x28, nullptr, vu::adda},
    {Vsuba, Kind::sub, Source::vf, 0x2c, nullptr, vu::suba},
    {Vmula, Kind::mul, Source::vf, 0x2a, nullptr, vu::mula},
    {Vmadda, Kind::madd, Source::vf, 0x29, nullptr, vu::madda},
    {Vmsuba, Kind::msub, Source::vf, 0x2d, nullptr, vu::msuba},
    {Vaddabc, Kind::add, Source::bc, 0x00, nullptr, vu::addabc},
    {Vsubabc, Kind::sub, Source::bc, 0x04, nullptr, vu::subabc},
    {Vmulabc, Kind::mul, Source::bc, 0x18, nullptr, vu::mulabc},
    {Vmaddabc, Kind::madd, Source::bc, 0x08, nullptr, vu::maddabc},
    {Vmsubabc, Kind::msub, Source::bc, 0x0c, nullptr, vu::msubabc},
    {Vaddai, Kind::add, Source::i, 0x22, nullptr, vu::addabc},
    {Vsubai, Kind::sub, Source::i, 0x26, nullptr, vu::subabc},
    {Vmulai, Kind::mul, Source::i, 0x1e, nullptr, vu::mulabc},
    {Vmaddai, Kind::madd, Source::i, 0x23, nullptr, vu::maddabc},
    {Vmsubai, Kind::msub, Source::i, 0x27, nullptr, vu::msubabc},
    {Vaddaq, Kind::add, Source::q, 0x20, nullptr, vu::addabc},
    {Vsubaq, Kind::sub, Source::q, 0x24, nullptr, vu::subabc},
    {Vmulaq, Kind::mul, Source::q, 0x1c, nullptr, vu::mulabc},
    {Vmaddaq, Kind::madd, Source::q, 0x21, nullptr, vu::maddabc},
    {Vmsubaq, Kind::msub, Source::q, 0x25, nullptr, vu::msubabc},
};

void arithmetic(Cases& cases, Arithmetic a, u32 bc, u32 mask, u32 fd) {
    constexpr int s[] = {2, -3, 4, -5}, t[] = {-2, 3, 1, 5}, acc[] = {4, -9, 7, 25};
    const u32 ft = a.src == Source::vf || a.src == Source::bc ? 2 : 0;
    const u32 sub = a.code + bc;
    const u32 word = a.acc ? macro(mask, ft, 1, sub >> 2, 60 + (sub & 3)) : macro(mask, ft, 1, fd, sub);
    auto& test = cases.add(a.op, "mask" + std::to_string(mask) + "-bc" + std::to_string(bc), word);
    auto& v = test.in.c.vu0;
    for (int j = 0; j < 4; ++j) {
        v.vf[1].w[j] = bits(s[j]);
        v.vf[2].w[j] = bits(t[j]);
        v.acc.w[j] = bits(acc[j]);
    }
    v.i = bits(-4);
    v.q = bits(2);
    v.mac = 0xabcd;
    v.status = 0x830;  // sticky D and current I/D must survive
    test.expect();
    auto& out = test.out.c.vu0;
    u32 mac = 0, flags = 0;
    for (unsigned j = 0; j < 4; ++j) {
        const u32 lane = 8 >> j;
        if (!(mask & lane)) continue;
        const int b = a.src == Source::vf ? t[j] : a.src == Source::bc ? t[bc] : a.src == Source::i ? -4 : 2;
        int result = 0;
        switch (a.kind) {
        case Kind::add: result = s[j] + b; break;
        case Kind::sub: result = s[j] - b; break;
        case Kind::mul: result = s[j] * b; break;
        case Kind::madd: result = acc[j] + s[j] * b; break;
        case Kind::msub: result = acc[j] - s[j] * b; break;
        case Kind::max: result = std::max(s[j], b); break;
        case Kind::mini: result = std::min(s[j], b); break;
        }
        if (a.acc) out.acc.w[j] = bits(result);
        else if (fd) out.vf[fd].w[j] = bits(result);
        if (!result) { mac |= lane; flags |= 1; }
        if (result < 0) { mac |= lane << 4; flags |= 2; }
    }
    if (a.kind != Kind::max && a.kind != Kind::mini) {
        out.mac = mac;
        out.status |= flags | (flags << 6);
    }
    test.helper = [=](State& state) {
        auto& u = state.c.vu0;
        const u32 arg = a.src == Source::vf ? ft : a.src == Source::bc ? u.vf[ft].w[bc] :
                        a.src == Source::i ? u.i : u.q;
        if (a.acc) a.acc(u, mask, 1, arg);
        else a.vf(u, mask, fd, 1, arg);
    };
}

void extremes(Cases& cases) {
    auto binary = [&](Op op, const char* label, u32 fn, auto helper,
                      Reg128 s, Reg128 t, Reg128 acc, Reg128 result, u32 mac, u32 status) {
        auto& test = cases.add(op, label, macro(15, 2, 1, 3, fn));
        auto& v = test.in.c.vu0;
        v.vf[1] = s;
        v.vf[2] = t;
        v.acc = acc;
        test.expect();
        auto& out = test.out.c.vu0;
        out.vf[3] = result;
        out.mac = mac;
        out.status = status;
        test.helper = [helper](State& state) { helper(state.c.vu0, 15, 3, 1, 2); };
    };
    binary(Vsub, "one-guard-bit", 0x2c, vu::sub,
           lanes(bits(1), 0x80000001, 0x7f800000, bits(1)), lanes(0x33800001, 0, 0, bits(1)), {},
           lanes(0x3f7fffff, 0x80000000, 0x7f800000, 0), 0x45, 0xc3);
    binary(Vmul, "saturate-both-signs", 0x2a, vu::mul,
           lanes(0x7fffffff, 0xffffffff, 0x7f800000, 0x807fffff),
           lanes(bits(2), bits(2), 0x3f000000, bits(2)), {},
           lanes(0x7fffffff, 0xffffffff, 0x7f000000, 0x80000000), 0xc051, 0x2cb);
    binary(Vmul, "signed-underflow", 0x2a, vu::mul,
           lanes(0x80800000, 0x00800000, 1, bits(2)), lanes(0x3f000000, bits(1), bits(1), bits(1)), {},
           lanes(0x80000000, 0x00800000, 0, bits(2)), 0x88a, 0x1c7);
    binary(Vmul, "exact-maximum", 0x2a, vu::mul,
           lanes(0x7fffffff, 0xffffffff, 0x7f800000, bits(2)), lanes(bits(1), bits(1), bits(1), bits(1)), {},
           lanes(0x7fffffff, 0xffffffff, 0x7f800000, bits(2)), 0x40, 0x82);
    binary(Vadd, "near-cancellation-and-carry", 0x28, vu::add,
           lanes(0x00800000, 0x7f800000, 0x7fffffff, 0x80000000),
           lanes(0x80800001, 0x7f800000, 0, 0x80000000), {},
           lanes(0x80000000, 0x7fffffff, 0x7fffffff, 0x80000000), 0x4899, 0x3cf);
    binary(Vmsub, "final-step-flags", 0x2d, vu::msub,
           lanes(0x00800000, 0xff800000, 0xffffffff, bits(-1)), lanes(bits(1), bits(1), bits(2), bits(1)),
           lanes(0x00800001, 0x7f800000, 0, bits(2)),
           lanes(0, 0x7fffffff, 0x7fffffff, bits(3)), 0x4808, 0x34d);
    binary(Vmadd, "truncate-product-before-add", 0x29, vu::madd,
           lanes(0x3f800001, 0, 0, 0), lanes(0x3f800001, 0, 0, 0), lanes(0xbf800002, 0, 0, 0),
           {}, 15, 0x41);
}

void special(Cases& cases) {
    for (bool acc : {false, true}) {
        auto& test = cases.add(acc ? Vopmula : Vopmsub, "xyz-rotated",
                               acc ? macro(14, 2, 1, 11, 62) : macro(14, 2, 1, 1, 46));
        auto& v = test.in.c.vu0;
        v.vf[1] = lanes(bits(1), bits(2), bits(3), bits(4));
        v.vf[2] = lanes(bits(5), bits(6), bits(7), bits(8));
        v.acc = lanes(bits(14), bits(13), bits(7), bits(11));
        test.expect();
        auto& out = test.out.c.vu0;
        if (acc) out.acc = lanes(bits(14), bits(15), bits(6), bits(11));
        else {
            out.vf[1] = lanes(0, bits(-2), bits(1), bits(4));
            out.mac = 0x48;
            out.status = 0xc3;
        }
        test.helper = [acc](State& state) {
            if (acc) vu::opmula(state.c.vu0, 1, 2);
            else vu::opmsub(state.c.vu0, 1, 1, 2);
        };
    }
    {
        auto& test = cases.add(Vabs, "clear-sign-in-place", macro(11, 1, 1, 7, 61));
        test.in.c.vu0.vf[1] = lanes(0x80000000, bits(-2), 0xffffffff, 0x80000001);
        test.expect();
        test.out.c.vu0.vf[1] = lanes(0, bits(-2), 0x7fffffff, 1);
        test.helper = [](State& state) { vu::abs(state.c.vu0, 11, 1, 1); };
    }
    {
        auto& test = cases.add(Vclip, "strict-boundary-and-history", macro(14, 2, 1, 7, 63));
        auto& v = test.in.c.vu0;
        v.vf[1] = lanes(bits(3), bits(-4), bits(-2), bits(8));
        v.vf[2].w[3] = bits(-2);
        v.clip = 0xf12345;
        test.expect();
        test.out.c.vu0.clip = 0x48d149;  // +X, -Y, Z exactly on plane
        test.helper = [](State& state) { vu::clip(state.c.vu0, 1, 2); };
    }
}

void convert(Cases& cases) {
    constexpr Op itof[] = {Vitof0, Vitof4, Vitof12, Vitof15};
    constexpr Op ftoi[] = {Vftoi0, Vftoi4, Vftoi12, Vftoi15};
    constexpr int fraction[] = {0, 4, 12, 15};
    for (u32 j = 0; j < 4; ++j) {
        const int frac = fraction[j], scale = 1 << frac;
        auto& a = cases.add(itof[j], "signed-fixed-in-place", macro(15, 1, 1, 4, 60 + j));
        a.in.c.vu0.vf[1] = lanes(0u - 2 * scale, 3 * scale, 0x80000000, 0x7fffffff);
        a.expect();
        a.out.c.vu0.vf[1] = lanes(bits(-2), bits(3), 0xcf000000u - (frac << 23), 0x4effffffu - (frac << 23));
        a.helper = [frac](State& state) { vu::itof(state.c.vu0, 15, 1, 1, frac); };
        auto& b = cases.add(ftoi[j], "truncate-and-clamp", macro(15, 1, 1, 5, 60 + j));
        b.in.c.vu0.vf[1] = lanes(0xbfc00000u - (frac << 23), 0x7f800000, 0xffffffff, 0x3fe00000u - (frac << 23));
        b.expect();
        b.out.c.vu0.vf[1] = lanes(0xffffffff, 0x7fffffff, 0x80000000, 1);
        b.helper = [frac](State& state) { vu::ftoi(state.c.vu0, 15, 1, 1, frac); };
    }
}
} // namespace

void vufloat(Cases& cases) {
    for (auto a : table) {
        for (u32 bc = 0; bc < (a.src == Source::bc ? 4u : 1u); ++bc) {
            arithmetic(cases, a, bc, 15, 3);
            arithmetic(cases, a, bc, 10, a.src == Source::bc ? 2 : 1);
            if (!a.acc) arithmetic(cases, a, bc, 5, 0);
        }
    }
    extremes(cases);
    special(cases);
    convert(cases);
}
} // namespace ee
