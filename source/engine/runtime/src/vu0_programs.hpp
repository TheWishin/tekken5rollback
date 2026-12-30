// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

namespace ps2::vu0 {

// Runs the VU0 microprogram at `address`: the translated one registered for the current micro memory, or the
// reference interpreter. PS2_VU0_CHECK=1 runs both for every call and compares all registers and the data memory
// (the interpreter's result is kept); PS2_VU0_INTERPRET=1 never uses translated programs; PS2_VU0_RECORD=<dir>
// writes the image and entry of every call that has no translated program; PS2_VU0_STATS=1 prints the counts at exit.
void call(std::uint32_t address);

struct Counts {
    std::uint64_t translated = 0, interpreted = 0, left = 0, checked = 0, mismatches = 0, images = 0, hashed = 0;
};
Counts counts();

}
