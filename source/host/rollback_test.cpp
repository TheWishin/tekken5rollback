// SPDX-License-Identifier: GPL-3.0-or-later
// Self-test of ps2/rollback.hpp inside a running game. T5_ROLLBACK=key=value,... with
//   first=<frame>      where it starts (a fight)
//   count=<frames>     require exactly this many fight frames (set --frames beyond first + count)
//   mode=record        a snapshot and a hash every frame, no rollback: the reference (hashes=<file> writes "frame hash" lines)
//   mode=replay        at every frame boundary: back 1..depth frames (in turn), the frames run again silently; each of their hashes
//                      must be the one the frame had the first time (and the reference's, with check=<file>)
//   mode=net           what a netplay driver does: the scripted pad's inputs are known `depth` frames late, the frames in between
//                      run on the last known input, and a wrong guess is put right by a rollback. Every frame, once its inputs are
//                      all known, must have the reference's hash (check=<file>)
//   mode=force         a correction of exactly `depth` frames every `every` frames (default 30): the frames before it ran with wrong
//                      pads and held output, then they are run again with the right ones, as a netplay driver does it
//   fight=<seed>       the fight of PS2G_FIGHT (the match driver) with random pads for both sides; first= is not needed
//   mode=shown         corrections without a network: every `every` frames (default 20) the pads are wrong for 1..depth frames (in
//                      turn), those frames are shown, then the machine goes back and runs them again with the right pads. From the
//                      first frame after a correction on, states and pictures must be those of a run without any
//   depth=<n>          1..16, default 8          snapshots=<n>   ring size, default depth + 4
//   parts=<file>       "frame repeated name=hash..." for every section of every state: names what differs
//   dump=<n>           frame n, the last time it is saved, into the parts= file's name + .dump (state, page hashes, memory)
//   verify=<n>         every n-th save: compare all of memory with the ring's copy (slow)
//   watch=0            in the environment as PS2_RAM_WATCH=0 instead: no write watch
#include "rollback_test.hpp"

#include "iop/sio2.hpp"
#include "ps2/rollback.hpp"
#include "ps2/system.hpp"

