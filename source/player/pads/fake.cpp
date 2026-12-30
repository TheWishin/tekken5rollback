// SPDX-License-Identifier: GPL-3.0-or-later
#include "fake.hpp"

#include "pads.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <mutex>
#include <sstream>
#include <thread>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace ps2g::fake {

namespace {

using Clock = std::chrono::steady_clock;

enum class What { connect, disconnect, down, up, axis, key_down, key_up };

struct Event {
    std::int64_t at_us = 0;
    What what = What::connect;
    int slot = 0;
    bind::Src src{};
    int axis = 0, value = 0;
    std::uint16_t vk = 0;
};

struct Hold {
    int slot;
    std::uint64_t frame;
    std::uint32_t frames;
    bind::RawPad pad;
};

struct Slot {
    bool connected = false;
    bind::RawPad pad;
};

std::mutex g_m;
Slot g_slot[pads::kSlots];
std::vector<std::uint16_t> g_keys;  // held
std::vector<Event> g_events;        // sorted by time
std::vector<Hold> g_holds;
std::atomic<bool> g_active{false}, g_stop{false};
std::atomic<std::uint64_t> g_frame{0};
std::thread g_thread;
bool g_started = false;

void apply(bind::RawPad &pad, const bind::Src &s, bool down) {
    switch (s.kind) {
    case bind::SK_BUTTON: pad.buttons = static_cast<std::uint16_t>(down ? pad.buttons | s.arg : pad.buttons & ~s.arg); break;
    case bind::SK_LT: pad.lt = down ? 255 : 0; break;
    case bind::SK_RT: pad.rt = down ? 255 : 0; break;
    case bind::SK_AXIS: {
        // LUP LDOWN LLEFT LRIGHT RUP RDOWN RLEFT RRIGHT; XInput: y up
        const int v = down ? 32767 : 0;
        const std::int16_t neg = static_cast<std::int16_t>(-v), pos = static_cast<std::int16_t>(v);
        switch (s.arg) {
        case 0: pad.ly = pos; break;
        case 1: pad.ly = neg; break;
        case 2: pad.lx = neg; break;
        case 3: pad.lx = pos; break;
        case 4: pad.ry = pos; break;
        case 5: pad.ry = neg; break;
        case 6: pad.rx = neg; break;
        default: pad.rx = pos; break;
        }
        break;
    }
    default: break;
    }
}

void run(const Event &e) {
    const std::lock_guard lock(g_m);
    Slot &s = g_slot[e.slot];
    switch (e.what) {
    case What::connect: s.connected = true; break;
    case What::disconnect: s = Slot{}; break;
    case What::down: apply(s.pad, e.src, true); break;
    case What::up: apply(s.pad, e.src, false); break;
    case What::axis: {
        const auto v = static_cast<std::int16_t>(std::clamp(e.value, -32768, 32767));
        (e.axis == 0 ? s.pad.lx : e.axis == 1 ? s.pad.ly : e.axis == 2 ? s.pad.rx : s.pad.ry) = v;
        break;
    }
    case What::key_down:
        if (std::find(g_keys.begin(), g_keys.end(), e.vk) == g_keys.end()) g_keys.push_back(e.vk);
        break;
    case What::key_up: g_keys.erase(std::remove(g_keys.begin(), g_keys.end(), e.vk), g_keys.end()); break;
    }
}

void wait_until(Clock::time_point at) {
#ifdef _WIN32
    static const HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, 0x00000002 /* high resolution */, TIMER_ALL_ACCESS);
#endif
    for (;;) {
        const auto left = std::chrono::duration_cast<std::chrono::microseconds>(at - Clock::now()).count();
        if (left <= 0 || g_stop) return;
#ifdef _WIN32
        if (left > 1500 && timer) {
            LARGE_INTEGER due;
            due.QuadPart = -(left - 1000) * 10;
            if (SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE)) {
                WaitForSingleObject(timer, static_cast<DWORD>(std::min<std::int64_t>(left / 1000 + 1, 200)));
                continue;
            }
        }
        YieldProcessor();  // the last millisecond: the event lands when the file says, not a timer tick later
#else
        std::this_thread::sleep_for(std::chrono::microseconds(std::min<std::int64_t>(left, 200)));
#endif
    }
}

void thread(Clock::time_point t0, void (*on_change)()) {
#ifdef _WIN32
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
#endif
    for (const Event &e : g_events) {
        if (!e.at_us) continue;  // initial state was delivered synchronously
        wait_until(t0 + std::chrono::microseconds(e.at_us));
        if (g_stop) return;
        run(e);
        on_change();
    }
    std::printf("[pad-fake] done: %zu timed events\n", g_events.size());
    std::fflush(stdout);
}

bool source(const std::string &name, bind::Src &out) { return bind::parsePadSource(name, out); }

}

