// SPDX-License-Identifier: GPL-3.0-or-later
#include "loading.hpp"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <memory>

namespace ps2g {
namespace {

constexpr wchar_t kClass[] = L"PS2GLoading";
constexpr COLORREF kGround = RGB(14, 15, 20), kBig = RGB(240, 240, 244), kSmall = RGB(170, 174, 186),
                   kTrack = RGB(40, 43, 54), kBar = RGB(208, 58, 48);
constexpr UINT kTick = 40;          // ms between two steps of the bar
constexpr DWORD kRound = 1800;      // ms the bar needs from one end to the other

struct View {
    std::wstring big, small_line;
    RECT bar{};
    UINT dpi = 0;
};

// The fonts Windows itself brings for these scripts; Segoe UI has neither kana nor hangul of its own.
const wchar_t *font_of(const std::wstring &text) {
    for (const wchar_t c : text)
        if ((c >= 0xAC00 && c <= 0xD7A3) || (c >= 0x1100 && c <= 0x11FF)) return L"Malgun Gothic";
    for (const wchar_t c : text)
        if (c >= 0x2E80 && c <= 0x9FFF) return L"Yu Gothic UI";
    return L"Segoe UI";
}

HFONT font(const wchar_t *face, int height, int weight) {
    return CreateFontW(-height, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                       CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, face);
}

// Height of the text in a box `width` wide, and its widest line.
SIZE measure(HDC dc, HFONT f, const std::wstring &text, int width) {
    const auto old = SelectObject(dc, f);
    RECT r{0, 0, width, 0};
    DrawTextW(dc, text.c_str(), int(text.size()), &r, DT_CALCRECT | DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);
    SelectObject(dc, old);
    return {r.right, r.bottom};
}

UINT dpi_of(HWND window) {
    // PS2G_TEST_DPI: a test looks at the 150 % picture on a 100 % screen.
    wchar_t text[16];
    if (const DWORD n = GetEnvironmentVariableW(L"PS2G_TEST_DPI", text, 16); n && n < 16)
        if (const int v = _wtoi(text); v >= 96 && v <= 480) return UINT(v);
    const UINT dpi = GetDpiForWindow(window);
    return dpi ? dpi : 96;
}

void fill(HDC dc, const RECT &r, COLORREF color) {
    SetDCBrushColor(dc, color);
    FillRect(dc, &r, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}

void draw_bar(HDC dc, const RECT &bar) {
    fill(dc, bar, kTrack);
    const int width = bar.right - bar.left, piece = width / 4;
    // there and back again
    const DWORD at = GetTickCount() % (2 * kRound);
    const int x = int(std::int64_t(width - piece) * (at < kRound ? at : 2 * kRound - at) / kRound);
    fill(dc, {bar.left + x, bar.top, bar.left + x + piece, bar.bottom}, kBar);
}

void draw(HWND window, HDC dc, View &v) {
    RECT client;
    GetClientRect(window, &client);
    const int w = client.right, h = client.bottom, dpi = int(v.dpi = dpi_of(window));
    fill(dc, client, kGround);
    // The text grows with the window and with the player's DPI, and always fits into nine tenths of the width.
    const int room = std::max(1, w * 9 / 10);
    int size = std::max(h / 20, MulDiv(24, dpi, 96));
    HFONT big{}, small_font{};
    SIZE a{}, b{};
    for (;; size = size * 9 / 10) {
        big = font(font_of(v.big), size, FW_SEMIBOLD);
        small_font = font(font_of(v.small_line), std::max(9, size * 11 / 20), FW_NORMAL);
        a = measure(dc, big, v.big, room), b = measure(dc, small_font, v.small_line, room);
        if ((a.cx <= room && b.cx <= room && a.cy + b.cy + 2 * size <= h) || size <= 14) break;
        DeleteObject(big), DeleteObject(small_font);
    }
    const int gap = size * 3 / 5, thick = std::max(4, size / 7);
    int y = (h - (a.cy + b.cy + 3 * gap + thick)) / 2;
    SetBkMode(dc, TRANSPARENT);
    const auto line = [&](HFONT f, COLORREF color, const std::wstring &text, int height) {
        const auto old = SelectObject(dc, f);
        SetTextColor(dc, color);
        RECT r{(w - room) / 2, y, (w + room) / 2, y + height};
        DrawTextW(dc, text.c_str(), int(text.size()), &r, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX | DT_NOCLIP);
        SelectObject(dc, old);
        y += height;
    };
    line(big, kBig, v.big, a.cy);
    y += gap;
    line(small_font, kSmall, v.small_line, b.cy);
    y += 2 * gap;
    const int length = std::min(room, size * 11);
    v.bar = {(w - length) / 2, y, (w + length) / 2, y + thick};
    draw_bar(dc, v.bar);
    DeleteObject(big), DeleteObject(small_font);
}

// The size of the game window (fullscreen too) or the DPI changed: true, and the picture is drawn again.
bool follow(HWND window, const View &v) {
    RECT want{}, have{};
    GetClientRect(GetParent(window), &want);
    GetClientRect(window, &have);
    if (want.right <= 0 || want.bottom <= 0) return false;      // minimized
    const bool size = want.right != have.right || want.bottom != have.bottom;
    if (!size && v.dpi == dpi_of(window)) return false;
    if (size) SetWindowPos(window, HWND_TOP, 0, 0, want.right, want.bottom, SWP_NOACTIVATE);
    InvalidateRect(window, nullptr, FALSE);
    return true;
}

LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    auto *v = reinterpret_cast<View *>(GetWindowLongPtrW(window, GWLP_USERDATA));
    switch (message) {
    case WM_NCHITTEST: return HTTRANSPARENT;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_ERASEBKGND: return 1;
    case WM_TIMER:
        // The timer also runs while the player drags an edge of the window (SDL's events wait then).
        if (!v || follow(window, *v)) return 0;
        if (const HDC dc = GetDC(window)) {
            draw_bar(dc, v->bar);
            ReleaseDC(window, dc);
        }
        return 0;
    case WM_PRINTCLIENT:
        if (v) draw(window, reinterpret_cast<HDC>(wp), *v);
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        const HDC dc = BeginPaint(window, &ps);
        RECT client;
        GetClientRect(window, &client);
        // off screen first: a size change must not flicker
        const HDC back = CreateCompatibleDC(dc);
        const HBITMAP picture = CreateCompatibleBitmap(dc, std::max(1L, client.right), std::max(1L, client.bottom));
        if (v && back && picture) {
            const auto old = SelectObject(back, picture);
            draw(window, back, *v);
            BitBlt(dc, 0, 0, client.right, client.bottom, back, 0, 0, SRCCOPY);
            SelectObject(back, old);
        }
        DeleteObject(picture);
        DeleteDC(back);
        EndPaint(window, &ps);
        return 0;
    }
    case WM_NCDESTROY:
        SetWindowLongPtrW(window, GWLP_USERDATA, 0);
        delete v;
        break;
    }
    return DefWindowProcW(window, message, wp, lp);
}

std::wstring environment(const wchar_t *name) {
    std::wstring text(1024, L'\0');
    const DWORD n = GetEnvironmentVariableW(name, text.data(), DWORD(text.size()));
    text.resize(n < text.size() ? n : 0);
    return text;
}

} // namespace

