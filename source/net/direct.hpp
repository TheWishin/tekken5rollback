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
