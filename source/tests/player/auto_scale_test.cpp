// SPDX-License-Identifier: GPL-3.0-or-later
// The size "Auto" takes from the time measured for one picture. No card, window or driver is needed.
#include "measure.hpp"

#include <cstdio>

int main() {
    int bad = 0;
    const auto want = [&](int wanted, double ms, double size, const char *what) {
        const double got = ps2g::auto_scale(wanted, ms);
        if (got == size) return;
        std::printf("%s: %d wanted, %.1f ms: %g, not %g\n", what, wanted, ms, got, size);
        ++bad;
    };
    want(4, 0, 4, "not measured");
    want(4, 7.2, 4, "GeForce RTX 3090, Vulkan");
    want(4, 4.1, 4, "GeForce RTX 3090, Direct3D 11");
    want(4, 64, 1, "graphics of a Ryzen 7000, Direct3D 11");
    want(3, 36, 1, "the same with a 1080p screen");
    want(3, 20, 1.5, "one twice as fast");
    want(3, 9.5, 3, "just fast enough");
    want(3, 12, 2, "one step down");
    want(3, 48, 0.75, "a slower one");
    want(3, 200, 0.5, "a very slow one");
    want(1, 3, 1, "a small window");
    want(1, 6, 0.75, "a small window and a slow card");
    double last = 100;  // a slower card never gets a larger picture
    for (double ms = 0.5; ms < 500; ms *= 1.07) {
        const double size = ps2g::auto_scale(5, ms);
        if (size > last || size < 0.5 || size > 5) std::printf("%.1f ms: %g after %g\n", ms, size, last), ++bad;
        last = size;
    }
    std::printf(bad ? "%d wrong\n" : "auto_scale: all right\n", bad);
    return bad != 0;
}
