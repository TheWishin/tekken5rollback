#include "cases.hpp"
#include <cstdlib>
#include <initializer_list>

namespace ee {
namespace {
using enum Op;

struct Arithmetic {
    Op op;
    u32 function;
    bool writes_acc;
};

constexpr Arithmetic add{AddS, 0x00, false}, adda{AddaS, 0x18, true};
constexpr Arithmetic sub{SubS, 0x01, false}, suba{SubaS, 0x19, true};
constexpr Arithmetic mul{MulS, 0x02, false}, mula{MulaS, 0x1a, true};
constexpr Arithmetic divide{DivS, 0x03, false}, root{SqrtS, 0x04, false}, reciprocal{RsqrtS, 0x16, false};
constexpr Arithmetic madd{MaddS, 0x1c, false}, madda{MaddaS, 0x1e, true};
constexpr Arithmetic msub{MsubS, 0x1d, false}, msuba{MsubaS, 0x1f, true};

struct Vector {
    const char *label;
    u32 fs, ft, answer;
    u32 acc = 0x40e00000; // 7, left alone by operations writing fd
    u32 fd = 3;
    bool exceptional = false;
};

void rows(Cases& t, Arithmetic op, std::initializer_list<Vector> vectors) {
    for (auto v : vectors) {
        const u32 fd = op.writes_acc ? 0 : v.fd;
        const u32 fs = op.op == SqrtS ? 0 : 1;
        constexpr u32 ft = 2;
        auto& x = t.add(op.op, v.label, 0x46000000u | (ft << 16) | (fs << 11) | (fd << 6) | op.function);
        auto& c = x.in.c;
        c.f[0] = 0x41100000;
        c.f[1] = v.fs;
        c.f[2] = v.ft;
        c.f[3] = 0x42f00000;
        c.facc = v.acc;
        c.fcr31 = kFpuCondition;
        x.expect();
        if (op.writes_acc) x.out.c.facc = v.answer;
        else x.out.c.f[fd] = v.answer;
        // The local arithmetic spec does not settle exceptional cause/sticky bits.
        if (v.exceptional) x.fcrMask = ~0x0003c078u;
        x.helper = [op, fd](State& s) {
            auto& cpu = s.c;
            const u32 a = cpu.f[1], b = cpu.f[2];
            auto& dst = op.writes_acc ? cpu.facc : cpu.f[fd];
            switch (op.op) {
            case AddS: case AddaS: dst = fp::add(a, b); break;
            case SubS: case SubaS: dst = fp::sub(a, b); break;
            case MulS: case MulaS: dst = fp::mul(a, b); break;
            case DivS: fpu_div(cpu, fd, a, b); break;
            case SqrtS: dst = fpu_sqrt(b); break;
            case RsqrtS: fpu_rsqrt(cpu, fd, a, b); break;
            case MaddS: case MaddaS: dst = fp::add(cpu.facc, fp::mul(a, b)); break;
            case MsubS: case MsubaS: dst = fp::sub(cpu.facc, fp::mul(a, b)); break;
            default: std::abort();
            }
        };
    }
}
} // namespace

void fpu(Cases& t) {
    constexpr u32 zero = 0, nz = 0x80000000, half = 0x3f000000, one = 0x3f800000;
    constexpr u32 two = 0x40000000, three = 0x40400000, four = 0x40800000, seven = 0x40e00000;
    constexpr u32 top = 0x7fffffff, bottom = 0xffffffff, big = 0x7f800000;
    for (auto op : {add, adda}) rows(t, op, {
        {"1.5 + 2.5", 0x3fc00000, 0x40200000, four, seven, 1},
        {"negative zeros", nz, 0x807fffff, nz, seven, 0},
        {"opposite zeros", nz, 1, zero},
        {"cancel exponent 255", 0x7fc00000, 0xffc00000, zero, seven, 2},
        {"carry into exponent 255", 0x7f000000, 0x7f000000, big},
        {"positive overflow", big, big, top, seven, 3, true},
        {"negative underflow", 0x80800001, 0x00800000, nz, seven, 3, true},
    });
    for (auto op : {sub, suba}) rows(t, op, {
        {"negative difference", one, three, 0xc0000000, seven, 2},
        {"one guard bit", one, 0x33800001, 0x3f7fffff, seven, 1},
        {"exponent gap 25", one, 0x337fffff, one, seven, 0},
        {"negative zero minus positive zero", nz, 0x007fffff, nz},
        {"negative overflow", bottom, top, bottom, seven, 3, true},
    });
    for (auto op : {mul, mula}) rows(t, op, {
        {"negative times negative", 0xbfc00000, 0xc0000000, three, seven, 2},
        {"truncate product", 0x3f800001, 0x3f800001, 0x3f800002, seven, 1},
        {"flush before multiplying", 0x80000001, big, nz, seven, 0},
        {"finite exponent 255", 0x7fc00000, half, 0x7f400000},
        {"negative overflow", big, 0xc0000000, bottom, seven, 3, true},
        {"negative underflow", 0x80800000, half, nz, seven, 3, true},
    });
    rows(t, divide, {
        {"-3 / 2", 0xc0400000, two, 0xbfc00000, seven, 1},
        {"finite exponent 255", big, two, 0x7f000000, seven, 2},
        {"negative denormal dividend", 0x80000001, two, nz, seven, 0},
        {"zero divisor", one, zero, top, seven, 3, true},
        {"negative denormal divisor", one, 0x807fffff, bottom, seven, 3, true},
        {"zero over zero", zero, zero, top, seven, 3, true},
        {"positive overflow", big, half, top, seven, 3, true},
        {"negative underflow", 0x80800000, two, nz, seven, 3, true},
        // Results of a console, published in ps2autotests (tests/cpu/ee_fpu): the last bit is not simply cut off.
        {"console: 1 / 3fffffff", one, 0x3fffffff, 0x3f000001},
        {"console: 1 / 3f800001", one, 0x3f800001, 0x3f7fffff},
        {"console: 3fffffff / 1", 0x3fffffff, one, 0x3fffffff},
        {"console: top / -top", top, bottom, 0xbf800000},
        // log(size) / log(2) as Tekken Tag Tournament works out a texture's size: 3, 6 and 7, not one less.
        {"log 8 / log 2", 0x40051591, 0x3f317217, three},
        {"log 64 / log 2", 0x40851591, 0x3f317217, 0x40c00000},
        {"log 128 / log 2", 0x409b43d4, 0x3f317217, seven},
    });
    rows(t, root, {
        {"root uses ft", one, four, two, seven, 2},
        {"negative radicand", one, 0xc1100000, three, seven, 0, true},
        {"flush input", one, 0x007fffff, zero},
        {"sqrt 2^128", one, big, 0x5f800000},
        {"console: sqrt 2", one, two, 0x3fb504f3},
        {"console: sqrt 3", one, three, 0x3fddb3d7},
        {"console: sqrt 3fffffff", one, 0x3fffffff, 0x3fb504f3},
        {"console: sqrt top", one, top, 0x5fb504f3},
        {"console: sqrt deadbeef", one, 0xdeadbeef, 0x4f152108, seven, 3, true},
    });
    rows(t, reciprocal, {
        {"-3 / sqrt 4", 0xc0400000, four, 0xbfc00000, seven, 1},
        {"negative radicand", three, 0xc1100000, one, seven, 2, true},
        {"1 / sqrt 2^128", one, big, 0x1f800000, seven, 0},
        {"zero radicand", 0xbf800000, 0x007fffff, bottom, seven, 3, true},
        {"negative denormal dividend", 0x807fffff, four, nz},
        {"console: 1 / sqrt 25", one, 0x41c80000, 0x3e4ccccd},
        {"console: 2 / sqrt 2", two, two, 0x3fb504f3},
        {"console: 3 / sqrt 3", three, three, 0x3fddb3d7},
        {"console: 1 / sqrt 3fffffff", one, 0x3fffffff, 0x3f3504f3},
        {"console: top / sqrt top", top, top, 0x5fb504f2},
        {"console: 1 / sqrt 7f800001", one, 0x7f800001, 0x1f800000},
    });
    for (auto op : {madd, madda}) rows(t, op, {
        {"7 + 2 * 3", two, three, 0x41500000, seven, 1},
        {"truncate before cancellation", 0x3f800001, 0x3f800001, zero, 0xbf800002, 2},
        {"saturate before cancellation", big, two, zero, bottom, 0, true},
        {"denormal accumulator", two, half, one, 0x80000001},
    });
    for (auto op : {msub, msuba}) rows(t, op, {
        {"7 - 2 * 3", two, three, one, seven, 2},
        {"truncate before cancellation", 0x3f800001, 0x3f800001, zero, 0x3f800002, 1},
        {"saturate before cancellation", big, two, zero, top, 0, true},
        {"subtract signed zero", 0x007fffff, big, nz, nz},
    });
}
} // namespace ee
