// SPDX-License-Identifier: GPL-3.0-or-later
// Link with match.cpp and match_tag1.cpp. No game files needed.
#include "../match/match.hpp"
#include "../net/outcome.hpp"
#include "ps2/state.hpp"
#include <cassert>

// What net/lockstep.cpp asks of the driver when the session ends.
bool proven(const match::Driver &d) {
    return net::proven({d.phase() == match::Phase::MatchOver, true, d.winner(), {d.wins(0), d.wins(1)}});
}

int main() {
    using namespace match;
    FightLine line;
    assert(parse("1,2,3,4,60,0,1", line));
    assert(line.fighter[2] == 2 && line.costume[2] == 1 && !line.costume[1]);
    assert(parse("7+8,9+10,11,3,60,0+1,1+0", line));
    assert(line.fighter[3] == 10 && line.stage == 11 && line.rounds == 3 && line.costume[1] == 1);
    for (auto s : {"", "1,2,3,4", "1+2,3,4,5,6", "1,2,3,0,60", "1,2,3,4,65536",
                   "1,2,3,4,5,", "1,2,3,4,5,1", "1,2,3,4,5,6,7x", "-1,2,3,4,5", "256,2,3,4,5"})
        assert(!parse(s, line));
    assert(line.fighter[3] == 10);

    std::vector<uint8_t> ram(32 << 20);
    Memory m{ram.data()};
    PadState pads[2];
    bool live;
    Driver d;
    d.start(line);
    m.write16(0x5F5C20, 3);
    m.write16(0x5F5C22, 1);
    d.frame(240, m, pads, live);
    ps2::state::Writer save;
    d.state(save);
    Driver replay;
    ps2::state::Reader load(save.out.data(), save.out.size());
    replay.state(load);
    for (auto *driver : {&d, &replay}) {
        driver->frame(250, m, pads, live);
        assert(!live && pads[0].buttons == 64 && !pads[1].buttons);
        driver->next(line);
        assert(!driver->winner() && !driver->wins(0) && !driver->wins(1));
    }

    // A selector state change precedes confirmation. Only the pick record
    // tells us which of the two models the next press should load.
    m.write16(0x5F5C20, 5);
    m.write16(0x5F5C22, 4);
    m.write32(0x440D08, 1);
    m.write32(0x440D10, 1);
    m.write32(0x440C28, ~0u);
    m.write32(0x440C34, ~0u);
    m.write8(0x520460 + 6, 7);
    m.write8(0x520460 + 3, 8);
    d.frame(300, m, pads, live);
    d.frame(320, m, pads, live);
    assert(m.read32(0x440D0C) == 6 && m.read32(0x440D18) == 7 && pads[0].buttons == (1 << 15));
    m.write32(0x440C28, 7);
    d.frame(340, m, pads, live);
    assert(m.read32(0x440D0C) == 3 && m.read32(0x440D18) == 8 && pads[0].buttons == (1 << 14));

    // Selection done, the stage loads, the fight, and a last round that nobody won: the game's result 3 is a draw.
    m.write16(0x5F5C22, 5);
    d.frame(360, m, pads, live);
    m.write16(0x5F5C20, 4);
    m.write16(0x5F5C22, 2);
    m.write8(0x43B7F8, 1);
    d.frame(400, m, pads, live);
    assert(d.phase() == Phase::Loading && !proven(d));
    m.write16(0x5F5C22, 8);
    m.write32(0x5F5E88, 1);
    d.frame(1500, m, pads, live);
    assert(live && d.phase() == Phase::Fight && !proven(d)); // an abort in the fight at 0-0
    m.write32(0x5F5E88, 2);
    for (uint32_t side = 0; side < 2; ++side) m.write16(0x879640 + 0xB8A0 * side + 0x5A, 3);
    d.frame(1600, m, pads, live);
    assert(d.phase() == Phase::RoundOver && !proven(d));
    m.write8(0x43B7F8 + 0x1F, 3);
    d.frame(1700, m, pads, live);
    assert(d.phase() == Phase::MatchOver && !d.winner() && d.wins(0) == 3 && d.wins(1) == 3 && proven(d));
    d.frame(1701, m, pads, live);
    assert(d.phase() == Phase::Idle);
}
