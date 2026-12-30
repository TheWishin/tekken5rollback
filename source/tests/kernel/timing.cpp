// SPDX-License-Identifier: GPL-3.0-or-later
// Synthetic EE time. No translated instructions, wall-clock waits or display.
#include "hw.hpp"
#include "iop/hw.hpp"
#include "kernel.hpp"
#include "ps2/generated.hpp"
#include "ps2/system.hpp"

#include <cstdint>
#include <cstdio>
#include <vector>

namespace {
using namespace ps2;
constexpr unsigned stat = 0x1000F000, mask = 0x1000F010;
constexpr unsigned start = 1u << 2, end = 1u << 3;
constexpr unsigned istat = 0x1F801070;
constexpr unsigned line = 4915200u * 2 / 525;
int failures = 0;

void check(bool ok, const char *message) {
    if (!ok) {
        std::fprintf(stderr, "FAIL at cycle %llu: %s\n", static_cast<unsigned long long>(now()), message);
        ++failures;
    }
}

void advance(unsigned cycles) {
    set_budget(g_cpu, cycles);
    g_cpu.budget = 0;
    preempt(g_cpu);
}

void interrupts() {
    hw::intc_raise(2);
    hw::intc_raise(3);
    check(!hw::intc_pending() && hw::read32(stat) == (start | end), "masked causes still latch");
    hw::write32(mask, start | end);
    hw::write32(mask, end);
    check(hw::intc_pending() == start && hw::read32(mask) == start, "mask writes toggle");
    kernel::service(g_cpu);
    check(!hw::intc_pending() && hw::read32(stat) == (start | end), "kernel ack retains polling latch");
    g_cpu.cop0[12] &= ~1u;
    check(hw::read32(stat) == end, "interrupt-disabled code sees only undelivered causes");
    g_cpu.cop0[12] |= 1u;
    hw::write32(stat, start);
    check(hw::read32(stat) == end, "guest write clears just the requested latch");
    hw::write32(stat, end);
    hw::write32(mask, start);
}

void timers() {
    constexpr unsigned div[] = {2, 32, 512, line};
    for (unsigned i = 0; i < 4; ++i) {
        const unsigned count = 0x10000000 + i * 0x800;
        const unsigned mode = count + 0x10, comp = count + 0x20;
        const unsigned cause = 1u << (9 + i);
        const int event = hw::kEventTimer0 + i;
        hw::write32(mask, cause);
        hw::write32(mode, 0);
        hw::write32(count, 0x10001);
        hw::write32(comp, 0x10004);
        advance(17);
        check(hw::read32(count) == 1 && hw::read32(comp) == 4, "stopped count and 16-bit width");
        hw::write32(mode, 0x1C0 | i); // count, compare IRQ, zero on compare
        check(scheduled_at(event) == now() + 3 * div[i], "compare deadline");
        advance(3 * div[i] - 1);
        check(hw::read32(count) == 3 && !hw::intc_pending(), "cycle before compare");
        advance(1);
        check(hw::read32(count) == 0 && (hw::read32(mode) & 0x400), "compare flag and zero return");
        check(hw::intc_pending() == cause && scheduled_at(event) == now() + 4 * div[i], "IRQ and rearm");
        hw::write32(stat, cause);
        hw::write32(mode, 0x680 | i); // clear compare, enable overflow IRQ
        check(!(hw::read32(mode) & 0x400), "clear compare flag");
        hw::write32(count, 0xFFFF);
        advance(div[i]);
        check(hw::read32(count) == 0 && (hw::read32(mode) & 0x800) && hw::intc_pending() == cause,
              "overflow interrupt and wrap");
        hw::write32(mode, 0x800);
        check(!hw::read32(mode) && scheduled_at(event) == UINT64_MAX, "stopping cancels timer");
        hw::write32(stat, cause);
        hw::write32(mask, cause);
    }
}

void video() {
    constexpr unsigned field = 4915200;
    hw::gs_set_crt(1, 3, 0);
    check(hblank_cycles() == 5898240u * 2 / 625, "PAL HBlank divider");
    hw::gs_set_crt(1, 2, 0);
    g_options.rate_forced = true;
    hw::gs_set_crt(1, 3, 0);
    check(hblank_cycles() == line, "forced 60 Hz ignores PAL request");
    g_options.rate_forced = false;
    hw::gs_set_crt(1, 2, 0);
    check(scheduled_at(hw::kEventVblank) == field && now() < field, "initial NTSC deadline");
    unsigned hooks = 0;
    g_options.on_vblank = [&] {
        ++hooks;
        check(frame_count() == hooks && !(hw::read32(stat) & start), "host hook precedes VBlank IRQ");
    };
    advance(field - static_cast<unsigned>(now()) - 1);
    check(!frame_count() && !hooks, "no early VBlank");
    const auto parity = hw::gs_csr() & 0x2000;
    advance(1);
    check(hooks == 1 && (hw::gs_csr() & 0x2000) != parity && (hw::gs_csr() & 8), "field and GS VSINT");
    check((hw::read32(stat) & start) && (iop::hw::read(istat, 4) & 1), "EE and IOP start");
    check(scheduled_at(hw::kEventVblankEnd) == field + line * 22, "VBlank end deadline");
    check(scheduled_at(hw::kEventVblank) == 2 * field, "next field deadline");

    // Save with an acknowledged latch and multiple live event callbacks.
    hw::intc_ack(2);
    hw::write32(0x10000020, 5);
    hw::write32(0x10000010, 0x180);
    std::vector<std::uint8_t> image;
    if (!save_state(image)) {
        check(false, "save mid-field");
    } else {
        for (int pass = 0; pass < 2; ++pass) {
            if (pass) {
                if (!load_state(image.data(), image.size())) {
                    check(false, "restore mid-field");
                    break;
                }
                hooks = 1;
            }
            check(hw::read32(stat) & start, "retained latch");
            hw::write32(stat, start);
            advance(10);
            check(hw::read32(stat) & (1u << 9), "timer callback");
            hw::write32(0x10000010, 0x400);
            advance(line * 22 - 11);
            check(!(hw::read32(stat) & end) && !(iop::hw::read(istat, 4) & 0x800), "no early end");
            advance(1);
            check((hw::read32(stat) & end) && (iop::hw::read(istat, 4) & 0x800), "EE and IOP end");
            advance(field - line * 22);
            check(hooks == 2 && now() == 2 * field && (hw::gs_csr() & 0x2000) == parity, "next field");
        }
    }
    g_options.on_vblank = {};
}
}

int main() {
    static const ps2::UnitInfo empty{};
    ps2::register_units(&empty, 0);
    ps2::g_options.rtc = 0;
    ps2::g_options.pal = false;
    ps2::boot(0x10000, {});
    interrupts();
    timers();
    video();
    check(!ps2::halted(), "runtime halted");
    return failures ? 1 : 0;
}
