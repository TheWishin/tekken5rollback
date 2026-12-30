#include "cases.hpp"
#include "ps2/mmi.hpp"

namespace ee {
namespace {
constexpr u32 mmi_op = 28u << 26;
constexpr u64 guard = 0xfedcba9876543210ull;

void seed(Cpu& c) {
    c.hi.d[0] = 0xdeadbeefacbd1234ull;
    c.hi.d[1] = 0x0123456789abcdefull;
    c.lo.d[0] = 0x89abcdef11223344ull;
    c.lo.d[1] = 0x54321098fedcba98ull;
    for (unsigned i = 1; i <= 3; ++i) {
        c.r[i].d[0] = guard + i;
        c.r[i].d[1] = guard - i;
    }
}

// Each expected half is already sign extended. No runtime arithmetic or
// helper is used to compute a result. Both pipelines run the same table.
struct Arithmetic {
    Op op[2];
    u32 encoding[2];
    void (*run)(Cpu&, int, u32, u32);
    bool writes_rd;
};
constexpr Arithmetic mult{{Op::Mult, Op::Mult1}, {24, mmi_op | 24}, mmi::mult, true};
constexpr Arithmetic multu{{Op::Multu, Op::Multu1}, {25, mmi_op | 25}, mmi::multu, true};
constexpr Arithmetic madd{{Op::Madd, Op::Madd1}, {mmi_op, mmi_op | 32}, mmi::madd, true};
constexpr Arithmetic maddu{{Op::Maddu, Op::Maddu1}, {mmi_op | 1, mmi_op | 33}, mmi::maddu, true};
constexpr Arithmetic divide{{Op::Div, Op::Div1}, {26, mmi_op | 26}, mmi::div, false};
constexpr Arithmetic divideu{{Op::Divu, Op::Divu1}, {27, mmi_op | 27}, mmi::divu, false};

struct Calculation {
    Arithmetic a;
    const char* label;
    u32 rs_value, rt_value;
    std::int64_t hi, lo;
    u32 rd = 0;
    u64 accumulator = 0;
};
constexpr Calculation calculations[] = {
    {mult,   "negative",       0xffffffff, 0x7fffffff, -1, -2147483647, 3},
    {mult,   "square min",     0x80000000, 0x80000000, 0x40000000, 0, 1},
    {mult,   "discard rd",     0x80000000, 2, -1, 0},
    {mult,   "zero source",    0, 0xffffffff, 0, 0, 2},
    {multu,  "square max",     0xffffffff, 0xffffffff, -2, 1, 3},
    {multu,  "alias rt",       0xffffffff, 2, 1, -2, 2},
    {multu,  "discard rd",     0x80000000, 1, 0, -2147483648ll},
    {multu,  "zero source",    0x80000000, 0, 0, 0, 1},
    {madd,   "borrow",         0xfffffffe, 3, 0x7fffffff, -5, 3, 0x8000000000000001ull},
    {madd,   "signed wrap",    1, 1, -2147483648ll, 0, 1, 0x7fffffffffffffffull},
    {madd,   "discard rd",     2, 2, 0, 3, 0, 0xffffffffffffffffull},
    {madd,   "zero source",    0, 2, 1, -1, 2, 0x1ffffffffull},
    {maddu,  "carry",          0xffffffff, 2, -2147483648ll, 3, 3, 0x7ffffffe00000005ull},
    {maddu,  "unsigned wrap",  0xffffffff, 0xffffffff, 0, 0, 2, 0x1ffffffffull},
    {maddu,  "discard rd",     3, 3, -1, -7, 0, 0xfffffffffffffff0ull},
    {maddu,  "zero source",    0xffffffff, 0, -1, 1, 1, 0xffffffff00000001ull},
    {divide, "truncate",       0xfffffff5, 3, -2, -3},
    {divide, "negative divisor", 11, 0xfffffffd, 2, -3},
    {divide, "min over -1",    0x80000000, 0xffffffff, 0, -2147483648ll},
    {divide, "negative over 0", 0xfffffffe, 0, -2, 1},
    {divide, "positive over 0", 7, 0, 7, -1},
    {divide, "zero over 0",    0, 0, 0, -1},
    {divideu,"high quotient",  0x80000001, 1, 0, -2147483647},
    {divideu,"high remainder", 0xfffffffe, 0xffffffff, -2, 0},
    {divideu,"nonexact",       0xffffffff, 2, 1, 0x7fffffff},
    {divideu,"over 0",         0x80000000, 0, -2147483648ll, -1},
};

void arithmetic(Cases& t, int pipe) {
    for (const auto& v : calculations) {
        const u32 rs = v.rs_value ? 1 : 0;
        const u32 rt = v.rt_value == v.rs_value ? rs : (v.rt_value ? 2 : 0);
        auto& x = t.add(v.a.op[pipe], v.label, v.a.encoding[pipe] | R(rs, rt, v.rd, 0, 0));
        auto& c = x.in.c;
        seed(c);
        c.r[1].w[0] = v.rs_value;
        c.r[2].w[0] = v.rt_value;
        // Poison the high words. MADD reads HI[31:0] concatenated with LO[31:0].
        c.hi.w[pipe * 2] = static_cast<u32>(v.accumulator >> 32);
        c.lo.w[pipe * 2] = static_cast<u32>(v.accumulator);
        x.expect();
        x.out.c.hi.sd[pipe] = v.hi;
        x.out.c.lo.sd[pipe] = v.lo;
        if (v.rd) x.out.c.r[v.rd].sd[0] = v.lo;
        x.helper = [pipe, rs, rt, rd = v.rd, a = v.a](State& s) {
            auto& cpu = s.c;
            a.run(cpu, pipe, cpu.r[rs].w[0], cpu.r[rt].w[0]);
            // The scalar helper ends at HI/LO. The generated code owns rd.
            if (a.writes_rd && rd) cpu.r[rd].d[0] = cpu.lo.d[pipe];
        };
    }
}

void transfers(Cases& t, int pipe) {
    struct Transfer { Op op[2]; u32 fn; bool to, hi; };
    constexpr Transfer moves[] = {
        {{Op::Mfhi, Op::Mfhi1}, 16, false, true},
        {{Op::Mthi, Op::Mthi1}, 17, true, true},
        {{Op::Mflo, Op::Mflo1}, 18, false, false},
        {{Op::Mtlo, Op::Mtlo1}, 19, true, false},
    };
    for (const auto& m : moves) {
        for (u32 reg : {0u, 3u}) {
            const u32 word = R(m.to ? reg : 0, 0, m.to ? 0 : reg, 0, m.fn);
            auto& x = t.add(m.op[pipe], reg ? "full doubleword" : "zero register",
                            (pipe ? mmi_op : 0) | word);
            seed(x.in.c);
            x.expect();
            auto& half = (m.hi ? x.out.c.hi : x.out.c.lo).d[pipe];
            if (m.to) half = x.in.c.r[reg].d[0];
            else if (reg) x.out.c.r[reg].d[0] = half;
        }
    }
}
} // namespace

void muldiv(Cases& t) {
    for (int pipe : {0, 1}) {
        arithmetic(t, pipe);
        transfers(t, pipe);
    }
    for (u32 rd : {0u, 3u}) {
        auto& x = t.add(Op::Mfsa, rd ? "byte offset" : "zero register", R(0, 0, rd, 0, 40));
        seed(x.in.c);
        x.in.c.sa = 15;
        x.expect();
        if (rd) x.out.c.r[rd].d[0] = 15;
    }
    struct Offset { Op op; u32 word, value, result; };
    constexpr Offset offsets[] = {
        {Op::Mtsa,  R(1, 0, 0, 0, 41), 0xfffffff9, 9},
        {Op::Mtsa,  R(0, 0, 0, 0, 41), 0, 0},
        {Op::Mtsab, I(1, 1, 24, -6), 0xfffffff5, 15},
        {Op::Mtsab, I(1, 0, 24, 0x1234), 0, 4},
        {Op::Mtsah, I(1, 1, 25, -6), 0xfffffffd, 14},
        {Op::Mtsah, I(1, 0, 25, 0x1234), 0, 8},
    };
    for (const auto& v : offsets) {
        auto& x = t.add(v.op, v.value ? "mask" : "zero register", v.word);
        seed(x.in.c);
        x.in.c.r[1].w[0] = v.value;
        x.in.c.sa = 1;
        x.expect();
        x.out.c.sa = v.result;
    }
    struct Count { u32 rs, rd, a, b, na, nb; };
    constexpr Count counts[] = {
        {1, 3, 0, 0xffffffff, 31, 31},
        {1, 1, 0x80000000, 0x7fffffff, 0, 0},
        {1, 1, 0x00001000, 0xfffffffe, 18, 30},
        {0, 3, 0, 0, 31, 31},
        {1, 0, 1, 0x80000000, 30, 0},
    };
    for (const auto& v : counts) {
        auto& x = t.add(Op::Plzcw, "redundant sign bits", mmi_op | R(v.rs, 0, v.rd, 0, 4));
        seed(x.in.c);
        x.in.c.r[1].w[0] = v.a;
        x.in.c.r[1].w[1] = v.b;
        x.expect();
        if (v.rd) {
            x.out.c.r[v.rd].w[0] = v.na;
            x.out.c.r[v.rd].w[1] = v.nb;
            x.helper = [rs = v.rs, rd = v.rd](State& s) { mmi::plzcw(s.c.r[rd], s.c.r[rs]); };
        }
    }
}
} // namespace ee
