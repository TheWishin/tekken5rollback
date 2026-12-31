// SPDX-License-Identifier: GPL-3.0-or-later
// SLUS-21059 v1.00. See games/t5/facts.md for the selection and VS traces.
#include "match.hpp"

namespace match {
namespace {
constexpr uint32_t scene = 0x3a885c, subscene = 0x3a8868, roundState = 0x15512c;
constexpr uint16_t startButton = 1 << 3, up = 1 << 4, right = 1 << 5, down = 1 << 6, left = 1 << 7, cross = 1 << 14;

// Profile index to first USA model. Kuma and Panda share one slot.
constexpr uint8_t models[] = {
    25, 36, 34, 0, 2, 12, 51, 16, 14, 5, 9, 7, 43, 32, 28, 21,
    23, 41, 38, 30, 31, 47, 59, 73, 70, 49, 66, 63, 54, 56, 45, 68,
    75,  // Jinpachi, the last opponent of Arcade and Story, no cell on the select screen: 75 and 76 the demon, 77 and 78 the man
};
constexpr int jinpachi = 32;

// Costumes a fighter can wear: two for most, and the game's own extra ones.
int costumes(int id) {
    switch (models[id]) {
    case 2: case 9: case 25: case 38: case 51: case 56: case 63: case 70: return 3;
    case 59: return 4;
    case 16: return 5;
    default: return 2;
    }
}
uint32_t modelOf(int id, int costume) {
    if (id == 19 || id == 20) return models[id];
    return static_cast<uint32_t>(models[id] + (id == jinpachi ? 2 * costume : costume));
}
constexpr uint8_t stages[] = {5, 1, 0, 3, 13, 9, 2, 4, 10, 8, 6, 7, 11, 12, 15, 16};

int timeIndex(uint16_t seconds) {
    constexpr uint16_t times[] = {30, 40, 60, 80, 99, 0};
    for (int i = 0; i < 6; ++i)
        if (seconds == times[i]) return i;
    return -1;
}
bool select(Memory &m, const FightLine &line) {
    const int time = timeIndex(line.seconds);
    if (time < 0 || line.rounds < 1 || line.rounds > 5 || line.stage >= sizeof stages ||
        line.fighter[0] >= sizeof models || line.fighter[2] >= sizeof models ||
        line.costume[0] >= costumes(line.fighter[0]) || line.costume[2] >= costumes(line.fighter[2])) return false;
    for (int side = 0; side < 2; ++side) {
        const uint32_t model = modelOf(line.fighter[2 * side], line.costume[2 * side]);
        const uint32_t choice = 0x1559a0 + side * 0x70;
        m.write32(choice, m.read16(0x465b68 + 36 * model));
        m.write32(choice + 4, model);
        m.write32(choice + 8, model);
        m.write32(choice + 0x40, model);
    }
    m.write32(0x3a8880, stages[line.stage]);
    m.write8(0x3a83ef, line.rounds);
    m.write32(0x3a8894, static_cast<uint32_t>(time));
    return true;
}
// The old games of the Arcade History as "stages" 101, 102 and 103 of a fight line. Each is a program of its own, known here by one
// instruction that only it has at that address.
constexpr uint8_t firstArcade = 101, lastArcade = 103;
constexpr struct { uint32_t at, word; } arcades[] = {{0x141770, 0x8c620000}, {0x120000, 0x0c0487d8}, {0x19d330, 0x0c0654ba}};
} // namespace

// Both players are in the old game from its start to its end: START joins, the fighters are picked on its own screens. There is no
// result: it ends when somebody leaves it the game's own way (hold START, then press SELECT).
void Driver::arcade(uint32_t frame, const Memory &m, PadState out[2], bool &live) {
    const auto &game = arcades[line_.stage - firstArcade];
    const bool running = m.read32(game.at) == game.word;
    if (phase_ == Phase::Boot) {
        // The way there: MODE SELECT without a saved card, Arcade History, the game, its two questions. When it comes from an old game
        // (step_), the main program asks for the card and the difficulty and stands in Arcade History again, on the game just left.
        const uint32_t t = frame - entered_, take = step_ ? 520 : 1400;  // take: when the game is chosen there
        const int moves = line_.stage - (step_ ? int(step_) : firstArcade);
        auto press = [t](uint32_t at) { return t - at < 6; };
        if (step_) {
            if (press(260)) out[0].buttons = left;
            if (press(300) || press(420)) out[0].buttons = cross;
        } else {
            if (press(700) || press(1100)) out[0].buttons = startButton;
            if (press(900)) out[0].buttons = left;
            if (press(960) || press(1160) || press(1273)) out[0].buttons = cross;
            if (press(1215) || press(1229) || press(1243)) out[0].buttons = up;
        }
        if ((moves && press(take - 18)) || ((moves == 2 || moves == -2) && press(take - 34))) out[0].buttons = moves > 0 ? right : left;
        if (press(take) || press(take + 60) || press(take + 110) || press(take + 200)) out[0].buttons = cross;
        if (press(take + 180)) out[0].buttons = left;
        if (t > take + 206 && running) {
            phase_ = Phase::Loading;
            entered_ = frame;
        }
        return;
    }
    if (phase_ == Phase::Loading && frame - entered_ < 60) return;
    if (!running) {
        phase_ = Phase::MatchOver;
        entered_ = frame;
        return;
    }
    phase_ = Phase::Fight;
    live = true;
}

void Driver::frame(uint32_t frame, Memory &m, PadState out[2], bool &live) {
    out[0] = out[1] = {};
    live = false;
    if (phase_ == Phase::Idle) return;
    if (phase_ == Phase::MatchOver) {
        phase_ = Phase::Idle;
        return;
    }
    if (line_.stage >= firstArcade && line_.stage <= lastArcade) return arcade(frame, m, out, live);
    const uint32_t mode = m.read32(scene), sub = m.read32(subscene);
    if (mode != mode_) {
        mode_ = mode;
        entered_ = frame;
    }
    const auto t = frame - entered_;
    if (phase_ == Phase::Boot && frame < 1275) {
        // USA boot with no saved card. Skip StarBlade and the intro.
        auto press = [frame](uint32_t at) { return frame - at < 6; };
        if (press(700) || press(1100)) out[0].buttons = startButton;
        if (press(900)) out[0].buttons = left;
        if (press(960) || press(1160) || press(1273)) out[0].buttons = cross;
        if (press(1215) || press(1229) || press(1243)) out[0].buttons = down;
        return;
    }
    if (mode == 7 && m.read32(0x3a83c0) == 3) {
        phase_ = Phase::Menus;
        if (sub == 2 && t >= 24 && t % 24 < 5) out[0].buttons = out[1].buttons = cross;
        if (sub == 4) {
            // Last select VBlank, before the game builds the resource list.
            if (!select(m, line_)) {
                phase_ = Phase::Idle;
                return;
            }
            step_ = 1;
            phase_ = Phase::Loading;
        }
        return;
    }
    if (mode != 4 || m.read32(0x3a83c0) != 3) return;
    if (!step_) {
        // next() can run while the last KO and replay are still on screen.
        if (t % 24 < 4) out[0].buttons = startButton;
        return;
    }
    if (sub != 16) return;
    const auto state = m.read32(roundState);
    if (state == 1 || state == 2) {
        if (t % 16 < 4) out[0].buttons = startButton;
        return;
    }
    if (state == 5) {
        step_ = 2;
        phase_ = Phase::Fight;
        live = true;
    } else if (step_ == 2 && state >= 6) {
        phase_ = Phase::RoundOver;
        for (int i = 0; i < 2; ++i)
            wins_[i] = static_cast<uint8_t>(m.read16(0x3a8b60 + 0x8d0 * i));
        const auto target = m.read32(0x3a8898);
        if (wins_[0] >= target || wins_[1] >= target || m.read32(0x151fac) >= m.read32(0x3a889c)) {
            const auto result = m.read8(0x3a83f0);
            if (result >= 1 && result <= 3) {
                winner_ = result == 3 ? 0 : result;
                phase_ = Phase::MatchOver;
            }
        }
    }
}
} // namespace match
