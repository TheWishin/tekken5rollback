#include "cases.hpp"
#include <cstring>

namespace ee {
namespace {

// COP2 formats. The last argument of macro() includes the extension
// field for SPECIAL2 or the destination VI for SPECIAL1.
constexpr u32 transfer(u32 rs, u32 rt, u32 fs, u32 interlock = 0) {
    return 0x48000000 | rs << 21 | rt << 16 | fs << 11 | interlock;
}
constexpr u32 macro(u32 dest, u32 ft, u32 fs, u32 opcode) {
    return 0x4a000000 | dest << 21 | ft << 16 | fs << 11 | opcode;
}
Reg128 lanes(u32 x, u32 y, u32 z, u32 w) {
    Reg128 r{};
    r.w[0] = x;
    r.w[1] = y;
    r.w[2] = z;
    r.w[3] = w;
    return r;
}

void transfers(Cases& t) {
    // Raw vectors include both a denormal payload and a high exponent.
    const auto a = lanes(0x80000001, 0xffabcdef, 0x01234567, 0x89abcdef);
    const auto b = lanes(1, 2, 3, 4);
    for (u32 wait : {0u, 1u}) {
        auto& from = t.add(Op::Qmfc2, wait ? "interlocked" : "raw", transfer(1, 7, 9, wait));
        from.in.c.vu0.vf[9] = a;
        from.in.c.r[7] = b;
        from.expect();
        from.out.c.r[7] = a;

        auto& to = t.add(Op::Qmtc2, wait ? "interlocked" : "raw", transfer(5, 7, 9, wait));
        to.in.c.r[7] = a;
        to.in.c.vu0.vf[9] = b;
        to.expect();
        to.out.c.vu0.vf[9] = a;
    }
    auto& r0 = t.add(Op::Qmfc2, "discard r0", transfer(1, 0, 9));
    r0.in.c.vu0.vf[9] = a;
    r0.expect();
    auto& vf0 = t.add(Op::Qmtc2, "discard vf0", transfer(5, 7, 0));
    vf0.in.c.r[7] = a;
    vf0.expect();
    auto& one = t.add(Op::Qmfc2, "constant vf0", transfer(1, 7, 0));
    one.in.c.r[7] = a;
    one.expect();
    one.out.c.r[7] = lanes(0, 0, 0, 0x3f800000);
    auto& zero = t.add(Op::Qmtc2, "read r0", transfer(5, 0, 9));
    zero.in.c.vu0.vf[9] = a;
    zero.expect();
    zero.out.c.vu0.vf[9] = {};

    auto& fromVI = t.add(Op::Cfc2, "zero extend VI", transfer(2, 7, 9));
    fromVI.in.c.r[7] = a;
    fromVI.in.c.vu0.vi[9] = 0x8001;
    fromVI.expect();
    fromVI.out.c.r[7].d[0] = 0x8001;
    fromVI.helper = [](State& s) { set32(s.c.r[7], s.c.vu0.vi[9]); };
    for (u32 index : {0u, 9u}) {
        auto& x = t.add(Op::Ctc2, index ? "truncate VI" : "discard vi0", transfer(6, 7, index));
        x.in.c.r[7] = lanes(0x1234abcd, 1, 2, 3);
        x.expect();
        if (index) x.out.c.vu0.vi[index] = 0xabcd;
        x.helper = [index](State& s) { vu::set_vi(s.c.vu0, index, s.c.r[7].w[0]); };
    }
    struct Control {
        u32 reg;
        const char* name;
        u32 Vu0Regs::*field;
        u32 old, value, written;
        u64 read;
    };
    constexpr Control controls[] = {
        {16, "status", &Vu0Regs::status, 0x021, 0xfffff5c0, 0x5e1, 0x021},
        {18, "clip", &Vu0Regs::clip, 0xeeddcc, 0xffabcdef, 0xabcdef, 0xeeddcc},
        {21, "I", &Vu0Regs::i, 0x80000001, 0x7fabc123, 0x7fabc123, 0xffffffff80000001ull},
        {22, "Q", &Vu0Regs::q, 0xc0100000, 0x81234567, 0x81234567, 0xffffffffc0100000ull},
        {27, "CMSAR0", &Vu0Regs::cmsar0, 0x1cc, 0x123, 0x123, 0x1cc},
    };
    for (auto p : controls) {
        auto& read = t.add(Op::Cfc2, p.name, transfer(2, 7, p.reg));
        read.in.c.r[7] = a;
        read.in.c.vu0.*p.field = p.old;
        read.expect();
        read.out.c.r[7].d[0] = p.read;
        read.helper = [p](State& s) { set32(s.c.r[7], cfc2(s.c, p.reg)); };
        auto& write = t.add(Op::Ctc2, p.name, transfer(6, 7, p.reg));
        write.in.c.r[7] = lanes(p.value, 1, 2, 3);
        write.in.c.vu0.*p.field = p.old;
        write.expect();
        write.out.c.vu0.*p.field = p.written;
        write.helper = [p](State& s) { ctc2(s.c, p.reg, s.c.r[7].w[0]); };
    }
}

void vi(Cases& t) {
    struct Binary { Op op; u32 code, a, b, result; };
    constexpr Binary table[] = {
        {Op::Viadd, 0x30, 0xffff, 3, 2},
        {Op::Visub, 0x31, 1, 3, 0xfffe},
        {Op::Viand, 0x34, 0xa55a, 0x0ff0, 0x0550},
        {Op::Vior, 0x35, 0xa55a, 0x0ff0, 0xaffa},
    };
    for (auto p : table) {
        for (u32 d : {3u, 1u, 0u}) {
            auto& x = t.add(p.op, d == 3 ? "binary" : d ? "alias" : "discard vi0",
                            macro(0, 2, 1, d << 6 | p.code));
            x.in.c.vu0.vi[1] = p.a;
            x.in.c.vu0.vi[2] = p.b;
            x.expect();
            if (d) x.out.c.vu0.vi[d] = p.result;
            x.helper = [d, p](State& s) {
                auto& v = s.c.vu0;
                const u32 a = v.vi[1], b = v.vi[2];
                switch (p.op) {
                case Op::Viadd: vu::set_vi(v, d, a + b); break;
                case Op::Visub: vu::set_vi(v, d, a - b); break;
                case Op::Viand: vu::set_vi(v, d, a & b); break;
                case Op::Vior: vu::set_vi(v, d, a | b); break;
                default: break;
                }
            };
        }
    }
    for (int imm : {-16, 15}) {
        auto& x = t.add(Op::Viaddi, imm < 0 ? "min" : "max", macro(0, 1, 1, (imm & 31) << 6 | 0x32));
        x.in.c.vu0.vi[1] = 7;
        x.expect();
        x.out.c.vu0.vi[1] = imm < 0 ? 0xfff7 : 22;
        x.helper = [imm](State& s) { vu::set_vi(s.c.vu0, 1, s.c.vu0.vi[1] + imm); };
    }
}

void vuMemory(Cases& t) {
    const auto mem = lanes(0x11110001, 0x22228002, 0x33330003, 0x44440004);
    const auto reg = lanes(10, 20, 30, 40);
    const auto store = lanes(10, 0x22228002, 30, 0x44440004);
    const auto load = lanes(0x11110001, 20, 0x33330003, 40);
    struct Access { Op op; u32 code; bool load, pre; };
    constexpr Access rows[] = {
        {Op::Vlqi, 0x37c, true, false}, {Op::Vlqd, 0x37e, true, true},
        {Op::Vsqi, 0x37d, false, false}, {Op::Vsqd, 0x37f, false, true},
    };
    for (auto p : rows) {
        auto& x = t.add(p.op, "xz", macro(10, p.load ? 7 : 2, p.load ? 2 : 7, p.code));
        x.in.c.vu0.vi[2] = p.pre ? 6 : 5;
        x.in.c.vu0.vf[7] = reg;
        std::memcpy(x.in.vmem.data() + 80, &mem, 16);
        x.expect();
        x.out.c.vu0.vi[2] = p.pre ? 5 : 6;
        if (p.load) x.out.c.vu0.vf[7] = load;
        else std::memcpy(x.out.vmem.data() + 80, &store, 16);
        x.helper = [p](State& s) {
            auto& v = s.c.vu0;
            if (p.pre) vu::set_vi(v, 2, v.vi[2] - 1);
            if (p.load) lqc2_vu(s.c, 10, 7, v.vi[2]);
            else sqc2_vu(s.c, 10, 7, v.vi[2]);
            if (!p.pre) vu::set_vi(v, 2, v.vi[2] + 1);
        };
    }
    auto& discard = t.add(Op::Vlqi, "increment despite vf0", macro(15, 0, 2, 0x37c));
    discard.in.c.vu0.vi[2] = 5;
    std::memcpy(discard.in.vmem.data() + 80, &mem, 16);
    discard.expect();
    discard.out.c.vu0.vi[2] = 6;
    discard.helper = [](State& s) {
        auto& v = s.c.vu0;
        lqc2_vu(s.c, 15, 0, v.vi[2]);
        vu::set_vi(v, 2, v.vi[2] + 1);
    };
    auto& fixed = t.add(Op::Vsqi, "store through vi0", macro(15, 0, 7, 0x37d));
    fixed.in.c.vu0.vf[7] = reg;
    fixed.expect();
    std::memcpy(fixed.out.vmem.data(), &reg, 16);
    fixed.helper = [](State& s) {
        auto& v = s.c.vu0;
        sqc2_vu(s.c, 15, 7, v.vi[0]);
        vu::set_vi(v, 0, v.vi[0] + 1);
    };
    auto& il = t.add(Op::Vilwr, "y", macro(4, 7, 2, 0x3fe));
    il.in.c.vu0.vi[2] = 5;
    std::memcpy(il.in.vmem.data() + 80, &mem, 16);
    il.expect();
    il.out.c.vu0.vi[7] = 0x8002;
    il.helper = [](State& s) {
        std::uint16_t value;
        std::memcpy(&value, vu0_data() + vu0_addr(s.c.vu0.vi[2]) + 4, 2);
        vu::set_vi(s.c.vu0, 7, value);
    };
    auto& is = t.add(Op::Viswr, "yw", macro(5, 7, 2, 0x3ff));
    is.in.c.vu0.vi[2] = 5;
    is.in.c.vu0.vi[7] = 0x8001;
    std::memcpy(is.in.vmem.data() + 80, &mem, 16);
    is.expect();
    const auto result = lanes(0x11110001, 0x8001, 0x33330003, 0x8001);
    std::memcpy(is.out.vmem.data() + 80, &result, 16);
    is.helper = [](State& s) {
        auto* p = vu0_data() + vu0_addr(s.c.vu0.vi[2]);
        const u32 value = s.c.vu0.vi[7];
        for (int i = 0; i < 4; ++i)
            if (vu::lane(5, i)) std::memcpy(p + 4 * i, &value, 4);
    };
}

void divide(Cases& t) {
    struct Quotient { Op op; const char* label; u32 a, b, q; };
    constexpr Quotient table[] = {
        {Op::Vdiv, "minus six over two", 0xc0c00000, 0x40000000, 0xc0400000},
        {Op::Vdiv, "negative denormal numerator", 0x80001234, 0x40000000, 0x80000000},
        {Op::Vdiv, "exponent 255", 0x7f800000, 0x40000000, 0x7f000000},
        {Op::Vsqrt, "nine", 0, 0x41100000, 0x40400000},
        {Op::Vsqrt, "exponent 255", 0, 0x7f800000, 0x5f800000},
        {Op::Vrsqrt, "minus six over sqrt four", 0xc0c00000, 0x40800000, 0xc0400000},
        {Op::Vrsqrt, "one over sqrt sixteen", 0x3f800000, 0x41800000, 0x3e800000},
    };
    for (auto p : table) {
        const bool unary = p.op == Op::Vsqrt;
        const u32 code = unary ? 0x3bd : p.op == Op::Vdiv ? 0x3bc : 0x3be;
        auto& x = t.add(p.op, p.label, macro(unary ? 12 : 13, 2, unary ? 0 : 1, code));
        x.in.c.vu0.vf[1].w[1] = p.a;
        x.in.c.vu0.vf[2].w[3] = p.b;
        x.in.c.vu0.q = 0x3f000000;
        x.in.c.vu0.status = 0x41;
        x.expect();
        x.out.c.vu0.q = p.q;
        x.helper = [p](State& s) {
            auto& v = s.c.vu0;
            const u32 a = v.vf[1].w[1], b = v.vf[2].w[3];
            if (p.op == Op::Vsqrt) vu::sqrt(v, b);
            else if (p.op == Op::Vdiv) vu::div(v, a, b);
            else vu::rsqrt(v, a, b);
        };
    }
}

void random(Cases& t) {
    auto& init = t.add(Op::Vrinit, "mantissa", macro(2, 0, 1, 0x43e));
    init.in.c.vu0.vf[1].w[2] = 0xffab1234;
    init.expect();
    init.out.c.vu0.r = 0x2b1234;
    auto& mix = t.add(Op::Vrxor, "mantissa xor", macro(2, 0, 1, 0x43f));
    mix.in.c.vu0.vf[1].w[2] = 0xffab1234;
    mix.in.c.vu0.r = 0x7fffff;
    mix.expect();
    mix.out.c.vu0.r = 0x54edcb;
    struct Sample { Op op; u32 seed, next, value; const char* label; };
    constexpr Sample table[] = {
        {Op::Vrget, 0x123456, 0x123456, 0x3f923456, "unchanged"},
        {Op::Vrnext, 0x400001, 3, 0x3f800003, "bit 22"},
        {Op::Vrnext, 0x10, 0x21, 0x3f800021, "bit 4"},
        {Op::Vrnext, 0x400010, 0x20, 0x3f800020, "both taps"},
    };
    for (auto p : table) {
        auto& x = t.add(p.op, p.label, macro(9, 2, 0, p.op == Op::Vrget ? 0x43d : 0x43c));
        x.in.c.vu0.r = p.seed;
        x.in.c.vu0.vf[2] = lanes(1, 2, 3, 4);
        x.expect();
        x.out.c.vu0.r = p.next;
        x.out.c.vu0.vf[2] = lanes(p.value, 2, 3, p.value);
        x.helper = [p](State& s) {
            auto& v = s.c.vu0;
            if (p.op == Op::Vrnext) v.r = vu::rand_next(v.r);
            vu::apply(v, 9, 2, [&](int) { return v.r | fp::kOne; });
        };
    }
}
} // namespace

void vuother(Cases& t) {
    transfers(t);
    vi(t);
    vuMemory(t);
    divide(t);
    random(t);

    auto& move = t.add(Op::Vmove, "yw raw", macro(5, 2, 1, 0x33c));
    move.in.c.vu0.vf[1] = lanes(10, 0x80000001, 30, 0x7fffffff);
    move.in.c.vu0.vf[2] = lanes(1, 2, 3, 4);
    move.expect();
    move.out.c.vu0.vf[2] = lanes(1, 0x80000001, 3, 0x7fffffff);
    move.helper = [](State& s) { vu::move(s.c.vu0, 5, 2, 1); };
    auto& rotate = t.add(Op::Vmr32, "in place", macro(15, 1, 1, 0x33d));
    rotate.in.c.vu0.vf[1] = lanes(1, 2, 3, 4);
    rotate.expect();
    rotate.out.c.vu0.vf[1] = lanes(2, 3, 4, 1);
    rotate.helper = [](State& s) { vu::mr32(s.c.vu0, 15, 1, 1); };
    auto& mt = t.add(Op::Vmtir, "truncate z", macro(2, 2, 1, 0x3fc));
    mt.in.c.vu0.vf[1].w[2] = 0x1234abcd;
    mt.expect();
    mt.out.c.vu0.vi[2] = 0xabcd;
    mt.helper = [](State& s) { vu::set_vi(s.c.vu0, 2, s.c.vu0.vf[1].w[2]); };
    auto& mf = t.add(Op::Vmfir, "sign extend xw", macro(9, 2, 1, 0x3fd));
    mf.in.c.vu0.vi[1] = 0x8001;
    mf.in.c.vu0.vf[2] = lanes(1, 2, 3, 4);
    mf.expect();
    mf.out.c.vu0.vf[2] = lanes(0xffff8001, 2, 3, 0xffff8001);
    mf.helper = [](State& s) { vu::mfir(s.c.vu0, 9, 2, 1); };

    for (auto op : {Op::Vcallms, Op::Vcallmsr}) {
        auto& x = t.add(op, "micro address", op == Op::Vcallms ? 0x4a000038 | (0x145 << 6) : 0x4a00d839);
        x.in.c.vu0.cmsar0 = 0x1ab;
        x.expect();
        x.out.event = Event::vcallms;
        x.out.arg = op == Op::Vcallms ? 0xa28 : 0xd58;
    }
    for (auto op : {Op::Vnop, Op::Vwaitq}) {
        auto& x = t.add(op, "idle", macro(0, 0, 0, op == Op::Vnop ? 0x2ff : 0x3bf));
        x.in.c.vu0.q = 0x41200000;
        x.in.c.vu0.vf[1] = lanes(1, 2, 3, 4);
        x.in.c.vu0.status = 0x865;
        x.expect();
    }
}
} // namespace ee
