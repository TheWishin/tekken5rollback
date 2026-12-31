// SPDX-License-Identifier: GPL-3.0-or-later
// A real 16:9 picture. The drawing stream is changed on its way to the renderer and nowhere else: no guest
// instruction, memory word or cycle, so a 16:9 and a 4:3 player play the same match.
// Everything drawn into the picture is squeezed to 3/4 around its centre and the picture is shown at 16:9. What the
// game shows at 4:3 keeps its shape in the middle, and the sides fill with what it draws beyond the 4:3 edges, which
// the edge of the picture used to cut away. A frame without a stage at its sides gets black ones.
#pragma once

#include <cstdint>

namespace ps2::gs::wide {

// A host that never calls it pays nothing. Any thread; takes effect at the next vertical blank of the renderer's side.
void want(bool on);
bool wanted();

// The render thread only, like all below: whether the picture drawn now is a wide one.
bool on();
// One transfer on its way to the renderer. The answer is `data` or a changed copy that holds until the next call.
const std::uint8_t *filter(int path, const std::uint8_t *data, std::uint32_t qwc);
void reset_paths();
// The end of a drawn frame. Returns how many quadwords of `packet` have to be drawn (PATH3) before it is shown.
std::uint32_t vblank(const std::uint8_t *&packet);

}
