// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "loading.hpp"
#include "coregs/coregs.h"
#include <SDL3/SDL.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace ps2g {

struct Settings;

class Video {
public:
    // Window and event handling belong to the main thread. Stop after joining the GS thread.
    bool start(const Settings &settings, const char *title);
    // The renderer for that window, on any thread while the main one keeps handling events: a first start on this PC
    // compiles the shaders for half a minute (player/graphics.hpp). Before everything of the GS thread below.
    bool start_renderer(const Settings &settings, const coregs::GameProfile *profile = nullptr);
    bool open_renderer(const std::string &scale, const Settings &s, const coregs::GameProfile *profile);
    void stop_renderer();
    void stop();
    bool event(const SDL_Event &event);  // false requests a clean shutdown
    void tick();    // main thread, with every round of the events: takes the loading text away
    void toggle_fullscreen();
    void toggle_wide();  // F9: 4:3 and the wider view
    void minimize();
    void restore();
    SDL_Window *window() const { return window_; }
    void *hwnd() const { return hwnd_; }
    bool minimized() const { return minimized_.load(); }
    float refresh_hz() const { return refresh_.load(); }

    // GS thread. Capture before presenting, while the current field is still available.
    coregs::Renderer &renderer() { return *renderer_; }
    void present(std::uint64_t frame, coregs::PresentPhase phase);
    bool capture(std::uint64_t frame, const std::string &path, coregs::PresentPhase phase);
    bool software() const { return software_; }
    void software_frame(std::uint64_t frame, const std::string &shot);

private:
    // Drawing thread: is this the time to show a picture? Until the first one the window says that the game loads.
    bool uncover(std::uint64_t frame, const std::function<bool()> &visible);
    void shown() { if (covered_ && ++pictures_ >= 2) covered_ = false; }
    // Drawing thread: the shape of the picture follows a change of the drawing after the last old picture.
    void follow_shape();
    void display_changed();
    void size_changed();
    SDL_Window *window_ = nullptr;
    void *hwnd_ = nullptr;
    std::unique_ptr<coregs::Renderer> renderer_;
    Loading loading_;
    bool match_ = false;                // a match shows nothing before its first fight frame; offline the console's black start comes first
    int pictures_ = 0;                  // drawing thread
    std::atomic<bool> covered_{false};
    bool background_ = false, fullscreen_ = false;
    int restore_w_ = 0, restore_h_ = 0;
    int last_w_ = 0, last_h_ = 0, screen_height_ = 0;
    bool software_ = false, smooth_ = true;
    std::atomic<bool> wide_{false};     // the picture is to be shown at 16:9, wider view or stretched
    bool shown_wide_ = false;           // drawing thread, like the next
    int until_shape_ = 0;
    std::vector<std::uint32_t> pixels_;
    std::atomic<bool> minimized_{false};
    std::atomic<float> refresh_{0};
    std::atomic<std::uint64_t> pending_size_{0};
};

}
