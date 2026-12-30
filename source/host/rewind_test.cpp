// SPDX-License-Identifier: GPL-3.0-or-later
// Saves the machine in memory at a frame, plays on, puts it back and plays the same frames again, several times and at several places. Every
// frame's fingerprint (audit.cpp: registers, all memories, both VUs, IOP, SPU2) must be the one of the first pass.
#include "rewind_test.hpp"

#include "audit.hpp"
#ifdef TAG_MATCH
#include "lab.hpp"
#include "ps2/state.hpp"
#endif
#include "ps2/system.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace t5::rewind_test {
namespace {
using Clock = std::chrono::steady_clock;
double ms(Clock::duration d) { return std::chrono::duration<double, std::milli>(d).count(); }

unsigned long long g_first = 0, g_length = 0;
unsigned g_times = 0, g_blocks = 1, g_pass = 0, g_block = 0;
std::vector<std::string> g_lines;
std::vector<std::uint8_t> g_state;
#ifdef TAG_MATCH
std::vector<std::uint8_t> g_match;
#endif
unsigned long long g_compared = 0, g_different = 0;
double g_save_ms = 0, g_load_ms = 0;
unsigned g_saves = 0, g_loads = 0;

void save() {
    const auto t = Clock::now();
    if (!ps2::save_state(g_state)) return ps2::halt("rewind test: cannot save");
#ifdef TAG_MATCH
    ps2::state::Writer writer;
    lab::match_state(writer);
    g_match.swap(writer.out);
#endif
    g_save_ms += ms(Clock::now() - t);
    ++g_saves;
}

void load() {
    const auto t = Clock::now();
    if (!ps2::load_state(g_state.data(), g_state.size())) return ps2::halt("rewind test: cannot load");
#ifdef TAG_MATCH
    if (!g_match.empty()) {
        ps2::state::Reader reader(g_match.data(), g_match.size());
        lab::match_state(reader);
    }
#endif
    g_load_ms += ms(Clock::now() - t);
    ++g_loads;
}
}

void install_from_env() {
    if (const char *s = std::getenv("T5_REWIND"))
        if (std::sscanf(s, "%llu:%llu:%u:%u", &g_first, &g_length, &g_times, &g_blocks) < 3) g_length = 0;
    g_lines.resize(static_cast<std::size_t>(g_length));
}

void vblank() {
    if (!g_length || g_block >= g_blocks) return;
    const unsigned long long f = ps2::frame_count();
    if (f == g_first && !g_pass) return ps2::at_boundary(save);
    if (f <= g_first || f > g_first + g_length) return;
    ps2::drain_vu();
    std::string line = state_line();
    std::string &known = g_lines[static_cast<std::size_t>(f - g_first - 1)];
    if (!g_pass) known = std::move(line);
    else {
        ++g_compared;
        if (line != known && ++g_different <= 6) std::fprintf(stderr, "[rewind] DIFFERENT at frame %llu, pass %u\n  first %s\n  now   %s\n", f, g_pass, known.c_str(), line.c_str());
    }
    if (f < g_first + g_length) return;
    if (g_pass < g_times) {
        ++g_pass;
        return ps2::at_boundary(load);
    }
    g_pass = 0;
    g_first = f;
    if (++g_block < g_blocks) ps2::at_boundary(save);
}

int report() {
    if (g_lines.empty()) return 0;
    std::fprintf(stderr, "[rewind] %u blocks of %llu frames, %u times each: %llu frames compared, %llu different; state %zu KB, save %.2f ms, load %.2f ms\n", g_block, g_length, g_times,
                 g_compared, g_different, g_state.size() >> 10, g_saves ? g_save_ms / g_saves : 0.0, g_loads ? g_load_ms / g_loads : 0.0);
    return g_different || !g_compared ? 1 : 0;
}
}
