#include "cases.hpp"

namespace ee {
namespace {
// Trap operands are doublewords. The immediate form sign-extends even for U.
// The six expected bits are in table order, low bit first.
void traps(Cases& tests) {
    struct Predicate { Op reg, imm; u32 fn, sub; };
    constexpr Predicate predicates[] = {
        {Op::Tge,  Op::Tgei,  0x30, 0x08}, {Op::Tgeu, Op::Tgeiu, 0x31, 0x09},
        {Op::Tlt,  Op::Tlti,  0x32, 0x0a}, {Op::Tltu, Op::Tltiu, 0x33, 0x0b},
        {Op::Teq,  Op::Teqi,  0x34, 0x0c}, {Op::Tne,  Op::Tnei,  0x36, 0x0e},
    };
    struct Pair { const char* label; u32 rs, rt; u64 lhs; int rhs; u32 taken; };
    constexpr Pair pairs[] = {
        {"positive vs negative", 1, 2, 1,        -1, 0x29},
        {"negative vs positive", 1, 2, ~0ull,     1, 0x26},
        {"equal, same source",   1, 1, ~0ull,    -1, 0x13},
        {"bit 32 vs zero",       1, 0, 1ull<<32,  0, 0x23},
        {"zero vs imm16 min",    0, 2, 0,    -32768, 0x29},
    };
    for (const auto& p : pairs) {
        u32 bit = 1;
        for (const auto& pred : predicates) {
            for (bool immediate : {false, true}) {
                auto& x = tests.add(immediate ? pred.imm : pred.reg, p.label,
                    immediate ? I(1, p.rs, pred.sub, p.rhs) : R(p.rs, p.rt, 0, 0, pred.fn));
                if (p.rs) x.in.c.r[p.rs].d[0] = p.lhs;
                if (p.rt) x.in.c.r[p.rt].d[0] = static_cast<u64>(p.rhs);
                x.in.c.r[1].d[1] = 0x12343210;
                x.in.c.r[2].d[1] = ~0ull;
                x.expect();
                if (p.taken & bit) {
                    x.out.event = Event::trap;
                    x.out.arg = x.pc;
                }
            }
            bit <<= 1;
        }
    }
}

void cop0(Cases& tests) {
    constexpr u64 poison = 0x123456789abcdef0ull;
    struct Read { const char* label; u32 rd, rt, value; u64 result; };
    constexpr Read reads[] = {
        {"EPC high bit", 14, 14, 0x81234560, 0xffffffff81234560ull},
        {"Status", 12, 5, 0x70010c01, 0x70010c01},
        {"discard to zero", 14, 0, 0x80000000, 0},
    };
    for (auto v : reads) {
        auto& x = tests.add(Op::Mfc0, v.label, 0x40000000 | R(0, v.rt, v.rd, 0, 0));
        x.in.c.cop0[v.rd] = v.value;
        if (v.rt) x.in.c.r[v.rt].d[0] = x.in.c.r[v.rt].d[1] = poison;
        x.expect();
        x.out.c.r[v.rt].d[0] = v.result;
        x.helper = [v](State& s) {
            const auto word = mfc0(s.c, v.rd, 0);
            if (v.rt) set32(s.c.r[v.rt], word);
        };
    }
    for (u32 rt : {0u, 14u}) {
        auto& x = tests.add(Op::Mtc0, rt ? "EPC low word" : "zero source",
                            0x40000000 | R(4, rt, 14, 0, 0));
        x.in.c.cop0[14] = 0x11223344;
        x.in.c.r[14].d[0] = poison;
        x.in.c.r[14].d[1] = ~0ull;
        x.expect();
        x.out.c.cop0[14] = rt ? 0x9abcdef0 : 0;
        x.helper = [rt](State& s) { mtc0(s.c, 14, s.c.r[rt].w[0]); };
    }
    for (bool enable : {false, true}) {
        for (u32 status : {0x70000c01u, 0x70010c01u}) {
            auto& x = tests.add(enable ? Op::Ei : Op::Di,
                                status & 0x10000 ? "EIE set" : "EIE clear",
                                enable ? 0x42000038 : 0x42000039);
            x.in.c.cop0[12] = status;
            x.expect();
            x.out.c.cop0[12] = enable ? 0x70010c01 : 0x70000c01;
            x.helper = [enable](State& s) { set_interrupts(s.c, enable); };
        }
    }
    for (bool error : {false, true}) {
        auto& x = tests.add(Op::Eret, error ? "ERL before EXL" : "EXL", 0x42000018);
        x.in.c.cop0[12] = error ? 0x70010c07 : 0x70010c03;
        x.in.c.cop0[14] = 0x00400000;
        x.in.c.cop0[30] = 0x00800000;
        x.expect();
        x.out.c.cop0[12] = error ? 0x70010c03 : 0x70010c01;
        x.out.c.pc = error ? 0x00800000 : 0x00400000;
        x.helper = [](State& s) { s.c.pc = eret(s.c); };
    }
}
} // namespace

void system(Cases& tests) {
    traps(tests);
    cop0(tests);
    struct Boundary { Op op; const char* label; u32 word; Event event; };
    constexpr Boundary cases[] = {
        {Op::Break,   "nonzero code", 0x0048d14d, Event::breakpoint},
        {Op::Syscall, "kernel entry", 0x0000000c, Event::syscall},
        {Op::Sync,    "ordering",     0x0000000f, Event::none},
        {Op::Sync,    "pipeline",     0x0000040f, Event::none},
        {Op::Cache,   "registers",    I(0x2f, 1, 0x18, -16), Event::none},
        {Op::Pref,    "registers",    I(0x33, 1, 0, 16), Event::none},
        {Op::Tlbr,    "unsupported",  0x42000001, Event::stop},
        {Op::Tlbwi,   "unsupported",  0x42000002, Event::stop},
        {Op::Tlbwr,   "unsupported",  0x42000006, Event::stop},
        {Op::Tlbp,    "unsupported",  0x42000008, Event::stop},
    };
    for (const auto& v : cases) {
        auto& x = tests.add(v.op, v.label, v.word);
        x.in.c.r[1].d[0] = ram_addr + 16;
        x.in.c.r[3].d[0] = 0x20;
        x.in.c.cop0[12] = 0x70010c01;
        x.in.ram.fill(0xa5);
        x.expect();
        x.out.event = v.event;
        if (v.event != Event::none) x.out.arg = x.pc;
    }
}
} // namespace ee