bool load(const std::string &file, std::string &error) {
    std::ifstream in(std::filesystem::u8path(file));
    if (!in) {
        error = "cannot read " + file;
        return false;
    }
    int number = 0;
    for (std::string raw; std::getline(in, raw);) {
        ++number;
        if (const auto cut = raw.find('#'); cut != std::string::npos) raw.erase(cut);
        std::istringstream line(raw);
        std::string when, who, what;
        if (!(line >> when)) continue;
        const auto bad = [&] {
            error = file + " line " + std::to_string(number) + ": not understood";
            return false;
        };
        if (when.size() < 2 || (when[0] != 't' && when[0] != 'f') || !(line >> who >> what)) return bad();
        char *end = nullptr;
        const double time = std::strtod(when.c_str() + 1, &end);
        if (*end || !std::isfinite(time) || time < 0 || time > 4294967295.0 ||
            (when[0] == 'f' && std::floor(time) != time)) return bad();
        Event e;
        e.at_us = static_cast<std::int64_t>(time * 1000.0);
        if (who == "key") {
            std::string key;
            if (when[0] != 't' || !(line >> key)) return bad();
            e.vk = bind::parseKey(key);
            if (!e.vk) return bad();
            if (what == "down") e.what = What::key_down, g_events.push_back(e);
            else if (what == "up") e.what = What::key_up, g_events.push_back(e);
            else if (what == "tap") {
                long us = 0;
                if (!(line >> us) || us <= 0) return bad();
                e.what = What::key_down, g_events.push_back(e);
                e.what = What::key_up, e.at_us += us, g_events.push_back(e);
            } else return bad();
            continue;
        }
        if (who.compare(0, 3, "pad") != 0) return bad();
        const long slot = std::strtol(who.c_str() + 3, &end, 10);
        if (who.size() == 3 || *end || slot < 0 || slot >= pads::kSlots) return bad();
        e.slot = static_cast<int>(slot);
        if (when[0] == 'f') {
            std::string names;
            unsigned frames = 0;
            if (what != "press" || !(line >> names >> frames)) return bad();
            Hold h{e.slot, static_cast<std::uint64_t>(time), frames, {}};
            for (std::size_t at = 0; at <= names.size();) {
                const std::size_t plus = std::min(names.find('+', at), names.size());
                bind::Src s;
                if (!source(names.substr(at, plus - at), s)) return bad();
                apply(h.pad, s, true);
                at = plus + 1;
            }
            g_holds.push_back(h);
            continue;
        }
        if (what == "connect") e.what = What::connect, g_events.push_back(e);
        else if (what == "disconnect") e.what = What::disconnect, g_events.push_back(e);
        else if (what == "axis") {
            std::string name;
            if (!(line >> name >> e.value)) return bad();
            e.axis = name == "LX" ? 0 : name == "LY" ? 1 : name == "RX" ? 2 : name == "RY" ? 3 : -1;
            if (e.axis < 0) return bad();
            e.what = What::axis, g_events.push_back(e);
        } else {
            std::string name;
            if (!(line >> name) || !source(name, e.src)) return bad();
            if (what == "down") e.what = What::down, g_events.push_back(e);
            else if (what == "up") e.what = What::up, g_events.push_back(e);
            else if (what == "tap") {
                long us = 0;
                if (!(line >> us) || us <= 0) return bad();
                e.what = What::down, g_events.push_back(e);
                e.what = What::up, e.at_us += us, g_events.push_back(e);
            } else return bad();
        }
    }
    std::stable_sort(g_events.begin(), g_events.end(), [](const Event &a, const Event &b) { return a.at_us < b.at_us; });
    g_active = true;
    return true;
}

bool active() { return g_active; }

void start_clock(void (*on_change)()) {
    if (!g_active || g_started) return;
    g_started = true;
    for (const Event &e : g_events) {
        if (e.at_us) break;
        run(e);
        on_change();
    }
    if (!g_events.empty() && g_events.back().at_us)
        g_thread = std::thread(thread, Clock::now(), on_change);
}

void set_frame(std::uint64_t frame) { g_frame = frame; }

void stop() {
    g_stop = true;
    if (g_thread.joinable()) g_thread.join();
    g_keys.clear();
    g_events.clear();
    g_holds.clear();
    for (Slot &s : g_slot) s = {};
    g_started = false;
    g_active = false;
    g_frame = 0;
    g_stop = false;
}

void add_press(int slot, std::uint64_t frame, std::uint32_t frames, std::uint16_t ps2) {
    using namespace bind;
    Hold h{slot, frame, frames, {}};
    static constexpr std::pair<int, std::uint16_t> kButtons[] = {{B_SELECT, X_BACK}, {B_L3, X_LS},   {B_R3, X_RS},      {B_START, X_START}, {B_UP, X_DUP},   {B_RIGHT, X_DRIGHT}, {B_DOWN, X_DDOWN},
                                                                {B_LEFT, X_DLEFT},  {B_L1, X_LB},   {B_R1, X_RB},      {B_TRIANGLE, X_Y},  {B_CIRCLE, X_B}, {B_CROSS, X_A},      {B_SQUARE, X_X}};
    for (const auto &[bit, mask] : kButtons)
        if (ps2 & (1u << bit)) h.pad.buttons |= mask;
    if (ps2 & (1u << B_L2)) h.pad.lt = 255;
    if (ps2 & (1u << B_R2)) h.pad.rt = 255;
    const std::lock_guard lock(g_m);
    g_holds.push_back(h);
    g_active = true;
}

void connect(int slot) {
    const std::lock_guard lock(g_m);
    g_slot[slot].connected = true;
    g_active = true;
}

bool read(int slot, bind::RawPad &out) {
    const std::lock_guard lock(g_m);
    const Slot &s = g_slot[slot];
    if (!s.connected) return false;
    out = s.pad;
    const std::uint64_t frame = g_frame;
    for (const Hold &h : g_holds)
        if (h.slot == slot && frame >= h.frame && frame < h.frame + h.frames) {
            out.buttons |= h.pad.buttons;
            out.lt = std::max(out.lt, h.pad.lt), out.rt = std::max(out.rt, h.pad.rt);
            if (h.pad.lx) out.lx = h.pad.lx;
            if (h.pad.ly) out.ly = h.pad.ly;
            if (h.pad.rx) out.rx = h.pad.rx;
            if (h.pad.ry) out.ry = h.pad.ry;
        }
    return true;
}

bool key_down(std::uint16_t vk) {
    const std::lock_guard lock(g_m);
    return std::find(g_keys.begin(), g_keys.end(), vk) != g_keys.end();
}

}
