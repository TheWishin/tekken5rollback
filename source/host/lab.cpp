// SPDX-License-Identifier: GPL-3.0-or-later
// Laboratory helpers of the headless test program (never part of a player build):
//   pad 2:    "p2 <press>" lines of a --press-file, --press2 <press>, or T5_PAD2=1 (plugged in, nothing pressed)
//   T5_TRACE: <address>:<bytes 1..64>[:<name>][,...] (hexadecimal address): one line per VBlank at which the value changed
//   TAG_BOT:  Tekken Tag Tournament 1 (USA): a pad player that follows the game's mode, see Bot below
//   PS2G_FIGHT: direct VS fight(s) in a TAG_MATCH build. TAG_QUICK=N tries both tags and shortens the timer at live tick N.
#include "lab.hpp"

#ifdef TAG_MATCH
#include "../match/match.hpp"
#include "ps2/state.hpp"
#include <chrono>
#include <string_view>
#endif

#include "ps2/memory.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace t5::lab {
namespace {

std::vector<ps2::Press> g_presses2;
bool g_pad2 = false;

struct Trace {
    std::uint32_t address;
    unsigned bytes;  // 1, 2, 4: a number; more (up to 64): shown as bytes
    std::string name;
    std::vector<std::uint8_t> last;
};
std::vector<Trace> g_traces;
unsigned g_trace_lines = 0;

std::uint32_t peek(std::uint32_t address, unsigned bytes) {
    std::uint32_t v = 0;
    std::memcpy(&v, ps2::g_ram + (address & (ps2::kRamSize - 1)), bytes);
    return v;
}
void poke(std::uint32_t address, unsigned bytes, std::uint32_t v) { std::memcpy(ps2::g_ram + (address & (ps2::kRamSize - 1)), &v, bytes); }

// Tekken Tag Tournament 1 (USA, SLUS-20001 v2.00). Addresses are facts confirmed in games/tag1/facts.md.
constexpr std::uint32_t kMode = 0x5F5C20, kSubMode = 0x5F5C22, kSetup = 0x43B7F8;
constexpr std::uint32_t kCharacters = 0x5F5C98, kCostumes = 0x5F5CA0, kStage = 0x5F5CB6, kFighters = 0x879640, kFighterSize = 0xB8A0;

constexpr std::uint32_t kRoundResult = 0x5F5CAC;
constexpr std::uint32_t kRoundState = 0x5F5E88, kRoundTimer = 0x5F5C30, kLife = 0x3F4, kTeams = 0x440940;

// TAG_BOT=<key>=<value>[,...]: a pad player that looks at the game's mode instead of the clock, for long play-throughs.
//   sel1 / sel2  moves at the character select for pad 1 / pad 2, one every 10 VBlanks: r l u d, x s t o (cross, square, triangle, circle),
//                S (start), w (wait); afterwards cross every 30 VBlanks
//   fight / fight2  mash | idle  what the pad does in a round (default mash / idle)
//   ko / lose    after that many VBlanks of a round the other / the own side's life is cut to 1 point, so one hit ends the round (0: never)
//   skip         1: outside rounds and menus START and cross in turns (results, continue, name entry, endings); 0: nothing
struct Bot {
    bool on = false, skip = true, mash[2] = {true, false};
    std::string sel[2];
    unsigned ko = 0, lose = 0;
    std::uint16_t mode = 0xFFFF, sub = 0xFFFF;
    std::uint32_t round_state = 0;
    std::uint64_t entered = 0, round_frames = 0;
    std::uint16_t last[2] = {0, 0};
    bool scan = false;  // scan=1: after every round, the bytes of the game's small data that went up by one since the round before
    std::vector<std::uint8_t> scan_last;
} g_bot;

constexpr std::uint32_t kScanFrom = 0x5F5C00, kScanTo = 0x5F7400;

void scan_round(unsigned long long f) {
    const std::uint8_t *now = ps2::g_ram + kScanFrom;
    if (!g_bot.scan_last.empty()) {
        std::fprintf(stderr, "[bot] frame %llu up by one since the last round:", f);
        unsigned n = 0;
        for (std::uint32_t i = 0; i < kScanTo - kScanFrom && n < 48; ++i)
            if (now[i] == static_cast<std::uint8_t>(g_bot.scan_last[i] + 1)) std::fprintf(stderr, " %X=%u", kScanFrom + i, now[i]), ++n;
        std::fputc('\n', stderr);
    }
    g_bot.scan_last.assign(now, now + (kScanTo - kScanFrom));
}

std::uint16_t button(char c) {
    switch (c) {
    case 'u': return 1u << 4;
    case 'r': return 1u << 5;
    case 'd': return 1u << 6;
    case 'l': return 1u << 7;
    case 't': return 1u << 12;
    case 'o': return 1u << 13;
    case 'x': return 1u << 14;
    case 's': return 1u << 15;
    case 'S': return 1u << 3;
    case 'L': return 1u << 10;  // L1
    case 'R': return 1u << 11;  // R1
    case 'e': return 1u << 0;   // select
    default: return 0;
    }
}

void cut_life(int slot) {
    const std::uint32_t at = kFighters + slot * kFighterSize + kLife;
    if (static_cast<std::int32_t>(peek(at, 4)) > 0x1000) poke(at, 4, 0x1000);
    if (static_cast<std::int32_t>(peek(at + 4, 4)) > 0x1000) poke(at + 4, 4, 0x1000);  // the part that can come back: Unknown only falls when it is empty too
}

void bot_vblank() {
    if (!g_bot.on) return;
    const std::uint64_t f = ps2::frame_count();
    const std::uint16_t mode = static_cast<std::uint16_t>(peek(kMode, 2)), sub = static_cast<std::uint16_t>(peek(kSubMode, 2));
    if (mode != g_bot.mode || sub != g_bot.sub) {
        if (mode == 4 && sub == 8) {
            std::fprintf(stderr, "[bot] frame %llu fight: type %u stage %u teams", static_cast<unsigned long long>(f), peek(kSetup, 1), peek(kStage, 2));
            for (int i = 0; i < 4; ++i) std::fprintf(stderr, " %u/%u", peek(kTeams + i * 0x30, 4), peek(kTeams + i * 0x30 + 4, 4));
            std::fprintf(stderr, " picks %08X costumes %08X wins needed %u\n", peek(kCharacters, 4), peek(kCostumes, 4), peek(kSetup + 0x1E, 1) + 1);
        }
        if (mode != g_bot.mode || mode != 4) g_bot.entered = f;
        g_bot.mode = mode;
        g_bot.sub = sub;
    }
    const std::uint32_t round_state = mode == 4 ? peek(kRoundState, 4) : 0;
    if (round_state != g_bot.round_state) {
        if (round_state == 2)
            std::fprintf(stderr, "[bot] frame %llu round over after %llu: life %X %X timer %u result bits %X\n", static_cast<unsigned long long>(f),
                         static_cast<unsigned long long>(g_bot.round_frames), peek(kFighters + kLife, 4), peek(kFighters + kFighterSize + kLife, 4), peek(kRoundTimer, 4),
                         peek(kRoundResult, 4));
        if (round_state == 1) g_bot.round_frames = 0;
        if (round_state == 3 && g_bot.scan) scan_round(f);
        g_bot.round_state = round_state;
    }
    std::uint16_t mask[2] = {0, 0};
    const std::uint64_t t = f - g_bot.entered;
    if (mode == 5) {
        for (int pad = 0; pad < 2; ++pad) {
            if (g_bot.sel[pad].empty() || t < 40) continue;
            const std::uint64_t step = (t - 40) / 10, phase = (t - 40) % 10;
            if (step < g_bot.sel[pad].size()) mask[pad] = phase < 5 ? button(g_bot.sel[pad][step]) : 0;
            else if ((t + pad * 15) % 30 < 5) mask[pad] = button('x');
        }
    } else if (mode == 4 && sub == 8 && round_state == 1) {
        const std::uint64_t r = g_bot.round_frames++;
        for (int pad = 0; pad < 2; ++pad) {
            if (!g_bot.mash[pad]) continue;
            if (r % 23 < 6) mask[pad] |= button('s');
            if ((r + 11) % 37 < 6) mask[pad] |= button('t');
            if ((r + 20) % 61 < 20) mask[pad] |= button(pad ? 'l' : 'r');
            if ((r + 30) % 53 < 6) mask[pad] |= button('o');
            if ((r + 200) % 401 < 6) mask[pad] |= button('R');
        }
        if (g_bot.ko && r >= g_bot.ko) cut_life(1), cut_life(3);
        if (g_bot.lose && r >= g_bot.lose) cut_life(0), cut_life(2);
    } else if (g_bot.skip && (mode == 4 || mode == 6 || mode == 7 || mode == 8 || mode == 10)) {
        if (f % 40 < 5) mask[0] = button('S');
        else if (f % 40 >= 20 && f % 40 < 25) mask[0] = button('x');
    }
    for (int pad = 0; pad < 2; ++pad) {  // a pad the bot leaves alone keeps what a press file gives it
        if (mask[pad] || g_bot.last[pad]) ps2::set_pad_buttons(mask[pad], pad);
        g_bot.last[pad] = mask[pad];
    }
}

#ifdef TAG_MATCH
// Headless coverage only. A semicolon separates successive fights in one process.
using Clock = std::chrono::steady_clock;
struct VsRun {
    match::Driver driver;
    std::vector<match::FightLine> lines;
    std::size_t index = 0;
    Clock::time_point start;
    unsigned quick = 0, live_frames = 0;
    bool live = false;
    uint32_t active = ~0u;
} g_vs;

void vs_from_env() {
    const char *spec = std::getenv("PS2G_FIGHT");
    if (!spec || !*spec) return;
    std::string_view rest(spec);
    for (;;) {
        const auto end = rest.find(';');
        match::FightLine line;
        if (!match::parse(rest.substr(0, end), line)) {
            std::fprintf(stderr, "[vs] invalid fight %zu\n", g_vs.lines.size() + 1);
            std::exit(2);
        }
        g_vs.lines.push_back(line);
        if (end == std::string_view::npos) break;
        rest.remove_prefix(end + 1);
    }
    if (const char *s = std::getenv("TAG_QUICK")) g_vs.quick = static_cast<unsigned>(std::strtoul(s, nullptr, 10));
    g_pad2 = true;
    g_vs.driver.start(g_vs.lines.front());
    g_vs.start = Clock::now();
}

void vs_vblank() {
    auto &vs = g_vs;
    if (vs.lines.empty()) return;
    auto &driver = vs.driver;
    const auto before = driver.phase();
    if (before == match::Phase::Idle && vs.index + 1 < vs.lines.size()) {
        driver.next(vs.lines[++vs.index]);
        vs.start = Clock::now();
        vs.live_frames = 0;
        vs.active = ~0u;
    }
    const auto frame = static_cast<uint32_t>(ps2::frame_count());
    match::Memory ram{ps2::g_ram};
    match::PadState pads[2]{};
    bool live = false;
    driver.frame(frame, ram, pads, live);
    if (before != driver.phase() || live != vs.live) {
        static constexpr const char *names[] = {"Boot", "Menus", "Loading", "Fight", "RoundOver", "MatchOver", "Idle"};
        std::fprintf(stderr, "[vs] match %zu frame %u %s live %d elapsed %.3f wins %d-%d winner %d picks %08X costumes %08X stage %u rounds %u time-index %u\n",
                     vs.index + 1, frame, names[static_cast<unsigned>(driver.phase())], live,
                     std::chrono::duration<double>(Clock::now() - vs.start).count(), driver.wins(0), driver.wins(1), driver.winner(),
                     peek(kCharacters, 4), peek(kCostumes, 4), peek(kStage, 2), peek(kSetup + 0x1E, 1) + 1, peek(kSetup + 0xB, 1));
    }
    vs.live = live;
    if (live) {
        const unsigned tick = vs.live_frames++;
        const uint32_t active = peek(kFighters, 2) | (peek(kFighters + kFighterSize, 2) << 16);
        if (vs.active != active) {
            auto fighter = [](unsigned side, unsigned member) {
                return member < 2 ? peek(kTeams + (side * 2 + member) * 0x30, 4) : ~0u;
            };
            std::fprintf(stderr, "[vs] match %zu frame %u active %u/%u fighters %u/%u\n", vs.index + 1, frame, active & 0xffff, active >> 16,
                         fighter(0, active & 0xffff), fighter(1, active >> 16));
            vs.active = active;
        }
        if (!vs.quick) return;  // Leave ordinary live input to the press file or the bot.
        if (tick >= 10 && tick < 15) pads[0].buttons = pads[1].buttons = button('R');
        if (tick >= 62 && tick < 67 && !active) pads[0].buttons = pads[1].buttons = button('L');
        if (tick >= vs.quick) {
            const int loser = 1 - static_cast<int>(vs.index % 2);
            cut_life(loser);
            if (peek(kRoundTimer, 4) > 1) poke(kRoundTimer, 4, 1);
        }
    }
    for (int pad = 0; pad < 2; ++pad) ps2::set_pad_buttons(pads[pad].buttons, pad);
}
#endif

void bot_from_env() {
    const char *s = std::getenv("TAG_BOT");
    if (!s) return;
    g_bot.on = true;
    std::string spec = s;
    for (std::size_t at = 0; at < spec.size();) {
        const std::size_t end = std::min(spec.find(',', at), spec.size()), eq = spec.find('=', at);
        if (eq < end) {
            const std::string key = spec.substr(at, eq - at), value = spec.substr(eq + 1, end - eq - 1);
            if (key == "sel1") g_bot.sel[0] = value;
            else if (key == "sel2") g_bot.sel[1] = value, g_pad2 = true;
            else if (key == "fight") g_bot.mash[0] = value == "mash";
            else if (key == "fight2") g_bot.mash[1] = value == "mash", g_pad2 = true;
            else if (key == "ko") g_bot.ko = static_cast<unsigned>(std::strtoul(value.c_str(), nullptr, 10));
            else if (key == "lose") g_bot.lose = static_cast<unsigned>(std::strtoul(value.c_str(), nullptr, 10));
            else if (key == "skip") g_bot.skip = value != "0";
            else if (key == "scan") g_bot.scan = value != "0";
            else std::fprintf(stderr, "[bot] TAG_BOT: %s is not known\n", key.c_str());
        }
        at = end + 1;
    }
}

// T5_PLAY=<key>=<value>[,...]: the same for Tekken 5 (USA), only while its main program runs (Devil Within and the old games have their own memory).
//   fight  mash | idle   what the human side does in a round (default mash)
//   ko / lose            after that many VBlanks of a round the other / the own side's life is cut to 1 point (0: never)
//   turns                1: ko and lose take turns, one round each
//   skip                 1: between the fights START and cross in turns; 0: nothing
//   from                 the first VBlank at which the player does anything (the press file goes through the menus before)
struct Play5 {
    bool on = false, mash = true, skip = true, turns = false;
    unsigned ko = 0, lose = 0, rounds = 0;
    std::uint64_t from = 1200, live = 0;
    std::uint32_t state = 0, scene = ~0u;
    std::uint16_t last[2] = {0, 0};
} g_play5;

constexpr std::uint32_t k5Scene = 0x3A885C, k5State = 0x15512C, k5Humans = 0x3A88A8, k5Stage = 0x3A8880, k5Mode = 0x3A83C0, k5Fighter = 0x3A8AD0, k5FighterSize = 0x8D0, k5Life = 0x69C;

bool own_memory(const std::string &program) { return program == "T1.BIN" || program == "T2.BIN" || program == "T3.BIN" || program == "DW.BIN"; }

void play5_vblank() {
    Play5 &p = g_play5;
    const std::uint64_t f = ps2::frame_count();
    if (!p.on || f < p.from || own_memory(ps2::active_program())) return;
    const std::uint32_t scene = peek(k5Scene, 4), state = scene == 4 ? peek(k5State, 4) : 0, humans = peek(k5Humans, 4);
    auto life = [](int side) { return k5Fighter + side * k5FighterSize + k5Life; };
    if (scene != p.scene) std::fprintf(stderr, "[play] frame %llu scene %u mode %u\n", static_cast<unsigned long long>(f), scene, peek(k5Mode, 4)), p.scene = scene;
    if (state != p.state) {
        if (state == 5)
            p.live = 0, ++p.rounds,
            std::fprintf(stderr, "[play] frame %llu round: mode %u humans %u stage %u models %u/%u\n", static_cast<unsigned long long>(f), peek(k5Mode, 4), humans, peek(k5Stage, 4),
                         peek(k5Fighter + 0x42, 2), peek(k5Fighter + k5FighterSize + 0x42, 2));
        else if (p.state == 5)
            std::fprintf(stderr, "[play] frame %llu round over after %llu: life %X %X\n", static_cast<unsigned long long>(f), static_cast<unsigned long long>(p.live), peek(life(0), 4), peek(life(1), 4));
        p.state = state;
    }
    std::uint16_t mask[2] = {0, 0};
    const int own = humans == 2 ? 1 : 0;
    if (state == 5) {
        const std::uint64_t r = p.live++;
        if (p.mash) {
            if (r % 23 < 6) mask[own] |= button('s');
            if ((r + 11) % 37 < 6) mask[own] |= button('t');
            if ((r + 20) % 61 < 20) mask[own] |= button(own ? 'l' : 'r');
            if ((r + 30) % 53 < 6) mask[own] |= button('o');
        }
        auto cut = [&](int side) {
            if (static_cast<std::int32_t>(peek(life(side), 4)) > 0x10000) poke(life(side), 4, 0x10000);
        };
        const bool lose = p.turns ? p.rounds % 2 == 0 : p.lose != 0;
        if (p.ko && r >= p.ko && !(p.turns && lose)) cut(1 - own);
        if (p.lose && r >= p.lose && lose) cut(own);
    } else if (p.skip) {
        if (f % 40 < 5) mask[own] = button('S');
        else if (f % 40 >= 20 && f % 40 < 25) mask[own] = button('x');
    }
    for (int pad = 0; pad < 2; ++pad) {
        if (mask[pad] || p.last[pad]) ps2::set_pad_buttons(mask[pad], pad);
        p.last[pad] = mask[pad];
    }
}

void play5_from_env() {
    const char *s = std::getenv("T5_PLAY");
    if (!s) return;
    g_play5.on = true;
    std::string spec = s;
    for (std::size_t at = 0; at < spec.size();) {
        const std::size_t end = std::min(spec.find(',', at), spec.size()), eq = spec.find('=', at);
        if (eq < end) {
            const std::string key = spec.substr(at, eq - at), value = spec.substr(eq + 1, end - eq - 1);
            const unsigned n = static_cast<unsigned>(std::strtoul(value.c_str(), nullptr, 10));
            if (key == "fight") g_play5.mash = value == "mash";
            else if (key == "ko") g_play5.ko = n;
            else if (key == "lose") g_play5.lose = n;
            else if (key == "turns") g_play5.turns = n != 0;
            else if (key == "skip") g_play5.skip = n != 0;
            else if (key == "from") g_play5.from = n;
            else std::fprintf(stderr, "[play] T5_PLAY: %s is not known\n", key.c_str());
        }
        at = end + 1;
    }
}

void trace_vblank() {
    const unsigned long long f = ps2::frame_count();
    for (Trace &t : g_traces) {
        const std::uint8_t *now = ps2::g_ram + (t.address & (ps2::kRamSize - 1));
        if (!t.last.empty() && !std::memcmp(now, t.last.data(), t.bytes)) continue;
        if (g_trace_lines++ < 20000) {
            if (t.bytes <= 4) {
                std::uint32_t was = 0;
                if (!t.last.empty()) std::memcpy(&was, t.last.data(), t.bytes);
                std::fprintf(stderr, "[trace] frame %llu %s %X -> %X\n", f, t.name.c_str(), was, peek(t.address, t.bytes));
            } else {
                std::fprintf(stderr, "[trace] frame %llu %s", f, t.name.c_str());
                for (unsigned i = 0; i < t.bytes; ++i) std::fprintf(stderr, "%s%02X", i % 4 ? "" : " ", now[i]);
                std::fputc('\n', stderr);
            }
        }
        t.last.assign(now, now + t.bytes);
    }
}

void press2_vblank() {
    if (g_presses2.empty()) return;
    const std::uint64_t f = ps2::frame_count();
    std::uint16_t mask = 0;
    for (const ps2::Press &p : g_presses2)
        if (f >= p.frame && f < p.frame + p.frames) mask |= p.buttons;
    ps2::set_pad_buttons(mask, 1);
}

}

