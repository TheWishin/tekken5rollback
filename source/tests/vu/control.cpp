// SPDX-License-Identifier: GPL-3.0-or-later
#include "cases.hpp"

namespace vt {
namespace {
// Pairs are eight bytes. Relative branches add signed imm11 pairs to the
// address following the branch. A link contains the index after the slot.
constexpr unsigned branch(unsigned op, unsigned is, unsigned it, int displacement) {
    return (op << 25) | (it << 16) | (is << 11) | (unsigned(displacement) & 0x7ffu);
}

constexpr unsigned iaddi(unsigned it, unsigned is, int n) {
    return 0x80000032u | (it << 16) | (is << 11) | ((unsigned(n) & 31u) << 6);
}

constexpr unsigned count_slot = iaddi(10, 10, 1);
constexpr unsigned count_fallthrough = iaddi(11, 11, 1);
constexpr unsigned count_target = iaddi(12, 12, 1);

struct Cond {
    const char *name;
    unsigned op, a, b;
    bool taken;
};

constexpr Cond conditions[] = {
    {"IBEQ/equal",    0x28, 0xffff, 0xffff, true},
    {"IBEQ/unequal",  0x28, 0x8000, 0x0000, false},
    {"IBNE/equal",    0x29, 0x8000, 0x8000, false},
    {"IBNE/unequal",  0x29, 0x8000, 0x0000, true},
    {"IBLTZ/min",     0x2c, 0x8000, 0, true},
    {"IBLTZ/zero",    0x2c, 0,      0, false},
    {"IBGTZ/max",     0x2d, 0x7fff, 0, true},
    {"IBGTZ/zero",    0x2d, 0,      0, false},
    {"IBLEZ/zero",    0x2e, 0,      0, true},
    {"IBLEZ/max",     0x2e, 0x7fff, 0, false},
    {"IBGEZ/zero",    0x2f, 0,      0, true},
    {"IBGEZ/min",     0x2f, 0x8000, 0, false},
};
} // namespace

void control(Cases &cases) {
    auto add = [&](const char *name) -> Case & {
        Case &c = cases.emplace_back();
        c.name = std::string("control/") + name;
        return c;
    };
    // Every path retires the delay slot once, then either skips the
    // fall-through marker or executes it before reaching the target.
    auto path = [](Case &c, u32 instruction, bool taken) {
        c.emit(instruction);
        c.emit(count_slot);
        c.emit(count_fallthrough);
        c.emit(count_target, UNOP | E);
        c.emit();
        c.verify = [taken, tpc = c.code.size() * 8](const State &s, int) {
            check("branch slot", s.r.vi[10], 1);
            check("fall-through", s.r.vi[11], !taken);
            check("target", s.r.vi[12], 1);
            check("TPC", s.r.tpc, tpc);
        };
    };
    for (const auto &v : conditions) {
        Case &c = add(v.name);
        c.initial.r.vi[1] = v.a;
        c.initial.r.vi[2] = v.b;
        path(c, branch(v.op, 1, v.op <= 0x29 ? 2 : 0, 2), v.taken);
    }
    path(add("B"), branch(0x20, 0, 0, 2), true);
    {
        Case &c = add("BAL/link-visible-in-slot");
        c.emit(branch(0x21, 0, 15, 2));
        c.emit(iaddi(10, 15, 0));
        c.emit(count_fallthrough);
        c.emit(count_target, UNOP | E);
        c.emit();
        c.verify = [](const State &s, int) {
            check("BAL link", s.r.vi[15], 2);
            check("slot reads link", s.r.vi[10], 2);
            check("fall-through", s.r.vi[11], 0);
            check("target", s.r.vi[12], 1);
            check("TPC", s.r.tpc, 40);
        };
    }
    // JR and JALR use the current VI, even on the cycle after a write.
    // E makes the jump destination observable as TPC. JALR must sample
    // the target before overwriting the very same register with the link.
    for (bool link : {false, true}) {
        Case &c = add(link ? "JALR/alias" : "JR/forward");
        c.emit(iaddi(1, 0, 5));
        c.emit(branch(link ? 0x25 : 0x24, 1, link ? 1 : 0, 0), UNOP | E);
        c.emit(iaddi(10, 1, 0));
        c.emit(count_fallthrough);
        c.emit();
        c.emit(count_target);
        c.end();
        c.verify = [link](const State &s, int) {
            check("jump target", s.r.tpc, 40);
            check("link", s.r.vi[1], link ? 3 : 5);
            check("jump slot", s.r.vi[10], link ? 3 : 5);
            check("fall-through", s.r.vi[11], 0);
            check("end before target", s.r.vi[12], 0);
        };
    }
    // BranchView snapshots VI before the preceding lower write. Test both
    // comparator inputs, a signed comparison, a gap and a flag-read bypass.
    for (bool second : {false, true}) {
        Case &c = add(second ? "IBEQ/old-it" : "IBEQ/old-is");
        c.emit(iaddi(second ? 2 : 1, 0, 1));
        path(c, branch(0x28, 1, 2, 2), true);
    }
    {
        Case &c = add("IBLTZ/old-sign");
        c.initial.r.vi[1] = 0xffff;
        c.emit(iaddi(1, 1, 1));
        path(c, branch(0x2c, 1, 0, 2), true);
    }
    {
        Case &c = add("IBNE/one-gap");
        c.emit(iaddi(1, 0, 1));
        c.emit();
        path(c, branch(0x29, 1, 0, 2), true);
    }
    {
        Case &c = add("IBNE/FCAND-bypass");
        c.initial.r.clip = 1;
        c.emit((0x12u << 25) | 1u);
        path(c, branch(0x29, 1, 0, 2), true);
    }
    {
        // A taken branch makes its slot the predecessor of the next
        // comparison. The skipped pair writes a different register.
        Case &c = add("IBEQ/old-value-from-slot");
        c.emit(branch(0x20, 0, 0, 2));
        c.emit(iaddi(1, 0, 1));
        c.emit(iaddi(2, 0, 2));
        path(c, branch(0x28, 1, 2, 2), true);
    }
    {
        // A signed back edge sees 2, 1, 0, while the decremented register
        // holds 1, 0, -1. The untaken iteration still executes its slot.
        Case &c = add("IBGTZ/decrement-loop");
        c.initial.r.vi[1] = 2;
        c.emit(iaddi(1, 1, -1));
        c.emit(branch(0x2d, 1, 0, -2));
        c.emit(count_slot);
        c.end();
        c.verify = [](const State &s, int) {
            check("counter", s.r.vi[1], 0xffff);
            check("iterations", s.r.vi[10], 3);
            check("TPC", s.r.tpc, 40);
        };
    }
    {
        // The synchronous engine ignores D/T/M here. This checks that
        // execution continues, without claiming to test interrupt delivery.
        // E retires one more pair. A further write must never execute.
        Case &c = add("D-T-M-E");
        c.emit(iaddi(1, 1, 1), UNOP | 0x10000000u);
        c.emit(iaddi(1, 1, 2), UNOP | 0x08000000u);
        c.emit(iaddi(1, 1, 4), UNOP | 0x20000000u);
        c.emit(iaddi(1, 1, 8), UNOP | E);
        c.emit(count_slot);
        c.emit(count_fallthrough);
        c.end();
        c.verify = [](const State &s, int) {
            check("D/T/M/E writes", s.r.vi[1], 15);
            check("end slot", s.r.vi[10], 1);
            check("after end", s.r.vi[11], 0);
            check("TPC", s.r.tpc, 40);
        };
    }
    for (int unit : {0, 1}) {
        // Pair 0 runs once as the entry and once as the E delay slot.
        // The signed displacement crosses the start of micro memory.
        Case &c = add(unit ? "VU1/end-wrap" : "VU0/end-wrap");
        c.units = 1 << unit;
        c.emit(count_slot);
        c.emit(branch(0x20, 0, 0, -3));
        c.emit(count_fallthrough);
        c.code.resize((unit ? 2048 : 512) - 1, Pair{NOP, UNOP});
        c.emit(count_target, UNOP | E);
        c.verify = [](const State &s, int) {
            check("entry and end slot", s.r.vi[10], 2);
            check("branch slot", s.r.vi[11], 1);
            check("last pair", s.r.vi[12], 1);
            check("wrapped TPC", s.r.tpc, 8);
        };
    }
}
} // namespace vt