#ifdef PS2G_MATCH_DRIVER
#include "match.hpp"
#endif
#include "ps2/memory.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace t5::rollback_test {
namespace {
namespace rb = ps2::rollback;
using u64 = unsigned long long;

enum class Mode { off, record, replay, net, force, shown } g_mode = Mode::off;
u64 g_count = 0, g_first = 0, g_present = 0, g_confirm = 0;
unsigned g_every = 0, g_seed = 0;
bool g_live = false;
unsigned g_depth = 8, g_snapshots = 0, g_verify = 0;
std::string g_hashes_path, g_check_path;
std::FILE *g_hashes = nullptr, *g_parts = nullptr;
std::string g_parts_path;
u64 g_dump = 0;
std::unordered_map<u64, u64> g_reference;
bool g_finished = false, g_started = false, g_resim = false, g_failed = false;

constexpr unsigned kKept = 256;
u64 g_hash[kKept];        // of each frame as last saved
rb::Pads g_truth[kKept];  // the script's pads of each frame
rb::Pads g_used[kKept];   // what the frame ran with

u64 g_rollbacks = 0, g_compared = 0, g_different = 0, g_checked = 0, g_check_different = 0, g_check_missing = 0, g_verified = 0, g_verify_bad = 0;
u64 g_live_frames = 0, g_silent_frames = 0, g_silent_max_depth = 0;
double g_live_cycles = 0, g_silent_cycles = 0, g_work_cycles = 0;
u64 g_cycles_out = 0, g_tsc0 = 0;
std::chrono::steady_clock::time_point g_time0;

// shown: pads nobody pressed, other ones for every frame.
rb::Pads wrong(u64 frame, const rb::Pads &truth) {
    rb::Pads p = truth;
    u64 r = (frame + 1) * 0x9E3779B97F4A7C15ull;
    for (std::uint16_t &b : p.buttons) {
        r = (r ^ (r >> 29)) * 0xBF58476D1CE4E5B9ull;
        b ^= static_cast<std::uint16_t>(1u << (12 + (r & 3u)) | 1u << (4 + ((r >> 2) & 3u)));  // a direction and an attack
    }
    return p;
}

// Cycles this thread has run: frame times without the time it waited for other threads or for the processor.
u64 thread_cycles() {
#ifdef _WIN32
    ULONG64 c = 0;
    QueryThreadCycleTime(GetCurrentThread(), &c);
    return c;
#else
    return static_cast<u64>(std::chrono::steady_clock::now().time_since_epoch().count());
#endif
}

u64 clock_cycles() {
#ifdef _WIN32
    return __rdtsc();
#else
    return static_cast<u64>(std::chrono::steady_clock::now().time_since_epoch().count());
#endif
}

bool same(const rb::Pads &a, const rb::Pads &b) { return std::memcmp(&a, &b, sizeof a) == 0; }

void fail(const char *what) {
    g_failed = true;
    std::fprintf(stderr, "[rollback-test] %s at frame %llu\n", what, static_cast<u64>(ps2::frame_count()));
    ps2::halt("rollback test failed");
}

void against_reference(u64 frame, u64 hash) {
    if (g_check_path.empty()) return;
    const auto it = g_reference.find(frame);
    if (it == g_reference.end()) {
        ++g_check_missing;
        return;
    }
    ++g_checked;
    if (it->second != hash && ++g_check_different <= 6)
        std::fprintf(stderr, "[rollback-test] frame %llu is not the reference's: %016llx, reference %016llx\n", frame, hash, static_cast<u64>(it->second));
}

void go_back(u64 to, u64 present) {
    if (!rb::rewind(to)) return fail("cannot go back");
    g_present = present;
    g_resim = true;
    ++g_rollbacks;
    if (present - to > g_silent_max_depth) g_silent_max_depth = present - to;
    rb::set_silent(true);
}

#ifdef PS2G_MATCH_DRIVER
match::Driver g_driver;
#endif

// Random pads of a direct fight: the same for a frame on every run, held for 6 frames, moving and attacking.
rb::Pads fight_pads(u64 frame, bool wrong) {
    static constexpr std::uint16_t kMove[] = {0, 0x20, 0x20, 0x80, 0x80, 0x40, 0x10, 0x60, 0xC0}, kHit[] = {0, 0, 0x1000, 0x2000, 0x4000, 0x8000, 0x9000, 0x6000};
    rb::Pads p;
    for (unsigned side = 0; side < 2; ++side) {
        std::uint64_t h = (frame / 6 + 1) * 0x9E3779B185EBCA87ull + (g_seed * 2ull + side) * 0xC2B2AE3D27D4EB4Full + (wrong ? 0x1234567ull : 0ull);
        h ^= h >> 29, h *= 0x165667B19E3779F9ull, h ^= h >> 32;
        p.buttons[side] = static_cast<std::uint16_t>(kMove[h % 9] | (frame % 6 < 3 ? kHit[(h >> 16) % 8] : 0));
    }
    return p;
}

// One step of the match driver; the right pads of the frame that starts.
void match_frame(u64 frame) {
#ifdef PS2G_MATCH_DRIVER
    match::Memory memory{ps2::g_ram};
    match::PadState scripted[2]{};
    const auto was = g_driver.phase();
    g_driver.frame(static_cast<std::uint32_t>(frame), memory, scripted, g_live);
    rb::Pads p = fight_pads(frame, false);
    if (!g_live) p = {}, p.buttons[0] = scripted[0].buttons, p.buttons[1] = scripted[1].buttons;
    g_truth[frame % kKept] = p;
    if (was != g_driver.phase() && !rb::silent())
        std::fprintf(stderr, "[match] frame %llu phase %u wins %d:%d\n", frame, unsigned(g_driver.phase()), g_driver.wins(0), g_driver.wins(1));
#else
    (void)frame;
#endif
}

void force(u64 x, u64 hash) {
    if (g_resim) {
        against_reference(x, hash);
        if (x < g_present) {
            rb::set_pads(g_truth[x % kKept]);
            return;
        }
        g_resim = false;
        rb::set_silent(false);
    } else if (const u64 rel = x - g_first; rel && rel % g_every == 0) {
        go_back(x - g_depth, x);
        rb::set_pads(g_truth[(x - g_depth) % kKept]);
        return;
    } else if (rel >= g_every && rel % g_every > g_every - g_depth) {  // ran on a wrong guess
        rb::set_pads(g_live ? fight_pads(x, true) : g_truth[x % kKept]);
        return;
    } else {
        against_reference(x, hash);
    }
    const u64 rel = x - g_first;
    const bool guess = rel >= g_every && rel % g_every == g_every - g_depth;
    rb::set_pads(guess && g_live ? fight_pads(x, true) : g_truth[x % kKept]);
}

void boundary() {
    const u64 in = thread_cycles();
    const u64 x = ps2::frame_count();
    if (g_started) {
        (g_resim ? g_silent_cycles : g_live_cycles) += static_cast<double>(in - g_cycles_out);
        ++(g_resim ? g_silent_frames : g_live_frames);
    } else {
        if (!rb::init(g_snapshots ? g_snapshots : g_depth + 4)) return fail("cannot start");
#ifdef PS2G_MATCH_DRIVER
        if (g_seed) {
            rb::new_fight([](ps2::state::Stream &s) { g_driver.state(s); });
            rb::replay_at_boundary(boundary);
        }
#endif
        g_started = true;
        g_tsc0 = clock_cycles();
        g_time0 = std::chrono::steady_clock::now();
    }
    if (g_seed && x != g_first) match_frame(x);
    if (!rb::save(x)) return fail("cannot save");
    const u64 hash = rb::hash();
    if (g_parts) std::fprintf(g_parts, "%llu %d %s\n", x, g_resim, rb::parts().c_str());
    if (g_dump && x == g_dump) rb::dump_state(g_parts_path + ".dump", true);
    if (g_verify && rb::stats().saves % g_verify == 0) {
        ++g_verified;
        if (!rb::verify()) ++g_verify_bad;
    }
    if (g_mode == Mode::force) {
        g_hash[x % kKept] = hash;
        force(x, hash);
    } else {
    if (g_seed) rb::set_pads(g_truth[x % kKept]);
    const bool corrected = g_resim && x == g_present;  // the present once more, now on right pads
    const u64 known = x - g_depth;  // net: the newest frame whose inputs have arrived when x is the present
    if (g_resim) {
        if (g_mode == Mode::replay) {
            ++g_compared;
            if (hash != g_hash[x % kKept] && ++g_different <= 6)
                std::fprintf(stderr, "[rollback-test] DIFFERENT: frame %llu run again (present %llu): %016llx, first %016llx\n", x, g_present, hash, g_hash[x % kKept]);
            against_reference(x, hash);
        } else if (x == g_confirm) {
            against_reference(x, hash);
        }
        g_hash[x % kKept] = hash;
        if (g_mode == Mode::net) {
            const rb::Pads guess = g_truth[(g_present - g_depth) % kKept];
            g_used[x % kKept] = guess;
            rb::set_pads(guess);
        }
        if (g_mode == Mode::shown) {
            against_reference(x, hash);
            rb::set_pads(g_truth[x % kKept]);
        }
        if (x == g_present) {
            g_resim = false;
            rb::set_silent(false);
        }
    } else {
        g_hash[x % kKept] = hash;
        if (g_hashes && std::fprintf(g_hashes, "%llu %016llx\n", x, hash) < 0) return fail("hash write failed");
        if (g_mode == Mode::record) {
            against_reference(x, hash);
            rb::set_pads(g_truth[x % kKept]);  // the same way in as in a run with corrections
        }
        if (g_mode == Mode::replay) {
            against_reference(x, hash);
            const u64 d = 1 + g_rollbacks % g_depth;
            if (x >= g_first + d) {
                go_back(x - d, x);
                if (g_seed) rb::set_pads(g_truth[(x - d) % kKept]);
            }
        } else if (g_mode == Mode::net) {
            if (x >= g_first + g_depth) {
                if (!same(g_used[known % kKept], g_truth[known % kKept])) {
                    // The guess for frame `known` was wrong: that frame again with its real inputs, the rest on the new guess.
                    go_back(known, x);
                    g_confirm = known + 1;
                    g_used[known % kKept] = g_truth[known % kKept];
                    rb::set_pads(g_truth[known % kKept]);
                } else {
                    against_reference(known + 1, g_hash[(known + 1) % kKept]);
                    g_used[x % kKept] = g_truth[known % kKept];
                    rb::set_pads(g_truth[known % kKept]);
                }
            } else {
                g_used[x % kKept] = g_truth[x % kKept];
            }
        }
    }
    if (g_mode == Mode::shown && !g_resim) {
        const u64 at = (x - g_first) % g_every, d = 1 + (x - g_first) / g_every % g_depth;
        if (at == d && !corrected) {
            go_back(x - d, x);
            rb::set_pads(g_truth[(x - d) % kKept]);
        } else {
            if ((at == 0 || at > d) && !corrected) against_reference(x, hash);
            rb::set_pads(at < d ? wrong(x, g_truth[x % kKept]) : g_truth[x % kKept]);
        }
    }
    }
    if (g_mode != Mode::record) rb::show(ps2::frame_count());
    if (g_count && g_live_frames == g_count && !g_resim) {
        g_finished = true;
        if (g_seed) ps2::halt("frame limit reached");
    }
    g_cycles_out = thread_cycles();
    g_work_cycles += static_cast<double>(g_cycles_out - in);
}

}

