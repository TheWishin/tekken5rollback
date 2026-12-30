// SPDX-License-Identifier: GPL-3.0-or-later
// 64-bit content hash for the desync check: integer arithmetic only, so it is the same on every processor. 32 bytes
// a step in four lanes. Not cryptographic: two honest games compare their states with it.
#pragma once

#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace net {

inline std::uint64_t hash_bytes(const void *data, std::size_t bytes, std::uint64_t seed = 0) {
    constexpr std::uint64_t kA = 0x9E3779B97F4A7C15ull, kB = 0xD6E8FEB86659FD93ull;
    const auto *p = static_cast<const std::uint8_t *>(data);
    std::uint64_t lane[4] = {seed ^ kA, seed + kB, ~seed, seed * kA + 1};
    std::size_t i = 0;
    for (; i + 32 <= bytes; i += 32)
        for (int k = 0; k < 4; ++k) {
            std::uint64_t v;
            std::memcpy(&v, p + i + k * 8, 8);
            lane[k] = std::rotl(lane[k] ^ (v * kA), 29) * kB;
        }
    std::uint64_t h = lane[0] + std::rotl(lane[1], 13) + std::rotl(lane[2], 27) + std::rotl(lane[3], 41) + bytes * kA;
    for (; i < bytes; ++i) h = std::rotl(h ^ p[i], 9) * kB;
    h ^= h >> 32, h *= kA, h ^= h >> 29;
    return h;
}

}
