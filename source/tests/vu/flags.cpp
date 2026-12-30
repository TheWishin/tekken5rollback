// SPDX-License-Identifier: GPL-3.0-or-later
#include "cases.hpp"

namespace vt {
namespace {

// FC instructions take a contiguous imm24. FS instructions split imm12
// across bit 21 and bits 10..0, leaving the VI destination in bits 19..16.
constexpr u32 fcget(unsigned it) { return (0x1cu << 25) | (it << 16); }
constexpr u32 fs(unsigned op, unsigned it, unsigned imm) {
    return (op << 25) | (it << 16) | ((imm & 0x800) << 10) | (imm & 0x7ff);
}
constexpr u32 fm(unsigned op, unsigned it, unsigned is) { return (op << 25) | (it << 16) | (is << 11); }
constexpr u32 clip(unsigned s) { return (14u << 21) | (2u << 16) | (s << 11) | 0x1ffu; }

void clip_inputs(Case &c) {
    auto &vf = c.initial.r.vf;
    vf[2].w[3] = bits(-1);
    // Compare strictly against +/-abs(Ft.w). Each lane contributes two
    // bits (+ then -), X in the low pair. Equality contributes neither.
    constexpr int xyz[3][3] = {{3, -2, 1}, {-3, 2, -2}, {1, -1, 3}};
    for (unsigned i = 0; i < 3; ++i)
        for (unsigned j = 0; j < 3; ++j)
            vf[3+i].w[j] = bits(static_cast<float>(xyz[i][j]));
}

constexpr u32 add_xyz = (14u << 21) | (2u << 16) | (1u << 11) | (3u << 6) | 0x28u;
constexpr u32 add_x_zero_reg = (8u << 21) | (1u << 16) | (1u << 11) | 0x28u;

void arithmetic_inputs(Case &c) {
    auto &r = c.initial.r;
    r.mac = 0x8421;
    r.status = 0x520;
    r.vi[15] = 0xffff;
    // ADD.xyz gives (0,-4,2). The zero in X and sign in Y give MAC 0x48.
    // The masked negative W result must contribute nothing. Z and S set
    // both the current bits and sticky bits, preserving D/I and old sticky.
    r.vf[1].w[0] = bits(1);
    r.vf[2].w[0] = bits(-1);
    r.vf[1].w[1] = r.vf[2].w[1] = bits(-2);
    r.vf[1].w[2] = r.vf[2].w[2] = bits(1);
    r.vf[1].w[3] = r.vf[2].w[3] = bits(-1);
}

} // namespace

void flags(Cases &cases) {
    {
        auto &c = cases.emplace_back();
        c.name = "CLIP history and FCGET at cycles 0..6";
        clip_inputs(c);
        c.initial.r.clip = 0xabcdef;
        for (unsigned i = 0; i < 7; ++i)
            c.emit(fcget(i+1), i < 3 ? clip(3+i) : UNOP);
        c.end();
        c.verify = [](const State &s, int) {
            // CLIP shifts by six and retains four tests. FCGET extracts
            // only the last two, beginning four cycles after issue.
            constexpr u32 history[] = {0xdef, 0xdef, 0xdef, 0xdef, 0xbc9, 0x266, 0x990};
            for (unsigned i = 0; i < 7; ++i)
                check("FCGET cycle " + std::to_string(i), s.r.vi[i+1], history[i]);
            check("CLIP 24 bits", s.r.clip, (0x2fu << 18) | (9u << 12) | (0x26u << 6) | 0x10u);
        };
    }
    {
        auto &c = cases.emplace_back();
        c.name = "CLIP includes stalls in latency";
        clip_inputs(c);
        // MOVE.x VF6,VF3 in the CLIP pair. Reading VF6.x in the next
        // pair stalls three cycles, so the paired FCGET already sees +X,-Y.
        c.emit(0x8106033cu | (3u << 11), clip(3));
        c.emit(fcget(1), (8u << 21) | (7u << 16) | (6u << 11) | 0x1fdu); // ABS.x VF7,VF6
        c.end();
        c.verify = [](const State &s, int) {
            check("dependent ABS.x", s.r.vf[7].w[0], bits(3));
            check("FCGET after stall", s.r.vi[1], 9);
        };
    }
    {
        auto &c = cases.emplace_back();
        c.name = "FCSET and pending CLIP";
        clip_inputs(c);
        c.emit(NOP, clip(3));
        c.emit((0x11u << 25) | 0x234567);
        c.emit(fcget(1));
        c.emit(fcget(2));
        c.emit(fcget(3));
        c.end();
        c.verify = [](const State &s, int) {
            // FlagPipe orders clip writes by completion time. FCSET is
            // immediate, while the earlier CLIP still retires at cycle 4.
            check("FCSET immediate", s.r.vi[1], 0x567);
            check("CLIP pending", s.r.vi[2], 0x567);
            check("CLIP retired", s.r.vi[3], 9);
        };
    }
    // FCEQ compares all 24 bits, FCAND asks whether any bit overlaps,
    // FCOR whether the union covers all bits. Each writes a Boolean to VI1.
    struct Predicate { const char *name; u32 op, yes, no; };
    constexpr Predicate predicates[] = {
        {"FCEQ", 0x10, 0x8ab123, 0x0ab123},
        {"FCAND", 0x12, 0x800000, 0x700000},
        {"FCOR", 0x13, 0x754edc, 0x754ed8},
    };
    for (auto p : predicates) {
        for (u32 expected : {0u, 1u}) {
            auto &c = cases.emplace_back();
            c.name = std::string(p.name) + (expected ? " true" : " false");
            c.initial.r.vi[1] = 0xbeef;
            c.emit((0x11u << 25) | 0x8ab123);
            c.emit((p.op << 25) | (expected ? p.yes : p.no));
            c.end();
            c.verify = [expected](const State &s, int) {
                check("predicate VI1", s.r.vi[1], expected);
                check("FCSET", s.r.clip, 0x8ab123);
            };
        }
    }
    for (bool status : {false, true}) {
        auto &c = cases.emplace_back();
        c.name = status ? "FSAND delayed STATUS" : "FMAND delayed MAC";
        arithmetic_inputs(c);
        // Two adjacent producers. The second targets VF0, so its result
        // is discarded but it still clears the current Z and S bits.
        for (unsigned i = 0; i < 6; ++i)
            c.emit(status ? fs(0x16, i+1, 0xfff) : fm(0x1a, i+1, 15),
                   i == 0 ? add_xyz : i == 1 ? add_x_zero_reg : UNOP);
        c.end();
        c.verify = [status](const State &s, int) {
            for (unsigned i = 0; i < 4; ++i)
                check("old at slot " + std::to_string(i), s.r.vi[i+1], status ? 0x520 : 0x8421);
            check("first result at +4", s.r.vi[5], status ? 0x5e3 : 0x48);
            check("second result at +5", s.r.vi[6], status ? 0x5e0 : 0);
            check("MAC after VF0 write", s.r.mac, 0);
            check("sticky STATUS", s.r.status, 0x5e0);
            check("constant VF0.x", s.r.vf[0].w[0], 0);
        };
    }
    {
        auto &c = cases.emplace_back();
        c.name = "FMOR at branch target sees older MAC";
        // No STATUS reads. An optimizer cannot treat the second MAC
        // producer as killing the first until its own four slots elapse.
        c.emit(NOP, (8u << 21) | (3u << 6) | 0x28u); // ADD.x 0 + 0
        c.emit();
        c.emit((0x20u << 25) | 5u);                  // B to pair 8
        c.emit(NOP, (1u << 21) | (4u << 6) | 0x28u); // ADD.w 1 + 1 in delay slot
        for (int i = 4; i < 8; ++i) c.emit();
        c.emit(fm(0x1b, 5, 0), UNOP | E);
        c.emit();
        c.verify = [](const State &s, int) {
            check("FMOR at +4", s.r.vi[5], 8);
            check("delay slot ADD.w", s.r.vf[4].w[3], bits(2));
            check("new MAC", s.r.mac, 0);
            check("sticky Z", s.r.status, 0x40);
        };
    }
    {
        auto &c = cases.emplace_back();
        c.name = "FSSET paired with ADD and logical flag reads";
        arithmetic_inputs(c);
        c.initial.r.vi[11] = 0x48;
        c.initial.r.vi[12] = 0x408;
        // FSSET replaces only sticky bits after its upper half. Its low
        // six immediate bits are ignored. The pair is visible immediately.
        c.emit(fs(0x15, 0, 0x83f), add_xyz);
        c.emit(fs(0x14, 1, 0x823));  // FSEQ
        c.emit(fm(0x18, 2, 11));     // FMEQ
        c.emit(fs(0x14, 3, 0x023));
        c.emit(fm(0x18, 4, 12));
        c.emit(fs(0x17, 5, 0x104));  // FSOR
        c.emit(fm(0x1b, 6, 12));     // FMOR
        c.emit(fs(0x16, 7, 0x803));  // FSAND
        c.emit(fm(0x1a, 8, 12));     // FMAND
        c.end();
        c.verify = [](const State &s, int) {
            check("FSSET STATUS", s.r.status, 0x823);
            check("FSSET MAC", s.r.mac, 0x48);
            check("FSEQ true", s.r.vi[1], 1);
            check("FMEQ true", s.r.vi[2], 1);
            check("FSEQ false", s.r.vi[3], 0);
            check("FMEQ false", s.r.vi[4], 0);
            check("FSOR", s.r.vi[5], 0x927);
            check("FMOR", s.r.vi[6], 0x448);
            check("FSAND", s.r.vi[7], 0x803);
            check("FMAND", s.r.vi[8], 8);
        };
    }
}
} // namespace vt
