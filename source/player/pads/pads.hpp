// SPDX-License-Identifier: GPL-3.0-or-later
// Ported from our Tekken 4 port (PS2Recomp patches 60, 99, 99c, 99t: ps2_host_pad), with DirectInput pads added.
//
// Host controllers and keyboard for the two PS2 pad ports.
//
// Every pad is read in one shape (XInput's): slots 0..3 are XInput pads, 4..7 PlayStation pads read as HID devices
// (DualShock 4, DualSense, DualSense Edge: every USB and Bluetooth report mode, nothing is ever sent to the pad), 8..11
// DirectInput pads (anything else). A pad keeps its player for as long as the program runs, also while it is unplugged
// (order.hpp). The game thread reads a port once per game frame, fresh, right before the frame's code runs; a 1 ms
// thread only latches presses that start and end between two reads, so that a tap shorter than a frame is reported
// held for exactly one read. Pads are read whether the window has the focus or not; the keyboard only with the focus.
//
// PS2G_PAD_STICK_DPAD=0   the left stick no longer presses the d-pad
// PS2G_PAD_HID=0          PlayStation pads are left to DirectInput
// PS2G_PAD_DINPUT=0       no DirectInput pads
// PS2G_PAD_LOG=<file>     one line per change of what a port was given: frame, port, connected, buttons, sticks
// PS2G_PAD_FAKE=<file>    tests: no real device is read; pads and keys do what the file says (fake.hpp)
#pragma once

#include <cstdint>
#include <string>

namespace ps2g::pads {

// Active-high PS2 bits (SELECT = 0x0001 ... SQUARE = 0x8000); axes as PS2 bytes (0x80 centre, 0 = left/up).
struct State {
    std::uint16_t buttons = 0;
    std::uint8_t rx = 0x80, ry = 0x80, lx = 0x80, ly = 0x80;
    bool connected = false;
};

inline constexpr int kXInputSlots = 4, kHidSlots = 4, kDInputSlots = 4;
inline constexpr int kSlots = kXInputSlots + kHidSlots + kDInputSlots;

struct Options {
    std::string controls;      // controls.ini; "" = the fixed layout
    void *window = nullptr;    // HWND of the game window: the keyboard counts while it is in front
    bool keys_need_focus = true;
};

void start(const Options &options);
void stop();

// Game thread, once per game frame and port (0 or 1). `frame` is the game's frame number (log and frame scripts).
State read(int port, std::uint64_t frame);

// What a port reads now, for the log and the title: "XInput pad 1 + keyboard", "nothing connected".
std::string describe(int port);

// Since the last call: presses the 1 ms thread had to add because they were over before the game read (statistics).
std::uint32_t take_taps();

}