bool add_press2(const std::string &spec) {
    ps2::Press p;
    if (!ps2::parse_press(spec, p)) return false;
    g_presses2.push_back(p);
    g_pad2 = true;
    return true;
}

void install_from_env(bool fights) {
    if (const char *s = std::getenv("T5_PAD2")) g_pad2 = g_pad2 || std::atoi(s) != 0;
    if (const char *s = std::getenv("T5_TRACE"))
        while (*s) {
            unsigned address = 0, bytes = 0;
            int used = 0;
            if (std::sscanf(s, "%x:%u%n", &address, &bytes, &used) != 2 || !bytes || bytes > 64) break;
            if ((address & (ps2::kRamSize - 1)) > ps2::kRamSize - bytes) break;
            s += used;
            Trace t{address, bytes, "", {}};
            if (*s == ':') {
                const char *end = std::strchr(++s, ',');
                t.name = end ? std::string(s, end) : std::string(s);
                s += t.name.size();
            } else {
                char name[16];
                std::snprintf(name, sizeof name, "%X", address);
                t.name = name;
            }
            g_traces.push_back(t);
            if (*s == ',') ++s;
        }
    bot_from_env();
    play5_from_env();
#ifdef TAG_MATCH
    if (fights) vs_from_env();  // a netplay session drives the fight itself (net/direct.cpp)
#else
    (void)fights;
#endif
    if (g_pad2) ps2::set_pad_connected(1, true);
}

#ifdef TAG_MATCH
void match_state(ps2::state::Stream &stream) {
    if (g_vs.lines.empty()) return;
    g_vs.driver.state(stream);
    stream.size(g_vs.index);
    stream.pod(g_vs.live_frames);
    stream.pod(g_vs.live);
    stream.pod(g_vs.active);
}
#endif

void vblank() {
    press2_vblank();
    bot_vblank();
    play5_vblank();
#ifdef TAG_MATCH
    vs_vblank();
#endif
    trace_vblank();
}

}
