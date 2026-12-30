// SPDX-License-Identifier: GPL-3.0-or-later
// The three guest memories that are too big to copy every frame (main memory, IOP memory, SPU2 memory) in pages the
// system watches for writes, so a snapshot copies only what changed (rollback.cpp).
#pragma once

#include <cstddef>
#include <cstdint>

namespace ps2::tracked {

inline constexpr std::size_t kPage = 4096;
inline constexpr std::size_t kSlack = 65536;  // after each memory: reads a few bytes past its end stay inside the block

struct Block {
    std::uint8_t *base = nullptr;
    std::size_t pages = 0;
    bool watched = false;  // false: every page counts as written, every time
};

// The memories. Allocated on first use; they never move.
std::uint8_t *ee_ram();  // nullptr when main memory is the static array (PS2_RAM=array)
std::uint8_t *iop_ram();
std::uint16_t *spu2_ram();

// One or two blocks that together hold the three memories.
std::size_t block_count();
const Block &block(std::size_t n);
// The pages of a block written since the last call, as page numbers; returns how many (`pages` has room for all of them).
std::size_t written(std::size_t n, std::uint32_t *pages);
// Forgets the writes so far: they were our own (a restore).
void forget(std::size_t n);

}
