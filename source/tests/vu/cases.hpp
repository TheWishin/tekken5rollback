// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "checks.hpp"
#include "ps2/cpu.hpp"
#include <array>
#include <bit>
#include <functional>
#include <vector>

namespace vt {
using u32 = std::uint32_t;
constexpr u32 NOP = 0x8000033c, UNOP = 0x2ff, E = 0x40000000;
inline u32 bits(float f) { return std::bit_cast<u32>(f); }
struct Pair { u32 lo, hi; };
struct State {
    ps2::Vu0Regs r{};
    alignas(16) std::array<u32,4096> mem{}; // words
    u32 top = 17, itop = 29;
    bool exact = false;
    std::vector<u32> kicks; // qword counts
    State() { r.vf[0].w[3] = 0x3f800000; }
};
struct Case {
    std::string name;
    int units = 3; // bit 0 VU0, bit 1 VU1
    State initial;
    std::vector<Pair> code;
    std::function<void(const State &, int unit)> verify;
    void emit(u32 lo = NOP, u32 hi = UNOP) { code.push_back({lo,hi}); }
    void end() { emit(NOP, UNOP | E); emit(); }
};
using Cases = std::vector<Case>;
void upper(Cases &);
void flags(Cases &);
void lower(Cases &);
void control(Cases &);
void memory(Cases &);
void efu(Cases &);
void floats(Cases &);
void random(Cases &);
Cases corpus();
std::uint64_t encode(const Case &, int, std::uint8_t *);
}
