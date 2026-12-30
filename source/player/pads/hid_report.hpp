// SPDX-License-Identifier: GPL-3.0-or-later
// Ported from our Tekken 4 port (PS2Recomp patch 99c, ps2_hid_pad.h).
#pragma once
// PlayStation pads (DualShock 4, DualSense, DualSense Edge) read as raw HID reports: the parser only. Header only, no
// windows.h; pads.cpp owns the device handling (setupapi + hid.dll, one reader thread per pad) and
// tests/player/hid_report_test.cpp checks this file.
//
// Why: DirectInput only understands the pad's report 0x01. Over Bluetooth a
// pad switches to an extended report (DS4 0x11..0x19, DualSense 0x31) once Steam, DS4Windows or another program asked it
// for more, until it is turned off; the HID descriptor calls that report vendor-defined, so DirectInput gets nothing
// ("the pad only works through Steam"). Reading the reports ourselves covers every USB and Bluetooth mode. Nothing is
// ever sent to the pad: no output report, no feature report (reading the calibration report is what switches a pad to
// the extended mode).
//
// The result is an XInput-shaped gamepad (cross = A, circle = B, square = X, triangle = Y, share = BACK, options =
// START, L1/R1 = shoulders, L2/R2 = triggers), so the pad takes the same path as an XInput pad: the player's
// [playerN.pad] bindings, the stick -> d-pad rule, the 1 ms tap latch and the netplay local sample all apply unchanged.
//
// Report layouts ([0] = report id; Windows hands every report over padded to the device's longest one):
//   DS4  0x01 USB 64 / BT simple 10+  [1..4] LX LY RX RY  [5..7] buttons  [8] L2  [9] R2
//   DS4  0x11..0x19 BT extended        [1] bit 7 = input present  [3..6] sticks  [7..9] buttons  [10] L2  [11] R2
//   DS   0x01 USB 64                   [1..4] sticks  [5] L2  [6] R2  [7] counter  [8..10] buttons
//   DS   0x01 BT simple 10+            the DS4 layout
//   DS   0x31 BT extended 78           [2..5] sticks  [6] L2  [7] R2  [8] counter  [9..11] buttons
// Buttons: byte 0 = hat in the low nibble (0 up, clockwise to 7, 8 = centred) + square cross circle triangle in bits
// 4..7; byte 1 = L1 R1 L2 R2 share options L3 R3; byte 2 = PS, touchpad (and mute on a DualSense full report).
// Bluetooth extended reports end in a CRC-32 over 0xA1 + report (little endian).
#include <cstddef>
#include <cstdint>

namespace ps2g::hid
{
    enum Model
    {
        kNone = 0,
        kDS4 = 1,
        kDualSense = 2,
        kEdge = 3
    };

    enum Mode
    {
        kNoInput = 0,
        kDS4Usb,
        kDS4Simple,
        kDS4Ext,
        kDSUsb,
        kDSSimple,
        kDSExt
    };

    constexpr uint16_t kSonyVid = 0x054C;

    inline int modelOf(uint16_t vid, uint16_t pid)
    {
        if (vid != kSonyVid)
            return kNone;
        switch (pid)
        {
        case 0x05C4:
        case 0x09CC:
            return kDS4;
        case 0x0CE6:
            return kDualSense;
        case 0x0DF2:
            return kEdge;
        default:
            return kNone;
        }
    }

    // XINPUT_GAMEPAD button bits (the same values, no xinput.h needed here).
    enum : uint16_t
    {
        kDpadUp = 0x0001,
        kDpadDown = 0x0002,
        kDpadLeft = 0x0004,
        kDpadRight = 0x0008,
        kStart = 0x0010,
        kBack = 0x0020,
        kL3 = 0x0040,
        kR3 = 0x0080,
        kL1 = 0x0100,
        kR1 = 0x0200,
        kA = 0x1000,
        kB = 0x2000,
        kX = 0x4000,
        kY = 0x8000
    };

    struct Pad
    {
        uint16_t buttons = 0; // XINPUT_GAMEPAD_* wButtons
        uint8_t lt = 0, rt = 0;
        int16_t lx = 0, ly = 0, rx = 0, ry = 0; // XInput: y up
    };

    inline int16_t stickAxis(uint8_t v, bool up)
    {
        int x = (static_cast<int>(v) - 128) * 256; // 0..255, centre 128 -> -32768..32512
        if (up)
            x = -x; // the pad reports up = 0
        if (x > 32767)
            x = 32767;
        if (x < -32768)
            x = -32768;
        return static_cast<int16_t>(x);
    }

