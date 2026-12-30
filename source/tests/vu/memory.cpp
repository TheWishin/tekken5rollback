// SPDX-License-Identifier: GPL-3.0-or-later
#include "cases.hpp"

#include <algorithm>
#include <cstring>

namespace vt {
namespace {

constexpr u32 offset(u32 op, u32 mask, u32 t, u32 s, int delta) {
    return op << 25 | mask << 21 | t << 16 | s << 11 | (static_cast<u32>(delta) & 0x7ff);
}
constexpr u32 special(u32 op, u32 mask, u32 t, u32 s) {
    return offset(0x40, mask, t, s, ((op >> 2) << 6) | 0x3c | (op & 3));
}

using Words = std::array<u32, 4>;
constexpr Words data{0xc0808001, 0x00001234, 0xff808888, 0x8000ffff};
constexpr Words keep{11, 22, 33, 44};
void vf(State &s, unsigned index, const Words &w) {
    std::copy(w.begin(), w.end(), s.r.vf[index].w);
}
void mem(State &s, unsigned index, const Words &w) {
    std::copy(w.begin(), w.end(), s.mem.begin() + index * 4);
}

// Compare untouched lanes, other registers and every local-memory word too.
// In particular an erroneous write to the wrong address must fail even when
// the value at the intended address already happens to match.
void finish(Case &c, const State &expected) {
    c.end();
    c.verify = [expected](const State &s, int unit) {
        for (unsigned i = 0; i < 16; ++i)
            check("VI" + std::to_string(i), s.r.vi[i], expected.r.vi[i]);
        for (unsigned i = 0; i < 32; ++i)
            for (unsigned j = 0; j < 4; ++j)
                check("VF" + std::to_string(i) + "." + "xyzw"[j], s.r.vf[i].w[j], expected.r.vf[i].w[j]);
        const unsigned words = unit ? 4096 : 1024;
        if (std::memcmp(s.mem.data(), expected.mem.data(), words * 4) != 0)
            for (unsigned i = 0; i < words; ++i)
                if (s.mem[i] != expected.mem[i])
                    check("memory word " + std::to_string(i), s.mem[i], expected.mem[i]);
        check("packets", s.kicks.size(), expected.kicks.size());
        for (unsigned i = 0; i < std::min(s.kicks.size(), expected.kicks.size()); ++i)
            check("packet qwords " + std::to_string(i), s.kicks[i], expected.kicks[i]);
    };
}
} // namespace

void memory(Cases &cases) {
    {
        auto &c = cases.emplace_back("LQ SQ signed qword offsets");
        auto &a = c.initial;
        a.r.vi[2] = 35;
        vf(a, 18, keep);
        vf(a, 29, data);
        mem(a, 33, data);
        mem(a, 37, keep);
        // SQ uses It for the base, LQ uses Is. Both move unmodified words.
        c.emit(offset(0x00, 0xa, 18, 2, -2));
        c.emit(offset(0x01, 0x5, 2, 29, 2));
        c.emit(offset(0x00, 0xf, 0, 2, -2));
        c.emit(offset(0x01, 0xf, 2, 0, -1));
        auto e = a;
        vf(e, 18, {data[0], 22, data[2], 44});
        mem(e, 37, {11, data[1], 33, data[3]});
        mem(e, 34, {0, 0, 0, 0x3f800000});
        finish(c, e);
    }
    for (int unit : {0, 1}) {
        // Local memory wraps at 256 or 1024 qwords in this engine. The
        // address registers themselves wrap at 16 bits on both units.
        const unsigned last = unit ? 1023 : 255;
        auto &c = cases.emplace_back("LQI SQI LQD SQD address wrap", 1 << unit);
        auto &a = c.initial;
        a.r.vi[3] = a.r.vi[4] = 0xffff;
        vf(a, 17, keep);
        vf(a, 18, keep);
        vf(a, 21, data);
        mem(a, last, data);
        mem(a, 0, keep);
        c.emit(special(0x34, 0x9, 17, 3)); // LQI loads before increment
        c.emit(special(0x36, 0xf, 18, 5)); // LQD decrements before load
        c.emit(special(0x35, 0x6, 4, 17)); // SQI stores before increment
        c.emit(special(0x37, 0x8, 6, 0));  // SQD decrements before store
        c.emit(special(0x34, 0xf, 0, 7));  // discarded load still updates VI7
        c.emit(special(0x35, 0xf, 0, 21)); // VI0 cannot be incremented
        auto e = a;
        e.r.vi[3] = e.r.vi[4] = 0;
        e.r.vi[5] = e.r.vi[6] = 0xffff;
        e.r.vi[7] = 1;
        vf(e, 17, {data[0], 22, 33, data[3]});
        vf(e, 18, data);
        mem(e, last, {0, 22, 33, data[3]});
        mem(e, 0, data);
        finish(c, e);
    }
    {
        auto &c = cases.emplace_back("ILW ILWR ISW ISWR halfword transfers");
        auto &a = c.initial;
        a.r.vi[1] = 48;
        a.r.vi[2] = 49;
        a.r.vi[3] = 0xfedc;
        mem(a, 47, data);
        mem(a, 48, data);
        mem(a, 49, data);
        mem(a, 50, data);
        // Single-lane integer loads take the low half. Integer stores
        // zero-extend to 32 bits in each enabled lane, unlike MFIR.
        for (u32 lane = 0; lane < 4; ++lane) {
            c.emit(offset(0x04, 8 >> lane, 4 + lane, 1, -1));
            c.emit(special(0x3e, 8 >> lane, 8 + lane, 1));
        }
        c.emit(offset(0x05, 0x6, 3, 1, 2));
        c.emit(special(0x3f, 0x9, 3, 2));
        c.emit(special(0x3e, 0x8, 0, 1));
        auto e = a;
        for (u32 i = 0; i < 4; ++i)
            e.r.vi[4 + i] = e.r.vi[8 + i] = static_cast<std::uint16_t>(data[i]);
        mem(e, 49, {0xfedc, data[1], data[2], 0xfedc});
        mem(e, 50, {data[0], 0xfedc, 0xfedc, data[3]});
        finish(c, e);
    }
    {
        auto &c = cases.emplace_back("MTIR lane select and MFIR sign extension");
        auto &a = c.initial;
        vf(a, 28, data);
        vf(a, 29, keep);
        for (u32 lane = 0; lane < 4; ++lane)
            c.emit(special(0x3c, lane, 1 + lane, 28));
        c.emit(special(0x3d, 0xb, 29, 1));
        c.emit(special(0x3d, 0xf, 30, 2));
        c.emit(special(0x3c, 3, 0, 28));
        auto e = a;
        e.r.vi[1] = 0x8001;
        e.r.vi[2] = 0x1234;
        e.r.vi[3] = 0x8888;
        e.r.vi[4] = 0xffff;
        vf(e, 29, {0xffff8001, 22, 0xffff8001, 0xffff8001});
        vf(e, 30, {0x1234, 0x1234, 0x1234, 0x1234});
        finish(c, e);
    }
    {
        auto &c = cases.emplace_back("MOVE MR32 alias and dual issue");
        auto &a = c.initial;
        vf(a, 17, data);
        vf(a, 18, keep);
        c.emit(special(0x30, 0xc, 18, 17));
        // In-place MR32 uses the original x for w. ABS in the same pair
        // must see the original register on all lanes as well.
        c.emit(special(0x31, 0xf, 17, 17), special(0x1d, 0xf, 19, 17) & 0x7fffffff);
        c.emit(special(0x31, 0x5, 20, 18));
        c.emit(special(0x30, 0xf, 0, 17));
        auto e = a;
        vf(e, 17, {data[1], data[2], data[3], data[0]});
        vf(e, 18, {data[0], data[1], 33, 44});
        vf(e, 19, {0x40808001, 0x1234, 0x7f808888, 0xffff});
        vf(e, 20, {0, 33, 0, data[0]});
        finish(c, e);
    }
    {
        // XITOP reads the unit's VIF ITOP. XTOP normally belongs to VU1,
        // but the engine also decodes it on VU0.
        auto &c = cases.emplace_back("XTOP XITOP VIF registers");
        c.initial.top = 0xb2;
        c.initial.itop = 0x53;
        c.emit(special(0x68, 0, 12, 0));
        c.emit(special(0x69, 0, 13, 0));
        c.emit(special(0x69, 0, 0, 0));
        auto e = c.initial;
        e.r.vi[12] = 0xb2;
        e.r.vi[13] = 0x53;
        finish(c, e);
    }
    {
        auto &c = cases.emplace_back("XGKICK wrapped PACKED and REGLIST then IMAGE", 2);
        auto &a = c.initial;
        a.r.vi[2] = 1023;
        a.r.vi[3] = 8;
        // PACKED, one loop of two registers wraps to qwords 0 and 1.
        // REGLIST follows, three 64-bit entries round up to two qwords.
        // Its EOP ends packet one. Packet two is an IMAGE with one qword.
        mem(a, 1023, {1, 0x20000000, 0xff, 0});
        mem(a, 2, {0x8003, 0x14000000, 0xf, 0});
        mem(a, 8, {0x8001, 0x08000000, 0, 0});
        c.emit(special(0x6c, 0, 0, 2));
        c.emit(special(0x6c, 0, 0, 3));
        auto e = a;
        e.kicks = {6, 2};
        finish(c, e);
    }
}
} // namespace vt
