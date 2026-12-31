// SPDX-License-Identifier: GPL-3.0-or-later
// The SDL thread owns the HWND. After attachment only the GS thread submits work
// to IronGS, including resize requests and readbacks of the composed picture.
#include "video.hpp"
#include "measure.hpp"
#include "settings.hpp"
#include "irongs_observer.hpp"
#include "coregs/caps.h"
#include "ps2/system.hpp"
#include "gs/wide.hpp"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace ps2g {
namespace {

bool error(const char *where, const char *detail = nullptr) {
    std::fprintf(stderr, "[video] %s failed: %s\n", where, detail ? detail : SDL_GetError());
    return false;
}

// Does the card the renderer is going to use share the processor's memory? (the renderer's own order and rules)
bool integrated_graphics(const std::string &renderer) {
    namespace caps = coregs::caps;
    caps::Api asked;
    if (caps::parse(renderer, asked)) {
        const caps::Report report = caps::probe(asked);
        const caps::Adapter *card = report.best();
        return card && card->integrated;
    }
    for (const caps::Api api : caps::kAutomaticOrder) {
        const caps::Report report = caps::probe(api);
        if (const caps::Adapter *card = report.best()) return card->integrated;
    }
    return false;
}

constexpr double kNarrow = 4.0 / 3.0, kWide = 16.0 / 9.0;
constexpr int kOldPictures = 2;  // drawn before a change and shown after it

// Some of the picture is brighter than nearly black (every 16th pixel is looked at).
bool not_black(const std::vector<std::uint32_t> &pixels) {
    std::size_t bright = 0;
    for (std::size_t i = 0; i < pixels.size(); i += 16)
        bright += (pixels[i] & 0xffu) > 24 || (pixels[i] >> 8 & 0xffu) > 24 || (pixels[i] >> 16 & 0xffu) > 24;
    return bright * 16 * 1000 > pixels.size();
}

} // namespace

bool Video::start(const Settings &s, const char *title) {
    background_ = s.background;
    SDL_SetHint(SDL_HINT_VIDEO_MINIMIZE_ON_FOCUS_LOSS, "0");
    if (background_) {
        SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "0");
        SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_RAISED, "0");
        SDL_SetHint(SDL_HINT_WINDOW_ALLOW_TOPMOST, "0");
    }
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) return error("SDL video");
    SDL_Rect work{};
    if (!SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &work)) work = {0, 0, 1280, 720};
    wide_ = shown_wide_ = s.aspect != "4:3";
    ps2::gs::wide::want(s.aspect == "16:9");
    const double aspect = wide_ ? kWide : kNarrow;
    const int h = s.height ? s.height : std::min({1344, work.h * 9 / 10, int(work.w * 0.9 / aspect)});
    const int w = s.width ? s.width : int(h * aspect);
    SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (background_) flags |= SDL_WINDOW_NOT_FOCUSABLE | SDL_WINDOW_UTILITY;
    window_ = SDL_CreateWindow(title, w, h, flags);
    if (!window_) return error("window creation");
    hwnd_ = SDL_GetPointerProperty(SDL_GetWindowProperties(window_), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr);
    if (!hwnd_) return error("native window");
    if (background_) {
        const auto hwnd = static_cast<HWND>(hwnd_);
        SetWindowLongPtrW(hwnd, GWL_EXSTYLE, GetWindowLongPtrW(hwnd, GWL_EXSTYLE) | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW);
    }
    if (s.placed || background_) {
        if (!SDL_SetWindowPosition(window_, s.placed ? s.x : -12000, s.placed ? s.y : -12000))
            return error("window placement");
    }
    match_ = s.session || !s.fight.empty() || !s.ctl_dir.empty();
    if (!s.hidden) {
        loading_.show(hwnd_, match_);
        covered_ = loading_.visible();
        if (!SDL_ShowWindow(window_)) return error("show window");
        if (s.fullscreen) toggle_fullscreen();
        SDL_SyncWindow(window_);
    }
    display_changed();
    size_changed();
    loading_.paint();

    if (s.renderer == "software") {
        software_ = true;
        smooth_ = s.filter == "smooth";
        std::puts("[video] software GS, native resolution");
        return true;
    }
    t5::set_renderer_switches();
    if (s.renderer != "auto") _putenv_s("COREGS_HW_API", s.renderer.c_str());
    _putenv_s("COREGS_PRESENT_MODE", s.vsync ? "mailbox" : "immediate");
    _putenv_s("COREGS_CORE2_PRESENT_FILTER", s.filter == "sharp" ? "lanczos" : "bilinear");
    _putenv_s("COREGS_HW_POSTFX", s.fxaa ? "fxaa" : "");
    const SDL_DisplayMode *mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window_));
    screen_height_ = mode ? mode->h : work.h;
    return true;
}

