// SPDX-License-Identifier: GPL-3.0-or-later
// Run from an empty scratch directory. Builds with pads.cpp, fake.cpp, dinput8, dxguid, setupapi, hid and user32.
#include "fake.hpp"
#include "pads.hpp"
#include "order.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <thread>

using namespace ps2g;
using namespace std::chrono_literals;

namespace {
int errors = 0;
void check(bool pass, const char *message) {
    if (!pass) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        ++errors;
    }
}

void start(const char *script, const char *controls = "") {
    std::ofstream("pads_test.ini") << controls;
    std::ofstream("pads_test.txt") << script;
    _putenv_s("PS2G_PAD_FAKE", "pads_test.txt");
    pads::start({"pads_test.ini"});
}

void wait_for_marker(char key) {
    const auto end = std::chrono::steady_clock::now() + 2s;
    while (!fake::key_down(key) && std::chrono::steady_clock::now() < end)
        std::this_thread::sleep_for(1ms);
    check(fake::key_down(key), "timed script finished before deadline");
}
} // namespace

int main() {
    start(R"(t0 pad0 connect
t0 pad4 connect
f0 pad0 press A+DRIGHT 2
f1 pad4 press X+LT 1
)");
    check(pads::read(0, 0).buttons == 0x4020, "XInput initial connection + chord on frame 0");
    check(pads::read(1, 0).connected && !pads::read(1, 0).buttons, "HID initially neutral");
    check(pads::read(0, 1).buttons == 0x4020, "player 1 held");
    check(pads::read(1, 1).buttons == 0x8100, "player 2 simultaneous independent chord");
    check(!pads::read(0, 2).buttons && !pads::read(1, 2).buttons, "both released");
    pads::stop();

    start(R"(t0 pad0 connect
t0 pad4 connect
t4 pad0 tap A 1000
t6 pad4 tap RT 1000
t8 key tap Z 1000
t12 key down P
)");
    pads::read(0, 0);
    pads::read(1, 0);
    wait_for_marker('P');
    check(pads::read(0, 1).buttons == 0xc000, "1 ms pad and keyboard taps latched");
    check(pads::read(1, 1).buttons == 0x0200, "1 ms trigger tap latched");
    check(pads::take_taps() == 3 && pads::take_taps() == 0, "three independent taps counted once");
    check(!pads::read(0, 2).buttons && !pads::read(1, 2).buttons, "taps last exactly one read");
    pads::stop();

    start(R"(t0 pad0 connect
t0 pad4 connect
t0 pad4 down Y
t10 pad0 disconnect
t15 pad8 connect
t16 pad8 down B
t17 pad8 axis LX -32768
t20 key down P
)");
    pads::read(0, 0);
    check(pads::read(1, 0).buttons == 0x1000, "HID player 2");
    wait_for_marker('P');
    auto a = pads::read(0, 1);
    check(a.connected && a.buttons == 0x2080 && a.lx == 0, "replacement DirectInput pad becomes player 1");
    check(pads::read(1, 1).buttons == 0x1000, "player 2 stays player 2 after replacement");
    pads::stop();

    start(R"(t0 pad0 connect
t0 pad4 connect
t0 pad4 down B
t0 pad0 down A
t0 key down H
)", R"([port1]
device = hid:0
CIRCLE = none
SQUARE = B
[port2]
device = pad+keyboard
[keys2]
TRIANGLE = H
)");
    check(pads::read(0, 0).buttons == 0x8000, "pinned HID remap");
    check(pads::read(1, 0).buttons == 0x5000, "auto skips pinned + second keyboard");
    pads::stop();

    order::Order<12> order;
    order.observeAdopt(0x11);
    order.observeAdopt(0x10);
    check(order.at(1) == 4, "disconnect preserves second player");
    order.observeAdopt(0x11);
    check(order.at(0) == 0 && order.at(1) == 4, "reconnect restores first player");

    std::printf("pad tests: %d failures\n", errors);
    return errors ? 1 : 0;
}
