// SPDX-License-Identifier: GPL-3.0-or-later
// How many frames of input delay a session gets. Pure functions (tests/net/net_test.cpp).
#pragma once

#include "wire.hpp"

#include <algorithm>
#include <cmath>

namespace net {

inline constexpr double kDelayFrameMs = 1000.0 / 59.94;

// Lockstep: frame f runs only when the opponent's pad for frame f is here. That pad was read `delay` frames earlier
// and needs half a round trip to arrive, and the two PCs' frames are up to a frame out of phase. With fewer frames
// than the line needs, every frame waits for the line and the game runs in slow motion: 75 ms one way and 2 frames
// are 37 ms a frame, 27 pictures a second. So the line decides. A number somebody chose (the launcher's setting, a
// lobby's fixed delay) only raises it; it never makes the game slower than the line allows.
// rtt_ms < 0: no measurement. Settings: -1 = automatic, else frames.
inline int lockstep_delay(int rtt_ms, int own_setting, int peer_setting) {
    const int limit = static_cast<int>(kMaxDelay);
    const int line = rtt_ms < 0 ? 3 : std::clamp(static_cast<int>(std::ceil((rtt_ms * 0.5 + 12.) / kDelayFrameMs)) + 1, 1, limit);
    return std::max(line, std::min(std::max(own_setting, peer_setting), limit));
}

// Rollback: the delay is what the player feels, prediction covers the rest of the line. One frame up to 60 ms, two above. One
// frame costs little and takes a frame off every correction.
// again_ms: what running one frame again takes on the slower of the two PCs (RollbackDriver::rehearse; 0 = not known). A
// correction that needs more than two pictures' time is seen as a jump, so a slow PC gets more delay, up to 4 frames.
// A number somebody chose replaces the automatic one on that side; the higher of the two sides counts, so nobody gets less
// than he asked for and 0 needs both. No setting goes beyond 4 frames, also not one an altered game sends.
inline constexpr int kMaxRollbackDelay = 4;
inline int rollback_delay(int rtt_ms, int own_setting, int peer_setting, double again_ms = 0) {
    int line = rtt_ms < 0 || rtt_ms > 60 ? 2 : 1;
    // How far a correction goes back: the frames a pad is under way that the delay does not cover.
    const auto back = [&] { return static_cast<int>(std::ceil(std::max(0, rtt_ms) * 0.5 / kDelayFrameMs + 0.5)) - line; };
    while (line < kMaxRollbackDelay && back() > 0 && (back() + 1) * again_ms > 2 * kDelayFrameMs) ++line;
    const auto side = [line](int setting) { return setting < 0 ? line : setting; };
    return std::min(std::max(side(own_setting), side(peer_setting)), kMaxRollbackDelay);
}

}  // namespace net
