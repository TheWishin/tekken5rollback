// SPDX-License-Identifier: GPL-3.0-or-later
#include "skips.hpp"

#include "dmac.hpp"
#include "gs/queue.hpp"
#include "hw.hpp"

#include "ps2/generated.hpp"
#include "ps2/memory.hpp"
#include "ps2/rollback.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace ps2::skips {

namespace {

// A loop that only counts until an interrupt ends it: x = 5x + 1 while flag == 1.
struct Spin {
    std::uint32_t at, word, flag;  // the loop's head; its two words, relative to gp
    std::int32_t cycles;           // of one round
};

struct Game {
    const char *name;
    Spin spin;
    std::uint32_t ring_begin, ring_end;  // main memory, whole pages: the ring of the display lists
    std::uint32_t stack;                 // bytes below sp a region uses at most
};

constexpr Game kGames[] = {
    // Region 00343340: one view of the scene. Models through VU0 into GIF packets; called for the main view and for the overlay.
    // 00398CF8: the wait for VBlank turns a random number that nothing else reads.
    {"tag1", {0x00398CF8u, 0u - 26044u, 0u - 25728u, 12}, 0x00200000u, 0x00300000u, 4096u},
};

constexpr std::uint32_t kLook = 65536;  // garbage mode: how far below sp the depth of a region is looked for

const Game *g_game = nullptr;
bool g_enabled = false, g_inside = false;
enum { kOff, kOn, kGarbage } g_how = kOn;
std::uint64_t g_called = 0, g_left_out = 0, g_plain = 0, g_waited = 0, g_behind = 0, g_boundaries = 0, g_rounds = 0;
std::uint32_t g_deepest = 0;

struct Before {
    Cpu cpu;
    alignas(16) std::uint8_t spr[kScratchpadSize];
    std::uint8_t vu0[4096];
    dmac::ListChannels dma;
    std::uint32_t dmac_stat;
};

// What the calling convention lets a call destroy gets one value, whether the call was made or not.
void finish(Cpu &c, std::uint32_t ra) {
    static constexpr int kScratch[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 24, 25};
    for (const int r : kScratch) c.r[r] = {};
    c.hi = c.lo = {};
    c.sa = 0;
    for (int f = 0; f < 20; ++f) c.f[f] = 0;
    c.facc = 0;
    const std::uint32_t sp = physical(c.r[29].w[0]);
    if (sp <= kRamSize && sp >= g_game->stack) std::memset(g_ram + sp - g_game->stack, 0, g_game->stack);
    c.pc = ra;
}

void garbage() {
    static std::uint64_t x = 0x9E3779B97F4A7C15ull;
    for (std::uint32_t at = g_game->ring_begin; at < g_game->ring_end; at += 8) {
        x ^= x << 13, x ^= x >> 7, x ^= x << 17;
        std::memcpy(g_ram + at, &x, 8);
    }
}

void region(Cpu &c, std::uint32_t entry) {
    const std::uint32_t ra = c.r[31].w[0];
    static Before b;
    b.dma = dmac::list_channels();
    ++g_called;
    if (!b.dma.drained) {  // an earlier part of the list still waits in the ring: the game's own way, in every frame
        ++g_plain;
        return;
    }
    if (g_how != kOff && gs::queue::frame_unseen()) {
        ++g_left_out;
        if (g_how == kGarbage) garbage();
        return finish(c, ra);
    }
    b.cpu = c;
    std::memcpy(b.spr, g_spr, sizeof b.spr);
    std::memcpy(b.vu0, vu0_data(), sizeof b.vu0);
    b.dmac_stat = hw::dmac_stat();
    const std::uint32_t sp = physical(c.r[29].w[0]);
    const bool look = g_how == kGarbage && sp >= kLook && sp <= kRamSize;
    static std::uint8_t below[kLook];
    if (look) {
        std::memcpy(below, g_ram + sp - kLook, kLook);
        std::memset(g_ram + sp - kLook, 0xA5, kLook);
    }
    g_inside = true;
    if (!run_held(c, entry)) ++g_waited;
    g_inside = false;
    if (halted()) return;
    if (look) {
        std::uint32_t mark = 0;
        while (mark < kLook && g_ram[sp - kLook + mark] == 0xA5) ++mark;
        g_deepest = std::max(g_deepest, kLook - mark);
        std::memcpy(g_ram + sp - kLook, below, kLook);
    }
    if (!dmac::list_channels().drained) ++g_behind;
    dmac::set_list_channels(b.dma);
    hw::set_dmac_stat((hw::dmac_stat() & ~0x300u) | (b.dmac_stat & 0x300u));
    std::memcpy(g_spr, b.spr, sizeof b.spr);
    std::memcpy(vu0_data(), b.vu0, sizeof b.vu0);
    const std::int32_t budget = c.budget;
    c = b.cpu;
    c.budget = budget;
    finish(c, ra);
}

std::uint32_t turned(std::uint32_t x, std::uint32_t a, std::uint32_t b, std::uint32_t n);

// As many rounds as fit before the loop looks for an interrupt again; the last one is left to the game's own code.
void spin(Cpu &c) {
    const Spin &s = g_game->spin;
    const std::uint32_t word = physical(c.r[28].w[0] + s.word), flag = physical(c.r[28].w[0] + s.flag);
    if (c.budget < 2 * s.cycles || load<std::uint32_t>(g_ram + flag) != 1) return;
    const std::uint32_t rounds = static_cast<std::uint32_t>(c.budget / s.cycles - 1);
    const std::uint32_t x = turned(load<std::uint32_t>(g_ram + word), 5, 1, rounds);
    std::memcpy(g_ram + word, &x, 4);
    c.budget -= static_cast<std::int32_t>(rounds) * s.cycles;
    g_rounds += rounds;
}

// x = a x + b, n times.
std::uint32_t turned(std::uint32_t x, std::uint32_t a, std::uint32_t b, std::uint32_t n) {
    for (; n; n >>= 1) {
        if (n & 1) x = a * x + b;
        b = a * b + b;
        a *= a;
    }
    return x;
}

// Tekken 3 of the Arcade History (T3.BIN 0019D330) waits for the next picture turning two random numbers: its own r = 5r + 1 and
// x = 69069 (x + 1), while the word at gp - 6D8C hex is zero. 18 cycles a round; the last rounds are left to the game's own code.
constexpr std::uint32_t kTekken3Wait = 0x0019D330u;
void tekken3_wait(Cpu &c) {
    constexpr std::int32_t kRound = 18;
    const auto reg = [&c](int n) { return c.r[n].w[0]; };
    const std::uint32_t flag = physical(reg(28) - 0x6D8Cu), r = physical(reg(28) - 0x6DF0u), x = physical(reg(17) + 0x7838u);
    if (reg(16) != 69069u || c.budget < 2 * kRound || flag >= kRamSize || r >= kRamSize || x >= kRamSize || load<std::uint32_t>(g_ram + flag)) return;
    const std::uint32_t rounds = static_cast<std::uint32_t>(c.budget / kRound - 1);
    const std::uint32_t r1 = turned(load<std::uint32_t>(g_ram + r), 5, 1, rounds), x1 = turned(load<std::uint32_t>(g_ram + x), 69069u, 69069u, rounds);
    std::memcpy(g_ram + r, &r1, 4);
    std::memcpy(g_ram + x, &x1, 4);
    c.budget -= static_cast<std::int32_t>(rounds) * kRound;
}

// The hook leaves c.pc at 0 when the game's code goes on as it is.
bool hook(Cpu &c, std::uint32_t pc) {
    if (pc == kTekken3Wait) tekken3_wait(c);  // a mark in the translation of T3.BIN alone
    if (!g_game) return true;
    if (pc == g_game->spin.at) spin(c);
    else if (g_enabled && !g_inside) region(c, pc);
    return true;
}

}

