// SPDX-License-Identifier: GPL-3.0-or-later
#include "cases.hpp"

#include <utility>

namespace vt {
namespace {
constexpr u32 integer(u32 op, u32 id, u32 is, u32 it) {
    return 0x80000000u | (it << 16) | (is << 11) | (id << 6) | op;
}
constexpr u32 unsigned_imm(u32 major, u32 it, u32 is, u32 imm) {
    return (major << 25) | ((imm & 0x7800) << 10) | (it << 16) | (is << 11) | (imm & 0x7ff);
}
constexpr u32 rng(u32 op, u32 field, u32 ft, u32 fs) {
    return 0x8000043cu | (field << 21) | (ft << 16) | (fs << 11) | op;
}
}

void lower(Cases &cases) {
    {
        Case c{"integer ALU / forwarding"};
        c.initial.r.vi[1] = 0xf0f0;
        c.initial.r.vi[2] = 0x1f37;
        c.initial.r.mac = 0x35;
        c.initial.r.status = 0xc3;
        // Arithmetic wraps at 16 bits. The next ALU operation sees the new
        // value immediately, even with a source also used as destination.
        c.emit(integer(0x30, 3, 1, 2));
        c.emit(integer(0x31, 4, 2, 1));
        c.emit(integer(0x34, 5, 1, 2));
        c.emit(integer(0x35, 6, 1, 2));
        c.emit(integer(0x30, 7, 3, 4));
        c.emit(integer(0x31, 7, 7, 5));
        c.emit(integer(0x30, 0, 1, 2));
        c.emit(integer(0x35, 8, 0, 1));
        c.end();
        c.verify = [](const State &s, int) {
            check("IADD wrap", s.r.vi[3], 0x1027);
            check("ISUB borrow", s.r.vi[4], 0x2e47);
            check("IAND", s.r.vi[5], 0x1030);
            check("IOR", s.r.vi[6], 0xfff7);
            check("ISUB alias", s.r.vi[7], 0x2e3e);
            check("VI0 constant", s.r.vi[0], 0);
            check("VI0 read", s.r.vi[8], 0xf0f0);
            check("MAC unchanged", s.r.mac, 0x35);
            check("status unchanged", s.r.status, 0xc3);
        };
        cases.push_back(std::move(c));
    }
    {
        Case c{"integer immediates"};
        c.initial.r.vi[1] = 0xf0f0;
        c.initial.r.vi[2] = 0x1f37;
        // IADDI uses a signed five-bit immediate in place of id. IADDIU
        // and ISUBIU join two fields into an unsigned 15-bit immediate.
        c.emit(integer(0x32, 16, 0, 9));
        c.emit(integer(0x32, 15, 9, 10));
        c.emit(integer(0x32, 31, 10, 11));
        c.emit(unsigned_imm(8, 12, 1, 0x7fff));
        c.emit(unsigned_imm(9, 13, 2, 0x6834));
        c.emit(unsigned_imm(8, 14, 1, 0x0800));
        c.emit(unsigned_imm(9, 15, 14, 0x07ff));
        c.end();
        c.verify = [](const State &s, int) {
            check("IADDI -16", s.r.vi[9], 0xfff0);
            check("IADDI +15", s.r.vi[10], 0xffff);
            check("IADDI -1", s.r.vi[11], 0xfffe);
            check("IADDIU wrap", s.r.vi[12], 0x70ef);
            check("ISUBIU borrow", s.r.vi[13], 0xb703);
            check("IADDIU high field", s.r.vi[14], 0xf8f0);
            check("ISUBIU low field", s.r.vi[15], 0xf0f1);
        };
        cases.push_back(std::move(c));
    }
    {
        Case c{"R register / shift feedback"};
        // R stores 23 fraction bits. RINIT and RXOR select one source lane.
        // RGET and RNEXT expose R with the sign and exponent of +1.0.
        c.initial.r.vf[19].w[2] = 0xffe00010;
        c.initial.r.vf[19].w[3] = 0xbc800051;
        c.initial.r.vf[20].w[1] = 0x12345678;
        c.initial.r.vf[20].w[3] = 0x89abcdef;
        c.emit(rng(2, 2, 0, 19));   // RINIT.z  600010
        c.emit(rng(1, 10, 20, 0));  // RGET.xz
        // RNEXT shifts left, inserting old bit 4 XOR old bit 22 in bit 0.
        c.emit(rng(0, 15, 21, 0));  // both taps set -> 400020
        c.emit(rng(0, 1, 22, 0));   // bit 22 only -> 41
        c.emit(rng(3, 3, 0, 19));   // RXOR.w -> 10
        c.emit(rng(1, 8, 23, 0));
        c.emit(rng(0, 4, 24, 0));   // bit 4 only -> 21
        c.emit(rng(0, 15, 0, 0));   // neither tap -> 42, VF0 discards data
        c.end();
        c.verify = [](const State &s, int) {
            check("RGET.x", s.r.vf[20].w[0], 0x3fe00010);
            check("RGET preserves y", s.r.vf[20].w[1], 0x12345678);
            check("RGET.z", s.r.vf[20].w[2], 0x3fe00010);
            check("RGET preserves w", s.r.vf[20].w[3], 0x89abcdef);
            for (int i = 0; i < 4; ++i) check("RNEXT both taps", s.r.vf[21].w[i], 0x3fc00020);
            check("RNEXT high tap", s.r.vf[22].w[3], 0x3f800041);
            check("RXOR.w", s.r.vf[23].w[0], 0x3f800010);
            check("RNEXT low tap", s.r.vf[24].w[1], 0x3f800021);
            check("RNEXT neither tap", s.r.r, 0x42);
            check("RNEXT VF0.w", s.r.vf[0].w[3], bits(1.f));
        };
        cases.push_back(std::move(c));
    }
    {
        Case c{"I bit / old and new I"};
        c.initial.r.i = bits(1.f);
        c.initial.r.vi[1] = 9;
        c.initial.r.vi[2] = 4;
        // ADDi.x uses the previous I even when paired with a new literal.
        // The last literal would add VI1 and VI2 if decoded as an instruction.
        c.emit(bits(2.f), 0x80000000u | (8u << 21) | (3u << 6) | 0x22);
        c.emit(integer(0x30, 3, 1, 2), 0x80000000u | (8u << 21) | (4u << 6) | 0x22);
        c.end();
        c.verify = [](const State &s, int) {
            check("ADDi old I", s.r.vf[3].w[0], bits(1.f));
            check("ADDi new I", s.r.vf[4].w[0], bits(2.f));
            check("literal raw bits", s.r.i, 0x800208f0);
            check("IADD suppressed", s.r.vi[3], 0);
        };
        cases.push_back(std::move(c));
    }
    {
        Case c{"dual issue / crossed VF reads"};
        c.initial.r.vf[1].w[0] = bits(2.f);
        c.initial.r.vf[2].w[0] = bits(5.f);
        c.initial.r.vf[3].w[0] = bits(1.f);
        // ADD.x VF2,VF1,VF3 and MOVE.x VF1,VF2 read before either writes.
        // The following MUL must see both replacements, including any cached
        // copies of normalized operands in the VU1 translation.
        c.emit(NOP | (8u << 21) | (1u << 16) | (2u << 11),
               (8u << 21) | (3u << 16) | (1u << 11) | (2u << 6) | 0x28);
        c.emit(NOP, (8u << 21) | (2u << 16) | (1u << 11) | (4u << 6) | 0x2a);
        c.end();
        c.verify = [](const State &s, int) {
            check("MOVE old VF2", s.r.vf[1].w[0], bits(5.f));
            check("ADD old VF1", s.r.vf[2].w[0], bits(3.f));
            check("MUL new operands", s.r.vf[4].w[0], bits(15.f));
        };
        cases.push_back(std::move(c));
    }
}
}
