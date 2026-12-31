// SPDX-License-Identifier: GPL-3.0-or-later
#include "match.hpp"
#include "ps2/state.hpp"
#include <charconv>
#include <cstring>

namespace match {

bool parse(std::string_view text, FightLine &line) {
    FightLine parsed;
    auto take = [&](char c) {
        if (text.empty() || text.front() != c) return false;
        text.remove_prefix(1);
        return true;
    };
    auto number = [&](auto &value) {
        if (text.empty()) return false;
        const auto r = std::from_chars(text.data(), text.data() + text.size(), value);
        if (r.ec != std::errc{}) return false;
        text.remove_prefix(r.ptr - text.data());
        return true;
    };
    if (!number(parsed.fighter[0])) return false;
    const bool tag = take('+');
    if (tag && !number(parsed.fighter[1])) return false;
    if (!take(',') || !number(parsed.fighter[2])) return false;
    if (tag && (!take('+') || !number(parsed.fighter[3]))) return false;
    if (!take(',') || !number(parsed.stage) || !take(',') || !number(parsed.rounds) || !parsed.rounds ||
        !take(',') || !number(parsed.seconds)) return false;
    if (take(',')) {
        for (int i = 0; i < 4; i += tag ? 1 : 2) {
            if (i && !take(i % 2 ? '+' : ',')) return false;
            if (!number(parsed.costume[i])) return false;
        }
    }
    if (!text.empty()) return false;
    line = parsed;
    return true;
}

uint16_t Memory::read16(uint32_t addr) const {
    uint16_t v;
    std::memcpy(&v, ram + addr, sizeof v);
    return v;
}
uint32_t Memory::read32(uint32_t addr) const {
    uint32_t v;
    std::memcpy(&v, ram + addr, sizeof v);
    return v;
}
void Memory::write16(uint32_t addr, uint16_t v) { std::memcpy(ram + addr, &v, sizeof v); }
void Memory::write32(uint32_t addr, uint32_t v) { std::memcpy(ram + addr, &v, sizeof v); }

void Driver::start(const FightLine &line) {
    *this = Driver{};
    line_ = line;
    phase_ = Phase::Boot;
}

bool Driver::next(const FightLine &line) {
    // After a fight the game waits at its select screen. After an old game the main program has started again and goes back to its
    // Arcade History. There is no way from the one to the other: that needs a new start.
    if (old(line.stage) != old(line_.stage)) return false;
    const uint32_t restarted = entered_, last = line_.stage;
    start(line);
    if (old(line.stage)) {
        entered_ = restarted;
        step_ = last;
    } else {
        phase_ = Phase::Menus;
    }
    return true;
}

void Driver::state(ps2::state::Stream &stream) {
    stream.tag("match");
    stream.pod(line_.fighter);
    stream.pod(line_.costume);
    stream.pod(line_.stage);
    stream.pod(line_.rounds);
    stream.pod(line_.seconds);
    stream.pod(phase_);
    stream.pod(wins_);
    stream.pod(winner_);
    stream.pod(entered_);
    stream.pod(mode_);
    stream.pod(step_);
    stream.pod(timer_);
}

} // namespace match