bool Video::start_renderer(const Settings &s, const coregs::GameProfile *profile) {
    if (software_) return true;
    const bool any_api = s.renderer == "auto" && !std::getenv("COREGS_HW_API");
    if (any_api) {
        if (const std::string first = automatic_api(); !first.empty()) {
            std::printf("[video] AMD on Windows: %s first\n", first.c_str());
            _putenv_s("COREGS_HW_API", first.c_str());
        }
    }
    const bool integrated = s.resolution == "auto" && integrated_graphics(s.renderer);
    std::string scale = scale_text(s.resolution, screen_height_, integrated);
    if (integrated) std::puts("[video] integrated graphics: Auto stops at the 1080p step");
    if (s.resolution == "auto") {
        const int wanted = scale_of(s.resolution, screen_height_, integrated);
        Measured card = measure_card(wanted);
        if (any_api && card.api != "d3d11" && auto_scale(wanted, card.ms) < wanted && has_direct3d11()) {
            _putenv_s("COREGS_HW_API", "d3d11");  // a weak card: perhaps it is faster the other way
            const Measured other = measure_card(wanted);
            if (other.ms > 0 && other.ms < card.ms * 0.85) card = other;
            else _putenv_s("COREGS_HW_API", "");
        }
        const double fits = auto_scale(wanted, card.ms);
        if (fits < wanted) std::printf("[video] Auto: %dx fits the screen, %gx is what this card draws in time\n", wanted, fits);
        scale = size_text(fits);
    }
    _putenv_s("COREGS_HW_SCALE", scale.c_str());
    if (open_renderer(scale, s, profile)) return true;
    if (s.renderer != "auto") return false;
    // The automatic choice can name an interface that has a device but cannot show a picture in this window (Direct3D 11
    // under Wine without shared textures, a broken driver). The others get their turn before the game gives up.
    const std::string failed = renderer_ ? renderer_->device_report().api : std::string();
    for (const char *api : {"vulkan", "d3d12", "d3d11"}) {
        if (failed == api) continue;
        renderer_.reset();
        std::printf("[video] %s could not show a picture: trying %s\n", failed.empty() ? "the automatic choice" : failed.c_str(), api);
        _putenv_s("COREGS_HW_API", api);
        if (open_renderer(scale, s, profile)) return true;
    }
    return false;
}

bool Video::open_renderer(const std::string &scale, const Settings &s, const coregs::GameProfile *profile) {
    coregs::Options options;
    try {
        options = coregs::parse_options([](const char *name) { return std::getenv(name); });
    } catch (const coregs::OptionError &e) {
        return error("IronGS options", e.what());
    }
    renderer_ = std::make_unique<coregs::Renderer>();
    if (profile) renderer_->set_profile(*profile);
    std::string why;
    if (!renderer_->init(options, why)) return error("IronGS initialization", why.c_str());
    // The main thread may note another size at any time: that one comes with the first picture.
    const auto size = pending_size_.exchange(0);
    const int w = size ? int(size >> 32) : 640, h = size ? int(std::uint32_t(size)) : 480;
    if (!renderer_->attach_window(hwnd_, w, h, why)) return error("IronGS surface", why.c_str());
    renderer_->set_display_aspect(true, shown_wide_ ? 1777778u : 1333333u);
    const auto &device = renderer_->device_report();
    std::printf("[video] %s, %s, scale %sx, aspect %s, anti-aliasing %s, requested %s\n", device.device_name.c_str(),
                device.api.c_str(), scale.c_str(), s.aspect.c_str(), s.fxaa ? "fxaa" : "off", s.vsync ? "mailbox" : "immediate");
    return true;
}

