// SPDX-License-Identifier: GPL-3.0-or-later
#include "cases.hpp"

namespace vt {
namespace {
constexpr u32 special(u32 index) {
    return 0x8000003cu | ((index >> 2) << 6) | (index & 3u);
}
constexpr u32 waitp = special(0x7b), waitq = special(0x3b);
constexpr u32 mfp = special(0x64) | (10u << 21) | (2u << 16); // MFP.xz vf2,P
constexpr u32 read_q(u32 fd) { return (8u << 21) | (fd << 6) | 0x20; } // ADDq.x vfD,vf0,Q

// The engine implements the VU1 elementary functions with binary32 and host
// libm. These are regression vectors for that contract, not measured PS2
// approximation coefficients. ESADD uses xyz only, ESUM also includes w.
struct Elementary {
    const char *name;
    u32 index, lane;
    float src[4];
    u32 expected;
};
constexpr Elementary p_cases[] = {
    {"ESADD",   0x70, 0, {3, 4, 0, 9}, 0x41c80000}, // x^2+y^2+z^2 = 25
    {"ERSADD",  0x71, 0, {0, 3, 4, 9}, 0x3d23d70a}, // reciprocal sum
    {"ELENG",   0x72, 0, {4, 0, 3, 9}, 0x40a00000}, // length = 5
    {"ERLENG",  0x73, 0, {3, 4, 0, 9}, 0x3e4ccccd}, // reciprocal length
    {"EATANxy", 0x74, 0, {1, 1,-1, 9}, 0x3f490fdb}, // atan2(y,x)
    {"EATANxz", 0x75, 0, {1, 1,-1, 9}, 0xbf490fdb}, // atan2(z,x)
    {"ESUM",    0x76, 0, {1, 2, 4, 8}, 0x41700000},
    {"ESQRT",   0x78, 3, {1, 2, 3,-9}, 0x40400000}, // sqrt(abs(w))
    {"ERSQRT",  0x79, 2, {1, 2,-4, 3}, 0x3f000000},
    {"ERCPR",   0x7a, 1, {1,-4, 3, 2}, 0xbe800000},
    {"ESIN",    0x7c, 0, {1, 2, 3, 4}, 0x3f576aa4}, // radians
    {"EATAN",   0x7d, 2, {2, 3, 1, 4}, 0x3f490fdb},
    {"EEXP",    0x7e, 3, {2, 3, 4, 1}, 0x3ebc5ab2}, // exp(-w)
    // The EFU's zero reciprocal sentinel is 3.4e38f, distinct from DIV's.
    {"ERSADD zero", 0x71, 0, {0, 0, 0, 1}, 0x7f7fc99e},
    {"ERLENG zero", 0x73, 0, {0, 0, 0, 1}, 0x7f7fc99e},
    {"ERSQRT zero", 0x79, 1, {1, 0, 2, 3}, 0x7f7fc99e},
    {"ERCPR zero",  0x7a, 2, {1, 2, 0, 3}, 0x7f7fc99e},
    // As for other host-float VU1 operations, clamp overflow and flush
    // subnormal results before publishing P (engine/README.md, Vector units).
    {"ESADD overflow", 0x70, 0, {0x1p100f, 0, 0, 0}, 0x7f7fffff},
    {"ESUM negative overflow", 0x76, 0, {-0x1p127f, -0x1p127f, 0, 0}, 0xff7fffff},
    {"ERCPR negative underflow", 0x7a, 0, {-0x1p127f, 0, 0, 0}, 0x80000000},
};

// Select vf1.y and vf2.z so an exchanged field or a default x read fails.
constexpr u32 produce_q(u32 index) {
    return special(index) | (2u << 23) | (2u << 16) |
           (index == 0x39 ? 0u : (1u << 21) | (1u << 11));
}
struct Quotient {
    const char *name;
    u32 index, latency;
    float result;
};
constexpr Quotient q_cases[] = {
    {"DIV", 0x38, 7, 1.5f}, {"SQRT", 0x39, 7, 2}, {"RSQRT", 0x3a, 13, 3}
};

Case start_q(std::string name) {
    Case c{std::move(name)};
    c.initial.r.q = bits(-8);
    c.initial.r.vf[1].w[1] = bits(6);
    c.initial.r.vf[2].w[2] = bits(4);
    return c;
}
} // namespace

void efu(Cases &out) {
    for (const auto &p : p_cases) {
        Case c{p.name, 2};
        c.initial.r.p = bits(-12);
        for (int i = 0; i < 4; ++i) {
            c.initial.r.vf[1].w[i] = bits(p.src[i]);
            c.initial.r.vf[2].w[i] = bits(8 + i);
        }
        c.emit(special(p.index) | (1u << 11) | (p.lane << 21));
        // P is synchronous in the engine. WAITP preserves it. MFP broadcasts
        // the raw word to enabled lanes and leaves the other lanes untouched.
        c.emit(waitp);
        c.emit(mfp);
        c.end();
        c.verify = [want = p.expected](const State &s, int) {
            check("P", s.r.p, want);
            check("MFP.x", s.r.vf[2].w[0], want);
            check("MFP.y masked", s.r.vf[2].w[1], bits(9));
            check("MFP.z", s.r.vf[2].w[2], want);
            check("MFP.w masked", s.r.vf[2].w[3], bits(11));
        };
        out.push_back(std::move(c));
    }
    for (const auto &q : q_cases) {
        // Without hazards the last old read issues at latency-1. WAITQ
        // interlocks even the upper half of the pair containing WAITQ.
        for (bool wait : {false, true}) {
            auto c = start_q(std::string(q.name) + (wait ? " WAITQ" : " latency"));
            c.emit(produce_q(q.index));
            if (!wait)
                while (c.code.size() < q.latency - 1) c.emit();
            c.emit(NOP, read_q(3));
            c.emit(wait ? waitq : NOP, read_q(4));
            c.emit(NOP, read_q(5));
            c.end();
            c.verify = [want = bits(q.result)](const State &s, int) {
                check("pending Q", s.r.vf[3].w[0], bits(-8));
                check("first ready Q", s.r.vf[4].w[0], want);
                check("following Q", s.r.vf[5].w[0], want);
                check("Q", s.r.q, want);
            };
            out.push_back(std::move(c));
        }
    }
    {
        // A dependent VF read adds three stall cycles. Pair 4 issues at
        // cycle 7 and must see DIV's result without WAITQ.
        auto c = start_q("DIV VF stall");
        c.emit(produce_q(0x38));
        c.emit(NOP, (8u << 21) | (6u << 6) | 0x28); // ADD.x vf6,vf0,vf0
        c.emit(NOP, (8u << 21) | (6u << 11) | (7u << 6) | 0x28);
        c.emit(NOP, read_q(3));
        c.emit(NOP, read_q(4));
        c.end();
        c.verify = [](const State &s, int) {
            check("cycle 6", s.r.vf[3].w[0], bits(-8));
            check("cycle 7", s.r.vf[4].w[0], bits(1.5f));
        };
        out.push_back(std::move(c));
    }
    {
        // A second writer serializes against the first. Its own result is
        // pending until completion or until the program drains the pipe.
        auto c = start_q("DIV then RSQRT");
        c.emit(produce_q(0x38));
        c.emit(produce_q(0x3a), read_q(3));
        c.emit(NOP, read_q(4));
        c.end();
        c.verify = [](const State &s, int) {
            check("interlock", s.r.vf[3].w[0], bits(1.5f));
            check("RSQRT pending", s.r.vf[4].w[0], bits(1.5f));
            check("exit drains Q", s.r.q, bits(3));
        };
        out.push_back(std::move(c));
    }
    // DIV and RSQRT saturate on a flushed zero denominator, replacing
    // status bits 4..5. SQRT takes the magnitude and leaves status alone
    // in these helpers. Check the raw Q word before any VU1 FMAC conversion.
    struct Edge { const char *name; u32 index, a, b, value, status; };
    const Edge edges[] = {
        {"DIV 1/3 cut", 0x38, bits(1), bits(3), 0x3eaaaaaa, 0x40},
        {"DIV -denormal divisor", 0x38, bits(1), 0x80000001, 0xffffffff, 0x60},
        {"DIV denormal numerator", 0x38, 1, bits(-1), 0x80000000, 0x40},
        {"DIV overflow", 0x38, 0x7fffffff, bits(0.5f), 0x7fffffff, 0x40},
        {"SQRT -2", 0x39, 0, bits(-2), 0x3fb504f3, 0x50},
        {"SQRT -0", 0x39, 0, 0x80000000, 0, 0x50},
        {"RSQRT -1/0", 0x3a, bits(-1), 0, 0xffffffff, 0x60},
        {"RSQRT negative radicand", 0x3a, bits(-6), bits(-4), bits(-3), 0x40},
    };
    for (const auto &e : edges) {
        auto c = start_q(e.name);
        c.initial.r.status = 0x50;
        c.initial.r.vf[1].w[1] = e.a;
        c.initial.r.vf[2].w[2] = e.b;
        c.emit(produce_q(e.index));
        c.emit(waitq);
        c.end();
        c.verify = [e](const State &s, int) {
            check("Q bits", s.r.q, e.value);
            check("Q status", s.r.status, e.status);
        };
        out.push_back(std::move(c));
    }
}
} // namespace vt
