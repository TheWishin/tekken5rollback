// SPDX-License-Identifier: GPL-3.0-or-later
// What VU1 and the renderer need to go back to an earlier frame.
//
// With rollback the newest frame is drawn and shown on guessed pads. After a wrong guess the emulation thread goes back to
// frame k and runs the frames up to the present again; the output threads get the same order through the queue:
//     kBack(k)  kFrame(k, skip) ... kFrame(present - 1, redraw) ... kFrame(present, live) ...
// VU1 is small: its thread copies it at every frame (vu_* below). GS memory is not copied. The games draw every picture from
// nothing, starting with the copy of the last frame's drawing to the shown buffer, so one redrawn frame brings all targets up
// to date. What outlives a frame is what the program uploaded (textures, palettes) and the registers. The render thread keeps
// every upload that is still visible anywhere in GS memory; going back means sending the ones that hold what the wrong frames
// overwrote once more, in their order, and the registers, all as ordinary GIF packets.
#pragma once

#include <cstdint>

namespace ps2::gs::redo {

enum Mode : std::uint32_t {
    kLive,    // drawn and shown
    kRedraw,  // drawn, not shown: the last frame before the present
    kSkip,    // only what lasts: uploads, registers, microprograms
    kIdle,    // no frame can be asked back any more (the fight is over)
};

// Before the machine starts: from then on uploads are kept.
void enable();
bool on();

// Render thread.
void gif(int path, const std::uint8_t *data, std::uint32_t qwc);
void gif_reset();
void gs_reset();
void privileged(std::uint32_t address, std::uint64_t value);
void frame(std::uint64_t frame, Mode mode);
void back(std::uint64_t frame);
bool shown();  // the VBlank of a live frame

// VU thread.
void vu_frame(std::uint64_t frame, Mode mode);
void vu_back(std::uint64_t frame);
bool vu_skipping();

struct Stats {
    std::uint64_t backs = 0, missing = 0, unclean = 0;             // corrections; snapshots not there; boundaries inside a GIF packet
    std::uint64_t resent = 0, resent_bytes = 0;                    // uploads sent again
    std::uint64_t frames = 0, kept = 0, kept_bytes = 0;            // uploads kept now
    double track_us = 0, clean_us = 0, sync_us = 0, sync_max_us = 0;  // render thread: following the stream; going back
    double vu_save_us = 0, vu_load_us = 0;
    std::uint64_t vu_saves = 0, vu_loads = 0, vu_missing = 0;
};
const Stats &stats();
void report();

}
