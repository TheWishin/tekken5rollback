// SPDX-License-Identifier: GPL-3.0-or-later
// Guest work that only makes the picture, left out of frames that are run again and that nobody sees.
//
// A region is a guest function, named by address, whose only output is a display list: it transforms models with VU0 and writes
// GIF packets into a ring that a DMA channel empties at once. The translator puts a hook at its entry (eerecomp --hooks). While
// rollback is on, every frame of every PC runs it as one step that takes no guest time and gives back the state it was called
// with: processor, scratchpad, VU0, DMA channels. What it drew has gone to the renderer by then. So a frame that leaves the call
// out has the same clock, registers and memory as one that made it, and the game's own code after it cannot tell.
// Only the ring's memory differs. No game code reads it; it is left out of the snapshots and of the state hash, on every PC.
//
// PS2G_RB_SKIPS=0 makes every call (the states stay the same). PS2G_RB_SKIPS=garbage fills the ring after a call left out.
#pragma once

#include "ps2/cpu.hpp"

#include <cstdint>
#include <string>

namespace ps2::skips {

void select(const std::string &game);  // the game of the loaded game.dll
void enable();                         // rollback starts: from here on regions are single steps
// The page of main memory holds nothing but display lists on their way to the renderer.
bool list_page(std::uint32_t page);
void boundary();  // a snapshot is taken: counts the ones with a list still on its way
void report();

}

namespace ps2 {
// system.cpp: runs a guest function to its return with the clock held. False when it had to wait for the machine: the clock ran.
bool run_held(Cpu &c, std::uint32_t entry);
}
