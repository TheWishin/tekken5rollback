// SPDX-License-Identifier: GPL-3.0-or-later
#include "iop/hw.hpp"
#include "iop/kernel.hpp"
#include "ps2/state.hpp"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {
using namespace ps2::iop;
using Word = std::uint32_t;
constexpr Word stat = 0x1f801070, mask = stat + 4, ctrl = stat + 8;
constexpr Word dma4 = 0x1f8010c0, dma7 = 0x1f801500, start = 1u << 24;
constexpr Word dicr = 0x1f8010f4, dicr2 = 0x1f801574;
int failures;

void check(bool ok, const char *what) {
    if (!ok) {
        std::fprintf(stderr, "FAIL IOP hardware %s\n", what);
        ++failures;
    }
}

void interrupts() {
    reset();
    hw::raise_interrupt(17);
    hw::raise_interrupt(9);
    check(hw::next_pending_interrupt() == -1, "masked interrupts stay pending");
    write32(mask, (1u << 17) | (1u << 9));
    check(hw::next_pending_interrupt() == 9, "lowest non-DMA line first");
    check(read32(ctrl) == 1 && read32(ctrl) == 0, "read disables I_CTRL");
    check(hw::next_pending_interrupt() == -1, "controller inhibits dispatch");
    write32(stat, ~(1u << 9));
    write32(ctrl, 1);
    check(hw::next_pending_interrupt() == 17, "write zero only acknowledges selected line");
    hw::acknowledge_interrupt(17);
    check(read32(stat) == 0, "all lines drained");
}

void channels() {
    reset();
    for (unsigned ch = 0; ch < 14; ++ch) {
        const Word addr = ch < 7 ? 0x1f801080 + ch * 16 : dma7 + (ch - 7) * 16;
        write32(addr, ch * 0x1000);
        write16(addr + 4, 4);
        write16(addr + 6, 1);
        write32(addr + 12, 0x11110000 + ch);
    }
    for (unsigned ch = 0; ch < 14; ++ch) {
        const Word addr = ch < 7 ? 0x1f801080 + ch * 16 : dma7 + (ch - 7) * 16;
        check(read32(addr) == ch * 0x1000 && read32(addr + 4) == 0x10004 &&
              read32(addr + 12) == 0x11110000 + ch, "DMA bank and halfword lanes");
    }
    hw::set_interrupt_mask(36, true);
    hw::set_interrupt_mask(40, true);
    write32(ctrl, 0);
    write32(dma7 + 8, start | 1);
    write8(dma4 + 8, 1);
    write8(dma4 + 11, 1);
    run(65 * kClockDivider);
    check((read32(dma4 + 8) & read32(dma7 + 8) & start) != 0, "before completion dispatch");
    run(kClockDivider);
    check(((read32(dma4 + 8) | read32(dma7 + 8)) & start) == 0, "both DMAs progress with I_CTRL off");
    check((read32(dicr) & (1u << 28)) && (read32(dicr2) & (1u << 24)), "completion flags in both banks");
    hw::raise_interrupt(0);
    hw::set_interrupt_mask(0, true);
    write32(ctrl, 1);
    check(hw::next_pending_interrupt() == 36, "first DMA bank priority");
    write32(dicr, read32(dicr));
    check(hw::next_pending_interrupt() == 40, "write-one-clear leaves other bank pending");
    hw::acknowledge_interrupt(40);
    check(hw::next_pending_interrupt() == 0 && read32(stat) == 1, "aggregate DMA line releases VBlank");
}

void restart() {
    reset();
    write32(dma4 + 4, 4);
    write32(dma4 + 8, start | 1); // Due at 65.
    run(8 * kClockDivider);
    write32(dma4 + 8, 0);
    write32(dma4 + 4, 128);
    write32(dma4 + 8, start | 1); // Due at 8 + 64 + 128/4 = 104.
    run(96 * kClockDivider);
    check((read32(dma4 + 8) & start) && !(read32(dicr) & (1u << 28)),
          "cancelled completion cannot finish a replacement transfer");
    run(kClockDivider);
    check(!(read32(dma4 + 8) & start) && (read32(dicr) & (1u << 28)),
          "replacement transfer finishes on its own deadline");
}

// Import the real HLE services through an in-memory module with no executable entry.
Word timer_imports() {
    std::vector<std::uint8_t> elf(0x200);
    auto put = [&](Word off, Word value) { std::memcpy(elf.data() + off, &value, 4); };
    put(0, 0x464c457f);
    put(28, 52);
    put(42, (2u << 16) | 32); // Two program headers.
    put(52, 0x70000080);
    put(56, 0x80);
    put(84, 1);
    put(88, 0x100);
    put(100, 0x100);
    put(104, 0x100);
    put(0x100, 0x41e00000);
    std::memcpy(elf.data() + 0x10c, "timrman", 8);
    for (Word i = 4; i <= 11; ++i) {
        put(0x114 + 8 * (i - 4), 0x03e00008);
        put(0x118 + 8 * (i - 4), 0x24000000 | i);
    }
    const int id = link_module(elf, "timers.irx");
    if (id < 0) return 0;
    return kernel::modules().at(id).base + 20;
}

void timers() {
    reset();
    const Word imports = timer_imports();
    check(imports != 0, "timrman imports");
    if (!imports) return;
    auto timer = [=](Word ordinal, Word a, Word b = 0, Word c = 0) {
        Cpu cpu{};
        cpu.r[4] = a;
        cpu.r[5] = b;
        cpu.r[6] = c;
        const Word op = ram32(imports + 8 * (ordinal - 4));
        check(op >> 26 == kHleOpcode, "timer thunk linked");
        if (op >> 26 == kHleOpcode) call_hle(cpu, op & 0x03ffffffu);
        return cpu.r[2];
    };
    const Word id = timer(4, 1, 16, 8);
    check(id != 0, "allocate prescaled timer");
    timer(11, id, 5);
    timer(7, id, 0x50); // Target interrupt, repeat.
    run(31 * kClockDivider);
    check(timer(10, id) == 3 && !(read32(stat) & (1u << 14)), "prescaler before compare");
    ps2::state::Writer saved;
    saved.set_version(11);
    kernel::libs_state(saved);
    timer(9, id, 1);
    check(timer(10, id) == 1, "counter changed in discarded timeline");
    ps2::state::Reader restored(saved.out.data(), saved.out.size());
    restored.set_version(saved.version());
    kernel::libs_state(restored);
    check(timer(10, id) == 3, "counter origin restored");
    run(10 * kClockDivider);
    check((read32(stat) & (1u << 14)) && timer(8, id) == 0x850 && timer(8, id) == 0x50,
          "compare latches IRQ and read-clears reached flag");
    write32(stat, ~(1u << 14));
    timer(7, id, 0);
    run(41 * kClockDivider);
    check(!(read32(stat) & (1u << 14)), "disabled timer rejects pending repeat");
    check(read32(0x1f801100) == 82 && read32(0x1f8014a0) == 82, "raw counters follow IOP clock");
}
}

int main() {
    interrupts();
    channels();
    restart();
    timers();
    return failures != 0;
}
