// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "wire.hpp"

#ifdef PS2G_MATCH_DRIVER
#include "match.hpp"
#endif

#include <string>
#include <string_view>

namespace net {

// Only the match driver touches game-specific state. A scripted pair can run without it.
class Direct {
public:
    bool start(std::string_view game, std::string_view fight, bool rematch, std::string &error);
    void frame(std::uint32_t frame, PadInput pads[2], bool &live);
    const char *phase() const;
    int wins(int side) const;
    int winner() const;
    // What a player may send: no START and SELECT in a fight. The old games of the Arcade History need START to join.
    std::uint16_t keys() const { return stage > 100 ? 0xffffu : 0xfff6u; }
    // What the game gets of both players' buttons in one frame. SELECT leaves an old game (with START) or opens the machine's test
    // menu (alone): one player must not do that to the other, so it counts only while both hold START and SELECT.
    void rule(PadInput pads[2]) const {
        const bool both = stage > 100 && (pads[0].buttons & pads[1].buttons & 9u) == 9u;
        for (int i = 0; i < 2; ++i) pads[i].buttons &= both ? 0xffffu : keys() & 0xfffeu;
    }
#ifdef PS2G_MATCH_DRIVER
    void state(ps2::state::Stream &s) { driver_.state(s); }
#endif

    int chars[4]{}, costumes[4]{}, stage = 0;

private:
#ifdef PS2G_MATCH_DRIVER
    match::Driver driver_;
#endif
};

} // namespace net