    // st: LX LY RX RY, b: the three button bytes; b2 is unused (PS / touchpad / mute have no XInput equivalent).
    inline Pad fill(const uint8_t *st, const uint8_t *b, uint8_t l2, uint8_t r2)
    {
        static const uint16_t hat[8] = {kDpadUp, kDpadUp | kDpadRight, kDpadRight, kDpadRight | kDpadDown,
                                        kDpadDown, kDpadDown | kDpadLeft, kDpadLeft, kDpadLeft | kDpadUp};
        Pad p;
        const unsigned h = b[0] & 15u;
        if (h < 8)
            p.buttons = hat[h];
        if (b[0] & 0x10)
            p.buttons |= kX; // square
        if (b[0] & 0x20)
            p.buttons |= kA; // cross
        if (b[0] & 0x40)
            p.buttons |= kB; // circle
        if (b[0] & 0x80)
            p.buttons |= kY; // triangle
        if (b[1] & 0x01)
            p.buttons |= kL1;
        if (b[1] & 0x02)
            p.buttons |= kR1;
        if (b[1] & 0x10)
            p.buttons |= kBack; // share / create
        if (b[1] & 0x20)
            p.buttons |= kStart; // options
        if (b[1] & 0x40)
            p.buttons |= kL3;
        if (b[1] & 0x80)
            p.buttons |= kR3;
        p.lx = stickAxis(st[0], false);
        p.ly = stickAxis(st[1], true);
        p.rx = stickAxis(st[2], false);
        p.ry = stickAxis(st[3], true);
        p.lt = l2;
        p.rt = r2;
        return p;
    }

    // One input report -> *out. n = the bytes ReadFile returned. bt: 1 Bluetooth, 0 USB, -1 not known (the length
    // decides: 64 = USB). Only a DualSense's report 0x01 depends on it. Returns the mode, kNoInput (out untouched) for a
    // report without input state.
    inline int parse(int model, int bt, const uint8_t *p, size_t n, Pad *out)
    {
        if (!p || n < 10 || !out)
            return kNoInput;
        const uint8_t id = p[0];
        const bool simple = bt > 0 || (bt < 0 && n != 64);
        if (model == kDS4)
        {
            if (id == 0x01)
            {
                *out = fill(p + 1, p + 5, p[8], p[9]);
                return simple ? kDS4Simple : kDS4Usb;
            }
            if (id >= 0x11 && id <= 0x19 && n >= 12 && (p[1] & 0x80))
            {
                *out = fill(p + 3, p + 7, p[10], p[11]);
                return kDS4Ext;
            }
            return kNoInput;
        }
        if (model == kDualSense || model == kEdge)
        {
            if (id == 0x01)
            {
                if (simple)
                {
                    *out = fill(p + 1, p + 5, p[8], p[9]);
                    return kDSSimple;
                }
                if (n < 11)
                    return kNoInput;
                *out = fill(p + 1, p + 8, p[5], p[6]);
                return kDSUsb;
            }
            if (id == 0x31 && n >= 12)
            {
                *out = fill(p + 2, p + 9, p[6], p[7]);
                return kDSExt;
            }
        }
        return kNoInput;
    }

    // CRC-32 (zlib / IEEE 802.3, reflected 0xEDB88320); crc32(crc32(0, a), b) = crc of a then b.
    inline uint32_t crc32(uint32_t crc, const uint8_t *p, size_t n)
    {
        crc = ~crc;
        for (size_t i = 0; i < n; ++i)
        {
            crc ^= p[i];
            for (int k = 0; k < 8; ++k)
                crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
        }
        return ~crc;
    }

    // Bytes of an extended report the CRC covers (with its 4 byte CRC at the end); 0: no CRC on this report.
    inline size_t crcLength(int model, uint8_t id)
    {
        if (model == kDS4 && id >= 0x11 && id <= 0x19)
            return id == 0x19 ? 547u : 78u + 64u * static_cast<size_t>(id - 0x11);
        if ((model == kDualSense || model == kEdge) && id == 0x31)
            return 78u;
        return 0;
    }

    // True when the report has no CRC or its CRC is right.
    inline bool crcOk(int model, const uint8_t *p, size_t n)
    {
        if (!p || !n)
            return false;
        const size_t len = crcLength(model, p[0]);
        if (!len)
            return true;
        if (n < len)
            return false;
        const uint8_t hdr = 0xA1;
        const uint32_t crc = crc32(crc32(0, &hdr, 1), p, len - 4);
        const uint8_t *c = p + len - 4;
        return crc == (static_cast<uint32_t>(c[0]) | static_cast<uint32_t>(c[1]) << 8 | static_cast<uint32_t>(c[2]) << 16 |
                       static_cast<uint32_t>(c[3]) << 24);
    }

    // A pad that never sends a good CRC (another Bluetooth stack strips it): after kLenientAfter bad reports in a row
    // they are used anyway; one good one ends it. Same rule as T5DR Online's reader.
    struct CrcGate
    {
        static constexpr unsigned kLenientAfter = 20;
        unsigned run = 0;
        bool lenient = false;
        bool accept(bool ok)
        {
            if (ok)
            {
                run = 0;
                lenient = false;
                return true;
            }
            if (++run >= kLenientAfter)
                lenient = true;
            return lenient;
        }
    };
}