void install_from_env() {
    const char *s = std::getenv("T5_ROLLBACK");
    if (!s) return;
    std::string spec = s;
    g_mode = Mode::replay;
    for (std::size_t at = 0; at < spec.size();) {
        const std::size_t end = std::min(spec.find(',', at), spec.size());
        const std::string item = spec.substr(at, end - at);
        at = end + 1;
        const std::size_t eq = item.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = item.substr(0, eq), value = item.substr(eq + 1);
        if (key == "first") g_first = std::strtoull(value.c_str(), nullptr, 10);
        else if (key == "count") g_count = std::strtoull(value.c_str(), nullptr, 10);
        else if (key == "depth") g_depth = static_cast<unsigned>(std::strtoul(value.c_str(), nullptr, 10));
        else if (key == "snapshots") g_snapshots = static_cast<unsigned>(std::strtoul(value.c_str(), nullptr, 10));
        else if (key == "verify") g_verify = static_cast<unsigned>(std::strtoul(value.c_str(), nullptr, 10));
        else if (key == "hashes") g_hashes_path = value;
        else if (key == "check") g_check_path = value;
        else if (key == "parts") g_parts = std::fopen(value.c_str(), "w"), g_parts_path = value;
        else if (key == "dump") g_dump = std::strtoull(value.c_str(), nullptr, 10);
        else if (key == "every") g_every = static_cast<unsigned>(std::strtoul(value.c_str(), nullptr, 10));
        else if (key == "fight") g_seed = static_cast<unsigned>(std::strtoul(value.c_str(), nullptr, 10));
        else if (key == "mode") g_mode = value == "record" ? Mode::record : value == "net" ? Mode::net : value == "force" ? Mode::force : value == "shown" ? Mode::shown : Mode::replay;
    }
    if (g_depth < 1) g_depth = 1;
    if (g_depth > 16) g_depth = 16;
    if (!g_every) g_every = g_mode == Mode::shown ? 20 : 30;
    if (g_every < g_depth + 2) g_every = g_depth + 2;
    if (g_mode != Mode::record) rb::keep_output();
#ifdef PS2G_MATCH_DRIVER
    if (g_seed) {
        match::FightLine line;
        const char *fight = std::getenv("PS2G_FIGHT");
        if (!fight || !match::parse(fight, line)) {
            std::fprintf(stderr, "[rollback-test] fight= needs PS2G_FIGHT\n");
            std::exit(2);
        }
        ps2::iop::sio2::set_connected(1, true);
        g_driver.start(line);
        g_first = ~0ull;
    }
#endif
    if (!g_hashes_path.empty()) g_hashes = std::fopen(g_hashes_path.c_str(), "w");
    if (!g_check_path.empty()) {
        if (std::FILE *f = std::fopen(g_check_path.c_str(), "r")) {
            u64 frame, hash;
            while (std::fscanf(f, "%llu %llx", &frame, &hash) == 2) g_reference[frame] = hash;
            std::fclose(f);
        }
        if (g_reference.empty()) std::fprintf(stderr, "[rollback-test] no reference hashes in %s\n", g_check_path.c_str());
    }
}