void Video::stop_renderer() {
    if (renderer_) {
        if (renderer_->has_window()) {
            renderer_->wait_idle();
            const auto stats = renderer_->stats();
            std::printf("[video] mode=%s presents=%llu shown=%llu failed=%llu\n", stats.present_method,
                        static_cast<unsigned long long>(stats.presents), static_cast<unsigned long long>(stats.presents_shown),
                        static_cast<unsigned long long>(stats.presents_failed));
            renderer_->detach_window();
        }
        renderer_.reset();
    }
}

void Video::stop() {
    loading_.hide();
    stop_renderer();
    if (window_) SDL_DestroyWindow(window_);
    window_ = nullptr;
    hwnd_ = nullptr;
}

void Video::display_changed() {
    const SDL_DisplayMode *mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window_));
    if (mode && refresh_.exchange(mode->refresh_rate) != mode->refresh_rate)
        std::printf("[video] display %dx%d %.3f Hz\n", mode->w, mode->h, mode->refresh_rate);
}

void Video::size_changed() {
    int w = 0, h = 0;
    if (!SDL_GetWindowSizeInPixels(window_, &w, &h) || w <= 0 || h <= 0) return;
    if (last_w_ == w && last_h_ == h) return;
    last_w_ = w;
    last_h_ = h;
    pending_size_ = (std::uint64_t(w) << 32) | std::uint32_t(h);
    std::printf("[video] client %dx%d\n", w, h);
}

void Video::toggle_fullscreen() {
    if (background_) {
        // Exercise the border and swapchain changes off screen. SDL desktop
        // fullscreen would move the test onto the owner's primary display.
        if (!fullscreen_) SDL_GetWindowSize(window_, &restore_w_, &restore_h_);
        const auto *mode = SDL_GetCurrentDisplayMode(SDL_GetPrimaryDisplay());
        if (!mode || !SDL_SetWindowBordered(window_, fullscreen_) ||
            !SDL_SetWindowSize(window_, fullscreen_ ? restore_w_ : mode->w, fullscreen_ ? restore_h_ : mode->h)) {
            error("background borderless window");
            return;
        }
    } else if (!SDL_SetWindowFullscreen(window_, !fullscreen_)) {
        error("fullscreen");
        return;
    }
    fullscreen_ = !fullscreen_;
    std::printf("[video] %s%s\n", background_ ? "offscreen " : "", fullscreen_ ? "borderless" : "windowed");
}

void Video::toggle_wide() {
    const bool wide = !wide_;
    // A window that fits the picture goes on fitting it.
    int w = 0, h = 0;
    if (!fullscreen_ && !(SDL_GetWindowFlags(window_) & SDL_WINDOW_MAXIMIZED) && SDL_GetWindowSize(window_, &w, &h) &&
        std::abs(w - h * (wide ? kNarrow : kWide)) <= 8)
        SDL_SetWindowSize(window_, int(h * (wide ? kWide : kNarrow)), h);
    ps2::gs::wide::want(wide);
    wide_ = wide;
    std::printf("[video] picture %s\n", wide ? "16:9" : "4:3");
}

void Video::minimize() {
    if (background_) ShowWindow(static_cast<HWND>(hwnd_), SW_SHOWMINNOACTIVE);
    else SDL_MinimizeWindow(window_);
}

void Video::restore() {
    if (background_) ShowWindow(static_cast<HWND>(hwnd_), SW_SHOWNOACTIVATE);
    else SDL_RestoreWindow(window_);
}

bool Video::event(const SDL_Event &event) {
    if (event.type == SDL_EVENT_QUIT) return false;
    if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat &&
        (event.key.key == SDLK_F11 || (event.key.key == SDLK_RETURN && (event.key.mod & SDL_KMOD_ALT))))
        toggle_fullscreen();
    if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat && event.key.key == SDLK_F9) toggle_wide();
    if (event.type < SDL_EVENT_WINDOW_FIRST || event.type > SDL_EVENT_WINDOW_LAST ||
        event.window.windowID != SDL_GetWindowID(window_)) return true;
    switch (event.type) {
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED: return false;
    case SDL_EVENT_WINDOW_MINIMIZED:
        if (!minimized_.exchange(true)) std::puts("[video] minimized");
        break;
    case SDL_EVENT_WINDOW_RESTORED:
        if (minimized_.exchange(false)) std::puts("[video] restored");
        size_changed();
        break;
    case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
    case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
        display_changed();
        size_changed();
        break;
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
    case SDL_EVENT_WINDOW_RESIZED:
        size_changed();
        break;
    }
    return true;
}

