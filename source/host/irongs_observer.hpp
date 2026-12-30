// Modified by the Rollback project on 2026-12-30. Based on Tekken 5 Native Recomp v0.2.0 (Apache-2.0).
// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 Tekken 4 Native Recomp contributors
// Copyright (c) 2026 Tekken 5 Native Recomp contributors
// Adapted from Tekken 4 Native Recomp native/irongs_observer.{hpp,cpp}: reduced to what an offscreen run needs.
// IronGS as the GS backend of the runtime, through its public API only. Knows nothing of a window system.
#pragma once

#include "coregs/coregs.h"
#include "ps2/gs_observer.hpp"

#include <cstdint>
#include <functional>
#include <string>

namespace t5 {

// The renderer's own switches this game needs, set in the environment unless they are there already. Before init().
void set_renderer_switches();

// <program> --compile-shaders: IronGS's shader helper (COREGS_HW_SHADER_HELPER). The game starts it to compile the renderer's own
// shader variants where a crash of the graphics driver ends nothing but this process. Exit code.
int compile_shaders();

struct IronGsTotals {
    std::uint64_t gif_calls = 0, gif_bytes = 0, privileged = 0, vblanks = 0, downloads = 0, crt_unknown = 0, dumps = 0;
    double host_us = 0;  // wall time inside IronGS on the calling thread
};

class IronGsObserver final : public ps2::gs::Observer {
public:
    explicit IronGsObserver(coregs::Renderer &renderer) : r_(renderer) {}
    void gif(int path, const std::uint8_t *data, std::size_t bytes) override;
    void privileged(std::uint32_t address, std::uint64_t value) override;
    void set_crt(std::uint32_t interlace, std::uint32_t mode, std::uint32_t field) override;
    void vblank(bool odd_field) override;
    void reset_paths() override { r_.reset_gif_paths(); }
    bool read_image(std::uint8_t *data, std::uint32_t qwords) override;
    void save(std::vector<std::uint8_t> &out) override;
    void load(const std::vector<std::uint8_t> &data) override;
    // Every `every` frames, the composed picture to dir/frame_NNNNN.ppm (same names as the software GS).
    void set_dumps(const std::string &dir, std::uint32_t every) { dir_ = dir, every_ = every; }
    // Picture comparison (ours, GPL-3.0-or-later): `chosen` replaces `every`; with a `vram` folder the 4 MiB of GS memory
    // and the display registers of those frames are written too, after the picture (devtools/gsdiff.py reads them).
    void set_shots(std::function<bool(std::uint64_t)> chosen, const std::string &vram) { chosen_ = std::move(chosen), vram_ = vram; }
    // After each VBlank's drawing, on the thread that draws: the host's chance to show the picture.
    void set_after_vblank(std::function<void(std::uint64_t frame, coregs::PresentPhase phase)> f) { after_ = std::move(f); }
    // Which field the picture composed at a VBlank belongs to. Tekken 5 copies its picture into the shown buffer after the
    // VBlank, so it is the field that just ended (default). Tag has swapped its buffers by then: the field that starts.
    // With the wrong one every edge has comb lines and the picture shakes by a line.
    void set_new_field(bool starts) { new_field_ = starts; }
    const IronGsTotals &totals() const { return t_; }

private:
    void dump(std::uint64_t frame, coregs::PresentPhase phase);
    void dump_vram(std::uint64_t frame);
    void hash(std::uint64_t frame, coregs::PresentPhase phase);
    coregs::Renderer &r_;
    std::uint64_t smode2_ = 0;
    bool new_field_ = false;
    std::string dir_;
    std::uint32_t every_ = 0;
    std::function<bool(std::uint64_t)> chosen_;
    std::string vram_;
    std::function<void(std::uint64_t, coregs::PresentPhase)> after_;
    IronGsTotals t_;
};

}
