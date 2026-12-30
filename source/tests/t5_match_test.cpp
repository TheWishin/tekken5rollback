// SPDX-License-Identifier: GPL-3.0-or-later
// Exercise snapshot boundaries and reject invalid indices without a disc.
#include "../match/match.hpp"
#include "../net/outcome.hpp"
#include "ps2/state.hpp"
#include <cassert>

// What net/lockstep.cpp asks of the driver when the session ends.
bool proven(const match::Driver &d, bool agreed = true) {
    return net::proven({d.phase() == match::Phase::MatchOver, agreed, d.winner(), {d.wins(0), d.wins(1)}});
}

int main() {
    using namespace match;
    std::vector<uint8_t> ram(0x500000);
    Memory m{ram.data()};
    Driver driver;
    PadState pad[2]{};
    bool live = false;
    FightLine line;
    assert(parse("0,1,6,2,40,0,1", line));
    driver.start(line);
    m.write32(0x3a83c0, 3);
    m.write32(0x3a885c, 7);
    m.write32(0x3a8868, 4);
    driver.frame(1549, m, pad, live);
    assert(!live && driver.phase() == Phase::Loading);
    assert(m.read32(0x1559a4) == 25 && m.read32(0x155a14) == 37);
    assert(m.read32(0x3a8880) == 2 && m.read8(0x3a83ef) == 2 && m.read32(0x3a8894) == 1);
    m.write32(0x3a885c, 4);
    m.write32(0x3a8868, 16);
    m.write32(0x3a8898, 2);
    m.write32(0x3a889c, 3);
    m.write32(0x151fac, 1);
    m.write32(0x15512c, 5);
    driver.frame(2000, m, pad, live);
    assert(live && driver.phase() == Phase::Fight);
    ps2::state::Writer save;
    driver.state(save);
    m.write32(0x15512c, 6);
    m.write16(0x3a9430, 1);
    m.write8(0x3a83f0, 1); // A previous result can persist across matches.
    driver.frame(2100, m, pad, live);
    assert(!live && driver.phase() == Phase::RoundOver && driver.wins(1) == 1);
    ps2::state::Reader load(save.out.data(), save.out.size());
    driver.state(load);
    assert(driver.phase() == Phase::Fight && driver.wins(1) == 0);
    m.write16(0x3a9430, 2);
    m.write8(0x3a83f0, 2);
    driver.frame(2200, m, pad, live);
    assert(!live && driver.phase() == Phase::MatchOver);
    assert(driver.winner() == 2 && driver.wins(1) == 2 && proven(driver) && !proven(driver, false));
    driver.frame(2201, m, pad, live);
    assert(driver.phase() == Phase::Idle);
    line.stage = 16;
    driver.next(line);
    m.write32(0x3a885c, 7);
    m.write32(0x3a8868, 4);
    driver.frame(3000, m, pad, live);
    assert(!live && driver.phase() == Phase::Idle && driver.winner() == 0);
    assert(!proven(driver)); // 0-0 without a winner, but the match never took place

    // Both fighters take the last round together: the game's own result is 3, a draw.
    line.stage = 2;
    driver.next(line);
    driver.frame(4000, m, pad, live);
    assert(driver.phase() == Phase::Loading);
    m.write32(0x3a885c, 4);
    m.write32(0x3a8868, 16);
    m.write32(0x15512c, 5);
    m.write16(0x3a8b60, 0);
    m.write16(0x3a9430, 0);
    driver.frame(4500, m, pad, live);
    assert(live && driver.phase() == Phase::Fight && !proven(driver)); // an abort in the fight at 0-0
    m.write32(0x15512c, 6);
    m.write8(0x3a83f0, 0);
    m.write16(0x3a8b60, 1);
    m.write16(0x3a9430, 1);
    driver.frame(4600, m, pad, live);
    assert(driver.phase() == Phase::RoundOver && !proven(driver)); // an abort between two rounds at 1-1
    m.write16(0x3a8b60, 2);
    m.write16(0x3a9430, 2);
    m.write8(0x3a83f0, 3);
    driver.frame(4700, m, pad, live);
    assert(driver.phase() == Phase::MatchOver && driver.winner() == 0);
    assert(driver.wins(0) == 2 && driver.wins(1) == 2 && proven(driver) && !proven(driver, false));
}
