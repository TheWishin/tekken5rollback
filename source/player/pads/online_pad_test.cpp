// SPDX-License-Identifier: GPL-3.0-or-later
//   clang++ -std=c++20 player/pads/online_pad_test.cpp
#include "online_pad.hpp"

#include <cstdio>

using ps2g::pads::OnlinePad;
using ps2g::pads::State;

int main() {
    int errors = 0;
    const auto check = [&](bool pass, const char *what) {
        if (!pass) ++errors, std::fprintf(stderr, "FAIL: %s\n", what);
    };
    const State idle;
    State cross, square, drift, left;
    cross.buttons = 0x4000, square.buttons = 0x8000, drift.lx = 0x68, left.lx = 0;
    OnlinePad pad;
    check(pad.pick(idle, idle).buttons == 0 && pad.active() == 0, "nobody pressed: the first one");
    check(pad.pick(idle, cross).buttons == 0x4000, "the second controller plays with its first press");
    check(pad.pick(idle, idle).buttons == 0 && pad.active() == 1, "and keeps playing");
    check(pad.pick(drift, idle).lx == 0x80 && pad.active() == 1, "a stick that drifts takes nothing");
    check(pad.pick(left, idle).lx == 0, "a stick that is pushed does");
    check(pad.pick(left, square).buttons == 0x8000, "a new press counts, not one that is held");
    check(pad.pick(left, square).lx == 0x80, "the held stick does not come back");
    check(pad.pick(cross, square).buttons == 0x4000, "a new press beside a button that is held");
    check(pad.pick(cross, square).buttons == 0x4000, "both held: nothing changes");
    pad.pick(idle, idle);
    check(pad.pick(cross, cross).buttons == 0x4000 && pad.active() == 0, "both at once: nothing changes");
    std::printf("%s\n", errors ? "FAILED" : "OK");
    return errors != 0;
}
