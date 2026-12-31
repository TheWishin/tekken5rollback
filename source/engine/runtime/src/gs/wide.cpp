// SPDX-License-Identifier: GPL-3.0-or-later
#include "wide.hpp"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <vector>

namespace ps2::gs::wide {
namespace {

constexpr int kSub = 16;               // GS coordinates have 1/16 pixel
constexpr std::uint32_t kEnough = 24;  // triangles with depth beyond an edge that make a stage
constexpr int kHold = 12;              // frames without them before the sides close

std::atomic<bool> g_want{false}, g_used{false};
bool g_on = false;
bool g_open = false;  // the sides show the stage
int g_closing = 0;
std::uint64_t g_blank = 1;

struct Path {
    bool active = false;
    std::uint32_t nloop = 0, loop = 0, nreg = 0, reg = 0, flg = 0;
    std::uint64_t regs = 0;
    std::uint32_t looked = 0;  // how many of a loop's registers matter here
    std::uint8_t at[16]{}, code[16]{};
};
Path g_paths[4];

// The registers as the renderer has them (the scissor squeezed where it was).
struct Context {
    std::uint64_t frame = 0, scissor = 0, offset = 0, tex0 = 0, test = 0, zbuf = 0;
    std::uint8_t seen = 0;    // FRAME, SCISSOR and XYOFFSET came by: 7
    bool main = false;        // draws into a picture as wide as the screen
    bool copies = false;      // its texture is such a picture
    std::uint64_t marked = 0; // the frame its target was noted in
    int width = 640, height = 448, centre = 0;
};
Context g_ctx[2];
std::uint64_t g_prim = 0, g_prmode = 0, g_ac = 1, g_dither = 0, g_scan = 0, g_buffer = 0;

// Pictures drawn with this view: a texture out of one is a copy or an effect over the whole picture and stays as it is.
struct Target {
    std::uint32_t base = ~0u;
    std::uint64_t blank = 0;  // the last frame that drew into it
    std::uint64_t frame = 0, zbuf = 0;
    int width = 0, height = 0;
};
Target g_targets[8];

// Smaller copies of a picture, made by copying (glow, blur): drawn back over the picture they stay as they are too.
struct Echo {
    std::uint32_t base = ~0u;
    std::uint64_t blank = 0;
};
Echo g_echoes[8];

// The transfer as it came and its copy, made when the first value changes: most of the bytes are textures.
std::vector<std::uint8_t> g_copy;
const std::uint8_t *g_from = nullptr;
std::uint32_t g_size = 0;
bool g_copied = false;
std::uint32_t g_solid;      // triangles with depth anywhere: a camera that looks into the sky ends no scene
std::uint32_t g_beyond[2];  // triangles with depth beyond the left and the right edge

struct Stats {
    std::uint64_t squeezed = 0, whole = 0, masked = 0;
} g_stats;

struct Vertex {
    std::uint8_t *at = nullptr;  // where its X is written, in this call
    std::uint32_t raw = 0;
    int x = 0, y = 0;
    std::uint32_t z = 0;
};
Vertex g_last[3];
std::uint32_t g_count = 0;

// The triangles since the last PRIM: a flat rectangle over the whole picture is one.
struct Run {
    Vertex v[6];
    std::uint32_t count = 0;
} g_run;

std::uint32_t kind() { return static_cast<std::uint32_t>(g_prim) & 7u; }
std::uint32_t attributes() { return static_cast<std::uint32_t>(g_ac & 1u ? g_prim : g_prmode); }
Context &context() { return g_ctx[attributes() >> 9 & 1u]; }
bool colour(std::uint32_t psm) { return psm == 0 || psm == 1 || psm == 2 || psm == 0xA; }

Target *target(std::uint32_t base) {
    for (Target &t : g_targets)
        if (t.base == base) return &t;
    return nullptr;
}

void texture_of(Context &c) {
    const auto base = static_cast<std::uint32_t>(c.tex0) & 0x3FFFu, wide = static_cast<std::uint32_t>(c.tex0 >> 14) & 63u;
    c.copies = std::any_of(std::begin(g_echoes), std::end(g_echoes), [base](const Echo &e) { return e.base == base && e.blank == g_blank; });
    if (c.copies || wide < 8 || !colour(static_cast<std::uint32_t>(c.tex0 >> 20) & 63u) || (static_cast<std::uint32_t>(c.tex0 >> 26) & 15u) < 9) return;
    c.copies = target(base) != nullptr;  // however long ago: a loading picture is drawn once and copied all the time
}

void mark(Context &c) {
    const std::uint32_t base = (static_cast<std::uint32_t>(c.frame) & 0x1FFu) * 32;
    Target *t = target(base);
    if (!t) t = std::min_element(std::begin(g_targets), std::end(g_targets), [](const Target &a, const Target &b) { return a.blank < b.blank; });
    *t = Target{base, g_blank, c.frame, c.zbuf, c.width, c.height};
    c.marked = g_blank;
}

void echo(const Context &c) {
    const std::uint32_t base = (static_cast<std::uint32_t>(c.frame) & 0x1FFu) * 32;
    Echo *oldest = g_echoes;
    for (Echo &e : g_echoes) {
        if (e.base == base) {
            e.blank = g_blank;
            return;
        }
        if (e.blank < oldest->blank) oldest = &e;
    }
    *oldest = Echo{base, g_blank};
}

void shape(Context &c) {
    const int buffer = static_cast<int>(c.frame >> 16 & 63u) * 64;
    const int x0 = static_cast<int>(c.scissor & 0x7FFu), x1 = static_cast<int>(c.scissor >> 16 & 0x7FFu) + 1;
    c.main = c.seen == 7 && buffer >= 512 && buffer <= 704 && colour(static_cast<std::uint32_t>(c.frame >> 24) & 63u);
    c.marked = 0;
    if (!c.main) return;
    if (x0 == 0 && x1 >= 512) {
        c.width = std::min(x1, buffer);
        c.height = static_cast<int>(c.scissor >> 48 & 0x7FFu) + 1;
    }
    c.width = std::min(c.width, buffer);
    c.centre = static_cast<int>(c.offset & 0xFFFFu) + c.width / 2 * kSub;
}

// The place of a value in the copy.
std::uint8_t *own(const std::uint8_t *at) {
    if (!g_copied) {
        const std::size_t bytes = static_cast<std::size_t>(g_size) * 16;
        if (g_copy.size() < bytes) g_copy.resize(bytes);
        std::memcpy(g_copy.data(), g_from, bytes);
        g_copied = true;
    }
    return g_copy.data() + (at - g_from);
}

// 3/4 around the centre, to the nearest 1/16 pixel; equal places stay equal, so no seams open.
std::uint32_t squeeze(const Context &c, std::uint32_t x) {
    return static_cast<std::uint32_t>(std::clamp(c.centre + (((static_cast<int>(x) - c.centre) * 3 + 2) >> 2), 0, 0xFFFF));
}

void put_x(std::uint8_t *at, std::uint32_t x) {
    const auto v = static_cast<std::uint16_t>(x);
    std::memcpy(at, &v, 2);
}

// Fills, fades and effects over the whole picture reach the sides.
bool stays(const Context &c, int x0, int x1, int y0, int y1, bool sprite) {
    const bool across = x0 <= kSub && x1 >= (c.width - 1) * kSub, high = (y1 - y0) * 9 >= c.height * kSub * 8;
    if (!(attributes() >> 4 & 1u)) return across || high;
    if (c.copies && sprite) return true;
    return g_open && high && (across || sprite);
}

void end_run() {
    Run &r = g_run;
    if (r.count >= 3 && r.count <= 6 && g_on) {
        const Context &c = context();
        int x0 = r.v[0].x, x1 = x0, y0 = r.v[0].y, y1 = y0;
        bool flat = c.main;
        for (std::uint32_t i = 0; i < r.count; ++i) {
            const Vertex &v = r.v[i];
            flat = flat && v.z == r.v[0].z;
            x0 = std::min(x0, v.x), x1 = std::max(x1, v.x);
            y0 = std::min(y0, v.y), y1 = std::max(y1, v.y);
        }
        if (flat && x0 <= kSub && x1 >= (c.width - 1) * kSub && stays(c, x0, x1, y0, y1, false)) {
            for (std::uint32_t i = 0; i < r.count; ++i) put_x(r.v[i].at, r.v[i].raw);
            ++g_stats.whole;
        }
    }
    r.count = 0;
}

void set_prim(std::uint64_t v) {
    end_run();
    g_prim = v & 0x7FFu;
    g_count = 0;
}

// `from`: where the X coordinate stands; `kick`: the vertex draws.
void vertex(const std::uint8_t *from, std::uint32_t x, std::uint32_t y, std::uint32_t z, bool kick) {
    Context &c = context();
    if (!c.main) {
        if (c.copies && kick && kind() == 6 && attributes() >> 4 & 1u) echo(c);
        return;
    }
    if (c.marked != g_blank) mark(c);
    std::uint8_t *at = own(from);
    const Vertex v{at, x, static_cast<int>(x) - static_cast<int>(c.offset & 0xFFFFu), static_cast<int>(y) - static_cast<int>(c.offset >> 32 & 0xFFFFu), z};
    put_x(at, squeeze(c, x));
    const std::uint32_t k = kind();
    if (k == 6) {
        if (!(g_count++ & 1u)) {
            g_last[0] = v;
            return;
        }
        const Vertex &a = g_last[0];
        if (a.at && kick && stays(c, std::min(a.x, v.x), std::max(a.x, v.x), std::min(a.y, v.y), std::max(a.y, v.y), true)) {
            put_x(a.at, a.raw);
            put_x(v.at, v.raw);
            ++g_stats.whole;
        } else {
            ++g_stats.squeezed;
        }
        return;
    }
    if (k < 3 || k > 5) return;
    if (g_run.count < 6) g_run.v[g_run.count] = v;
    ++g_run.count;
    const Vertex &a = g_last[(g_count + 1) % 3], &b = g_last[(g_count + 2) % 3];
    // A stage has textures; the untextured 3D of a loading game comes and goes at the edges.
    if (kick && g_count >= 2 && (attributes() >> 4 & 1u) && (g_beyond[0] < kEnough || g_beyond[1] < kEnough) && (z != a.z || z != b.z)) {
        ++g_solid;
        const int w = c.width * kSub, side = w / 6;
        if (std::max({v.y, a.y, b.y}) > 0 && std::min({v.y, a.y, b.y}) < c.height * kSub) {
            const int x0 = std::min({v.x, a.x, b.x}), x1 = std::max({v.x, a.x, b.x});
            g_beyond[0] += x0 < -side / 2 && x1 > -side;
            g_beyond[1] += x1 > w + side / 2 && x0 < w + side;
        }
    }
    g_last[g_count % 3] = v;
    if (++g_count == 6) g_count = 3;
}

// A register with its value; `at` is where the value stands.
void address(std::uint32_t reg, std::uint64_t v, const std::uint8_t *at) {
    Context &c = g_ctx[reg & 1u];  // for the registers that exist twice, the even one first
    switch (reg) {
    case 0x00: set_prim(v); break;
    case 0x04: case 0x0C: if (g_on) vertex(at, v & 0xFFFFu, v >> 16 & 0xFFFFu, v >> 32 & 0xFFFFFFu, reg == 0x04); break;
    case 0x05: case 0x0D: if (g_on) vertex(at, v & 0xFFFFu, v >> 16 & 0xFFFFu, static_cast<std::uint32_t>(v >> 32), reg == 0x05); break;
    case 0x06: case 0x07: end_run(), c.tex0 = v, texture_of(c); break;
    case 0x18: case 0x19: end_run(), c.offset = v, c.seen |= 1, shape(c); break;
    case 0x1A: end_run(), g_ac = v; break;
    case 0x1B: end_run(), g_prmode = v; break;
    case 0x22: g_scan = v; break;
    case 0x45: g_dither = v; break;
    case 0x40: case 0x41: {
        end_run(), c.scissor = v, c.seen |= 2, shape(c);
        const auto x0 = static_cast<int>(v & 0x7FFu), x1 = static_cast<int>(v >> 16 & 0x7FFu) + 1;
        if (g_on && c.main && (x0 > 0 || x1 < c.width)) {  // a window inside the picture
            const int n0 = x0 > 0 ? c.width / 8 + x0 * 3 / 4 : 0, n1 = x1 < c.width ? c.width / 8 + (x1 * 3 + 3) / 4 : x1;
            c.scissor = (v & ~0x7FF07FFull) | static_cast<std::uint64_t>(n0) | static_cast<std::uint64_t>(std::max(n1 - 1, 0)) << 16;
            std::memcpy(own(at), &c.scissor, 8);
        }
        break;
    }
    case 0x47: g_ctx[0].test = v; break;
    case 0x4C: case 0x4D: end_run(), c.frame = v, c.seen |= 4, shape(c); break;
    case 0x4E: case 0x4F: c.zbuf = v; break;
    case 0x50: g_buffer = v; break;
    case 0x53:
        // Something else is loaded where a picture was: no copy of it any more.
        if (!(v & 3u))
            for (Echo &e : g_echoes)
                if (e.base == (static_cast<std::uint32_t>(g_buffer >> 32) & 0x3FFFu)) e = Echo{};
        if (!(v & 3u) && colour(static_cast<std::uint32_t>(g_buffer >> 56) & 63u) && (g_buffer >> 48 & 63u) >= 8)
            if (Target *t = target(static_cast<std::uint32_t>(g_buffer >> 32) & 0x3FFFu)) *t = Target{};
        break;
    default: break;
    }
}

void packed(std::uint32_t code, const std::uint8_t *q) {
    std::uint64_t d[2];
    std::memcpy(d, q, 16);
    const auto x = static_cast<std::uint32_t>(d[0]) & 0xFFFFu, y = static_cast<std::uint32_t>(d[0] >> 32) & 0xFFFFu;
    switch (code) {
    case 0x4: vertex(q, x, y, static_cast<std::uint32_t>(d[1] >> 4) & 0xFFFFFFu, !(d[1] >> 47 & 1u)); break;
    case 0x5: vertex(q, x, y, static_cast<std::uint32_t>(d[1]), !(d[1] >> 47 & 1u)); break;
    case 0xC: vertex(q, x, y, static_cast<std::uint32_t>(d[1] >> 4) & 0xFFFFFFu, false); break;
    case 0xD: vertex(q, x, y, static_cast<std::uint32_t>(d[1]), false); break;
    case 0xE: address(static_cast<std::uint32_t>(d[1]) & 0xFFu, d[0], q); break;
    default: address(code, d[0], q); break;
    }
}

// Loops with one vertex each, long enough to be no flat rectangle: once both sides are known to be drawn, only X is left.
bool plain(const Path &p, const std::uint8_t *q, std::uint32_t loops) {
    if (p.looked != 1 || p.code[0] == 0x0 || (p.code[0] & 7u) >= 6 || g_beyond[0] < kEnough || g_beyond[1] < kEnough) return false;
    const Context &c = context();
    const std::uint32_t k = kind();
    if (!c.main || c.marked != g_blank || k < 3 || k > 5 || g_run.count + loops <= 6) return false;
    g_run.count += loops;
    g_count = 0;
    std::uint8_t *at = own(q + static_cast<std::size_t>(p.at[0]) * 16);
    for (const std::size_t step = static_cast<std::size_t>(p.nreg) * 16; loops--; at += step) {
        std::uint16_t x;
        std::memcpy(&x, at, 2);
        put_x(at, squeeze(c, x));
    }
    return true;
}

// Which registers of a packed loop are looked at. With the picture at 4:3 only the state is followed.
bool looked_at(std::uint32_t code) {
    switch (code) {
    case 0x0: case 0x6: case 0x7: case 0xE: return true;
    case 0x4: case 0x5: case 0xC: case 0xD: return g_on;
    default: return false;
    }
}

void look(Path &p) {
    p.looked = 0;
    if (p.flg != 0) return;
    for (std::uint32_t r = 0; r < p.nreg; ++r) {
        const std::uint32_t code = static_cast<std::uint32_t>(p.regs >> (r * 4)) & 0xFu;
        if (looked_at(code)) p.at[p.looked] = static_cast<std::uint8_t>(r), p.code[p.looked++] = static_cast<std::uint8_t>(code);
    }
}

void open_tag(Path &p, const std::uint8_t *q) {
    std::uint64_t d[2];
    std::memcpy(d, q, 16);
    p.nloop = static_cast<std::uint32_t>(d[0]) & 0x7FFFu;
    p.flg = static_cast<std::uint32_t>(d[0] >> 58) & 3u;
    p.nreg = static_cast<std::uint32_t>(d[0] >> 60) & 0xFu;
    if (!p.nreg) p.nreg = 16;
    p.regs = d[1];
    p.loop = p.reg = 0;
    p.active = p.nloop != 0;
    if ((d[0] >> 46 & 1u) && p.flg == 0) set_prim(d[0] >> 47 & 0x7FFu);
    look(p);
}

void walk(Path &p, const std::uint8_t *data, std::uint32_t qwc) {
    const auto next = [&p] {
        if (++p.reg < p.nreg) return;
        p.reg = 0;
        ++p.loop;
    };
    for (std::uint32_t i = 0; i < qwc;) {
        const std::uint8_t *q = data + static_cast<std::size_t>(i) * 16;
        const std::uint32_t left = qwc - i;
        if (!p.active) {
            open_tag(p, q);
            ++i;
            continue;
        }
        if (p.flg >= 2) {  // image data
            const std::uint32_t run = std::min(left, p.nloop - p.loop);
            p.loop += run;
            i += run;
        } else if (p.flg == 1) {
            for (int half = 0; half < 2 && p.loop < p.nloop; ++half, next()) {
                const std::uint32_t code = static_cast<std::uint32_t>(p.regs >> (p.reg * 4)) & 0xFu;
                std::uint64_t v;
                std::memcpy(&v, q + half * 8, 8);
                if (code < 0xE) address(code, v, q + half * 8);
            }
            ++i;
        } else if (p.reg == 0 && left >= p.nreg) {  // whole loops
            const std::uint32_t loops = std::min(left / p.nreg, p.nloop - p.loop);
            if (p.looked && !plain(p, q, loops))
                for (std::uint32_t n = 0; n < loops; ++n, q += static_cast<std::size_t>(p.nreg) * 16)
                    for (std::uint32_t r = 0; r < p.looked; ++r) packed(p.code[r], q + static_cast<std::size_t>(p.at[r]) * 16);
            p.loop += loops;
            i += loops * p.nreg;
        } else {
            const std::uint32_t code = static_cast<std::uint32_t>(p.regs >> (p.reg * 4)) & 0xFu;
            if (looked_at(code)) packed(code, q);
            next();
            ++i;
        }
        if (p.loop >= p.nloop) p.active = false;
    }
}

// Black sides over every picture this frame drew, and the registers as they were.
void close_sides(std::vector<std::uint64_t> &out) {
    const auto put = [&out](std::uint32_t reg, std::uint64_t v) { out.push_back(v), out.push_back(reg); };
    out = {0, 0xE};
    put(0x1A, 1), put(0x00, 6), put(0x18, 0), put(0x47, 0x30000), put(0x22, 0), put(0x45, 0), put(0x01, 0x3F80000080000000ull);
    for (const Target &t : g_targets) {
        if (!t.width || t.blank != g_blank) continue;
        const auto w = static_cast<std::uint64_t>(t.width), h = static_cast<std::uint64_t>(t.height), side = w / 8;
        put(0x4C, (t.frame & 0xFFFFFFFFull) | 0xFF00000000000000ull);  // the upper byte can hold textures
        put(0x4E, t.zbuf | 1ull << 32);
        put(0x40, (w - 1) << 16 | (h - 1) << 48);
        put(0x05, 0), put(0x05, side * 16 | h * 16 << 16);
        put(0x05, (w - side) * 16), put(0x05, w * 16 | h * 16 << 16);
    }
    const Context &c = g_ctx[0];
    put(0x4C, c.frame), put(0x4E, c.zbuf), put(0x40, c.scissor), put(0x18, c.offset), put(0x47, c.test);
    put(0x22, g_scan), put(0x45, g_dither), put(0x1A, g_ac), put(0x00, g_prim);
    out[0] = (out.size() / 2 - 1) | 0x8000u | 1ull << 60;
    g_count = 0;
    ++g_stats.masked;
}

}

void want(bool on) { g_want = on, g_used = true; }
bool wanted() { return g_want; }
bool on() { return g_on; }

void reset_paths() {
    for (Path &p : g_paths) p = Path{};
}

const std::uint8_t *filter(int path, const std::uint8_t *data, std::uint32_t qwc) {
    if (!g_used) return data;
    g_from = data, g_size = qwc, g_copied = false;
    walk(g_paths[path & 3], data, qwc);
    // Places in this copy are gone with the next one.
    end_run();
    g_last[0].at = nullptr;
    return g_copied ? g_copy.data() : data;
}

std::uint32_t vblank(const std::uint8_t *&packet) {
    static const bool talks = std::getenv("PS2G_WIDE_DEBUG") != nullptr;
    static std::vector<std::uint64_t> out;
    out.clear();
    if (g_on) {
        const bool drawn = std::any_of(std::begin(g_targets), std::end(g_targets), [](const Target &t) { return t.width && t.blank == g_blank; });
        const bool was = g_open;
        if (g_beyond[0] >= kEnough && g_beyond[1] >= kEnough) g_open = true, g_closing = kHold;
        else if (g_solid >= kEnough) g_closing = kHold;
        else if (drawn && g_open && --g_closing <= 0) g_open = false;
        if (talks && (was != g_open || g_blank % 60 == 0))
            std::fprintf(stderr, "[wide] frame %llu sides %s, beyond %u/%u, squeezed %llu, whole %llu\n", static_cast<unsigned long long>(g_blank),
                         g_open ? "open" : "closed", g_beyond[0], g_beyond[1], static_cast<unsigned long long>(g_stats.squeezed), static_cast<unsigned long long>(g_stats.whole));
        const bool idle = std::none_of(std::begin(g_paths), std::end(g_paths), [](const Path &p) { return p.active; });
        if (!g_open && drawn && idle && g_ctx[0].seen == 7) close_sides(out);
    }
    g_beyond[0] = g_beyond[1] = g_solid = 0;
    ++g_blank;
    if (g_on != g_want) {
        g_on = g_want;
        g_open = false;
        for (Target &t : g_targets) t = Target{};  // these have the other shape
        for (Path &p : g_paths) look(p);
    }
    packet = reinterpret_cast<const std::uint8_t *>(out.data());
    return static_cast<std::uint32_t>(out.size() / 2);
}

}
