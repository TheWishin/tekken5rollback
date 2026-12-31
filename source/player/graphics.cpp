// SPDX-License-Identifier: GPL-3.0-or-later
#include "graphics.hpp"
#include "settings.hpp"
#include "video.hpp"
#include "coregs/profile.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cwctype>
#include <iterator>
#include <thread>
#include <vector>

namespace ps2g::graphics {
namespace {
namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

fs::path folder;
std::wstring folder_id;

double seconds_since(Clock::time_point from) { return std::chrono::duration<double>(Clock::now() - from).count(); }

// The big programs are compiled by one process of this folder at a time. One that died in the middle gives its
// turn back by itself.
class Turn {
public:
    Turn() : handle_(CreateMutexW(nullptr, FALSE, (L"Local\\ps2g-graphics-" + folder_id).c_str())) {}
    ~Turn() {
        release();
        if (handle_) CloseHandle(handle_);
    }
    bool take(DWORD wait_ms) {
        if (!handle_) return true;
        const auto got = WaitForSingleObject(handle_, wait_ms);
        return mine_ = got == WAIT_OBJECT_0 || got == WAIT_ABANDONED;
    }
    void release() {
        if (mine_) ReleaseMutex(handle_);
        mine_ = false;
    }
private:
    HANDLE handle_;
    bool mine_ = false;
};

// Exists as long as a game of this folder runs.
std::wstring game_name() { return L"Local\\ps2g-playing-" + folder_id; }
bool game_runs() {
    const HANDLE h = OpenMutexW(SYNCHRONIZE, FALSE, game_name().c_str());
    if (h) CloseHandle(h);
    return h != nullptr;
}

// The states the fights of a game draw with, noted by the renderer in test fights: which variants of its own shaders
// to compile. Only switches of the renderer. A state that is missing here is compiled when it comes up.
constexpr std::uint32_t kStatesT5[] = {
#include "shader_states_t5ps2.inc"
};
constexpr std::uint32_t kStatesTag[] = {
#include "shader_states_tag1.inc"
};

// Points and lines know the internal resolution they are drawn at: the low byte of word 30 where bit 24 is set.
coregs::GameProfile with_states(const std::string &game) {
    static std::vector<std::uint32_t> states;
    const auto fill = [](const auto &list) { states.assign(std::begin(list), std::end(list)); };
    game == "tag1" ? fill(kStatesTag) : fill(kStatesT5);
    constexpr std::size_t row = coregs::GameProfile::kShaderVariantWords;
    states.resize(states.size() / row * row);
    const char *set = std::getenv("COREGS_HW_SCALE");  // by Video::start_renderer
    const auto scale = std::uint32_t(set ? std::max(std::atoi(set), 1) : 0);  // "0.5": points and lines at 1x
    for (std::size_t i = 30; scale && i < states.size(); i += row)
        if (states[i] & 0x1000000) states[i] = (states[i] & ~0xffu) | scale;
    coregs::GameProfile profile;
    profile.known_shader_variants = states.data();
    profile.known_shader_variant_words = states.size();
    return profile;
}

// The renderer writes its cache together with the list of states it prepared. With no list that is the big programs
// alone, at once; the list of earlier sessions is put back.
void keep_programs(Video &video) {
    std::error_code ec;
    const auto list = folder / "variants.bin", aside = folder / "variants.keep";
    fs::rename(list, aside, ec);
    std::string why;
    if (!video.renderer().prepare_shaders([](std::size_t, std::size_t) {}, why)) std::printf("[graphics] not kept: %s\n", why.c_str());
    if (fs::exists(aside, ec)) fs::rename(aside, list, ec);
}

} // namespace

void use_folder(const fs::path &root) {
    folder = (root / "game" / "graphics").lexically_normal();
    std::uint64_t hash = 14695981039346656037ull;
    for (const wchar_t c : folder.wstring()) hash = (hash ^ std::uint64_t(std::towlower(c))) * 1099511628211ull;
    folder_id = std::to_wstring(hash);
    if (!std::getenv("COREGS_HW_SHADER_CACHE")) _wputenv_s(L"COREGS_HW_SHADER_CACHE", folder.c_str());
}

bool open(Video &video, const Settings &settings) {
    if (video.software()) return true;
    static const HANDLE running = CreateMutexW(nullptr, FALSE, game_name().c_str());  // goes with this process
    (void)running;
    const auto from = Clock::now();
    Turn turn;
    if (!turn.take(0)) {
        std::puts("[graphics] a preparation runs: waiting for its drawing programs");
        turn.take(150000);
    }
    const double waited = seconds_since(from);
    if (!video.start_renderer(settings)) return false;
    const double took = seconds_since(from) - waited;
    std::printf("[graphics] ready after %.1f s, %.1f s of that waited\n", waited + took, waited);
    // The launcher ends a game without a goodbye, so what took this long is kept at once.
    if (took > 3) keep_programs(video);
    return true;
}

int prepare(Video &video, Settings settings, const std::string &game) {
    const auto from = Clock::now();
    if (settings.renderer == "software") {
        std::puts("[prepare] ok: the software renderer needs nothing");
        return 0;
    }
    settings.hidden = settings.background = true;
    settings.fullscreen = settings.fps = false;
    settings.session = false;
    settings.fight.clear();
    settings.ctl_dir.clear();
    long limit = 180;
    if (const char *v = std::getenv("PS2G_PREPARE_LIMIT"); v && std::atol(v) > 0) limit = std::atol(v);
    static std::atomic<bool> programs{true};
    // A compile cannot be interrupted, so somebody else watches the clock and makes room for a game: that one waits
    // for the big programs (at its own priority then) and does without the rest until the next time.
    std::thread([from, limit] {
        int said = 5;
        for (DWORD now = 0;; std::this_thread::sleep_for(std::chrono::milliseconds(200))) {
            const bool game = game_runs();
            if (game && !programs) {
                std::puts("[prepare] stopped: a game runs");
                TerminateProcess(GetCurrentProcess(), kGameRuns);
            }
            // The driver tells nothing about how far it is: the time does, half of the way after 20 s.
            if (const int done = 60 - int(3300.0 / (60.0 + 3.0 * seconds_since(from))); programs && done > said)
                std::printf("[prepare] %d\n", said = done);
            const DWORD wish = game ? NORMAL_PRIORITY_CLASS : BELOW_NORMAL_PRIORITY_CLASS;
            if (wish != now) SetPriorityClass(GetCurrentProcess(), now = wish);
            if (seconds_since(from) > double(limit)) {
                std::printf("[prepare] stopped: not ready after %ld s\n", limit);
                TerminateProcess(GetCurrentProcess(), kTooLong);
            }
        }
    }).detach();
    std::puts("[prepare] 5");
    if (!video.start(settings, "prepare")) return kNoGraphics;
    _putenv_s("COREGS_HW_SHADER_PREPARE", "1");  // the states are compiled below, not by the renderer's own worker
    Turn turn;
    turn.take(DWORD(limit) * 1000);
    Settings any_size = settings;  // the big programs draw every size: "Auto" tries out the card when they are there
    if (any_size.resolution == "auto") any_size.resolution = "native";
    if (!video.start_renderer(any_size)) return kNoGraphics;
    if (seconds_since(from) > 3) keep_programs(video);
    std::printf("[prepare] 60\n[prepare] drawing programs after %.1f s\n", seconds_since(from));
    programs = false;
    turn.release();
    // The list of states belongs to a renderer from its start.
    video.stop_renderer();
    const auto profile = with_states(game);
    if (!video.start_renderer(settings, &profile)) return kNoGraphics;
    std::string why;
    const bool all = video.renderer().prepare_shaders([](std::size_t done, std::size_t total) {
        if (total) std::printf("[prepare] %zu\n", 60 + 40 * done / total);
    }, why);
    std::printf("[prepare] ok after %.1f s%s%s\n", seconds_since(from), all ? "" : ": ", all ? "" : why.c_str());
    return 0;
}

} // namespace ps2g::graphics