void Video::tick() {
    if (covered_ || !loading_.visible()) return;
    loading_.hide();
    std::puts("[video] first picture");
}

bool Video::uncover(std::uint64_t frame, const std::function<bool()> &visible) {
    if (!covered_ || match_ || pictures_ || frame > 1800) return true;
    return frame % 6 == 0 && visible();
}

void Video::follow_shape() {
    if (shown_wide_ == wide_) {
        until_shape_ = kOldPictures;
        return;
    }
    if (--until_shape_ > 0) return;
    shown_wide_ = !shown_wide_;
    if (renderer_) renderer_->set_display_aspect(true, shown_wide_ ? 1777778u : 1333333u);
}

void Video::present(std::uint64_t frame, coregs::PresentPhase phase) {
    follow_shape();
    if (minimized_) return;
    if (!uncover(frame, [&] {
            coregs::ScanoutRequest picture;
            picture.phase = phase;
            return renderer_->scanout(picture) && not_black(picture.pixels);
        })) return;
    if (const auto size = pending_size_.exchange(0))
        renderer_->resize_window(std::uint32_t(size >> 32), std::uint32_t(size));
    renderer_->present(phase);
    shown();
}

static bool save_png(std::uint64_t frame, const std::string &path, std::uint32_t *pixels,
                     std::uint32_t width, std::uint32_t height) {
    auto *surface = SDL_CreateSurfaceFrom(int(width), int(height), SDL_PIXELFORMAT_RGBA32, pixels, int(width * 4));
    if (!surface) return error("capture surface");
    const bool saved = SDL_SavePNG(surface, path.c_str());
    SDL_DestroySurface(surface);
    if (!saved) return error("save PNG");
    std::printf("[video] captured frame %llu (%ux%u)\n", static_cast<unsigned long long>(frame), width, height);
    return true;
}

bool Video::capture(std::uint64_t frame, const std::string &path, coregs::PresentPhase phase) {
    coregs::ScanoutRequest request;
    request.phase = phase;
    if (!renderer_->scanout(request) || !request.width || !request.height)
        return error("capture", "no composed image");
    for (auto &pixel : request.pixels) pixel |= 0xff000000u;
    return save_png(frame, path, request.pixels.data(), request.width, request.height);
}

// Single-threaded engine path. GDI consumes a top-down bitmap directly without
// requiring another graphics API or sharing the SDL event thread's surfaces.
void Video::software_frame(std::uint64_t frame, const std::string &shot) {
    follow_shape();
    if (minimized_ && shot.empty()) return;
    std::uint32_t w = 0, h = 0;
    const bool valid = ps2::copy_frame(pixels_, w, h);
    if (valid && !shot.empty()) save_png(frame, shot, pixels_.data(), w, h);
    if (!uncover(frame, [&] { return valid && not_black(pixels_); })) return;
    HWND hwnd = static_cast<HWND>(hwnd_);
    RECT rect;
    if (!GetClientRect(hwnd, &rect) || !rect.right || !rect.bottom) return;
    HDC dc = GetDC(hwnd);
    if (!dc) return;
    const double aspect = shown_wide_ ? kWide : kNarrow;
    const int width = std::min(int(rect.right), int(rect.bottom * aspect));
    const int height = std::min(int(rect.bottom), int(rect.right / aspect));
    const int x = (rect.right - width) / 2, y = (rect.bottom - height) / 2;
    if (valid) {
        for (auto &pixel : pixels_)
            pixel = (pixel & 0xff00ff00u) | ((pixel & 255u) << 16) | ((pixel >> 16) & 255u);
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = LONG(w);
        info.bmiHeader.biHeight = -LONG(h);
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        SetStretchBltMode(dc, smooth_ ? HALFTONE : COLORONCOLOR);
        if (smooth_) SetBrushOrgEx(dc, 0, 0, nullptr);
        StretchDIBits(dc, x, y, width, height, 0, 0, int(w), int(h), pixels_.data(), &info, DIB_RGB_COLORS, SRCCOPY);
        ExcludeClipRect(dc, x, y, x + width, y + height);
    }
    PatBlt(dc, 0, 0, rect.right, rect.bottom, BLACKNESS);
    SelectClipRgn(dc, nullptr);
    ReleaseDC(hwnd, dc);
    shown();
}

} // namespace ps2g
