// SPDX-License-Identifier: GPL-3.0-or-later
#include "tracked.hpp"

#include "iop/iop.hpp"
#include "ps2/memory.hpp"

#include <cstdio>
#include <cstdlib>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace ps2::tracked {

namespace {

constexpr std::size_t kSpu2Bytes = 2u << 20;
#if defined(PS2_RAM_FIXED) || defined(PS2_RAM_POINTER)
constexpr std::size_t kEeBytes = kRamSize + kSlack;
#else
constexpr std::size_t kEeBytes = 0;
#endif
constexpr std::size_t kIopAt = kEeBytes, kSpu2At = kIopAt + iop::kRamSize + kSlack, kBytes = kSpu2At + kSpu2Bytes + kSlack;

struct Memory {
    Block blocks[2];
    std::size_t count = 0;
    std::uint8_t *base = nullptr;
    std::vector<void *> addresses;

    Memory() {
        void *want = nullptr;
#if defined(PS2_RAM_FIXED)
        want = reinterpret_cast<void *>(kRamHostAddress);
#endif
        bool watched = false;
#ifdef _WIN32
        // PS2_RAM_WATCH=0: the same memory without the write watch (every snapshot then copies everything).
        const char *off = std::getenv("PS2_RAM_WATCH");
        watched = !(off && off[0] == '0');
        base = static_cast<std::uint8_t *>(VirtualAlloc(want, kBytes, MEM_RESERVE | MEM_COMMIT | (watched ? MEM_WRITE_WATCH : 0), PAGE_READWRITE));
#else
        base = static_cast<std::uint8_t *>(std::calloc(kBytes / kPage, kPage));
#endif
        if (!base || (want && base != want)) {
            // The translated code has the address built in: there is no second place.
            std::fprintf(stderr, "[mem] cannot place the guest memory (%zu MB at %p)\n", kBytes >> 20, want);
            std::abort();
        }
#if !defined(PS2_RAM_FIXED) && !defined(PS2_RAM_POINTER)
        blocks[count++] = Block{g_ram, kRamSize / kPage, false};
#endif
        blocks[count++] = Block{base, kBytes / kPage, watched};
        addresses.resize(kBytes / kPage);
    }
};

Memory &memory() {
    static Memory m;
    return m;
}

}

std::uint8_t *ee_ram() { return kEeBytes ? memory().base : nullptr; }
std::uint8_t *iop_ram() { return memory().base + kIopAt; }
std::uint16_t *spu2_ram() { return reinterpret_cast<std::uint16_t *>(memory().base + kSpu2At); }

std::size_t block_count() { return memory().count; }
const Block &block(std::size_t n) { return memory().blocks[n]; }

std::size_t written(std::size_t n, std::uint32_t *pages) {
    Memory &m = memory();
    const Block &b = m.blocks[n];
#ifdef _WIN32
    if (b.watched) {
        std::size_t total = 0;
        for (;;) {
            ULONG_PTR count = m.addresses.size();
            DWORD granularity = 0;
            if (GetWriteWatch(WRITE_WATCH_FLAG_RESET, b.base, b.pages * kPage, m.addresses.data(), &count, &granularity) != 0) {
                std::fprintf(stderr, "[mem] GetWriteWatch failed (%lu)\n", GetLastError());
                std::abort();
            }
            for (ULONG_PTR i = 0; i < count; ++i) pages[total++] = static_cast<std::uint32_t>((static_cast<std::uint8_t *>(m.addresses[i]) - b.base) / kPage);
            if (count < m.addresses.size()) return total;
        }
    }
#endif
    for (std::size_t i = 0; i < b.pages; ++i) pages[i] = static_cast<std::uint32_t>(i);
    return b.pages;
}

void forget(std::size_t n) {
#ifdef _WIN32
    const Block &b = memory().blocks[n];
    if (b.watched) ResetWriteWatch(b.base, b.pages * kPage);
#else
    (void)n;
#endif
}

}

namespace ps2 {
#if defined(PS2_RAM_POINTER)
std::uint8_t *g_ram = tracked::ee_ram();
#elif defined(PS2_RAM_FIXED)
namespace {
// Main memory exists before anything else of the runtime runs.
[[maybe_unused]] const std::uint8_t *const g_placed = tracked::ee_ram();
}
#endif
}
