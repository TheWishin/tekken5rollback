// SPDX-License-Identifier: GPL-3.0-or-later
#include "measure.hpp"
#include "coregs/caps.h"
#include "coregs/coregs.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace ps2g {
namespace {

using Clock = std::chrono::steady_clock;
double ms_since(Clock::time_point from) { return std::chrono::duration<double, std::milli>(Clock::now() - from).count(); }

constexpr std::uint32_t kWidth = 640, kHeight = 448;
constexpr std::uint32_t kDepthPage = 140, kTextureBlock = 300 * 32, kPaletteBlock = 320 * 32;  // behind the picture and its depth

// GIF packets with register writes and picture data, as a game sends them.
class Stream {
public:
    void reg(std::uint8_t address, std::uint64_t value) { regs_.push_back({value, address}); }
    void image(const std::vector<std::uint8_t> &bytes) {
        close();
        word(bytes.size() / 16 | 1ull << 15 | 2ull << 58);
        word(0);
        out_.insert(out_.end(), bytes.begin(), bytes.end());
    }
    const std::vector<std::uint8_t> &close() {
        if (!regs_.empty()) {
            word(regs_.size() | 1ull << 15 | 1ull << 60);
            word(0xe);
            for (const auto &[value, address] : regs_) {
                word(value);
                word(address);
            }
            regs_.clear();
        }
        return out_;
    }
    void clear() { out_.clear(); }

private:
    void word(std::uint64_t v) {
        const std::size_t at = out_.size();
        out_.resize(at + 8);
        std::memcpy(&out_[at], &v, 8);
    }
    struct Reg {
        std::uint64_t value;
        std::uint8_t address;
    };
    std::vector<Reg> regs_;
    std::vector<std::uint8_t> out_;
};

std::uint64_t bits(float f) {
    std::uint32_t v;
    std::memcpy(&v, &f, 4);
    return v;
}

void upload(Stream &s, std::uint32_t block, std::uint32_t width, std::uint32_t format, std::uint32_t w, std::uint32_t h,
            const std::vector<std::uint8_t> &bytes) {
    s.reg(0x50, std::uint64_t{block} << 32 | std::uint64_t{width} << 48 | std::uint64_t{format} << 56);  // BITBLTBUF
    s.reg(0x51, 0);                                                                                       // TRXPOS
    s.reg(0x52, w | std::uint64_t{h} << 32);                                                              // TRXREG
    s.reg(0x53, 0);                                                                                       // TRXDIR: host to local
    s.image(bytes);
}

void prepare(Stream &s) {
    std::vector<std::uint8_t> texture(256 * 256), palette(16 * 16 * 4);
    std::uint32_t seed = 1;
    for (auto &t : texture) t = static_cast<std::uint8_t>((seed = seed * 1103515245u + 12345u) >> 16);
    for (std::size_t i = 0; i < palette.size(); ++i) palette[i] = static_cast<std::uint8_t>(i % 4 == 3 ? 0x30 + i / 16 % 0x50 : i * 7);
    upload(s, kTextureBlock, 4, 0x13, 256, 256, texture);
    upload(s, kPaletteBlock, 1, 0x00, 16, 16, palette);
    s.reg(0x1a, 1);                                                                                     // PRMODECONT
    s.reg(0x46, 1);                                                                                     // COLCLAMP
    s.reg(0x3d, 0x604020);                                                                              // FOGCOL
    s.reg(0x4c, std::uint64_t{10} << 16);                                                               // FRAME_1
    s.reg(0x4e, kDepthPage | std::uint64_t{1} << 24);                                                   // ZBUF_1: PSMZ24
    s.reg(0x40, std::uint64_t{kWidth - 1} << 16 | std::uint64_t{kHeight - 1} << 48);                    // SCISSOR_1
    s.reg(0x18, 0);                                                                                     // XYOFFSET_1
    s.reg(0x08, 0);                                                                                     // CLAMP_1
    s.reg(0x14, 1 | 1 << 5 | 1 << 6);                                                                   // TEX1_1: linear
    s.reg(0x06, kTextureBlock | std::uint64_t{4} << 14 | std::uint64_t{0x13} << 20 | std::uint64_t{8} << 26 |
                    std::uint64_t{8} << 30 | 1ull << 34 | std::uint64_t{kPaletteBlock} << 37 | 1ull << 61);  // TEX0_1
    s.reg(0x42, 0 | 1 << 2 | 0 << 4 | 1 << 6);                                                          // ALPHA_1: (Cs - Cd) * As + Cd
}

// One picture: twelve layers over the whole screen as a fight's stage and effects draw them. Textured with a palette, shaded,
// in fog, with depth; every third one covers, the others are mixed with what is there and leave out empty texels.
constexpr int kLayers = 12;
void picture(Stream &s) {
    s.reg(0x47, 1 << 16 | 1 << 17);  // TEST_1: depth always passes for the first layer
    for (int layer = 0; layer < kLayers; ++layer) {
        const bool mixed = layer % 3 != 0;
        if (layer) s.reg(0x47, (mixed ? 1 | 5 << 1 | 1 << 4 : 0) | 1 << 16 | 2 << 17);
        s.reg(0x00, 4 | 1 << 3 | 1 << 4 | 1 << 5 | (mixed ? 1 << 6 : 0));  // PRIM: strip, shaded, textured, fog, mixed
        const float turn = 1.5f + 0.25f * float(layer);
        for (int corner = 0; corner < 4; ++corner) {
            const std::uint32_t x = corner & 1 ? kWidth : 0, y = corner & 2 ? kHeight : 0;
            s.reg(0x02, bits(corner & 1 ? turn : 0.f) | bits(corner & 2 ? turn : 0.f) << 32);                       // ST
            s.reg(0x01, (0x60708090u ^ std::uint32_t(corner) * 0x00101010u) | bits(1.f) << 32);                    // RGBAQ
            s.reg(0x04, x * 16 | std::uint64_t{y} * 16 << 16 | std::uint64_t(1000 + layer * 100) << 32 | 0xc0ull << 56);  // XYZF2
        }
    }
}

}

