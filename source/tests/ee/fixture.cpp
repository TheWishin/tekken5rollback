#include "cases.hpp"
#include <cstdlib>

namespace ee {
Cases vectors() {
    Cases t;
    integer(t);
    muldiv(t);
    memory(t);
    branches(t);
    system(t);
    packed(t);
    shuffle(t);
    pmul(t);
    fpu(t);
    cop1(t);
    vufloat(t);
    vuother(t);
    return t;
}
State* active{};
}

// At the edge of a test fragment, leave the next PC for inspection.
// Capture kernel and microprogram requests without starting either machine.
namespace ps2 {
using ee::u32;
using ee::Event;
using ee::active;
void dispatch(Cpu&, u32, u32) {}
void call(Cpu& c, u32 target, u32) { c.pc = target; }
bool translated(u32) { return true; }
bool preempt(Cpu&) { std::abort(); }
void bad_entry(Cpu&, u32) { std::abort(); }
std::uint64_t now() { return 0; }
static void record(Event event, u32 arg) {
    if (active->event != Event::none) std::abort();
    active->event = event;
    active->arg = arg;
}
void syscall(Cpu&, u32 pc) { record(Event::syscall, pc); }
void breakpoint(Cpu&, u32 pc) { record(Event::breakpoint, pc); }
void trap(Cpu&, u32 pc) { record(Event::trap, pc); }
void stop(Cpu&, u32 pc, const char*) { record(Event::stop, pc); }
void vcallms(Cpu&, u32 addr) { record(Event::vcallms, addr); }

alignas(64) std::uint8_t g_ram[kRamSize], g_spr[kScratchpadSize], g_vu0_mem[4096];
bool g_watch_on{};
u32 g_watch_base{}, g_watch_end{};
void watch_hit(u32, u32, const char*) { std::abort(); }
std::uint8_t slow_ld8(u32) { std::abort(); }
std::uint16_t slow_ld16(u32) { std::abort(); }
u32 slow_ld32(u32) { std::abort(); }
std::uint64_t slow_ld64(u32) { std::abort(); }
void slow_ld128(u32, Reg128&) { std::abort(); }
void slow_st8(u32, std::uint8_t) { std::abort(); }
void slow_st16(u32, std::uint16_t) { std::abort(); }
void slow_st32(u32, u32) { std::abort(); }
void slow_st64(u32, std::uint64_t) { std::abort(); }
void slow_st128(u32, const Reg128&) { std::abort(); }
}
