// SPDX-License-Identifier: GPL-3.0-or-later
// How large a picture can this graphics card draw 60 times a second? "Auto" asks before the game starts: old cards and
// the graphics of a processor often cannot fill the screen's own size, and a fight that stutters is worse than a softer one.
#pragma once

#include <string>

namespace ps2g {

// Draws a made-up picture that costs about as much for each of its pixels as a fight, again and again for a fraction of a
// second: milliseconds for one picture at `wanted` times the original size, 0 when it could not be measured, and the interface
// that drew it ("vulkan", "d3d12", "d3d11").
struct Measured {
    double ms = 0;
    std::string api;
};
Measured measure_card(int wanted);

// The largest size up to `wanted` that this card draws in time, when `ms` is what measure_card() found for `wanted`:
// a whole number, or 1.5, 0.75 and 0.5.
// A part of a fight's picture costs the same at every size: shadows, palettes, textures, copies into the memory of the
// game. Found with the two graphics units of a Ryzen 7000 and Direct3D 11, where a picture of measure_card() takes 4.0 ms
// for each 640x448 pixels: a fight took 11 ms at 1x, 16 at 1.5x and 43 at 3x. The rest of the 16.7 ms is for heavier stages,
// for showing the picture and for other programs; the original size may use more of it, below it little is won.
inline double auto_scale(int wanted, double ms) {
    constexpr double kFixed = 1.75, kBudget = 11.5, kOriginalBudget = 14.5;
    if (ms <= 0) return wanted;
    const double each = ms / (double(wanted) * wanted);
    const auto fight = [&](double size) { return each * (size * size + kFixed); };
    for (int size = wanted; size >= 2; --size)
        if (fight(size) <= kBudget) return size;
    if (wanted > 1 && fight(1.5) <= kBudget) return 1.5;
    for (const double size : {1.0, 0.75})
        if (fight(size) <= kOriginalBudget) return size;
    return 0.5;
}
std::string size_text(double size);  // as COREGS_HW_SCALE takes it

// Which interface "auto" takes first: "" = the renderer's own order. AMD's Vulkan driver for Windows cannot compile the
// shaders made for one kind of drawing, only the big one for all of them; Direct3D 11 has them on the same card.
std::string automatic_api();
bool has_direct3d11(bool ordered = false);  // and not only by way of Vulkan, as under Wine; `ordered`: with ordered pixels

}
