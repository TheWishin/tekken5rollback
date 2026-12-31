// SPDX-License-Identifier: GPL-3.0-or-later
// See lockstep.hpp. Everything here runs on the emulation thread (the VBlank hook) or before and after the run.
#include "lockstep.hpp"
#include "rollback_driver.hpp"

#include "control.hpp"
#include "delay.hpp"
#include "direct.hpp"
#include "outcome.hpp"
#include "state_hash.hpp"
#include "transport.hpp"

#include "hw.hpp"
#include "iop/iop.hpp"
#include "iop/spu2.hpp"
#include "../host/threads.hpp"
#include "ps2/memory.hpp"

#include <algorithm>
#include <atomic>
#include <charconv>
#include <thread>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace net::lockstep {

namespace {

using Clock = std::chrono::steady_clock;
constexpr std::int64_t kBaseClock = 1735689600;  // 2025-01-01 00:00 UTC
constexpr std::uint32_t kClockSpan = 365u * 86400u;

constexpr std::uint32_t kShowEnd = 180;          // frames the last KO is shown before the result goes out
constexpr int kParts = 7;
constexpr const char *kPartNames[kParts] = {"registers", "ram", "scratchpad", "vu0_memory", "iop_ram", "spu2_ram", "cycles"};
struct Parts {
    std::uint64_t v[kParts]{};
};
struct Hashed {
    std::uint32_t frame = 0;
    std::uint64_t hash = 0;
    Parts parts;
};

struct State {
    bool on = false, offline = false, over = false;
    Transport *t = nullptr;
    Control control;
    Direct direct;
    RollbackDriver driver;
    bool rollback = false;              // wished until settled, then what both sides do
    bool settled = false;
    std::function<PadInput()> read_pad;
    std::function<bool()> closing;
    std::atomic<bool> live{false};
    bool connected = false, started = false, published = false;
    bool match_over = false;            // the match driver saw the game's own end of this match
    std::string fight, phase;
    std::uint32_t first = 1, round_end = 0, live_frames = 0, base_hashes = 0;
    std::uint32_t show_until = 0;       // the match is settled; its last KO is shown up to this frame, then the result goes out
    Clock::time_point ended{};
    std::uint32_t pad_frames[2]{};
    int delay_setting = -1;
    std::uint32_t loading_since = 0;
    Clock::time_point live_since;
    Clock::time_point next_status;
    std::string prefix, game, dir = ".", result_path, match, reason, detail;
    int code = -1, slot = 0, delay = 0, rtt = -1, final_agreed = 0;
    std::uint32_t hash_every = 30, seed = 0;
    std::uint64_t end = 0, build = 0, settings = 0, test_quit = 0, frames = 0;
    std::int64_t rtc = 0;
    std::vector<ps2::Press> script[2];
    std::FILE *hashes = nullptr;
    Hashed ring[64];
    unsigned hashed = 0;
    Hashed last;
    bool desync = false;
    std::uint32_t desync_frame = 0;
    std::uint64_t desync_local = 0, desync_peer = 0;
    std::vector<std::uint32_t> word_addresses, words;
    Clock::time_point began = Clock::now();
    int lead_min = 0, lead_max = 0;
};

State &S() {
    static State s;
    return s;
}

const char *env(const char *name) {
    const char *v = std::getenv((S().prefix + "_NET" + name).c_str());
    return v && *v ? v : nullptr;
}

std::filesystem::path path_of(const std::string &utf8) { return std::filesystem::path(std::u8string(utf8.begin(), utf8.end())); }

std::string hex(std::uint64_t v, int digits = 16) {
    char t[20];
    std::snprintf(t, sizeof t, "%0*llx", digits, static_cast<unsigned long long>(v));
    return t;
}

std::uint64_t file_hash(const std::string &path, bool *ok = nullptr) {
    std::ifstream in(path_of(path), std::ios::binary);
    const std::vector<char> bytes{std::istreambuf_iterator<char>(in), {}};
    if (ok) *ok = in.good() || in.eof();
    if (ok && bytes.empty()) *ok = false;
    return hash_bytes(bytes.data(), bytes.size());
}

std::uint64_t program_hash() {
#ifdef _WIN32
    wchar_t path[1024];
    const DWORD n = GetModuleFileNameW(nullptr, path, 1024);
    if (!n || n >= 1024) return 0;
    std::ifstream in(std::filesystem::path(path), std::ios::binary);
#else
    std::ifstream in("/proc/self/exe", std::ios::binary);
#endif
    const std::vector<char> bytes{std::istreambuf_iterator<char>(in), {}};
    return bytes.empty() ? 0 : hash_bytes(bytes.data(), bytes.size());
}

// The pad a script holds in a frame (as the engine's own --press does for pad 1).
PadInput from_script(const std::vector<ps2::Press> &script, std::uint64_t frame) {
    PadInput p;
    std::uint8_t stick = 0;
    for (const ps2::Press &k : script)
        if (frame >= k.frame && frame < k.frame + k.frames) p.buttons |= k.buttons, stick |= k.stick;
    p.axes[2] = (stick & 4u) ? 0x00 : (stick & 8u) ? 0xFF : 0x80;
    p.axes[3] = (stick & 1u) ? 0x00 : (stick & 2u) ? 0xFF : 0x80;
    return p;
}

}

