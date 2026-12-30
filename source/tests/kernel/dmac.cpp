// SPDX-License-Identifier: GPL-3.0-or-later
// Synthetic EE DMA packets. All register accesses use the EE hardware bus.
#include "dmac.hpp"
#include "hw.hpp"
#include "ps2/memory.hpp"
#include "ps2/state.hpp"

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {
using namespace ps2;
using hw::read32;
using hw::write32;
constexpr std::uint32_t base[] = {
    0x10008000, 0x10009000, 0x1000A000, 0x1000B000, 0x1000B400,
    0x1000C000, 0x1000C400, 0x1000C800, 0x1000D000, 0x1000D400
};
constexpr std::uint32_t ctrl = 0x1000E000, stat = ctrl + 0x10;
constexpr std::uint32_t madr = 0x10, qwc = 0x20, tadr = 0x30, sadr = 0x80;
constexpr std::uint32_t start = 0x100, chain = 4;
int failures = 0;

void check(bool ok, const char *what) {
    if (!ok) {
        std::fprintf(stderr, "DMAC failed: %s\n", what);
        ++failures;
    }
}

void tag(std::uint8_t *at, std::uint32_t id, std::uint32_t count, std::uint32_t address = 0) {
    const std::uint32_t packet[] = {(id << 28) | count, address, 0, 0};
    std::memcpy(at, packet, sizeof packet);
}

void channels() {
    hw::reset();
    write32(ctrl, 1);
    // SIF 5..7 acknowledge immediately in this high-level model.
    for (unsigned ch = 0; ch < 10; ++ch) {
        const auto bit = 1u << ch;
        write32(base[ch] + qwc, 0x10000);
        check(read32(base[ch] + qwc) == 0, "QWC uses low 16 bits");
        write32(base[ch], start | (ch == 1 ? 1u : 0u));
        check(!(read32(base[ch]) & start), "empty normal transfer clears STR");
        check(read32(stat) == bit && !hw::dmac_pending(), "completion latches while masked");
        write32(stat, bit << 16);
        check(hw::dmac_pending() == bit, "unmask exposes the pending channel");
        write32(stat, bit);
        check(!hw::dmac_pending() && read32(stat) == bit << 16, "write-one clears only status");
        write32(stat, bit << 16);
    }
}

void scratchpad() {
    for (unsigned i = 0; i < 48; ++i) g_ram[0x800 + i] = static_cast<std::uint8_t>(i + 1);
    write32(base[9] + madr, 0x800);
    write32(base[9] + qwc, 3);
    write32(base[9] + sadr, 0x3FF0);
    write32(base[9], start | 1);
    check(read32(base[9] + sadr) == 32 && read32(base[9] + madr) == 0x830, "toSPR wrap");
    std::memset(g_ram + 0x900, 0, 80);
    write32(ctrl + 0x30, (1u << 16) | 1); // One qword written, one skipped.
    write32(base[8] + madr, 0x900);
    write32(base[8] + qwc, 3);
    write32(base[8] + sadr, 0x3FF0);
    write32(base[8], start | 8);
    for (unsigned i = 0; i < 80; ++i) {
        const unsigned expected = (i & 16) ? 0 : (i / 32) * 16 + (i % 16) + 1;
        check(g_ram[0x900 + i] == expected, "fromSPR interleave payload or gap");
    }

    // CALL with inline data, REF, RET, then the original END.
    tag(g_ram + 0x1000, 5, 1, 0x1100);
    tag(g_ram + 0x1020, 7, 1);
    tag(g_ram + 0x1100, 3, 1, 0x810);
    tag(g_ram + 0x1110, 6, 0);
    std::memcpy(g_ram + 0x1010, g_ram + 0x800, 16);
    std::memcpy(g_ram + 0x1030, g_ram + 0x820, 16);
    write32(base[9] + tadr, 0x1000);
    write32(base[9] + sadr, 0x100);
    write32(base[9], start | chain | 1);
    check(!std::memcmp(g_spr + 0x100, g_ram + 0x800, 48), "source chain order");
    check(!(read32(base[9]) & 0x130) && read32(base[9] + 0x40) == 0x1020, "return pops ASR0");

    tag(g_spr + 0x200, 8 | 1, 1, 0x1200); // IRQ bit, nonterminal ID.
    tag(g_spr + 0x220, 7, 1, 0x1210);
    std::memset(g_spr + 0x210, 0xCA, 16);
    std::memset(g_spr + 0x230, 0xFE, 16);
    std::memset(g_ram + 0x1200, 0, 32);
    write32(base[8] + sadr, 0x200);
    write32(base[8], start | chain | 0x80);
    check(g_ram[0x1200] == 0xCA && !g_ram[0x1210] && read32(base[8] + sadr) == 0x220,
          "TIE stops the destination chain after the interrupting tag");
}

void ipu_output() {
    std::uint8_t packet[16] = {9, 8, 7};
    write32(base[3] + madr, 0x1800);
    write32(base[3] + qwc, 1);
    write32(base[3], start);
    check(dmac::ipu_push(packet) && !dmac::ipu_push(packet), "IPU accepts exactly one output");
    check(!std::memcmp(g_ram + 0x1800, packet, 16) && read32(base[3] + madr) == 0x1810,
          "IPU writes RAM and advances MADR");
}

void mfifo() {
    hw::reset();
    constexpr unsigned ring = 0x2000;
    write32(ctrl, 1 | (3u << 2)); // GIF drains fromSPR.
    write32(ctrl + 0x40, 0x30);
    write32(ctrl + 0x50, ring);
    write32(base[8] + madr, ring);
    write32(base[2] + tadr, ring);
    write32(base[2], start | chain | 1);
    check(read32(base[2]) & start, "empty ring holds the drain");
    // A producer can program MADR before setting STR. At this boundary the
    // wait latch cannot be recovered by comparing the two addresses.
    tag(g_ram + ring, 7, 0);
    write32(base[8] + madr, ring + 16);
    write32(base[8] + qwc, 1);
    state::Writer save;
    save.set_version(11);
    dmac::state(save);
    for (int replay = 0; replay < 2; ++replay) {
        if (replay) {
            write32(stat, 0x3ff);
            state::Reader load(save.out.data(), save.out.size());
            load.set_version(11);
            dmac::state(load);
        }
        write32(base[8], start);
        check(!(read32(base[2]) & start) && read32(stat) == ((1u << 8) | (1u << 2)),
              replay ? "restored producer wakes GIF" : "uninterrupted producer wakes GIF");
    }
}
} // namespace

int main() {
    channels();
    scratchpad();
    ipu_output();
    mfifo();
    return failures ? 1 : 0;
}