void loading_lines(std::wstring text, bool match, std::wstring &big, std::wstring &small_line) {
    for (auto at = text.find(L"\\n"); at != std::wstring::npos; at = text.find(L"\\n")) text.replace(at, 2, L"\n");
    std::erase(text, L'\r');
    const auto cut = text.find(L'\n');
    big = text.substr(0, cut);
    small_line = cut == std::wstring::npos ? L"" : text.substr(cut + 1);
    if (!big.empty()) return;
    big = match ? L"Loading the match..." : L"Starting the game...";
    small_line = L"This can take up to a minute. Please keep this window open.";
}

void Loading::show(void *parent, bool match) {
    if (window_) return;
    const auto instance = GetModuleHandleW(nullptr);
    WNDCLASSW wc{};
    wc.lpfnWndProc = procedure;
    wc.hInstance = instance;
    wc.lpszClassName = kClass;
    wc.style = CS_HREDRAW | CS_VREDRAW;
    RegisterClassW(&wc);            // a second time it fails, and that is fine
    auto view = std::make_unique<View>();
    loading_lines(environment(L"PS2G_LOADING_TEXT"), match, view->big, view->small_line);
    RECT r{};
    GetClientRect(static_cast<HWND>(parent), &r);
    // disabled: the mouse belongs to the game window below it
    const HWND window = CreateWindowExW(WS_EX_NOPARENTNOTIFY | WS_EX_NOACTIVATE, kClass, L"", WS_CHILD | WS_DISABLED,
                                        0, 0, r.right, r.bottom, static_cast<HWND>(parent), nullptr, instance, nullptr);
    if (!window) {
        std::fprintf(stderr, "[loading] no loading text: window error %lu\n", GetLastError());
        return;
    }
    SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(view.release()));
    window_ = window;
    SetTimer(window, 1, kTick, nullptr);
    ShowWindow(window, SW_SHOWNA);
}

void Loading::paint() {
    if (!window_) return;
    const auto window = static_cast<HWND>(window_);
    if (const auto *v = reinterpret_cast<View *>(GetWindowLongPtrW(window, GWLP_USERDATA))) follow(window, *v);
    UpdateWindow(window);
}

void Loading::hide() {
    if (!window_) return;
    const HWND parent = GetParent(static_cast<HWND>(window_));
    DestroyWindow(static_cast<HWND>(window_));
    window_ = nullptr;
    // Windows keeps the last GDI picture of a window behind the renderer's: black there, so that the text can never
    // shine through later (a new swapchain, a new size).
    if (const HDC dc = parent ? GetDC(parent) : nullptr) {
        RECT all{};
        GetClientRect(parent, &all);
        FillRect(dc, &all, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
        ReleaseDC(parent, dc);
    }
}

} // namespace ps2g
