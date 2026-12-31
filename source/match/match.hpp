// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string_view>

namespace ps2::state { class Stream; }

namespace match {

struct FightLine {
    uint8_t fighter[4]{}, costume[4]{}, stage = 0, rounds = 2;
    uint16_t seconds = 60;
};

// Decimal profile indices, e.g. 0+1,2+3,4,2,60,0+1,1+0 or 0,2,4,2,60,0,1.
bool parse(std::string_view text, FightLine &line);
enum class Phase : uint8_t { Boot, Menus, Loading, Fight, RoundOver, MatchOver, Idle };

struct PadState { uint16_t buttons = 0; };
struct Memory {
    uint8_t *ram;
    uint8_t read8(uint32_t addr) const { return ram[addr]; }
    uint16_t read16(uint32_t addr) const;
    uint32_t read32(uint32_t addr) const;
    void write8(uint32_t addr, uint8_t value) { ram[addr] = value; }
    void write16(uint32_t addr, uint16_t value);
    void write32(uint32_t addr, uint32_t value);
};

// The old games of Tekken 5's Arcade History stand in a fight line as the stages 101 (Tekken), 102 (Tekken 2) and 103 (Tekken 3).
constexpr bool old(int stage) { return stage > 100; }

class Driver {
public:
    void start(const FightLine &line);
    void frame(uint32_t frame, Memory &memory, PadState out[2], bool &live);
    Phase phase() const { return phase_; }
    int wins(int side) const { return side == 0 || side == 1 ? wins_[side] : 0; }
    int winner() const { return winner_; }
    bool next(const FightLine &line);  // the next fight in the same game; false: not from where the game stands now
    void state(ps2::state::Stream &stream);

private:
    void arcade(uint32_t frame, const Memory &memory, PadState out[2], bool &live);

    FightLine line_{};
    Phase phase_ = Phase::Idle;
    uint8_t wins_[2]{}, winner_ = 0;
    uint32_t entered_ = 0, mode_ = ~0u, step_ = 0, timer_ = 0;
};

} // namespace match
