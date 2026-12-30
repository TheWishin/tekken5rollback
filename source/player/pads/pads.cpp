// SPDX-License-Identifier: GPL-3.0-or-later
// Ported from our Tekken 4 port (PS2Recomp patches 60, 99, 99c, 99t: ps2_host_pad.cpp): XInput at read time, the 1 ms
// latch for short taps, PlayStation pads as HID devices, the stable order of players. New here: every kind of pad goes
// through one latch (edges, not levels), DirectInput pads are read by this file too, and a pad plugged in for one that
// is gone takes its player.
#include "pads.hpp"

#include "bindings.hpp"
#include "fake.hpp"
#include "hid_report.hpp"
#include "order.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwctype>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#define DIRECTINPUT_VERSION 0x0800
#include <windows.h>
#include <xinput.h>  // types and constants only: the functions are loaded at run time
#include <setupapi.h>
#include <hidsdi.h>
#include <hidpi.h>
#include <dinput.h>

namespace ps2g::pads {

namespace {

using bind::RawPad;

constexpr float kDeadzone = 0.24f;  // about XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE (7849 / 32767)
constexpr int kX0 = 0, kH0 = kXInputSlots, kD0 = kXInputSlots + kHidSlots;

// What counts as "pressed" for the latch: the 16 buttons, the two triggers, the eight stick directions.
constexpr std::uint32_t kLt = 1u << 16, kRt = 1u << 17;
constexpr int kAxis0 = 18;

struct Slot {
    std::mutex m;
    bool connected = false;
    RawPad cur;
    std::uint32_t down = 0;   // digital bits of cur
    std::uint32_t rises = 0;  // bits that went down since the game last read this slot
    char name[96]{};
};

Slot g_slot[kSlots];
Options g_options;
std::atomic<bool> g_started{false}, g_stop{false};
HANDLE g_stop_event = nullptr;
std::thread g_sampler, g_scanner;
bool g_stick_dpad = true, g_hid_on = true, g_dinput_on = true;
std::atomic<std::uint32_t> g_taps{0};
std::FILE *g_log = nullptr;

std::mutex g_order_m;
order::Order<kSlots> g_order;

void say(const char *format, ...) {
    va_list args;
    va_start(args, format);
    std::vprintf(format, args);
    va_end(args);
    std::fflush(stdout);
}

bool env_off(const char *name) {
    const char *v = std::getenv(name);
    return v && std::strcmp(v, "0") == 0;
}

const char *kind_of(int slot) { return slot < kH0 ? "XInput pad" : slot < kD0 ? "PlayStation pad" : "DirectInput pad"; }
int number_of(int slot) { return (slot < kH0 ? slot : slot < kD0 ? slot - kH0 : slot - kD0) + 1; }

std::uint32_t digital(const RawPad &r, std::uint32_t before) {
    std::uint32_t d = r.buttons;
    if (r.lt > bind::kTriggerThreshold) d |= kLt;
    if (r.rt > bind::kTriggerThreshold) d |= kRt;
    return d | (bind::axisBits(r, before >> kAxis0) << kAxis0);
}

// Any thread: this is the slot's state now.
void observe(int slot, bool connected, const RawPad &raw, const char *name = nullptr) {
    Slot &s = g_slot[slot];
    bool changed = false;
    {
        const std::lock_guard lock(s.m);
        changed = s.connected != connected;
        s.connected = connected;
        if (!connected) {
            s.cur = RawPad{};
            s.down = s.rises = 0;
        } else {
            const std::uint32_t d = digital(raw, s.down);
            s.rises |= d & ~s.down;
            s.down = d;
            s.cur = raw;
            if (name && changed) std::snprintf(s.name, sizeof s.name, "%s", name);
        }
    }
    if (changed) say("[pad] %s %d %s%s%s\n", kind_of(slot), number_of(slot), connected ? "connected" : "disconnected", connected && name && *name ? ": " : "", connected && name ? name : "");
}

// Game thread: the slot's state, with every press that began since the last take, also one that is over already.
bool take(int slot, RawPad &out) {
    Slot &s = g_slot[slot];
    const std::lock_guard lock(s.m);
    if (!s.connected) return false;
    out = s.cur;
    const std::uint32_t taps = s.rises & ~s.down;
    s.rises = 0;
    if (taps) {
        g_taps.fetch_add(1, std::memory_order_relaxed);
        out.buttons = static_cast<std::uint16_t>(out.buttons | (taps & 0xFFFFu));
        if (taps & kLt) out.lt = 255;
        if (taps & kRt) out.rt = 255;
        const std::uint32_t a = taps >> kAxis0;  // LUP LDOWN LLEFT LRIGHT RUP RDOWN RLEFT RRIGHT; y up
        if (a & 1u) out.ly = 32767;
        if (a & 2u) out.ly = -32767;
        if (a & 4u) out.lx = -32767;
        if (a & 8u) out.lx = 32767;
        if (a & 16u) out.ry = 32767;
        if (a & 32u) out.ry = -32767;
        if (a & 64u) out.rx = -32767;
        if (a & 128u) out.rx = 32767;
    }
    return true;
}

bool connected(int slot) {
    Slot &s = g_slot[slot];
    const std::lock_guard lock(s.m);
    return s.connected;
}

// ---------------------------------------------------------------------------------------------------------- XInput

using GetStateFn = DWORD(WINAPI *)(DWORD, XINPUT_STATE *);
GetStateFn g_get_state = nullptr;
std::atomic<bool> g_x_there[kXInputSlots];
std::mutex g_x_poll[kXInputSlots];
HMODULE g_x_module = nullptr;

void load_xinput() {
    for (const wchar_t *dll : {L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll"})
        if (const HMODULE m = LoadLibraryExW(dll, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)) {
            g_get_state = reinterpret_cast<GetStateFn>(reinterpret_cast<void *>(GetProcAddress(m, "XInputGetState")));
            if (g_get_state) {
                g_x_module = m;
                return;
            }
            FreeLibrary(m);
        }
    say("[pad] XInput is not on this PC: Xbox pads are read through DirectInput\n");
}

void sample_xinput(int i) {
    // A game-thread poll must never publish an older report after the sampler has latched a newer one.
    const std::lock_guard lock(g_x_poll[i]);
    XINPUT_STATE xs{};
    const bool there = g_get_state && g_get_state(static_cast<DWORD>(i), &xs) == ERROR_SUCCESS;
    g_x_there[i].store(there, std::memory_order_release);
    RawPad r;
    if (there) {
        r.buttons = xs.Gamepad.wButtons;
        r.lt = xs.Gamepad.bLeftTrigger, r.rt = xs.Gamepad.bRightTrigger;
        r.lx = xs.Gamepad.sThumbLX, r.ly = xs.Gamepad.sThumbLY, r.rx = xs.Gamepad.sThumbRX, r.ry = xs.Gamepad.sThumbRY;
    }
    observe(kX0 + i, there, r);
}

// ------------------------------------------------------------------------------------------- PlayStation pads, HID

struct HidDev {
    std::atomic<bool> used{false}, dead{false}, stop{false};
    bool active = false;  // reader thread only: a first valid report has arrived
    std::thread th;
    HANDLE file = INVALID_HANDLE_VALUE, ev = nullptr;
    int index = 0, model = 0, bt = -1;
    DWORD in_len = 0;
    std::wstring path;
    char name[96]{};
    hid::CrcGate gate;
};
HidDev g_hid[kHidSlots];
std::atomic<int> g_hid_failed{0};  // PlayStation pads that could not be opened: DirectInput may have them

void hid_feed(HidDev &d, const std::uint8_t *p, std::size_t n) {
    if (!d.gate.accept(hid::crcOk(d.model, p, n))) return;
    hid::Pad pad;
    if (hid::parse(d.model, d.bt, p, n, &pad) == hid::kNoInput) return;
    RawPad r;
    r.buttons = pad.buttons, r.lt = pad.lt, r.rt = pad.rt, r.lx = pad.lx, r.ly = pad.ly, r.rx = pad.rx, r.ry = pad.ry;
    d.active = true;
    observe(kH0 + d.index, true, r, d.name);
}

// One overlapped ReadFile at a time; every report is used as it comes, so no press is missed. Nothing is ever written
// to the pad: an output or feature report would switch a Bluetooth pad's report mode.
void hid_reader(HidDev *d) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    std::vector<std::uint8_t> buf(std::max<DWORD>(d->in_len, 64u));
    OVERLAPPED ov{};
    ov.hEvent = d->ev;
    int empty = 0;
    DWORD err = 0;
    while (!d->stop.load(std::memory_order_acquire)) {
        DWORD n = 0;
        ResetEvent(d->ev);
        if (!ReadFile(d->file, buf.data(), static_cast<DWORD>(buf.size()), &n, &ov)) {
            err = GetLastError();
            if (err != ERROR_IO_PENDING) break;
            err = 0;
            while (WaitForSingleObject(d->ev, 100) == WAIT_TIMEOUT)
                if (d->stop.load(std::memory_order_acquire)) {
                    CancelIoEx(d->file, &ov);
                    WaitForSingleObject(d->ev, 2000);  // the read lets go of buf and ov
                    return;
                }
            if (!GetOverlappedResult(d->file, &ov, &n, FALSE)) {
                err = GetLastError();
                break;
            }
        }
        if (!n && ++empty > 1000) {
            err = ERROR_HANDLE_EOF;
            break;
        }
        if (n) {
            empty = 0;
            hid_feed(*d, buf.data(), n);
        }
    }
    d->dead.store(true, std::memory_order_release);
}

void hid_close(HidDev &d) {
    d.stop.store(true, std::memory_order_release);
    if (d.th.joinable()) d.th.join();
    d.active = false;
    d.used.store(false, std::memory_order_release);
    observe(kH0 + d.index, false, RawPad{});
    if (d.file != INVALID_HANDLE_VALUE) CloseHandle(d.file);
    if (d.ev) CloseHandle(d.ev);
    d.file = INVALID_HANDLE_VALUE;
    d.ev = nullptr;
    // The path stays: the same pad gets the same slot when it comes back.
}

bool env_has(const char *env, const char *needle) {
    const char *v = std::getenv(env);
    if (!v) return false;
    std::string a(v);
    for (char &c : a) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return a.find(needle) != std::string::npos;
}

// Steam Input hands a PlayStation pad to its virtual Xbox pad and says so in SDL's ignore list: then the XInput slot
// is the pad, and a second copy through HID would be a phantom second player.
bool steam_owns_sony_pads(bool xinput_present) {
    return xinput_present && env_has("SDL_GAMECONTROLLER_IGNORE_DEVICES", "0x054c") && !env_has("SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT", "0x054c");
}

// Opens every PlayStation pad that is plugged in and not read yet; closes readers whose pad is gone. Scanner thread.
void hid_scan(std::vector<std::wstring> &failed, bool xinput_present) {
    GUID hg;
    HidD_GetHidGuid(&hg);
    const HDEVINFO set = SetupDiGetClassDevsW(&hg, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (set == INVALID_HANDLE_VALUE) return;
    struct Found {
        std::wstring path;
        int model, bt;
        DWORD in_len;
    };
    std::vector<Found> found;
    alignas(8) char raw[sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W) + MAX_PATH * sizeof(WCHAR)];
    auto *det = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W *>(raw);
    for (DWORD i = 0; found.size() < 16; ++i) {
        SP_DEVICE_INTERFACE_DATA ifd{};
        ifd.cbSize = sizeof ifd;
        if (!SetupDiEnumDeviceInterfaces(set, nullptr, &hg, i, &ifd)) break;
        det->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
        if (!SetupDiGetDeviceInterfaceDetailW(set, &ifd, det, sizeof raw, nullptr, nullptr)) continue;
        // No access asked: any HID device opens this way, and nothing is read from or written to it.
        const HANDLE f = CreateFileW(det->DevicePath, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (f == INVALID_HANDLE_VALUE) continue;
        HIDD_ATTRIBUTES at{};
        at.Size = sizeof at;
        const int model = HidD_GetAttributes(f, &at) ? hid::modelOf(at.VendorID, at.ProductID) : 0;
        HIDP_CAPS caps{};
        PHIDP_PREPARSED_DATA pp = nullptr;
        if (model && HidD_GetPreparsedData(f, &pp)) {
            if (HidP_GetCaps(pp, &caps) != HIDP_STATUS_SUCCESS) caps = HIDP_CAPS{};
            HidD_FreePreparsedData(pp);
        }
        if (model && caps.UsagePage == 0x01 && (caps.Usage == 0x05 || caps.Usage == 0x04)) {  // the game pad collection
            Found o{det->DevicePath, model, -1, caps.InputReportByteLength};
            std::wstring low = o.path;
            for (wchar_t &c : low) c = static_cast<wchar_t>(std::towlower(c));
            // The Bluetooth HID service's UUID in the path = Bluetooth; "hid#vid_" = USB; else the report length decides.
            o.bt = low.find(L"00001124-0000-1000-8000-00805f9b34fb") != std::wstring::npos ? 1 : low.find(L"hid#vid_") != std::wstring::npos ? 0 : -1;
            found.push_back(std::move(o));
        }
        CloseHandle(f);
    }
    SetupDiDestroyDeviceInfoList(set);

    const auto in = [](const std::vector<Found> &list, const std::wstring &path) {
        return std::any_of(list.begin(), list.end(), [&](const Found &o) { return _wcsicmp(o.path.c_str(), path.c_str()) == 0; });
    };
    for (HidDev &d : g_hid) {
        if (!d.used.load(std::memory_order_acquire)) continue;
        const bool present = in(found, d.path);
        if (!present || d.dead.load(std::memory_order_acquire)) {
            if (present) {
                say("[pad] %s: reading it failed, left to DirectInput\n", d.name);
                failed.push_back(d.path);
            }
            hid_close(d);
        }
    }
    failed.erase(std::remove_if(failed.begin(), failed.end(), [&](const std::wstring &p) { return !in(found, p); }), failed.end());
    g_hid_failed.store(static_cast<int>(failed.size()), std::memory_order_release);
    if (steam_owns_sony_pads(xinput_present)) return;
    for (const Found &o : found) {
        bool held = std::any_of(failed.begin(), failed.end(), [&](const std::wstring &p) { return _wcsicmp(p.c_str(), o.path.c_str()) == 0; });
        for (HidDev &d : g_hid) held = held || (d.used.load(std::memory_order_acquire) && _wcsicmp(d.path.c_str(), o.path.c_str()) == 0);
        if (held) continue;
        HidDev *slot = nullptr;
        for (HidDev &d : g_hid)
            if (!d.used.load(std::memory_order_acquire) && _wcsicmp(d.path.c_str(), o.path.c_str()) == 0) slot = &d;
        for (HidDev &d : g_hid)
            if (!slot && !d.used.load(std::memory_order_acquire) && d.path.empty()) slot = &d;
        for (HidDev &d : g_hid)
            if (!slot && !d.used.load(std::memory_order_acquire) && !in(found, d.path)) slot = &d;
        if (!slot) continue;
        const char *model = o.model == hid::kDS4 ? "DualShock 4" : "DualSense";
        const HANDLE h = CreateFileW(o.path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
        if (h == INVALID_HANDLE_VALUE) {
            say("[pad] %s: cannot open it (error %lu), left to DirectInput\n", model, static_cast<unsigned long>(GetLastError()));
            failed.push_back(o.path);
            g_hid_failed.store(static_cast<int>(failed.size()), std::memory_order_release);
            continue;
        }
        HidD_SetNumInputBuffers(h, 64);  // room for reports while the reader is late
        HidDev &d = *slot;
        d.index = static_cast<int>(slot - g_hid);
        d.file = h;
        d.ev = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        d.model = o.model, d.bt = o.bt, d.in_len = o.in_len, d.path = o.path;
        std::snprintf(d.name, sizeof d.name, "%s, %s", model, o.bt > 0 ? "Bluetooth" : o.bt == 0 ? "USB" : "link not known");
        d.gate = hid::CrcGate{};
        d.dead.store(false), d.stop.store(false);
        d.used.store(true, std::memory_order_release);
        d.th = std::thread(hid_reader, &d);
    }
}

// ----------------------------------------------------------------------------------------------------- DirectInput

struct DiDev {
    IDirectInputDevice8W *dev = nullptr;
    GUID instance{};
    bool seen = false;
    char name[96]{};
};
std::mutex g_di_m;  // the devices: the scanner makes and drops them, the sampler reads them
DiDev g_di[kDInputSlots];
IDirectInput8W *g_dinput = nullptr;

// DirectInput also lists XInput pads (as a plain copy without triggers): those have "IG_" in their device path.
bool di_is_xinput(IDirectInputDevice8W *dev) {
    DIPROPGUIDANDPATH p{};
    p.diph.dwSize = sizeof p, p.diph.dwHeaderSize = sizeof p.diph, p.diph.dwHow = DIPH_DEVICE;
    if (FAILED(dev->GetProperty(DIPROP_GUIDANDPATH, &p.diph))) return false;
    std::wstring path = p.wszPath;
    for (wchar_t &c : path) c = static_cast<wchar_t>(std::towupper(c));
    return path.find(L"IG_") != std::wstring::npos;
}

BOOL CALLBACK di_found(const DIDEVICEINSTANCEW *inst, void *) {
    const std::uint16_t vid = LOWORD(inst->guidProduct.Data1), pid = HIWORD(inst->guidProduct.Data1);
    if (hid::modelOf(vid, pid) && g_hid_on && !g_hid_failed.load(std::memory_order_acquire)) return DIENUM_CONTINUE;  // read as HID
    for (DiDev &d : g_di)
        if (d.dev && IsEqualGUID(d.instance, inst->guidInstance)) {
            d.seen = true;
            return DIENUM_CONTINUE;
        }
    DiDev *slot = nullptr;
    for (DiDev &d : g_di)
        if (!d.dev && IsEqualGUID(d.instance, inst->guidInstance)) slot = &d;  // the pad that was in this slot before
    for (DiDev &d : g_di)
        if (!slot && !d.dev && IsEqualGUID(d.instance, GUID{})) slot = &d;
    for (DiDev &d : g_di)
        if (!slot && !d.dev) slot = &d;
    if (!slot) return DIENUM_CONTINUE;  // keep visiting the other devices to mark them seen
    IDirectInputDevice8W *dev = nullptr;
    if (FAILED(g_dinput->CreateDevice(inst->guidInstance, &dev, nullptr))) return DIENUM_CONTINUE;
    if ((g_get_state && di_is_xinput(dev)) || FAILED(dev->SetDataFormat(&c_dfDIJoystick2)) ||
        FAILED(dev->SetCooperativeLevel(static_cast<HWND>(g_options.window), DISCL_BACKGROUND | DISCL_NONEXCLUSIVE))) {
        dev->Release();
        return DIENUM_CONTINUE;
    }
    DIPROPRANGE range{};
    range.diph.dwSize = sizeof range, range.diph.dwHeaderSize = sizeof range.diph, range.diph.dwHow = DIPH_DEVICE;
    range.lMin = -32768, range.lMax = 32767;
    dev->SetProperty(DIPROP_RANGE, &range.diph);
    dev->Acquire();
    slot->dev = dev;
    slot->instance = inst->guidInstance;
    slot->seen = true;
    WideCharToMultiByte(CP_UTF8, 0, inst->tszProductName, -1, slot->name, sizeof slot->name, nullptr, nullptr);
    slot->name[sizeof slot->name - 1] = 0;
    return DIENUM_CONTINUE;
}

void di_scan() {
    const std::lock_guard lock(g_di_m);
    if (!g_dinput && FAILED(DirectInput8Create(GetModuleHandleW(nullptr), DIRECTINPUT_VERSION, IID_IDirectInput8W, reinterpret_cast<void **>(&g_dinput), nullptr))) {
        g_dinput = nullptr;
        return;
    }
    for (DiDev &d : g_di) d.seen = false;
    g_dinput->EnumDevices(DI8DEVCLASS_GAMECTRL, di_found, nullptr, DIEDFL_ATTACHEDONLY);
    for (int i = 0; i < kDInputSlots; ++i)
        if (g_di[i].dev && !g_di[i].seen) {
            g_di[i].dev->Unacquire();
            g_di[i].dev->Release();
            g_di[i].dev = nullptr;
            observe(kD0 + i, false, RawPad{});
        }
}

// Buttons 1..12 as on the pads that have a "D" switch: X A B Y LB RB LT RT BACK START LS RS; the hat is the d-pad;
// X/Y the left stick, Z/RZ the right one.
void di_sample() {
    const std::lock_guard lock(g_di_m);
    for (int i = 0; i < kDInputSlots; ++i) {
        DiDev &d = g_di[i];
        if (!d.dev) continue;
        DIJOYSTATE2 js{};
        d.dev->Poll();
        HRESULT hr = d.dev->GetDeviceState(sizeof js, &js);
        if (hr == DIERR_INPUTLOST || hr == DIERR_NOTACQUIRED) {
            d.dev->Acquire();
            hr = d.dev->GetDeviceState(sizeof js, &js);
        }
        if (FAILED(hr)) {
            observe(kD0 + i, false, RawPad{});
            continue;
        }
        using namespace bind;
        static constexpr std::uint16_t kMask[12] = {X_X, X_A, X_B, X_Y, X_LB, X_RB, 0, 0, X_BACK, X_START, X_LS, X_RS};
        RawPad r;
        for (int b = 0; b < 12; ++b)
            if (js.rgbButtons[b] & 0x80) r.buttons |= kMask[b];
        if (js.rgbButtons[6] & 0x80) r.lt = 255;
        if (js.rgbButtons[7] & 0x80) r.rt = 255;
        if (const DWORD pov = js.rgdwPOV[0]; LOWORD(pov) != 0xFFFF) {
            const int dir = static_cast<int>((pov + 2250) % 36000 / 4500);  // 0 = up, clockwise in eighths
            static constexpr std::uint16_t kHat[8] = {X_DUP, X_DUP | X_DRIGHT, X_DRIGHT, X_DRIGHT | X_DDOWN, X_DDOWN, X_DDOWN | X_DLEFT, X_DLEFT, X_DLEFT | X_DUP};
            r.buttons |= kHat[dir];
        }
        const auto axis = [](LONG v, bool flip) { return static_cast<std::int16_t>(std::clamp<LONG>(flip ? -v - 1 : v, -32768, 32767)); };
        r.lx = axis(js.lX, false), r.ly = axis(js.lY, true), r.rx = axis(js.lZ, false), r.ry = axis(js.lRz, true);
        observe(kD0 + i, true, r, d.name);
    }
}

void di_close() {
    const std::lock_guard lock(g_di_m);
    for (DiDev &d : g_di)
        if (d.dev) {
            d.dev->Unacquire();
            d.dev->Release();
            d.dev = nullptr;
        }
    if (g_dinput) g_dinput->Release();
    g_dinput = nullptr;
}

// -------------------------------------------------------------------------------------------------------- keyboard

struct Keys {
    std::mutex m;
    std::uint16_t down[bind::kPlayers]{}, rises[bind::kPlayers]{};
    std::shared_ptr<const bind::Config> cfg;
    std::vector<std::pair<std::uint16_t, std::uint16_t>> flat[bind::kPlayers];
};
Keys g_keys;

bool key_down(std::uint16_t vk, bool alt) {
    if (fake::active()) return fake::key_down(vk);
    // Alt+Enter, Alt+Tab, Alt+F4, Alt+Space and Alt+Esc belong to the window, not to the game.
    if (alt && (vk == VK_RETURN || vk == VK_TAB || vk == VK_F4 || vk == VK_SPACE || vk == VK_ESCAPE)) return false;
    return (GetAsyncKeyState(vk) & 0x8000) != 0;
}

void sample_keys(const std::shared_ptr<const bind::Config> &cfg) {
    const std::lock_guard lock(g_keys.m);
    if (g_keys.cfg != cfg) {
        g_keys.cfg = cfg;
        for (int p = 0; p < bind::kPlayers; ++p) g_keys.flat[p] = cfg->p[p].keyboard ? bind::flatKeys(cfg->p[p].keyMap, p) : std::vector<std::pair<std::uint16_t, std::uint16_t>>{};
    }
    const bool focus = fake::active() || !g_options.keys_need_focus || (g_options.window && GetForegroundWindow() == static_cast<HWND>(g_options.window));
    const bool alt = focus && !fake::active() && (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
    for (int p = 0; p < bind::kPlayers; ++p) {
        std::uint16_t mask = 0;
        if (focus)
            for (const auto &[vk, bit] : g_keys.flat[p])
                if (key_down(vk, alt)) mask |= bit;
        if (!focus) g_keys.rises[p] = 0;
        else g_keys.rises[p] |= static_cast<std::uint16_t>(mask & ~g_keys.down[p]);
        g_keys.down[p] = mask;
    }
}

std::uint16_t take_keys(int player) {
    const std::lock_guard lock(g_keys.m);
    const std::uint16_t taps = static_cast<std::uint16_t>(g_keys.rises[player] & ~g_keys.down[player]);
    g_keys.rises[player] = 0;
    if (taps) g_taps.fetch_add(1, std::memory_order_relaxed);
    return static_cast<std::uint16_t>(g_keys.down[player] | taps);
}

// --------------------------------------------------------------------------------------------------------- threads

void sample_fake() {
    static std::mutex sample_lock;
    const std::lock_guard lock(sample_lock);
    for (int s = 0; s < kSlots; ++s) {
        RawPad r;
        const bool there = fake::read(s, r);
        observe(s, there, r);
    }
    sample_keys(bind::current());
}

// Every millisecond: what is down now, so that a press shorter than a frame is not lost. Empty XInput slots are asked
// once a second only (asking an empty slot is slow).
void sampler() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    const HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, 0x00000002 /* high resolution */, TIMER_ALL_ACCESS);
    std::uint64_t tick = 0;
    while (!g_stop.load(std::memory_order_acquire)) {
        for (int i = 0; i < kXInputSlots; ++i)
            if (g_get_state && (g_x_there[i].load(std::memory_order_acquire) || tick % 2000 == static_cast<std::uint64_t>(i) * 100)) sample_xinput(i);
        if (g_dinput_on) di_sample();
        sample_keys(bind::current());
        ++tick;
        if (timer) {
            LARGE_INTEGER due;
            due.QuadPart = -5000;  // leave scheduling headroom for a 1 ms press
            SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE);
            WaitForSingleObject(timer, 20);
        } else Sleep(1);
    }
    if (timer) CloseHandle(timer);
}

// Every two seconds: which PlayStation and DirectInput pads are plugged in. Listing devices takes milliseconds, so it
// never happens on the game's or the sampler's thread.
void scanner() {
    std::vector<std::wstring> failed;
    while (!g_stop.load(std::memory_order_acquire)) {
        bool xinput = false;
        for (const auto &there : g_x_there) xinput = xinput || there.load(std::memory_order_acquire);
        if (g_hid_on) hid_scan(failed, xinput);
        if (g_dinput_on) di_scan();
        WaitForSingleObject(g_stop_event, 2000);
    }
}

// ---------------------------------------------------------------------------------------------------- the players

std::uint8_t axis_byte(float v) { return static_cast<std::uint8_t>(std::lround((std::clamp(v, -1.0f, 1.0f) + 1.0f) * 127.5f)); }

// Radial deadzone, rescaled so that the stick still reaches full deflection.
void stick_bytes(float x, float y, std::uint8_t &bx, std::uint8_t &by) {
    const float m = std::sqrt(x * x + y * y);
    if (m < kDeadzone) x = y = 0.0f;
    else {
        const float s = std::min(1.0f, (m - kDeadzone) / (1.0f - kDeadzone)) / m;
        x *= s, y *= s;
    }
    bx = axis_byte(x), by = axis_byte(y);
}

// The slot a player's pad is in: the one the file names, or the next in the order the pads were first seen (-1: none).
int resolve(const bind::Config &cfg, int player) {
    const bind::PlayerCfg &c = cfg.p[player];
    if (!c.pad) return -1;
    if (c.xslot >= 0) return c.xslot;
    int rank = 0;
    for (int q = 0; q < player; ++q)
        if (cfg.p[q].pad && cfg.p[q].xslot < 0) ++rank;
    std::uint32_t present = 0;
    for (int s = 0; s < kSlots; ++s)
        if (connected(s)) present |= 1u << s;
    const std::lock_guard lock(g_order_m);
    g_order.observeAdopt(present);
    return g_order.at(rank, cfg.pinnedMask());
}

struct Port {
    std::uint32_t axis = 0;  // stick directions held, for their hysteresis
    State last;
    int slot = -2;
    bool keyboard = false;
};
Port g_port[bind::kPlayers];

}

void start(const Options &options) {
    if (g_started.exchange(true)) return;
    g_options = options;
    g_taps = 0;
    g_order = {};
    for (Port &p : g_port) p = {};
    for (Slot &s : g_slot) {
        s.connected = false;
        s.down = s.rises = 0;
        s.name[0] = 0;
    }
    g_keys.cfg.reset();
    for (int p = 0; p < bind::kPlayers; ++p) g_keys.down[p] = g_keys.rises[p] = 0;
    g_stick_dpad = !env_off("PS2G_PAD_STICK_DPAD");
    g_hid_on = !env_off("PS2G_PAD_HID");
    g_dinput_on = !env_off("PS2G_PAD_DINPUT");
    bind::setPath(options.controls);
    if (const char *file = std::getenv("PS2G_PAD_FAKE"); file && *file && !fake::active()) {
        std::string error;
        if (!fake::load(file, error)) {
            say("[pad-fake] %s; input disabled\n", error.c_str());
            fake::stop();
            g_started = false;
            return;
        }
    }
    if (const char *log = std::getenv("PS2G_PAD_LOG"); log && *log) g_log = std::fopen(log, "w");
    g_stop_event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (fake::active()) say("[pad] test pads from a file: no real pad or key is read\n");
    else {
        load_xinput();
        for (int i = 0; i < kXInputSlots; ++i) sample_xinput(i);
        g_scanner = std::thread(scanner);
        g_sampler = std::thread(sampler);
    }
}

void stop() {
    if (!g_started.exchange(false)) return;
    g_stop.store(true, std::memory_order_release);
    SetEvent(g_stop_event);
    if (g_sampler.joinable()) g_sampler.join();
    if (g_scanner.joinable()) g_scanner.join();
    for (HidDev &d : g_hid)
        if (d.used.load(std::memory_order_acquire)) hid_close(d);
    di_close();
    fake::stop();
    if (g_x_module) FreeLibrary(g_x_module);
    g_get_state = nullptr;
    g_x_module = nullptr;
    if (g_log) std::fclose(g_log);
    g_log = nullptr;
    CloseHandle(g_stop_event);
    g_stop.store(false);
}

State read(int port, std::uint64_t frame) {
    State out;
    if (port < 0 || port >= bind::kPlayers || !g_started.load(std::memory_order_acquire)) return out;
    const std::shared_ptr<const bind::Config> cfg = bind::current();
    const bind::PlayerCfg &c = cfg->p[port];
    Port &p = g_port[port];
    if (fake::active()) {
        fake::set_frame(frame);
        fake::start_clock(sample_fake);
        sample_fake(); // frame scripts and initial connection order are synchronous
    }
    const int slot = resolve(*cfg, port);
    RawPad raw;
    bool pad = false;
    if (slot >= 0) {
        // The newest state there is, taken now: the game's frame is about to use it.
        if (!fake::active() && slot < kH0 && g_x_there[slot].load(std::memory_order_acquire)) sample_xinput(slot);
        pad = take(slot, raw);
    }
    if (pad) {
        out.buttons = bind::evalPad(c.padMap, raw, g_stick_dpad, p.axis);
        stick_bytes(bind::axisNorm(raw.lx), -bind::axisNorm(raw.ly), out.lx, out.ly);
        stick_bytes(bind::axisNorm(raw.rx), -bind::axisNorm(raw.ry), out.rx, out.ry);
    } else p.axis = 0;
    if (c.keyboard) {
        if (!fake::active()) sample_keys(cfg);
        out.buttons |= take_keys(port);
    }
    out.connected = pad || c.keyboard;
    if ((pad ? slot : -1) != p.slot || c.keyboard != p.keyboard || out.connected != p.last.connected) {
        p.slot = pad ? slot : -1, p.keyboard = c.keyboard;
        say("[pad] player %d: %s\n", port + 1, describe(port).c_str());
    }
    if (g_log && (out.buttons != p.last.buttons || out.connected != p.last.connected || out.lx != p.last.lx || out.ly != p.last.ly || out.rx != p.last.rx || out.ry != p.last.ry)) {
        std::fprintf(g_log, "%llu %d %d %04X %02X %02X %02X %02X\n", static_cast<unsigned long long>(frame), port + 1, out.connected ? 1 : 0, out.buttons, out.lx, out.ly, out.rx, out.ry);
        std::fflush(g_log);
    }
    p.last = out;
    return out;
}

std::string describe(int port) {
    if (port < 0 || port >= bind::kPlayers) return "";
    const Port &p = g_port[port];
    std::string text;
    if (p.slot >= 0) {
        text = std::string(kind_of(p.slot)) + " " + std::to_string(number_of(p.slot));
        Slot &s = g_slot[p.slot];
        const std::lock_guard lock(s.m);
        if (s.name[0]) text += std::string(" (") + s.name + ")";
    }
    if (p.keyboard) text += text.empty() ? "keyboard" : " + keyboard";
    return text.empty() ? "nothing connected" : text;
}

std::uint32_t take_taps() { return g_taps.exchange(0, std::memory_order_relaxed); }

}