bool silent() { return rb::silent(); }

void vblank() {
    if (g_mode == Mode::off || g_failed || g_finished) return;
    const u64 x = ps2::frame_count();
    if (g_seed && x < g_first) {  // boot, menus and loading, driven at VBlank like in a session
        match_frame(x);
        rb::set_pads(g_truth[x % kKept]);
        if (g_live) g_first = x;
    }
    if (x < g_first) return;
    if (!rb::silent() && !g_seed) g_truth[x % kKept] = rb::pads();  // as the script just set them
    ps2::at_boundary(boundary);
}

int report() {
    if (g_mode == Mode::off) return 0;
    if (g_hashes && std::fclose(g_hashes) != 0) g_failed = true;
    const rb::Stats &s = rb::stats();
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - g_time0).count();
    const double per_ms = seconds > 0 ? static_cast<double>(clock_cycles() - g_tsc0) / (seconds * 1000.0) : 1.0;
    const auto avg = [](double total, u64 n) { return n ? total / static_cast<double>(n) : 0.0; };
    const char *mode = g_mode == Mode::record ? "record" : g_mode == Mode::replay ? "replay" : g_mode == Mode::net ? "net" : g_mode == Mode::shown ? "shown" : "force";
    std::fprintf(stderr, "[rollback-test] mode %s, depth %u: %llu live frames, %llu rollbacks, %llu frames run again (deepest %llu)\n", mode, g_depth, g_live_frames, g_rollbacks,
                 g_silent_frames, g_silent_max_depth);
    std::fprintf(stderr, "[rollback-test] hashes: %llu compared with the first run of the frame, %llu different; %llu compared with the reference, %llu different, %llu not in it\n",
                 g_compared, g_different, g_checked, g_check_different, g_check_missing);
    std::fprintf(stderr, "[rollback-test] memory checks: %llu, %llu bad\n", g_verified, g_verify_bad);
    std::fprintf(stderr, "[rollback-test] snapshot %.3f ms (ask which pages %.3f, copy pages %.3f, rest of the machine %.3f; %u KB), %.1f pages a snapshot (most %u), hash %.3f ms\n",
                 avg(s.save_us, s.saves) / 1000, avg(s.save_watch_us, s.saves) / 1000, avg(s.save_copy_us, s.saves) / 1000, avg(s.save_state_us, s.saves) / 1000, s.state_bytes >> 10,
                 avg(static_cast<double>(s.pages_saved), s.saves), s.pages_max, avg(s.hash_us, s.hashes) / 1000);
    std::fprintf(stderr, "[rollback-test] restore %.3f ms (pages %.3f, rest of the machine %.3f), %.1f pages a restore; %llu snapshots dropped for room\n", avg(s.rewind_us, s.rewinds) / 1000,
                 avg(s.rewind_pages_us, s.rewinds) / 1000, avg(s.rewind_state_us, s.rewinds) / 1000, avg(static_cast<double>(s.pages_restored), s.rewinds), static_cast<u64>(s.evicted));
    std::fprintf(stderr, "[rollback-test] main thread, processor time: live frame %.3f ms, frame run again %.3f ms, test's own work %.3f ms a boundary\n",
                 avg(g_live_cycles, g_live_frames) / per_ms, avg(g_silent_cycles, g_silent_frames) / per_ms, avg(g_work_cycles, g_live_frames + g_silent_frames) / per_ms);
    rb::report_output();
    const bool compared = g_mode == Mode::record || g_compared || g_checked;
    const bool complete = !g_count || (g_finished && g_live_frames == g_count);
    const bool ok = g_started && complete && !g_failed && compared && !g_different && !g_check_different &&
                    !g_verify_bad && !g_check_missing && (g_hashes_path.empty() || g_hashes) &&
                    (g_mode != Mode::replay || g_rollbacks == g_live_frames);
    std::fprintf(stderr, "[rollback-test] %s\n", ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}
}
