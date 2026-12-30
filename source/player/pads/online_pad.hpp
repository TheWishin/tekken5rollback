// SPDX-License-Identifier: GPL-3.0-or-later
// Which controller plays online: the one pressed last. Windows can put a pad nobody holds (a virtual Xbox pad, a handheld's
// own buttons, a wheel) before the player's. Offline that is seen and changed at once; online the player's presses would do nothing.
#pragma once
#include "pads.hpp"

namespace ps2g::pads {

class OnlinePad {
public:
    // Both local players of the controls, once per frame. The result plays for this side of the match.
    State pick(const State &first, const State &second) {
        const State *now[2] = {&first, &second};
        bool pressed[2];
        for (int p = 0; p < 2; ++p) {
            const std::uint32_t held = held_of(*now[p], held_[p]);
            pressed[p] = (held & ~held_[p]) != 0;
            held_[p] = held;
        }
        if (pressed[1 - active_] && !pressed[active_]) active_ = 1 - active_;
        return *now[active_];
    }
    int active() const { return active_; }

private:
    // The buttons and, above them, the eight stick directions: down past half way, up again below a quarter.
    static std::uint32_t held_of(const State &s, std::uint32_t before) {
        std::uint32_t held = s.buttons;
        const std::uint8_t axes[] = {s.lx, s.ly, s.rx, s.ry};
        for (int a = 0; a < 4; ++a)
            for (int side = 0; side < 2; ++side) {
                const std::uint32_t bit = 1u << (16 + a * 2 + side);
                const int out = side ? axes[a] - 0x80 : 0x80 - axes[a];
                if (out > (before & bit ? 0x20 : 0x40)) held |= bit;
            }
        return held;
    }
    std::uint32_t held_[2]{};
    int active_ = 0;
};

}
