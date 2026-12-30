// SPDX-License-Identifier: GPL-3.0-or-later
// SLUS-21059 v1.00. See games/t5/facts.md for the selection and VS traces.
#include "match.hpp"

namespace match {
namespace {
constexpr uint32_t scene = 0x3a885c, subscene = 0x3a8868, roundState = 0x15512c;
constexpr uint16_t startButton = 1 << 3, down = 1 << 6, left = 1 << 7, cross = 1 << 14;

// Profile index to first USA model. Kuma and Panda share one slot.
constexpr uint8_t models[] = {
    25, 36, 34, 0, 2, 12, 51, 16, 14, 5, 9, 7, 43, 32, 28, 21,
    23, 41, 38, 30, 31, 47, 59, 73, 70, 49, 66, 63, 54, 56, 45, 68,
};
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
        line.costume[0] > 1 || line.costume[2] > 1) return false;
    for (int side = 0; side < 2; ++side) {
        const auto id = line.fighter[2 * side];
        const uint32_t model = models[id] + (id == 19 || id == 20 ? 0 : line.costume[2 * side]);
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
} // namespace

void Driver::frame(uint32_t frame, Memory &m, PadState out[2], bool &live) {
    out[0] = out[1] = {};
    live = false;
    if (phase_ == Phase::Idle) return;
    if (phase_ == Phase::MatchOver) {
        phase_ = Phase::Idle;
        return;
    }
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
