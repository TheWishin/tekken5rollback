// SPDX-License-Identifier: GPL-3.0-or-later
#include "settings.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>

namespace ps2g {

namespace {

const char *env(const char *name) {
    const char *v = std::getenv(name);
    return v && *v ? v : nullptr;
}

void choice(const char *name, std::string &out, std::initializer_list<const char *> allowed, std::string &notes) {
    const char *v = env(name);
    if (!v) return;
    for (const char *a : allowed)
        if (out.assign(v), out == a) return;
    notes += std::string("[settings] ") + name + "=" + v + " is not understood: " + *allowed.begin() + " is used\n";
    out = *allowed.begin();
}

void flag(const char *name, bool &out, std::string &notes) {
    const char *v = env(name);
    if (!v) return;
    const std::string s = v;
    if (s == "1") out = true;
    else if (s == "0") out = false;
    else notes += std::string("[settings] ") + name + "=" + v + " is not understood: " + (out ? "1" : "0") + " is used\n";
}

void number(const char *name, int &out, int low, int high, std::string &notes) {
    const char *v = env(name);
    if (!v) return;
    char *end = nullptr;
    const long n = std::strtol(v, &end, 10);
    if (end == v || *end) notes += std::string("[settings] ") + name + "=" + v + " is not a number: " + std::to_string(out) + " is used\n";
    else out = static_cast<int>(std::clamp<long>(n, low, high));
}

}

Settings read_settings(std::string &notes) {
    Settings s;
    {
        std::string v = s.resolution;
        choice("PS2G_INTERNAL_RES", v, {"native", "lowest", "lower", "1080p", "1440p", "4k", "auto"}, notes);
        s.resolution = v;
    }
    flag("PS2G_FULLSCREEN", s.fullscreen, notes);
    choice("PS2G_ASPECT", s.aspect, {"4:3", "16:9", "stretched"}, notes);
    flag("PS2G_VSYNC", s.vsync, notes);
    choice("PS2G_FILTER", s.filter, {"smooth", "sharp"}, notes);
    {
        std::string v = s.fxaa ? "fxaa" : "off";
        choice("PS2G_AA", v, {"fxaa", "off"}, notes);
        s.fxaa = v == "fxaa";
    }
    choice("PS2G_RENDERER", s.renderer, {"auto", "vulkan", "d3d12", "d3d11", "software"}, notes);
    number("PS2G_VOLUME", s.volume, 0, 100, notes);
    flag("PS2G_AUDIO_MUTE", s.mute, notes);
    flag("PS2G_WINDOW_BACKGROUND", s.background, notes);
    flag("PS2G_FPS", s.fps, notes);
    flag("PS2G_UNLOCK_ALL", s.unlock_all, notes);
    number("PS2G_AUDIO_MS", s.audio_ms, 20, 200, notes);
    if (const char *v = env("PS2G_CONTROLS")) s.controls = v;
    if (const char *v = env("PS2G_ISO")) s.iso = v;
    if (const char *v = env("PS2G_FIGHT")) s.fight = v;
    if (const char *v = env("PS2G_CTL_DIR")) s.ctl_dir = v;
    if (const char *v = env("PS2G_LANG")) s.language = v;
    s.session = env("PS2G_NET") != nullptr;
    bool quiet = false;
    flag("PS2G_NO_DIALOGS", quiet, notes);
    s.dialogs = !quiet && !s.background;
    if (const char *v = env("PS2G_WINDOW_SIZE"))
        if (std::sscanf(v, "%dx%d", &s.width, &s.height) != 2 || s.width < 160 || s.height < 120) s.width = s.height = 0, notes += std::string("[settings] PS2G_WINDOW_SIZE=") + v + " is not understood\n";
    if (const char *v = env("PS2G_WINDOW_POS")) {
        s.placed = std::sscanf(v, "%d,%d", &s.x, &s.y) == 2;
        if (!s.placed) notes += std::string("[settings] PS2G_WINDOW_POS=") + v + " is not understood\n";
    }
    return s;
}

// The PS2 draws 448 lines; the named sizes are the first whole step that has at least that many lines. "lowest" and
// "lower" draw the 3D part of the picture at a half and at three quarters of the PS2's size; the rest stays at 1x.
int scale_of(const std::string &resolution, int screen_height, bool integrated) {
    const auto at_least = [](int lines) { return std::clamp((lines + 447) / 448, 1, 8); };
    if (resolution == "1080p") return at_least(1080);
    if (resolution == "1440p") return at_least(1440);
    if (resolution == "4k") return at_least(2160);
    if (resolution == "auto") return std::min(at_least(screen_height > 0 ? screen_height : 1080), integrated ? at_least(1080) : 5);
    return 1;
}

std::string scale_text(const std::string &resolution, int screen_height, bool integrated) {
    if (resolution == "lowest") return "0.5";
    if (resolution == "lower") return "0.75";
    return std::to_string(scale_of(resolution, screen_height, integrated));
}

}