void select(const std::string &game) {
    g_game = nullptr;
    for (const Game &g : kGames)
        if (game == g.name) g_game = &g;
    set_probe_handler(hook);
}

void enable() {
    if (!g_game || g_enabled) return;
    const char *v = std::getenv("PS2G_RB_SKIPS");
    g_how = v && !std::strcmp(v, "0") ? kOff : v && !std::strcmp(v, "garbage") ? kGarbage : kOn;
    g_enabled = true;
}

bool list_page(std::uint32_t page) { return g_enabled && page >= g_game->ring_begin >> 12 && page < g_game->ring_end >> 12; }

void boundary() {
    if (!g_enabled) return;
    const dmac::ListChannels v = dmac::list_channels();
    if ((v.drain.chcr & 0x100u) && !v.drained) ++g_boundaries;
}

void report() {
    if (!g_called) return;
    const auto n = [](std::uint64_t v) { return static_cast<unsigned long long>(v); };
    std::fprintf(stderr, "[skips] %llu calls that only draw, %llu left out; %llu made as the game does, %llu waited, %llu not drained, %llu boundaries with a list; stack %u; %llu rounds of waiting counted\n",
                 n(g_called), n(g_left_out), n(g_plain), n(g_waited), n(g_behind), n(g_boundaries), g_deepest, n(g_rounds));
}

}
