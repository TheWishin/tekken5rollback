// SPDX-License-Identifier: GPL-3.0-or-later
// Laboratory helpers of the headless test program: a scripted second pad, a memory trace per VBlank and the Tag direct-VS prototype.
#pragma once

#include <string>

namespace ps2::state { class Stream; }

namespace t5::lab {
bool add_press2(const std::string &spec);  // "<frame>:<button>[+<button>][:<frames>]" for pad 2; plugs the pad in
void install_from_env(bool fights = true); // T5_PAD2, T5_TRACE, PS2G_FIGHT (fights). Call before boot.
#ifdef TAG_MATCH
void match_state(ps2::state::Stream &stream);
#endif
void vblank();
}
