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
    // An old game of the Arcade History: the way there, both players in it until it is gone, and the next one from there.
    {
        std::vector<uint8_t> memory(0x500000);
        Memory o{memory.data()};
        uint32_t f = 0;
        uint16_t seen = 0;
        int rights = 0;
        bool in = false;
        const auto run = [&](uint32_t frames) {
            seen = 0;
            rights = 0;
            uint16_t before = 0;
            for (uint32_t end = f + frames; f < end; ++f) {
                PadState p[2]{};
                in = false;
                driver.frame(f, o, p, in);
                assert(!p[1].buttons);
                rights += p[0].buttons == 1 << 5 && before != p[0].buttons;
                seen |= before = p[0].buttons;
            }
        };
        assert(parse("0,1,102,2,60", line));
        driver.start(line);
        run(1650);
        assert(!in && rights == 1 && (seen & 1 << 4) && !(seen & 1 << 6) && driver.phase() == Phase::Boot);
        o.write32(0x120000, 0x0c0487d8);        // Tekken 2 is there
        run(30);
        assert(!in && driver.phase() == Phase::Loading);
        run(100);
        assert(in && !seen && driver.phase() == Phase::Fight && !proven(driver));
        o.write32(0x120000, 0);
        run(1);
        assert(!in && proven(driver) && !proven(driver, false) && !driver.winner());
        run(1);
        assert(driver.phase() == Phase::Idle);
        FightLine fight;
        assert(parse("0,1,6,2,40,0,1", fight) && !driver.next(fight) && driver.phase() == Phase::Idle);
        assert(parse("0,1,103,2,60", line) && driver.next(line));
        run(740);
        assert(!in && rights == 1 && !(seen & 1 << 3) && !(seen & 1 << 4));
        o.write32(0x19d330, 0x0c0654ba);        // Tekken 3
        run(100);
        assert(in && driver.phase() == Phase::Fight);
        driver.start(fight);
        assert(!driver.next(line));             // no way from a fight's select screen to an old game
    }
}
