// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 IronGS Core contributors
//
// G3: RasterScale. The grid of every scale is tiled exactly (no gap, no overlap, no drift), a whole scale is the old
// N * s rule, and the ownership matches what the rasteriser covers. Each check is also run against wrong rules, which it
// must reject (a check that accepts them proves nothing).
#include "core2_scale.hpp"

#include <cmath>
#include <cstdio>
#include <functional>

using coregs::core2::RasterScale;

namespace {

struct Rule {
    std::function<std::int64_t(std::int64_t)> first;
    std::function<std::int64_t(std::int64_t)> owner;
};

constexpr std::int64_t kSide = 4096;

// Every output pixel belongs to exactly one native pixel, the one that says so, and none is empty.
bool tiles(const Rule &r) {
    if (r.first(0) != 0) return false;
    for (std::int64_t n = 0; n < kSide; ++n) {
        if (r.first(n + 1) <= r.first(n)) return false;
        for (std::int64_t k = r.first(n); k < r.first(n + 1); ++k) {
            if (r.owner(k) != n) return false;
        }
    }
    return true;
}

// No drift: the grid never leaves the exact position by more than half an output pixel, and repeats every 4 native ones.
bool anchored(const Rule &r, std::uint32_t q) {
    for (std::int64_t n = 0; n < kSide; ++n) {
        if (std::abs(static_cast<double>(r.first(n)) - static_cast<double>(n) * q / 4.0) > 0.5) return false;
        if (r.first(n + 4) != r.first(n) + q) return false;
    }
    return true;
}

// The vertex stage's edge: scale * N - 1/320; the rasteriser covers a pixel when its centre is on or right of it.
bool as_rasterised(const Rule &r, std::uint32_t q) {
    for (std::int64_t n = 0; n < kSide; ++n) {
        const double edge = static_cast<double>(n) * q / 4.0 - 1.0 / 320.0;
        if (static_cast<std::int64_t>(std::ceil(edge - 0.5)) != r.first(n)) return false;
    }
    return true;
}

// The word a readback takes for native pixel N (its centre) is a word N owns: upload then readback is the identity.
bool round_trip(const Rule &r, std::uint32_t q) {
    for (std::int64_t n = 0; n < kSide; ++n) {
        const float scale = static_cast<float>(q) * 0.25f;
        if (r.owner(static_cast<std::int64_t>(std::floor((static_cast<float>(n) + 0.5f) * scale))) != n) return false;
    }
    return true;
}

bool all(const Rule &r, std::uint32_t q) { return tiles(r) && anchored(r, q) && as_rasterised(r, q) && round_trip(r, q); }

int failures = 0;
void expect(bool ok, const char *what, std::uint32_t q) {
    if (ok) return;
    std::printf("core2_scale: q=%u: %s\n", q, what);
    ++failures;
}

}  // namespace

int main() {
    for (std::uint32_t q = 4; q <= 48; ++q) {
        const RasterScale s = RasterScale::Quarters(q);
        const Rule right{[s](std::int64_t n) { return s.First(static_cast<std::int32_t>(n)); },
                         [s](std::int64_t k) { return s.Owner(static_cast<std::uint32_t>(k)); }};
        expect(all(right, q), "the rule breaks a property", q);
        for (std::int32_t n = -64; n <= 2048; ++n) {
            if (q % 4u == 0) expect(s.First(n) == n * static_cast<std::int32_t>(q / 4u), "a whole scale is not N * s", q);
            expect(s.First(n + 4) == s.First(n) + static_cast<std::int32_t>(q), "negative positions break the grid", q);
        }
        for (std::uint32_t limit : {4096u, 8192u, 16384u, 32768u}) {
            expect(s.Size(s.MaxNative(limit)) <= limit, "MaxNative does not fit", q);
        }
        expect(s.ShaderWord() == (q % 4u == 0 ? q / 4u : (RasterScale::kFractional | q)), "shader word", q);
        if (q % 4u == 0) continue;
        // Controls: wrong rules a fractional scale could be given. Each must be rejected.
        const Rule truncated{[q](std::int64_t n) { return n * q / 4; }, right.owner};
        const Rule ceiled{[q](std::int64_t n) { return (n * q + 3) / 4; }, right.owner};
        const Rule stepped{[q](std::int64_t n) { return n * ((q + 2) / 4); }, [q](std::int64_t k) { return k / ((q + 2) / 4); }};
        const Rule shifted{[&right](std::int64_t n) { return n == 0 ? 0 : right.first(n) + (n % 4 == 1 ? 1 : 0); }, right.owner};
        // At half scales every boundary lies on a whole or a half pixel, where truncation is the rule itself.
        expect(all(truncated, q) == (q % 2u == 0), "control: truncated positions", q);
        expect(!all(ceiled, q), "control accepted: rounded-up positions", q);
        expect(!all(stepped, q), "control accepted: accumulated whole steps", q);
        expect(!all(shifted, q), "control accepted: one boundary in four off by one", q);
    }
    expect(RasterScale::Quarters(5).Size(640) == 800 && RasterScale::Quarters(6).Size(448) == 672 && RasterScale::Quarters(7).Size(448) == 784,
           "display sizes", 0);
    std::printf("core2_scale: %d failures\n", failures);
    return failures == 0 ? 0 : 1;
}
