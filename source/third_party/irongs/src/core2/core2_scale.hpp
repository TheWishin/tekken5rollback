// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 IronGS Core contributors
//
// G3: the internal scale as an exact rational number, and who owns each output pixel. No graphics API: every backend
// (and its shaders, by the same two formulas: shaders/core2_scale.glsl) uses these rules.
//
// The scale is a whole number of quarters, q: 4 = x1, 5 = x1.25, 6 = x1.5, 7 = x1.75, 8 = x2. An image at that scale has
// one grid, anchored at its native origin: native position P lies at output position P * q / 4, always computed from P,
// never by adding steps, so nothing accumulates.
//
// Native pixel N covers [N, N + 1) and owns the output pixels whose centres lie in it: N * q / 4 <= k + 1/2 <
// (N + 1) * q / 4. Its first one is therefore ceil(N * q / 4 - 1/2) = floor((N * q + 1) / 4), and
//     First(N) .. First(N + 1) - 1     (one or two pixels per axis between x1 and x2)
// tiles the grid with no gap and no overlap. It is also what the rasteriser covers for an edge at N * q / 4, so uploads,
// scissors, clears, copies and drawn rectangles agree on every pixel. With a whole scale s, First(N) = N * s exactly: the
// rule every whole scale already followed.
// Changed on 2026-12-30 for Tekken 5 Rollback and Tekken Tag Rollback: internal resolutions of 0.5 and 0.75 for the 3D picture.
#pragma once

#include <cstdint>

namespace coregs::core2 {

class RasterScale {
public:
    static constexpr std::uint32_t kFractional = 0x00040000u;  // ShaderWord: the low byte holds quarters, not a whole scale

    constexpr RasterScale() = default;
    static constexpr RasterScale Whole(std::uint32_t scale) { return RasterScale(4u * (scale == 0 ? 1u : scale)); }
    static constexpr RasterScale Quarters(std::uint32_t quarters) { return RasterScale(quarters < 2u ? 2u : quarters); }

    constexpr std::uint32_t Q() const { return q_; }
    constexpr bool Below1x() const { return q_ < 4u; }  // a reduced 3D picture, see Renderer::SetScale
    // The larger of this scale and the PS2's own: with a reduced 3D picture the display and most targets stay at 1x.
    constexpr RasterScale AtLeast1x() const { return RasterScale(q_ < 4u ? 4u : q_); }
    constexpr bool Above1x() const { return q_ > 4u; }
    constexpr bool IsWhole() const { return (q_ & 3u) == 0u; }
    constexpr std::uint32_t Ceil() const { return (q_ + 3u) / 4u; }
    constexpr float Value() const { return static_cast<float>(q_) * 0.25f; }  // exact

    // The first output pixel of native pixel n (n may be negative: floor division).
    constexpr std::int32_t First(std::int32_t n) const {
        const std::int64_t v = static_cast<std::int64_t>(n) * q_ + 1;
        return static_cast<std::int32_t>(v >= 0 ? v / 4 : -((3 - v) / 4));
    }
    // Output pixels of the first n native ones: the side of an image n native pixels wide.
    constexpr std::uint32_t Size(std::uint32_t n) const { return static_cast<std::uint32_t>(First(static_cast<std::int32_t>(n))); }
    // The native pixel that owns output pixel k >= 0: the one its centre lies in.
    constexpr std::uint32_t Owner(std::uint32_t k) const { return (4u * k + 2u) / q_; }
    // The largest native side whose image fits in `limit` output pixels.
    constexpr std::uint32_t MaxNative(std::uint32_t limit) const {
        return static_cast<std::uint32_t>(static_cast<std::uint64_t>(limit) * 4u / q_);
    }
    // The scale as the shaders take it: a whole scale as itself (their paths for it are unchanged), else the quarters.
    constexpr std::uint32_t ShaderWord() const { return IsWhole() ? q_ / 4u : (kFractional | q_); }

    friend constexpr bool operator==(RasterScale a, RasterScale b) { return a.q_ == b.q_; }
    friend constexpr bool operator!=(RasterScale a, RasterScale b) { return a.q_ != b.q_; }

private:
    explicit constexpr RasterScale(std::uint32_t quarters) : q_(quarters) {}
    std::uint32_t q_ = 4;
};

}  // namespace coregs::core2
