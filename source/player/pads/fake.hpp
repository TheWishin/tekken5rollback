// SPDX-License-Identifier: GPL-3.0-or-later
// Pads and keys made of nothing, for tests on a PC without them (PS2G_PAD_FAKE=<file>). While it is set no real device
// is read: what happens depends on the file alone.
//
// One event per line, `#` starts a comment:
//   t<ms>  pad<slot> connect | disconnect          slot 0..3 XInput, 4..7 HID, 8..11 DirectInput
//   t<ms>  pad<slot> down <SOURCE> | up <SOURCE>   SOURCE as in controls.ini: A B X Y LB RB LT RT BACK START LS RS DUP ...
//   t<ms>  pad<slot> tap <SOURCE> <microseconds>   down, then up after that long
//   t<ms>  pad<slot> axis LX|LY|RX|RY <value>      -32768..32767, y up as XInput has it
//   t<ms>  key down|up <KEY>, key tap <KEY> <microseconds>
//   f<frame> pad<slot> press <SOURCE>[+<SOURCE>...] <frames>    held from that game frame on, for that many frames
// t = milliseconds after the game's first frame (a thread of its own, exact to a fraction of a millisecond);
// f = the game's frame number, applied when the game reads its pads: the same input in every run.
#pragma once

#include "bindings.hpp"

#include <cstdint>
#include <string>

namespace ps2g::fake {

bool load(const std::string &file, std::string &error);  // false: the file cannot be read or a line is wrong
bool active();
// Deliver each report to the normal edge latch, even if the emitter runs both edges in one time slice.
void start_clock(void (*on_change)());  // the game's first frame: t0 of the t-lines; starts the thread once
void set_frame(std::uint64_t frame);   // game thread, before the pads are read
void stop();

// A scripted button press by PS2 names, as the engine's own scenario files have them: buttons is the PS2 mask.
void add_press(int slot, std::uint64_t frame, std::uint32_t frames, std::uint16_t ps2_buttons);
void connect(int slot);

bool read(int slot, bind::RawPad &out);          // false: nothing connected in that slot
bool key_down(std::uint16_t vk);

}