Measured measure_card(int wanted) {
    const std::string before = std::getenv("COREGS_HW_SCALE") ? std::getenv("COREGS_HW_SCALE") : "";
    _putenv_s("COREGS_HW_SCALE", size_text(wanted).c_str());
    Measured best;
    const auto start = Clock::now();
    try {
        coregs::Renderer card;
        std::string why;
        const coregs::Options options = coregs::parse_options([](const char *name) { return std::getenv(name); });
        if (card.init(options, why)) {
            const double ready = ms_since(start);
            Stream s;
            prepare(s);
            bool ok = card.gif_transfer(3, s.close().data(), s.close().size());
            // A card at rest runs slowly at first, and shaders that are made while it draws come a little later: the shortest of the
            // last pictures counts.
            // The very first ones do not: with Direct3D the driver finishes the big shader in there, seconds on some cards.
            std::vector<double> times;
            const auto begin = Clock::now();
            auto drawing = begin;
            int first = 2;
            while (ok && ms_since(begin) < 8000 && (first || times.size() < 3 || ms_since(drawing) < 400)) {
                s.clear();
                picture(s);
                const auto from = Clock::now();
                ok = card.gif_transfer(3, s.close().data(), s.close().size());
                card.flush();
                card.next_frame();
                card.wait_idle();
                ok = ok && card.map_vram(0, 256);  // reading a pixel back waits for the card itself with every interface
                if (first) {
                    if (!--first) drawing = Clock::now();
                    continue;
                }
                times.push_back(ms_since(from));
                if (times.size() >= 8 && ms_since(drawing) > 100 && auto_scale(wanted, times.back() * 1.3) == wanted) break;  // fast enough
            }
            best.api = card.device_report().api;
            if (ok && times.size() >= 3) best.ms = *std::min_element(times.begin() + times.size() / 2, times.end());
            std::printf("[video] measured %s, %s at %dx: %.2f ms for a picture of %d layers (%zu in %.0f ms; ready after %.0f, first ones %.0f)\n",
                        card.device_report().device_name.c_str(), best.api.c_str(), wanted, best.ms, kLayers,
                        times.size(), ms_since(drawing), ready, std::chrono::duration<double, std::milli>(drawing - begin).count());
        } else {
            std::printf("[video] not measured: %s\n", why.c_str());
        }
    } catch (const std::exception &e) {
        std::printf("[video] not measured: %s\n", e.what());
    }
    _putenv_s("COREGS_HW_SCALE", before.c_str());
    return best;
}

std::string size_text(double size) {
    char text[16];
    std::snprintf(text, sizeof text, "%g", size);
    return text;
}

bool under_wine() {
    const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    return ntdll && GetProcAddress(ntdll, "wine_get_version");
}

bool has_direct3d11(bool ordered) {
    if (under_wine()) return false;  // there it is Vulkan again, with a detour
    const char *asked = std::getenv("COREGS_HW_ADAPTER");
    const coregs::caps::Report report = coregs::caps::probe(coregs::caps::Api::d3d11);
    const coregs::caps::Adapter *card = report.best(asked ? asked : "");
    return card && !card->software && (card->ordered_pixels || !ordered);
}

std::string automatic_api() {
    if (under_wine()) return "";
    const char *asked = std::getenv("COREGS_HW_ADAPTER");
    const coregs::caps::Report vulkan = coregs::caps::probe(coregs::caps::Api::vulkan);
    const coregs::caps::Adapter *card = vulkan.best(asked ? asked : "");
    return card && card->vendor_id == 0x1002 && has_direct3d11(true) ? "d3d11" : "";
}

}
