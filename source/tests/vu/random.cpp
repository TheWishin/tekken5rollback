// SPDX-License-Identifier: GPL-3.0-or-later
#include "cases.hpp"

namespace vt {
namespace {
// Each case has an independent seed. Generate raw bits (including both signs
// of exponent 0 and 255), never host floats or library-specific distributions.
struct Random {
    u32 x;
    u32 next() {
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        return x;
    }
    u32 reg() { return 1 + next() % 15; }
};

u32 special(u32 index) { return 0x3cu | ((index >> 2) << 6) | (index & 3); }

u32 upper_word(Random &rng) {
    // Encodings 0..47 cover regular upper ops. The extended table
    // substitutes conversions, ABS and CLIP for four groups of broadcasts.
    u32 op = rng.next() % 48;
    const bool extended = rng.next() & 1;
    if (extended && (op == 0x2b || op == 0x2f)) op = 0x2e; // no MAXA/MINIA
    const u32 mask = op == 0x2e || (extended && op == 0x1f) ? 14 : rng.reg();
    const u32 fs = rng.next() % 20;
    const u32 ft = rng.reg();
    const u32 fn = extended ? special(op) : ((rng.reg() << 6) | op);
    return (mask << 21) | (ft << 16) | (fs << 11) | fn;
}

u32 lower_word(Random &rng) {
    // Lower VF destinations 16..19 keep the two writes disjoint. Either
    // instruction can consume a previous result or read the other's old VF.
    const u32 mask = rng.reg() << 21;
    const u32 fs = (rng.next() % 20) << 11;
    const u32 ft = (16 + rng.next() % 4) << 16;
    const u32 is = rng.reg() << 11;
    const u32 it = rng.reg() << 16;
    const u32 imm = rng.next() & 2047;
    const u32 lane = rng.next() & 3;
    constexpr u32 ext = 0x80000000u;
    switch (rng.next() % 16) {
    case 0: return mask | ft | is | imm;                        // LQ
    case 1: return (1u << 25) | mask | it | fs | imm;           // SQ
    case 2: return (4u << 25) | (1u << (21 + lane)) | it | is | imm; // ILW
    case 3: return (5u << 25) | mask | it | is | imm;           // ISW
    case 4: return ext | mask | ft | fs | special(0x30);        // MOVE
    case 5: return ext | mask | ft | fs | special(0x31);        // MR32
    case 6: return ext | mask | ft | is | special(0x34);        // LQI
    case 7: return ext | mask | it | fs | special(0x37);        // SQD
    case 8: return ext | (lane << 21) | it | fs | special(0x3c); // MTIR
    case 9: return ext | mask | ft | is | special(0x3d);        // MFIR
    case 10: return ext | mask | ft | special(0x40);            // RNEXT
    case 11: return ext | (lane << 21) | fs | special(0x43);    // RXOR
    default: {
        constexpr u32 alu[] = {0x30, 0x31, 0x34, 0x35}; // IADD, ISUB, IAND, IOR
        return ext | it | is | (rng.reg() << 6) | alu[lane];
    }
    }
}
}

void random(Cases &cases) {
    cases.reserve(cases.size() + 2048);
    for (u32 n = 0; n < 2048; ++n) {
        Random rng{0x76543210u ^ n};
        Case &c = cases.emplace_back();
        c.name = "random/" + std::to_string(n);
        auto &r = c.initial.r;
        for (int i = 1; i < 32; ++i)
            for (auto &w : r.vf[i].w) w = rng.next();
        for (auto &w : r.acc.w) w = rng.next();
        for (int i = 1; i < 16; ++i) r.vi[i] = static_cast<std::uint16_t>(rng.next());
        r.q = rng.next();
        r.i = rng.next();
        r.r = rng.next() & 0x7fffff;
        r.clip = rng.next() & 0xffffff;
        r.mac = rng.next() & 0xffff;
        r.status = rng.next() & 0xfff;
        for (auto &w : c.initial.mem) w = rng.next();

        // IADDIU's low 11 bits identify the program even if every other
        // choice collides. Execute the fourth pair in the E delay slot.
        const u32 it = rng.reg();
        const u32 is = rng.reg();
        c.emit((8u << 25) | (it << 16) | (is << 11) | n, upper_word(rng));
        for (int i = 1; i < 4; ++i) {
            const u32 lo = lower_word(rng);
            c.emit(lo, upper_word(rng) | (i == 2 ? E : 0));
        }
        // The engine scans all micro memory to decide whether MAC is
        // observable. Exercise both settings without executing this FMAND.
        if (n & 1) c.emit(0x1au << 25);
    }
}
}