void log_pad(std::uint64_t frame) {
    static std::FILE *const file = [] {
        const char *to = std::getenv("PS2G_NET_PAD_LOG");
        return to ? std::fopen(to, "w") : nullptr;
    }();
    if (file) std::fprintf(file, "%llu %lld\n", static_cast<unsigned long long>(frame), static_cast<long long>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count())), std::fflush(file);
}

namespace {

void apply(int pad, const PadInput &in) {
    ps2::set_pad_buttons(in.buttons, pad);
    for (int a = 0; a < 4; ++a) ps2::set_pad_axis(a, in.axes[a], pad);
}

// The EE side of the machine at this VBlank: what the emulation thread owns. VU1 and the renderer run on their own
// threads behind it and are left out; what they give back to the game shows up here.
Hashed hash_state(std::uint32_t frame) {
    Hashed h;
    h.frame = frame;
    const ps2::Cpu &c = ps2::g_cpu;
    std::uint64_t r = hash_bytes(c.r, sizeof c.r);
    r = hash_bytes(&c.hi, sizeof c.hi, r);
    r = hash_bytes(&c.lo, sizeof c.lo, r);
    const std::uint32_t rest[4] = {c.sa, c.pc, c.facc, c.fcr31};
    r = hash_bytes(rest, sizeof rest, r);
    r = hash_bytes(c.f, sizeof c.f, r);
    h.parts.v[0] = hash_bytes(&c.vu0, sizeof c.vu0, r);
    h.parts.v[1] = hash_bytes(ps2::g_ram, ps2::kRamSize);
    h.parts.v[2] = hash_bytes(ps2::g_spr, 16384);
    h.parts.v[3] = hash_bytes(ps2::g_vu0_mem, sizeof ps2::g_vu0_mem);
    h.parts.v[4] = hash_bytes(ps2::iop::ram_ptr(0), ps2::iop::kRamSize);
    h.parts.v[5] = hash_bytes(ps2::iop::spu2::ram(), 2u << 20);
    h.parts.v[6] = ps2::now();
    h.hash = hash_bytes(h.parts.v, sizeof h.parts.v, frame);
    return h;
}

std::string parts_text(const Parts &p) {
    std::string t;
    for (int i = 0; i < kParts; ++i) t += std::string(i ? " " : "") + kPartNames[i] + "=" + hex(p.v[i]);
    return t;
}

void note(const char *format, ...) {
    char text[1024];
    va_list ap;
    va_start(ap, format);
    std::vsnprintf(text, sizeof text, format, ap);
    va_end(ap);
    if (S().t) S().t->note("%s", text);
    else std::fprintf(stderr, "[net] %s\n", text);
}

void hash_frame(std::uint32_t frame) {
    State &g = S();
    if (g.last.frame == frame) return;
    g.last = hash_state(frame);
    g.ring[g.hashed++ % 64] = g.last;
    if (g.hashes) {
        std::fprintf(g.hashes, "NETHASH f=%u h=%s %s", frame, hex(g.last.hash).c_str(), parts_text(g.last.parts).c_str());
        for (const auto addr : g.word_addresses) {
            std::uint32_t value;
            std::memcpy(&value, ps2::g_ram + (addr & (ps2::kRamSize - 4)), 4);
            std::fprintf(g.hashes, " %08x=%08x", addr, value);
        }
        std::fputc('\n', g.hashes);
        std::fflush(g.hashes);
    }
    if (g.t && g.connected) g.t->push_hash(frame, g.last.hash);
}

void capture_words() {
    State &g = S();
    g.words.clear();
    for (const std::uint32_t a : g.word_addresses) {
        std::uint32_t v = 0;
        std::memcpy(&v, ps2::g_ram + (a & (ps2::kRamSize - 4)), 4);
        g.words.push_back(v);
    }
}

// The session is over: say so to the peer and stop the machine at this VBlank.
void stop(const std::string &reason, int code, int bye, const std::string &detail = "") {
    State &g = S();
    if (g.over) return;
    g.over = true, g.reason = reason, g.code = code, g.detail = detail;
    capture_words();
    if (g.t && bye >= 0) g.t->bye(static_cast<std::uint8_t>(bye));
    note("session over at frame %llu: %s%s%s", static_cast<unsigned long long>(g.frames), reason.c_str(), detail.empty() ? "" : " - ", detail.c_str());
    ps2::halt("netplay: " + reason);
}

bool check_desync() {
    State &g = S();
    std::uint32_t frame = 0;
    std::uint64_t mine = 0, theirs = 0;
    if (!g.t || !g.t->take_mismatch(&frame, &mine, &theirs)) return false;
    g.desync = true, g.desync_frame = frame, g.desync_local = mine, g.desync_peer = theirs;
    std::string parts = "parts of that frame no longer kept";
    for (const Hashed &h : g.ring)
        if (h.frame == frame && h.hash == mine) parts = parts_text(h.parts);
    if (const auto text = g.driver.parts(frame); g.rollback && !text.empty()) parts = text;
    note("DESYNC: the two machines differ at frame %u (found at frame %llu): this side %s, the peer %s; this side's parts: %s", frame, static_cast<unsigned long long>(g.frames),
         hex(mine).c_str(), hex(theirs).c_str(), parts.c_str());
    stop("desync", 13, kByeDesync, "state hash of frame " + std::to_string(frame) + " differs");
    return true;
}

int code_of(const std::string &lost) {
    if (lost == "peer_quit") return 11;
    if (lost == "peer_timeout" || lost == "timeout") return 12;
    if (lost == "desync") return 13;
    if (lost.ends_with("_mismatch") || lost == "no_peer" || lost == "rejected") return 10;
    if (lost == "peer_desync") return 13;
    return 15;
}

std::string end_name(const State &g) {
    if (g.reason == "end") return "finished";
    if (g.reason == "peer_timeout" || g.reason == "peer_error" || g.reason == "peer_restarted" || g.reason == "peer_ended") return "peer_gone";
    if (g.reason == "peer_desync") return "desync";
    if (g.reason == "no_peer") return "timeout";
    if (g.code == 10) return "build_mismatch";
    return g.reason;
}

bool write_result() {
    State &g = S();
    if (g.result_path.empty()) return true;
    const std::string part = g.result_path + ".part";
#ifdef _WIN32
    std::FILE *f = _wfopen(path_of(part).c_str(), L"w");
#else
    std::FILE *f = std::fopen(part.c_str(), "w");
#endif
    if (!f) { note("cannot write %s", part.c_str()); return false; }
    const auto str = [](const std::string &s) {
        std::string o = "\"";
        for (const char ch : s) {
            if (ch == '"' || ch == '\\') o += '\\';
            o += static_cast<unsigned char>(ch) < 0x20 ? ' ' : ch;
        }
        return o + "\"";
    };
    const Stats st = g.t ? g.t->stats() : Stats{};
    std::fprintf(f, "{\n  \"game\": %s,\n  \"role\": %s,\n  \"slot\": %d,\n  \"match\": %s,\n", str(g.game).c_str(), str(g.offline ? "offline" : g.slot ? "join" : "host").c_str(), g.slot,
                 str(g.match).c_str());
    const auto &d = g.direct;
    const double seconds = g.started ? std::chrono::duration<double>((g.ended > g.live_since ? g.ended : Clock::now()) - g.live_since).count() : 0;
    const bool proven = g.reason == "end" && net::proven({g.match_over, g.final_agreed == 1, d.winner(), {d.wins(0), d.wins(1)}});
    std::fprintf(f, "  \"pad_frames\": [%u,%u],\n", g.pad_frames[0], g.pad_frames[1]);
    std::fprintf(f, "  \"end\": %s, \"winner\": %d, \"rounds\": [%d,%d], \"hash\": \"%s\", \"fps\": %.2f,\n",
                 str(end_name(g)).c_str(), d.winner(), d.wins(0), d.wins(1), hex(g.last.hash).c_str(), seconds > 0 ? g.live_frames / seconds : 0.);
    std::fprintf(f, "  \"live_frames\": %u, \"hash_agreed\": %s, \"match_result_proven\": %s, \"stage\": %d,\n",
                 g.live_frames, g.final_agreed == 1 ? "true" : "false", proven ? "true" : "false", d.stage);
    for (bool costume : {false, true}) {
        const auto &values = costume ? d.costumes : d.chars;
        std::fprintf(f, "  \"%s\": [%d,", costume ? "costumes" : "chars", values[0]);
        if (g.game == "tag1") std::fprintf(f, "%d,%d,%d],\n", values[1], values[2], values[3]);
        else std::fprintf(f, "%d],\n", values[2]);
    }
    std::fprintf(f, "  \"reason\": %s,\n  \"detail\": %s,\n  \"exit_code\": %d,\n  \"frames\": %llu,\n  \"end_frame\": %llu,\n", str(g.reason).c_str(), str(g.detail).c_str(), g.code,
                 static_cast<unsigned long long>(g.frames), static_cast<unsigned long long>(g.end));
    std::fprintf(f, "  \"netcode\": \"%s\",\n", g.offline ? "offline" : g.rollback ? "rollback" : "delay");
    std::fprintf(f, "  \"delay\": %d,\n  \"rtt_ms\": %d,\n  \"seed\": \"%s\",\n  \"rtc\": %lld,\n  \"build\": \"%s\",\n  \"peer_build\": \"%s\",\n  \"settings\": \"%s\",\n", g.delay, g.rtt,
                 hex(g.seed, 8).c_str(), static_cast<long long>(g.rtc), hex(g.build).c_str(), hex(g.t ? g.t->peer_build() : 0).c_str(), hex(g.settings).c_str());
    std::fprintf(f, "  \"hash_every\": %u,\n  \"hashes_made\": %u,\n  \"hashes_compared\": %u,\n  \"hash_mismatches\": %u,\n", g.hash_every, g.hashed, g.t ? g.t->hashes_compared() - g.base_hashes : 0,
                 g.t ? g.t->hash_mismatches() : 0);
    std::fprintf(f, "  \"last_hash\": {\"frame\": %u, \"hash\": \"%s\", \"agreed\": %s", g.last.frame, hex(g.last.hash).c_str(),
                 g.final_agreed == 1 ? "true" : g.final_agreed == -1 ? "false" : "null");
    for (int i = 0; i < kParts; ++i) std::fprintf(f, ", \"%s\": \"%s\"", kPartNames[i], hex(g.last.parts.v[i]).c_str());
    std::fputs("},\n", f);
    if (g.desync) {
        std::fprintf(f, "  \"desync\": {\"frame\": %u, \"local\": \"%s\", \"peer\": \"%s\"", g.desync_frame, hex(g.desync_local).c_str(), hex(g.desync_peer).c_str());
        for (const Hashed &h : g.ring)
            if (h.frame == g.desync_frame && h.hash == g.desync_local)
                for (int i = 0; i < kParts; ++i) std::fprintf(f, ", \"%s\": \"%s\"", kPartNames[i], hex(h.parts.v[i]).c_str());
        std::fputs("},\n", f);
    } else std::fputs("  \"desync\": null,\n", f);
    std::fputs("  \"words\": {", f);
    for (std::size_t i = 0; i < g.words.size(); ++i) std::fprintf(f, "%s\"%08x\": \"%08x\"", i ? ", " : "", g.word_addresses[i], g.words[i]);
    std::fputs("},\n", f);
    std::fprintf(f, "  \"net\": {\"packets_out\": %llu, \"packets_in\": %llu, \"bytes_out\": %llu, \"bytes_in\": %llu, \"resends\": %llu, \"dropped\": %llu, \"waited_ms\": %.1f, \"lead_min\": %d, \"lead_max\": %d},\n",
                 static_cast<unsigned long long>(st.packets_out), static_cast<unsigned long long>(st.packets_in), static_cast<unsigned long long>(st.bytes_out),
                 static_cast<unsigned long long>(st.bytes_in), static_cast<unsigned long long>(st.resends), static_cast<unsigned long long>(st.dropped), g.t ? g.t->waited_ms() : 0.0,
                 g.lead_min, g.lead_max);
    if (g.rollback) {
        const auto &r = g.driver;
        std::fprintf(f, "  \"rollback\": {\"corrections\": %u, \"replayed\": %u, \"deepest\": %u, \"stalls\": %u, \"stalled_ms\": %.1f, \"pauses\": %u, \"gave_way_ms\": %.1f, \"busy_ms\": %.2f, \"again_ms\": %.2f, \"unsaved\": %u},\n",
                     r.rollbacks(), r.replayed(), r.deepest(), r.stalls(), r.stalled_ms(), r.pace().pauses(), r.pace().gave_ms(), r.busy_ms(), r.again_ms(), r.unsaved());
    }
    std::fprintf(f, "  \"wall_s\": %.1f\n}\n", std::chrono::duration<double>(Clock::now() - g.began).count());
    const bool failed = std::ferror(f) != 0;
    if (std::fclose(f) != 0 || failed) return false;
    std::error_code ec;
    // A launcher polling the previous result can briefly hold it open on Windows.
    for (int attempt = 0; attempt < 20; ++attempt) {
        std::filesystem::rename(path_of(part), path_of(g.result_path), ec);
        if (ec != std::errc::permission_denied) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    if (ec) note("cannot rename %s", part.c_str());
    return !ec;
}

// The session's own memory card, the same on both PCs; the offline save is another file and is never opened.
bool set_card(const std::string &mode, std::string *fingerprint) {
    State &g = S();
    auto &o = ps2::g_options;
    if (mode == "none") {
        o.memcard_path.clear();
        *fingerprint = "none";
        return true;
    }
    const std::string card = g.dir + "/netcard_" + (g.offline ? "offline" : g.slot ? "join" : "host") + ".bin";
    std::error_code ec;
    std::filesystem::remove(card, ec);
    if (ec) return false;
    if (mode == "session") *fingerprint = "session";
    else {
        bool ok = false;
        *fingerprint = "image:" + hex(file_hash(mode, &ok));
        if (!ok || !std::filesystem::copy_file(path_of(mode), card, std::filesystem::copy_options::overwrite_existing, ec)) {
            std::fprintf(stderr, "[net] cannot copy the card image %s\n", mode.c_str());
            return false;
        }
    }
    o.memcard_path = card;
    return true;
}

bool closing() {
    State &g = S();
    return (g.closing && g.closing()) || g.control.closing();
}

void status(const std::string &phase, const std::string &error = {}) {
    State &g = S();
    if (!g.control.enabled()) return;
    const auto now = Clock::now();
    if (phase == g.phase && now < g.next_status && error.empty()) return;
    g.phase = phase;
    g.next_status = now + std::chrono::milliseconds(250);
    g.control.status(phase, g.frames, g.direct.wins(0), g.direct.wins(1), g.t ? g.t->rtt_ms() : 0, error, g.match,
                     g.connected ? g.rollback ? "rollback" : "delay" : "", g.delay);
}

bool fail_start(const std::string &detail) {
    State &g = S();
    g.reason = "error";
    g.detail = detail;
    g.code = 3;
    note("cannot start: %s", detail.c_str());
    status("error", detail);
    write_result();
    return false;
}

bool number(const char *v, auto &out, int base = 10) {
    const char *end = v + std::strlen(v);
    const auto r = std::from_chars(v, end, out, base);
    return r.ec == std::errc{} && r.ptr == end;
}

std::uint64_t match_settings() {
    const State &g = S();
    const auto text = hex(g.settings) + ":" + g.fight + ":" + g.match;
    return fnv1a(text.data(), text.size());
}

void peer_failed(const std::string &operation) {
    State &g = S();
    if (check_desync()) return;
    if (closing()) return stop("quit", 14, kByeQuit);
    std::string why = g.t->lost_reason();
    if (why.empty()) why = g.t->failure();
    if (why.empty()) why = "timeout";
    stop(why, code_of(why), why == "desync" ? kByeDesync : -1, operation);
}

// At the first live frame, before anything of either netcode runs: the handshake says what the peer wants.
bool settle_netcode() {
    State &g = S();
    if (g.settled || g.offline) return true;
    if (!g.t->wait_connected()) {
        peer_failed("handshake");
        return false;
    }
    // The slower PC can still be loading for half a minute. No frame ends in that wait, and a launcher that
    // reads no ping by then takes the good line for a dead one and starts both games again over the relay.
    // A few tries: a launcher that reads the file in this moment keeps it from being replaced.
    for (int i = 0; i < 6 && g.control.enabled(); ++i, std::this_thread::sleep_for(std::chrono::milliseconds(20)))
        g.control.status(g.phase, g.frames, g.direct.wins(0), g.direct.wins(1), std::max(0, g.t->rtt_ms()), {}, g.match, "", g.delay);
    const bool wished = g.rollback;
    g.rollback = g.t->features() & kFeatureRollback;
    g.settled = true;
    note("netcode: %s%s", g.rollback ? "rollback" : "input delay", wished && !g.rollback ? " (the opponent's game does not use rollback)" : "");
    return true;
}

bool synchronize(std::uint32_t f, double again_ms = 0) {
    State &g = S();
    if (!g.offline) {
        if (!g.connected) {
            if (!g.t->wait_connected()) {
                peer_failed("handshake");
                return false;
            }
            g.delay = g.t->agree_delay(1500, [again_ms](int rtt, int peer_setting, double peer_again_ms) {
                const State &g = S();
                if (!g.rollback) return lockstep_delay(rtt, g.delay_setting, peer_setting);
                note("a frame run again takes %.1f ms here, %.1f ms on the peer's PC", again_ms, peer_again_ms);
                return rollback_delay(rtt, g.delay_setting, peer_setting, std::max(again_ms, peer_again_ms));
            }, again_ms);
            if (g.delay < 0) {
                peer_failed("agreeing delay");
                return false;
            }
            g.connected = true;
        }
        g.rtt = g.t->rtt_ms();
        if (!g.rollback) g.t->set_input_base(f + g.delay);
    }
    if (!g.rollback) hash_frame(f);
    if (g.t && !g.rollback && !g.t->barrier(f, g.last.hash, match_settings())) {
        peer_failed("first live frame");
        return false;
    }
    note("live at frame %u, delay %d, round trip %d ms", f, g.delay, g.rtt);
    if (!g.started) g.live_since = Clock::now();
    g.started = true;
    return true;
}

}
bool live() { return S().live; }
bool paces() { return S().rollback && S().started && !S().published && !S().show_until; }
bool active() { return S().on; }
int exit_code() { return S().code; }

bool start(const Setup &setup) {
    State &g = S();
    const std::string name = path_of(setup.boot_path).filename().string();
    g.game = setup.game;
    if (g.game.empty()) {
        if (name.find("SLUS_210.59") != std::string::npos) g.game = "t5ps2";
        else if (name.find("SLUS_200.01") != std::string::npos) g.game = "tag1";
        else g.game = name;
    }
    g.prefix = "PS2G";
    if (!env("")) g.prefix = g.game == "tag1" ? "TEKKENTAG" : "TEKKEN5";
    const char *spec = env("");
    if (!spec) return true;
    g.began = Clock::now();
    TransportConfig tc;
    SessionConfig &sc = tc.session;
    const std::string role = spec;
    g.on = true;
    g.read_pad = setup.read_pad;
    g.closing = setup.closing;
    if (const char *v = env("_RESULT")) g.result_path = v;
    if (const char *v = std::getenv("PS2G_RESULT_FILE")) g.result_path = v;
    if (const char *v = env("_MATCH")) g.match = v;
    if (const char *v = std::getenv("PS2G_CTL_DIR"); v && *v && !g.control.open(v)) return fail_start("control folder");
    if (const char *v = std::getenv("PS2G_FIGHT")) g.fight = v;
    if (!g.fight.empty()) {
        std::string error;
        if (!g.direct.start(g.game, g.fight, false, error)) return fail_start(error);
    }
    if (role == "offline") g.offline = true;
    else if (role.starts_with("host:")) {
        sc.role = Role::host;
        if (!number(spec + 5, tc.port) || !tc.port) return fail_start("bad host port");
        if (const char *v = env("_PEER")) tc.peer = v;
    } else if (role.starts_with("join:")) {
        sc.role = Role::join;
        tc.peer = role.substr(5);
        tc.port = 0;
        if (const char *v = env("_PORT"); v && !number(v, tc.port)) return fail_start("bad local port");
    } else return fail_start("expected host:<port>, join:<ip>:<port> or offline");
    {
        const char *v = env("_ROLLBACK");
        g.rollback = !g.offline && setup.can_go_back && !(v && std::string_view(v) == "0");
    }
    if (g.rollback) {
        sc.features |= kFeatureRollback;
        ps2::rollback::keep_output();
    }
    g.slot = sc.role == Role::join ? 1 : 0;
    g.script[0] = setup.script[0], g.script[1] = setup.script[1];
    g.end = setup.end_frame;
    if (const char *v = env("_END")) g.end = std::strtoull(v, nullptr, 10);
    if (const char *v = env("_HASH_EVERY")) g.hash_every = std::max(1u, static_cast<unsigned>(std::strtoul(v, nullptr, 10)));
    if (const char *v = env("_DIR")) g.dir = v;
    else if (!g.result_path.empty()) {
        const auto parent = path_of(g.result_path).parent_path().u8string();
        if (!parent.empty()) g.dir.assign(parent.begin(), parent.end());
    }
    if (const char *v = env("_LIVE"); v && (!number(v, g.first) || !g.first)) return fail_start("bad live frame");
    if (const char *v = env("_ROUND_END"); v && !number(v, g.round_end)) return fail_start("bad round end");
    if (const char *v = env("_TEST_QUIT")) g.test_quit = std::strtoull(v, nullptr, 10);
    if (const char *v = env("_RESULT_WORDS"))
        for (const char *p = v; *p;) {
            char *next = nullptr;
            g.word_addresses.push_back(static_cast<std::uint32_t>(std::strtoul(p, &next, 16)));
            if (next == p) break;
            p = *next == ',' ? next + 1 : next;
        }
    if (const char *v = env("_BIND")) tc.bind = v;
    if (const char *v = env("_KEY")) sc.key = v;
    if (const char *v = env("_TIMEOUT"); v && (!number(v, sc.timeout_s) || sc.timeout_s < 1 || sc.timeout_s > 3600))
        return fail_start("bad timeout");
    if (const char *v = env("_CONNECT_TIMEOUT"); v && (!number(v, sc.connect_timeout_s) || sc.connect_timeout_s < 1 || sc.connect_timeout_s > 3600))
        return fail_start("bad handshake timeout");
    g.seed = 1;
    if (const char *v = env("_SEED")) {
        const bool hexadecimal = std::strncmp(v, "0x", 2) == 0;
        if (!number(v + (hexadecimal ? 2 : 0), g.seed, hexadecimal ? 16 : 10)) return fail_start("bad seed");
    }
    sc.seed = g.seed;
    if (const char *v = env("_DELAY"); v && std::strcmp(v, "auto") != 0) {
        if (!number(v, sc.delay_setting) || sc.delay_setting < 0 || sc.delay_setting > 4) return fail_start("bad input delay");
    }
    g.delay_setting = sc.delay_setting;
    std::error_code ec;
    std::filesystem::create_directories(path_of(g.dir), ec);
    if (ec) return fail_start("session folder");
    std::string card_print;
    const char *card = env("_CARD");
    if (!set_card(card ? card : "session", &card_print)) return fail_start("session card");
    ps2::g_options.on_memcard_saved = {};
    ps2::g_options.store_memcard = {};
    if (const char *v = env("_BUILD")) {
        if (std::strlen(v) != 16 || !number(v, g.build, 16) || !g.build) return fail_start("bad build id");
    } else {
        bool boot_ok = false;
        const std::uint64_t ids[3] = {file_hash(setup.boot_path, &boot_ok), program_hash(), kNetVersion};
        if ((!boot_ok && !g.offline) || !ids[1]) return fail_start("cannot fingerprint game and program");
        g.build = hash_bytes(ids, sizeof ids, 0x746B6E2D6275696Cull);
    }
    const char *rounds = env("_ROUNDS");
    const auto settings = std::string("netplay-3;hash=") + std::to_string(g.hash_every) + ";live=" + std::to_string(g.first)
        + ";end=" + std::to_string(g.end) + ";round_end=" + std::to_string(g.round_end) + ";card=" + card_print
        + ";seed=" + std::to_string(g.seed) + ";rounds=" + (rounds ? rounds : "") + ";" + setup.settings;
    g.settings = fnv1a(settings.data(), settings.size());
    sc.build = g.build;
    sc.settings = match_settings();
    sc.game = fnv1a(g.game.data(), g.game.size());
    tc.closing = closing;
    const std::string tag = g.offline ? "offline" : g.slot ? "join" : "host";
    if (!g.offline) {
        tc.log_path = g.dir + "/net_" + tag + ".log";
        std::string error;
        g.t = Transport::start(tc, &error);
        if (!g.t) return fail_start(error);
    }
    // No wait here. Each machine has the ticket before boot.
    g.rtc = kBaseClock + g.seed % kClockSpan;
    ps2::g_options.rtc = g.rtc;
    ps2::g_options.presses.clear();  // the engine's own scripted pad would bypass the exchange
    ps2::g_options.axis_presses.clear();
    ps2::set_pad_connected(1, true);
    g.hashes = std::fopen((g.dir + "/net_hashes_" + tag + ".log").c_str(), "w");
    note("%s: independent boot, first scripted live frame %u, card %s", g.game.c_str(), g.first, card_print.c_str());
    status("boot");
    return true;
}


namespace {

void idle() {
    State &g = S();
    status("idle");
    while (!closing() && !(g.t && (g.t->lost() || g.t->peer_ended()))) {
        Command cmd;
        if (g.control.poll(cmd)) {
            if (cmd.cmd == "idle") break;
            if (cmd.cmd != "fight") continue;
            const auto line = cmd.fight.empty() ? g.fight : cmd.fight;
            std::string error;
            if (!line.empty() && !g.direct.start(g.game, line, !g.fight.empty(), error)) {
                status("idle", error);
                continue;
            }
            g.fight = line;
            g.match = cmd.match;
            if (!cmd.result_path.empty()) g.result_path = cmd.result_path;
            g.published = g.started = g.match_over = false;
            g.loading_since = static_cast<std::uint32_t>(g.frames);
            g.live_frames = g.hashed = g.round_end = 0;
            g.pad_frames[0] = g.pad_frames[1] = 0;
            g.base_hashes = g.t ? g.t->hashes_compared() : 0;
            g.last = {};
            g.final_agreed = 0;
            g.reason.clear();
            g.code = -1;
            g.began = Clock::now();
            status("loading");
            return;
        }
        status("idle");
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    status("closed");
    stop("end", 0, kByeEnd);
}

std::uint64_t result_settings() {
    State &g = S();
    // Both peers must also agree on the reported score.
    const std::uint32_t score[] = {static_cast<std::uint32_t>(g.direct.winner()),
        static_cast<std::uint32_t>(g.direct.wins(0)), static_cast<std::uint32_t>(g.direct.wins(1))};
    return hash_bytes(score, sizeof score, match_settings());
}

// The launcher closes the game as soon as both results are in.
void publish() {
    State &g = S();
    g.show_until = 0;
    g.live = false;
    if (!write_result()) return stop("error", 3, kByeError, "cannot publish result");
    g.published = true;
    if (!g.control.enabled()) return stop("end", 0, kByeEnd);
    if (g.fight.empty()) idle();
    else status("match_over");
}

void complete(std::uint32_t f) {
    State &g = S();
    g.live = false;
    if (!g.started) return stop("error", 3, kByeError, "no live frame");
    if (!g.rollback) hash_frame(f);
    if (g.t && !g.rollback) {
        g.t->send_now();
        if (!g.t->barrier(f, g.last.hash, result_settings(), 15000) || check_desync()) {
            if (!g.over) peer_failed("final frame");
            return;
        }
        g.final_agreed = 1;
    }
    g.match_over = !g.fight.empty() && std::string_view(g.direct.phase()) == "match_over";
    g.reason = "end";
    g.code = 0;
    g.ended = Clock::now();
    capture_words();
    if (!g.control.enabled() || g.fight.empty()) return publish();
    // Nothing of the match can change any more: each side plays the fall by itself, without pads.
    g.show_until = f + kShowEnd;
    g.live = true;
}

// The first frame was found during normal boot. On subsequent frames the
// match driver runs under the same boundary as the snapshot, even on replay.
void rollback_boundary() {
    State &g = S();
    const auto f = static_cast<std::uint32_t>(ps2::frame_count());
    RollbackDriver::Result result;
    if (!g.started) {
        RollbackDriver::Hooks hooks;
        hooks.closing = closing;
        hooks.settings = match_settings();
        hooks.result_settings = result_settings;
        hooks.hash_every = g.hash_every;
        hooks.keys = g.direct.keys();
        hooks.rule = [](PadInput pads[2]) { S().direct.rule(pads); };
        hooks.match = [](std::uint32_t frame) {
            State &g = S();
            RollbackDriver::Frame m;
            if (g.fight.empty()) m.finished = frame == g.end || frame == g.round_end;
            else {
                PadInput pads[2];
                g.direct.frame(frame, pads, m.live);
                m.finished = std::string_view(g.direct.phase()) == "match_over";
                for (int i = 0; i < 2; ++i) m.scripted.buttons[i] = pads[i].buttons;
            }
            return m;
        };
#ifdef PS2G_MATCH_DRIVER
        if (!g.fight.empty()) hooks.state = [](ps2::state::Stream &s) { S().direct.state(s); };
#endif
        hooks.sleep_until = t5::sleep_until;
        hooks.confirmed = [](std::uint32_t frame, std::uint64_t hash) {
            ++S().hashed;
            if (std::FILE *log = S().hashes) std::fprintf(log, "NETHASH f=%u h=%s\n", frame, hex(hash).c_str()), std::fflush(log);
        };
        ps2::rollback::replay_at_boundary(rollback_boundary);
        if (!g.connected) {
            const auto rehearsal = g.driver.rehearse(hooks, {});
            if (rehearsal == RollbackDriver::Result::running) return;
            if (rehearsal == RollbackDriver::Result::failed) {
                ps2::rollback::replay_at_boundary(nullptr);
                if (closing()) return peer_failed("rehearsal");
                return stop("error", 3, kByeError, g.driver.error());
            }
        }
        // Back at the first live frame.
        const auto first = static_cast<std::uint32_t>(ps2::frame_count());
        if (!synchronize(first, g.driver.again_ms())) return ps2::rollback::replay_at_boundary(nullptr);
        hooks.sample = [first](std::uint32_t index) {
            State &g = S();
            log_pad(first + index + g.delay);
            return g.read_pad ? g.read_pad() : from_script(g.script[g.slot], first + index + g.delay);
        };
        result = g.driver.begin(*g.t, g.delay, std::move(hooks), {});
        g.live_since = Clock::now();
    } else result = g.driver.step();

    if (result != RollbackDriver::Result::running) ps2::rollback::replay_at_boundary(nullptr);
    if (result == RollbackDriver::Result::failed) {
        if (g.t->lost() || closing() || g.t->hash_mismatches()) return peer_failed(g.driver.error());
        return stop("error", 3, kByeError, g.driver.error());
    }
    if (ps2::rollback::silent()) return;
    g.live = true;
    g.frames = f;
    g.live_frames = g.driver.frames();
    for (int i = 0; i < 2; ++i) g.pad_frames[i] = g.driver.pad_frames(i);
    if (result == RollbackDriver::Result::finished) {
        g.last = hash_state(f);
        g.last.hash = g.driver.final_hash();
        g.hashed = 1 + (g.live_frames + g.hash_every - 1) / g.hash_every;
        const auto compared = g.t->hashes_compared() - g.base_hashes;
        ps2::rollback::report_output();
        const auto &d = g.driver;
        note("rollback: %u corrections, %u frames run again, the longest %u back; %u frames waited for the peer (%.0f ms); gave way %.0f ms, %u pauses; %u frames were in a round only by a wrong guess or out of it",
             d.rollbacks(), d.replayed(), d.deepest(), d.stalls(), d.stalled_ms(), d.pace().gave_ms(), d.pace().pauses(), d.ends_corrected());
        std::fprintf(stderr, "[rb-pair] PASS frames=%u hash=%016llx compared=%u mismatches=%u rollbacks=%u replayed=%u deepest=%u stalls=%u stalled_ms=%.0f gave_way_ms=%.0f pauses=%u busy_ms=%.1f again_ms=%.1f fps=%.2f saved=%u unsaved=%u\n",
                     g.live_frames, static_cast<unsigned long long>(g.last.hash), compared, g.t->hash_mismatches(), d.rollbacks(), d.replayed(),
                     d.deepest(), d.stalls(), d.stalled_ms(), d.pace().gave_ms(), d.pace().pauses(), d.busy_ms(), d.again_ms(), d.fps(), d.saved(), d.unsaved());
        g.final_agreed = 1;
        return complete(f);
    }
    status(g.fight.empty() ? "fight" : g.direct.phase());
}

}

bool preparing(bool still) {
    State &g = S();
    if (!g.on) return true;
    if (g.over) return false;
    if (closing()) stop("quit", 14, kByeQuit);
    else if (g.t && (g.t->lost() || g.t->peer_ended() || !g.t->failure().empty())) peer_failed("connection");
    if (g.over) return false;
    g.control.graphics(still ? "preparing" : "");
    if (!still) g.next_status = {};
    status(g.phase);
    return true;
}

void vblank() {
    State &g = S();
    if (!g.on || g.over) return;
    const auto f = static_cast<std::uint32_t>(ps2::frame_count());
    if (g.show_until) {                 // g.frames stays the match's last frame
        apply(0, {});
        apply(1, {});
        if (f >= g.show_until || closing()) publish();
        if (closing() && !g.over) stop("end", 0, kByeEnd);
        return;
    }
    g.frames = f;
    if (closing() || (g.test_quit && f == g.test_quit)) return stop("quit", 14, kByeQuit);
    if (g.t && (g.t->lost() || !g.t->failure().empty())) return peer_failed("connection");
    if (check_desync()) return;

    PadInput pads[2];
    bool use_pads = f >= g.first;
    const bool scripted = g.fight.empty();
    if (!scripted && !(g.rollback && g.started && !g.published)) g.direct.frame(f, pads, use_pads);
    if (use_pads && !settle_netcode()) return;
    if (g.rollback && !g.published && (g.started || use_pads)) {
        ps2::at_boundary(rollback_boundary);
        return;
    }
    const std::string phase = scripted ? (use_pads ? "fight" : "boot") : g.direct.phase();
    if (g.published) {
        if (phase == "idle") idle();
    } else if (phase == "idle") {
        return stop("error", 3, kByeError, "match driver stopped before MatchOver");
    } else if (phase == "match_over") {
        complete(f);
    } else if (!use_pads) {
        if (!scripted && f - g.loading_since > 7200)
            return stop("timeout", 12, kByeError, "match driver did not reach a live frame");
        g.live = false;
        status(phase);
        if (scripted) {
            pads[0] = from_script(g.script[0], f);
            pads[1] = from_script(g.script[1], f);
        }
    } else {
        if (!g.live && !synchronize(f)) return;
        g.live = true;
        g.loading_since = f;
        ++g.live_frames;
        status(phase);
        if (f % g.hash_every == 0 || f == g.end || f == g.round_end) hash_frame(f);
        if (g.offline) {
            log_pad(f);
            pads[0] = from_script(g.script[0], f);
            pads[1] = from_script(g.script[1], f);
        } else {
            // Scripts specify the frame of application. Hardware samples take effect after the agreed delay.
            const auto target = f + g.delay;
            log_pad(target);
            auto input = g.read_pad ? g.read_pad() : from_script(g.script[g.slot], target);
            input.buttons &= g.direct.keys();  // no Start/Select during an online fight
            g.t->set_local(target, input);
            if (g.t->wait_remote(f, UINT32_MAX) <= f) return peer_failed("waiting for input");
            if (check_desync()) return;
            if (!g.t->local(f, &pads[g.slot]) || !g.t->remote(f, &pads[1 - g.slot]))
                return stop("error", 3, kByeError, "missing confirmed input");
            const int lead = static_cast<int>(f) - (static_cast<int>(g.t->peer_frame()) - g.delay - 1);
            g.t->set_lead(lead);
            g.lead_min = std::min(g.lead_min, lead);
            g.lead_max = std::max(g.lead_max, lead);
        }
        if (!g.offline) g.direct.rule(pads);
        for (int side = 0; side < 2; ++side) {
            if (!(pads[side] == PadInput{})) ++g.pad_frames[side];
        }
        if (scripted && (f == g.end || f == g.round_end)) complete(f);
    }
    apply(0, pads[0]);
    apply(1, pads[1]);
}

int finish() {
    State &g = S();
    if (!g.on) return g.code;
    if (!g.over && g.show_until) publish();     // closed while the last KO was shown: the result stands
    if (!g.over && !g.published) {
        if (closing()) stop("quit", 14, kByeQuit);
        else stop("error", 3, kByeError, ps2::halt_reason());
    }
    g.live = false;
    if (g.hashes) std::fclose(g.hashes), g.hashes = nullptr;
    note("result %s (code %d) at frame %llu, %u hashes, %u mismatches", g.reason.c_str(), g.code,
         static_cast<unsigned long long>(g.frames), g.hashed, g.t ? g.t->hash_mismatches() : 0);
    if (!g.published) {
        write_result();
        status("error", end_name(g));
    }
    if (g.t) {
        g.t->shutdown();
        g.t = nullptr;
    }
    return g.code;
}

}
