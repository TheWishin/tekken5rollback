#pragma once

#include "ps2/cpu.hpp"

#include <cstdint>

namespace ps2::state {
class Stream;
}

namespace ps2::vu {

void state(ps2::state::Stream &s);

// VU1 alone, on its thread (gs/redo.hpp)
void vu1_state(ps2::state::Stream &s);

void reset();
void run(int unit, std::uint32_t address);
// The reference interpreter (flag and Q pipelines, PS2 number format), whatever is registered for the unit
void run_reference(int unit, std::uint32_t address);
// Changes whenever the unit's micro memory may have been written
std::uint32_t generation(int unit);
// Data accesses of VU0 programs in the reference interpreter outside qwords 0..255
std::uint64_t vu0_outside_accesses();
std::uint32_t tpc(int unit);
void set_tops(int unit, std::uint32_t top, std::uint32_t itop);
void code_changed(int unit);
Vu0Regs &regs(int unit);
std::uint64_t interpreted_calls();

}
