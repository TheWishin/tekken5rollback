#include "cases.hpp"

namespace ee {
namespace {

// Both destinations fall in holes between snippets.
constexpr int backward = -32766, forward = 32766;
constexpr u32 target(u32 pc, int disp) { return pc + 4 + 4 * disp; }
constexpr u32 count_slot = I(9, 3, 3, 1);  // addiu r3, r3, 1
constexpr u32 read_link(u32 link) { return R(link, 0, 3, 0, 0x2d); } // daddu

void conditional(Cases &t) {
    using enum Op;
    // Outcomes in order for rs = 0, 2^32 and -2^63. Equality tests
    // use a distinct rhs holding zero, with different upper bits.
    struct Row {
        Op op;
        u32 primary, rt;
        bool likely, link;
        bool taken[3];
    };
    constexpr Row rows[] = {
        {Beq,      4,  2, false, false, {1,0,0}},
        {Bne,      5,  2, false, false, {0,1,1}},
        {Blez,     6,  0, false, false, {1,0,1}},
        {Bgtz,     7,  0, false, false, {0,1,0}},
        {Beql,    20,  2, true,  false, {1,0,0}},
        {Bnel,    21,  2, true,  false, {0,1,1}},
        {Blezl,   22,  0, true,  false, {1,0,1}},
        {Bgtzl,   23,  0, true,  false, {0,1,0}},
        {Bltz,     1,  0, false, false, {0,0,1}},
        {Bgez,     1,  1, false, false, {1,1,0}},
        {Bltzl,    1,  2, true,  false, {0,0,1}},
        {Bgezl,    1,  3, true,  false, {1,1,0}},
        {Bltzal,   1, 16, false, true,  {0,0,1}},
        {Bgezal,   1, 17, false, true,  {1,1,0}},
        {Bltzall,  1, 18, true,  true,  {0,0,1}},
        {Bgezall,  1, 19, true,  true,  {1,1,0}},
    };
    constexpr u64 values[] = {0, 1ull << 32, 1ull << 63};
    constexpr const char *labels[] = {"zero", "positive", "negative"};
    for (auto &r : rows) {
        for (unsigned n = 0; n < 3; ++n) {
            const int disp = n == 1 ? forward : backward;
            auto &x = t.add(r.op, labels[n], I(r.primary, 1, r.rt, disp));
            x.in.c.r[1].d[0] = values[n];
            x.in.c.r[1].d[1] = ~0ull;
            x.in.c.r[31] = {{0x1234, 0x5678}};
            x.delay = r.link ? read_link(31) : count_slot;
            x.expect();
            x.out.c.pc = r.taken[n] ? target(x.pc, disp) : x.pc + 8;
            if (r.link) x.out.c.r[31].d[0] = x.pc + 8;
            if (!r.likely || r.taken[n]) x.out.c.r[3].d[0] = r.link ? x.pc + 8 : 1;
        }
    }
    // Compare first, then change one operand in the slot.
    auto &x = t.add(Beq, "sample before slot", I(4, 1, 0, 2));
    x.delay = I(9, 1, 1, 1);
    x.expect();
    x.out.c.pc = x.pc + 12;
    x.out.c.r[1].d[0] = 1;

    // Even an instruction unsupported in an executed slot must be annulled.
    auto &annul = t.add(Bnel, "annul syscall", I(21, 0, 0, 2));
    annul.delay = 0x0000000c;
    annul.expect();
    annul.out.c.pc = annul.pc + 8;
    auto &link = t.add(Bltzall, "link and annul syscall", I(1, 0, 18, 2));
    link.delay = 0x0000000c;
    link.expect();
    link.out.c.r[31].d[0] = link.out.c.pc = link.pc + 8;
}

void coprocessor(Cases &t) {
    using enum Op;
    constexpr Op ops[][4] = {
        {Bc0f, Bc0t, Bc0fl, Bc0tl},
        {Bc1f, Bc1t, Bc1fl, Bc1tl},
        {Bc2f, Bc2t, Bc2fl, Bc2tl},
    };
    for (u32 cop = 0; cop < 3; ++cop) {
        for (u32 rt = 0; rt < 4; ++rt) {
            const bool on_true = rt & 1, likely = rt & 2;
            for (bool bit : {false, true}) {
                if ((cop == 0 && !bit) || (cop == 2 && bit)) continue;
                auto &x = t.add(ops[cop][rt], bit ? "true" : "false", I(16 + cop, 8, rt, backward));
                if (cop == 1) x.in.c.fcr31 = (bit ? 0x800000 : 0) | 0x4001;
                x.delay = count_slot;
                x.expect();
                const bool taken = bit == on_true;
                x.out.c.pc = taken ? target(x.pc, backward) : x.pc + 8;
                if (!likely || taken) x.out.c.r[3].d[0] = 1;
                if (cop != 1) {
                    x.helper = [=, pc = x.pc](State &s) {
                        const bool actual = cop == 0 ? cpcond0(s.c) : vu0_busy(s.c);
                        const bool go = actual == on_true;
                        s.c.pc = go ? target(pc, backward) : pc + 8;
                        if (!likely || go) s.c.r[3].d[0]++;
                    };
                }
            }
        }
    }
}

void jumps(Cases &t) {
    using enum Op;
    constexpr u32 dest = 0x0ab12344;
    for (bool link : {false, true}) {
        auto &x = t.add(link ? Jal : J, "index", ((link ? 3u : 2u) << 26) | (dest >> 2));
        x.in.c.r[31] = {{0x55aa, 0xaaaa}};
        x.delay = link ? read_link(31) : count_slot;
        x.expect();
        x.out.c.pc = dest;
        if (link) x.out.c.r[31].d[0] = x.pc + 8;
        x.out.c.r[3].d[0] = link ? x.pc + 8 : 1;
    }
    for (u32 rs : {1u, 31u}) {
        auto &x = t.add(Jr, rs == 31 ? "return" : "indirect", R(rs,0,0,0,8));
        x.in.c.r[rs].d[0] = 0xabc0000000000000ull | dest;
        x.delay = I(9, 0, rs, -1);
        x.expect();
        x.out.c.pc = dest;
        x.out.c.r[rs].d[0] = ~0ull;
    }
    for (u32 rd : {0u, 5u, 31u}) {
        auto &x = t.add(Jalr, "rd" + std::to_string(rd), R(1,0,rd,0,9));
        x.in.c.r[1].d[0] = dest;
        if (rd) x.in.c.r[rd] = {{0x3456, 0xfedc}};
        x.delay = rd ? read_link(rd) : I(9, 0, 1, -1);
        x.expect();
        x.out.c.pc = dest;
        if (rd) x.out.c.r[3].d[0] = x.out.c.r[rd].d[0] = x.pc + 8;
        else x.out.c.r[1].d[0] = ~0ull;
    }
}

} // namespace

void branches(Cases &t) {
    conditional(t);
    coprocessor(t);
    jumps(t);
}
} // namespace ee
