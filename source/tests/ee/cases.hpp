#pragma once
#include "ps2/generated.hpp"
#include "r5900.hpp"
#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace ee {
using namespace ps2;
using recomp::Op;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
constexpr u32 base = 0x100000, stride = 16, ram_addr = 0x20000;
constexpr u32 R(u32 rs,u32 rt,u32 rd,u32 sa,u32 fn) {
    return rs<<21 | rt<<16 | rd<<11 | sa<<6 | fn;
}
constexpr u32 I(u32 op,u32 rs,u32 rt,int imm) {
    return op<<26 | rs<<21 | rt<<16 | (imm & 65535);
}
enum class Event { none, trap, breakpoint, syscall, stop, vcallms };
struct State {
    Cpu c{};
    std::array<std::uint8_t,64> ram{};
    std::array<std::uint8_t,4096> vmem{};
    Event event{};
    u32 arg{};
    State() { c.vu0.vf[0].w[3] = 0x3f800000; }
};
struct Case {
    Op op;
    std::string label;
    u32 word, pc, delay{};
    State in{}, out{};
    std::function<void(State&)> helper{};
    bool ignoreOddHL{};
    u32 fcrMask = ~0u;
    void expect() { out = in; }
};
struct Cases : std::vector<Case> {
    Case& add(Op op, std::string label, u32 word) {
        return emplace_back(Case{op,label,word,base+stride*static_cast<u32>(size())});
    }
};
Cases vectors();
extern State* active;
void integer(Cases&);
void muldiv(Cases&);
void memory(Cases&);
void branches(Cases&);
void system(Cases&);
void packed(Cases&);
void shuffle(Cases&);
void pmul(Cases&);
void fpu(Cases&);
void cop1(Cases&);
void vufloat(Cases&);
void vuother(Cases&);
}
