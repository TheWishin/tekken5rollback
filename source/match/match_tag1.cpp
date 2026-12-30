// SPDX-License-Identifier: GPL-3.0-or-later
#include "match.hpp"

namespace match {
namespace {
constexpr uint32_t setup = 0x43B7F8, stage = 0x5F5CB6;
constexpr uint32_t grid = 0x440A68, cells = 0x520460, selector = 0x440D08;
constexpr uint32_t roundState = 0x5F5E88, fighters = 0x879640, stride = 0xB8A0;
constexpr uint16_t startButton = 1 << 3, down = 1 << 6, cross = 1 << 14;

int timeIndex(uint16_t seconds) {
    constexpr uint16_t times[] = {30, 40, 60, 80, 99, 0};
    for (int i = 0; i < 6; ++i)
        if (seconds == times[i]) return i;
    return -1;
}

bool valid(const FightLine &line) {
    if (timeIndex(line.seconds) < 0 || !line.rounds || line.rounds > 5 || line.stage > 19) return false;
    for (int i = 0; i < 4; ++i) {
        const auto id = line.fighter[i], costume = line.costume[i];
        if (id > 33 || id == line.fighter[i ^ 1]) return false;
        // Tiger and Angel occupy alternate outfit slots for Eddy and Devil.
        if (costume > 1 && !(costume == 4 && (id == 8 || id == 29))) return false;
    }
    return true;
}
} // namespace

void Driver::frame(uint32_t frame, Memory &m, PadState out[2], bool &live) {
    out[0] = out[1] = {};
    live = false;
    if (phase_ == Phase::Idle) return;
    if (phase_ == Phase::MatchOver || (mode_ == ~0u && !valid(line_))) {
        phase_ = Phase::Idle;
        return;
    }
    const auto mode = m.read16(0x5F5C20), sub = m.read16(0x5F5C22);
    if (mode != mode_) {
        mode_ = mode;
        entered_ = frame;
    }
    const auto t = frame - entered_;
    if (mode == 2 && sub == 2 && t % 24 < 5) out[0].buttons = startButton;
    if (mode == 3 && sub == 1) {
        phase_ = Phase::Menus;
        if (t >= 10 && t < 15) out[0].buttons = down;
        if (t >= 26 && t < 31) out[0].buttons = startButton;
    }
    if (mode == 5) {
        phase_ = Phase::Menus;
        if (sub == 4) {
            for (int pad = 0; pad < 2; ++pad) {
                const auto at = selector + pad * 0x1C;
                const auto picks = 0x440C28 + 0x60 * pad;
                const unsigned count = m.read32(picks) == ~0u ? 0 : m.read32(picks + 12) == ~0u ? 1 : 2;
                uint16_t confirm = cross;
                if (m.read32(at) == 1 && count < 2) {
                    // Selection queues models immediately. Let the native pick load them.
                    const auto i = 2 * pad + count;
                    const auto id = line_.fighter[i];
                    for (unsigned cell = 0; cell < 36; ++cell) {
                        if (m.read8(cells + cell) != id) continue;
                        m.write16(grid + cell * 12 + 6, id);
                        m.write32(at + 4, cell);
                        m.write32(at + 16, id);
                        break;
                    }
                    const auto costume = line_.costume[i];
                    confirm = costume == 4 ? startButton : costume ? cross : 1 << 15;
                }
                if (t >= 20 && (t + pad * 7) % 20 < 3) out[pad].buttons = confirm;
            }
        }
        if (sub == 5) step_ = 1;
    }
    if (mode != 4 || m.read8(setup) != 1) return;
    if (!step_) {
        // next() can arrive while the previous winner is still on screen.
        if (sub >= 8 && t % 20 < 4) out[0].buttons = startButton;
        return;
    }
    if (step_ == 1) {
        phase_ = Phase::Loading;
        if (sub >= 2 && sub < 8) {
            m.write16(stage, line_.stage);
            m.write8(setup + 0x1E, line_.rounds - 1);
            m.write8(setup + 0x0B, static_cast<uint8_t>(timeIndex(line_.seconds)));
            step_ = 2;
        }
    }
    // The stage introduction consumes START. Release it before the first round.
    if (sub == 7 && t % 20 < 4) out[0].buttons = startButton;
    if (sub != 8) return;
    const auto round = m.read32(roundState);
    if (round == 1) {
        phase_ = Phase::Fight;
        live = true;
        step_ = 3;
    } else if (step_ == 3 && round >= 2) {
        phase_ = Phase::RoundOver;
        for (int side = 0; side < 2; ++side)
            wins_[side] = static_cast<uint8_t>(m.read16(fighters + stride * side + 0x5A));
        const auto result = m.read8(setup + 0x1F);
        if (result) {
            winner_ = result <= 2 ? result : 0;
            phase_ = Phase::MatchOver;
        }
    }
}

} // namespace match
