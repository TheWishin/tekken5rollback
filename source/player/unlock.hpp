// SPDX-License-Identifier: GPL-3.0-or-later
// PS2G_UNLOCK_ALL=1: every fighter can be chosen from the start in offline play. The player's save keeps its own
// state: nothing the games write to the memory card is touched. Never used in a session or a direct fight, where
// both PCs hash the whole guest memory.
#pragma once

#include <cstdint>
#include <string>

namespace ps2g::unlock {

// Once per VBlank on the emulation thread. `ram` is the EE's main memory. Returns true when it changed something.
bool frame(const std::string &game, std::uint8_t *ram);

}
