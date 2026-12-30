// SPDX-License-Identifier: GPL-3.0-or-later
// t5run only. PS2G_FIGHT starts VS. T5_NEXT_FIGHTS queues further lines separated by ';'.
#pragma once
#include "../match/match.hpp"
#include "ps2/gs_observer.hpp"
#include <atomic>
#include <sstream>

namespace t5::match_test {
// Keep the complete VU path when testing coverage without pictures. Fail on GS feedback.
inline struct Discard final : ps2::gs::Observer {
    std::atomic<bool> readback{false};
    void gif(int, const uint8_t *, std::size_t) override {}
    void privileged(uint32_t, uint64_t) override {}
    void set_crt(uint32_t, uint32_t, uint32_t) override {}
    void vblank(bool) override {}
    bool read_image(uint8_t *, uint32_t) override {
        readback.store(true);
        return false;
    }
} discard;

struct Test {
    match::Driver driver;
    std::vector<match::FightLine> lines;
    std::size_t current = 0;

    bool init() {
        const char *first = std::getenv("PS2G_FIGHT");
        if (!first) return true;
        if (!match::parse(first, lines.emplace_back())) return false;
        if (const char *more = std::getenv("T5_NEXT_FIGHTS")) {
            std::istringstream stream(more);
            for (std::string line; std::getline(stream, line, ';');)
                if (!match::parse(line, lines.emplace_back())) return false;
        }
        ps2::iop::sio2::set_connected(1, true);
        driver.start(lines.front());
        return true;
    }

    void frame(const std::vector<ps2::Press> &left, const std::vector<ps2::Press> &right) {
        if (lines.empty()) return;
        match::Memory m{ps2::g_ram};
        const auto f = static_cast<uint32_t>(ps2::frame_count());
        match::PadState pads[2]{};
        const auto prev = driver.phase();
        bool live = false;
        driver.frame(f, m, pads, live);
        for (int i = 0; i < 2; ++i) {
            uint16_t buttons = pads[i].buttons;
            if (live) {
                for (const auto &p : (i ? right : left))
                    if (f >= p.frame && f < p.frame + p.frames) buttons |= p.buttons;
                buttons &= ~9u; // START and SELECT are reserved online.
            }
            ps2::iop::sio2::set_buttons(i, buttons);
        }
        if (prev == driver.phase()) return;
        std::fprintf(stderr, "[match] n=%zu f=%u phase=%u wins=%d,%d winner=%d models=%u,%u stage=%u target=%u clock=%u\n",
                     current, f, unsigned(driver.phase()), driver.wins(0), driver.wins(1), driver.winner(),
                     m.read16(0x3a8b12), m.read16(0x3a93e2), m.read32(0x3a8880), m.read32(0x3a8898), m.read32(0x151f98));
        if (live) {
            ps2::drain_vu();
            std::fprintf(stderr, "[match] live %u %s\n", f, t5::state_line().c_str());
        }
        if (driver.phase() == match::Phase::Idle) {
            if (prev != match::Phase::MatchOver) ps2::halt("invalid fight line");
            else if (current + 1 < lines.size()) driver.next(lines[++current]);
        }
    }
};
} // namespace t5::match_test
