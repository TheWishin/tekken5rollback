// SPDX-License-Identifier: GPL-3.0-or-later
#include "direct.hpp"

#ifdef PS2G_MATCH_DRIVER
#include "ps2/memory.hpp"
#endif

namespace net {

#ifdef PS2G_MATCH_DRIVER

bool Direct::start(std::string_view game, std::string_view fight, bool rematch, std::string &error) {
    match::FightLine line;
    const bool teams = fight.find('+') != std::string_view::npos;
    if ((game != "tag1" && game != "t5ps2") || teams != (game == "tag1") || !match::parse(fight, line) ||
        (match::old(line.stage) && (teams || line.stage > 103))) {
        error = "invalid fight line for " + std::string(game);
        return false;
    }
    if (!rematch) {
        driver_.start(line);
    } else if (!driver_.next(line)) {
        error = "an old game needs a new start of the game";
        return false;
    }
    for (int i = 0; i < 4; ++i) {
        chars[i] = line.fighter[i];
        costumes[i] = line.costume[i];
    }
    stage = line.stage;
    return true;
}

void Direct::frame(std::uint32_t frame, PadInput pads[2], bool &live) {
    match::Memory memory{ps2::g_ram};
    match::PadState out[2]{};
    live = false;
    driver_.frame(frame, memory, out, live);
    for (int i = 0; i < 2; ++i) pads[i] = PadInput{out[i].buttons};
}

const char *Direct::phase() const {
    switch (driver_.phase()) {
    case match::Phase::Boot: return "boot";
    case match::Phase::Menus: return "menus";
    case match::Phase::Loading: return "loading";
    case match::Phase::Fight: return "fight";
    case match::Phase::RoundOver: return "round_over";
    case match::Phase::MatchOver: return "match_over";
    case match::Phase::Idle: return "idle";
    }
    return "error";
}

int Direct::wins(int side) const { return driver_.wins(side); }
int Direct::winner() const { return driver_.winner(); }

#else

bool Direct::start(std::string_view, std::string_view, bool, std::string &error) {
    error = "PS2G_FIGHT requires a match driver in this build";
    return false;
}

void Direct::frame(std::uint32_t, PadInput[2], bool &live) { live = false; }
const char *Direct::phase() const { return "idle"; }
int Direct::wins(int) const { return 0; }
int Direct::winner() const { return 0; }

#endif

} // namespace net
