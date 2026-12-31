// SPDX-License-Identifier: GPL-3.0-or-later
#include "redo.hpp"

#include "gif.hpp"
#include "wide.hpp"
#include "../vif.hpp"
#include "../vu_micro.hpp"

#include "ps2/gs_observer.hpp"
#include "ps2/state.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace ps2::gs::redo {

namespace {

constexpr unsigned kKept = 32;    // boundaries kept, by frame number
constexpr unsigned kWindow = 12;  // frames within which a correction can come (rollback.hpp keeps as many)
constexpr std::uint32_t kBlocks = 16384;

// GS memory in columns of 64 bytes, four to a block: the same bytes are the same quarter of a block in every pixel format, and
// the smallest palette (8 x 2 pixels of 32 bits) is exactly one.
struct Columns {
    std::uint8_t of[kBlocks] = {};
    std::uint32_t count = 0;  // blocks with a column set
    void set(std::uint32_t block, std::uint32_t mask) {
        if (!of[block] && mask) ++count;
        of[block] |= static_cast<std::uint8_t>(mask);
    }
    void clear(std::uint32_t block, std::uint32_t mask) {
        const std::uint8_t old = of[block];
        of[block] = static_cast<std::uint8_t>(old & ~mask);
        if (old && !of[block]) --count;
    }
    void none() {
        if (count) std::memset(of, 0, sizeof of);
        count = 0;
    }
};

bool g_on = false;
Stats g_stats;

double now_us() { return std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

// ---- which blocks (256 bytes) of GS memory an upload covers

constexpr std::uint8_t kBlock32[4][8] = {{0, 1, 4, 5, 16, 17, 20, 21}, {2, 3, 6, 7, 18, 19, 22, 23}, {8, 9, 12, 13, 24, 25, 28, 29}, {10, 11, 14, 15, 26, 27, 30, 31}};
constexpr std::uint8_t kBlock16[8][4] = {{0, 2, 8, 10}, {1, 3, 9, 11}, {4, 6, 12, 14}, {5, 7, 13, 15}, {16, 18, 24, 26}, {17, 19, 25, 27}, {20, 22, 28, 30}, {21, 23, 29, 31}};
constexpr std::uint8_t kBlock16S[8][4] = {{0, 2, 16, 18}, {1, 3, 17, 19}, {8, 10, 24, 26}, {9, 11, 25, 27}, {4, 6, 20, 22}, {5, 7, 21, 23}, {12, 14, 28, 30}, {13, 15, 29, 31}};

struct Format {
    std::uint32_t bits, block_w, block_h, page_w, page_h;
    bool whole;  // writes every bit of the words it touches
    bool wide;   // blocks in the order of 32-bit pixels (8 x 4 a page), otherwise 4 x 8
    bool s, z;
};

Format format(std::uint32_t psm) {
    switch (psm) {
    case 0x00: return {32, 8, 8, 64, 32, true, true, false, false};
    case 0x01: return {24, 8, 8, 64, 32, false, true, false, false};
    case 0x02: return {16, 16, 8, 64, 64, true, false, false, false};
    case 0x0A: return {16, 16, 8, 64, 64, true, false, true, false};
    case 0x13: return {8, 16, 16, 128, 64, true, true, false, false};
    case 0x14: return {4, 32, 16, 128, 128, true, false, false, false};
    case 0x1B: return {8, 8, 8, 64, 32, false, true, false, false};
    case 0x24: case 0x2C: return {4, 8, 8, 64, 32, false, true, false, false};
    case 0x30: return {32, 8, 8, 64, 32, true, true, false, true};
    case 0x31: return {24, 8, 8, 64, 32, false, true, false, true};
    case 0x32: return {16, 16, 8, 64, 64, true, false, false, true};
    case 0x3A: return {16, 16, 8, 64, 64, true, false, true, true};
    default: return {32, 8, 8, 64, 32, false, true, false, false};
    }
}

// One block of an upload: its number, the columns it touches, and those it writes completely.
constexpr std::uint32_t entry(std::uint32_t block, std::uint32_t touched, std::uint32_t whole) { return block | touched << 16 | whole << 24; }
constexpr std::uint32_t block_of(std::uint32_t e) { return e & 0x3FFFu; }
constexpr std::uint32_t touched(std::uint32_t e) { return (e >> 16) & 0xFu; }
constexpr std::uint32_t whole(std::uint32_t e) { return e >> 24; }

struct Upload {
    std::uint64_t buf = 0, pos = 0, reg = 0;
    std::uint64_t id = 0;    // what it writes and where: equal ids leave equal memory
    std::uint32_t want = 0;  // bytes the transfer takes
    std::vector<std::uint8_t> data;
    std::vector<std::uint32_t> blocks;  // entry(), row by row
};

std::uint64_t content(const Upload &u, const std::uint8_t *data, std::size_t size) {
    constexpr std::uint64_t k = 0x9E3779B185EBCA87ull;
    std::uint64_t h[4] = {u.buf * k, u.pos + k, u.reg ^ k, size};
    std::size_t i = 0;
    for (; i + 32 <= size; i += 32) {
        std::uint64_t w[4];
        std::memcpy(w, data + i, 32);
        for (int n = 0; n < 4; ++n) h[n] = std::rotl(h[n] + w[n] * k, 31) * 0xC2B2AE3D27D4EB4Full;
    }
    for (; i < size; ++i) h[0] = (h[0] ^ data[i]) * k;
    std::uint64_t all = h[0] ^ std::rotl(h[1], 7) ^ std::rotl(h[2], 12) ^ std::rotl(h[3], 18);
    all = (all ^ (all >> 32)) * k;
    return (all ^ (all >> 29)) | 1u;
}

void cover(Upload &u) {
    u.blocks.clear();
    const std::uint32_t bp = static_cast<std::uint32_t>(u.buf >> 32) & 0x3FFFu, psm = static_cast<std::uint32_t>(u.buf >> 56) & 0x3Fu;
    const std::uint32_t bw = static_cast<std::uint32_t>(u.buf >> 48) & 0x3Fu;
    const std::uint32_t x0 = static_cast<std::uint32_t>(u.pos >> 32) & 0x7FFu, y0 = static_cast<std::uint32_t>(u.pos >> 48) & 0x7FFu;
    const std::uint32_t w = static_cast<std::uint32_t>(u.reg) & 0xFFFu, h = static_cast<std::uint32_t>(u.reg >> 32) & 0xFFFu;
    const Format f = format(psm);
    const std::uint32_t pages = std::max(1u, f.page_w == 128 ? bw >> 1 : bw);
    const bool complete = u.data.size() >= u.want;
    if (!w || !h) return;
    const std::uint32_t row = f.block_h / 4;  // rows of a column
    for (std::uint32_t y = y0 - y0 % f.block_h; y < y0 + h; y += f.block_h)
        for (std::uint32_t x = x0 - x0 % f.block_w; x < x0 + w; x += f.block_w) {
            const std::uint32_t c = x % f.page_w / f.block_w, r = y % f.page_h / f.block_h;
            std::uint32_t in = f.wide ? kBlock32[r][c] : f.s ? kBlock16S[r][c] : kBlock16[r][c];
            if (f.z) in ^= 24;
            const std::uint32_t block = (bp + (y / f.page_h * pages + x / f.page_w) * 32 + in) % kBlocks;
            const bool wide = f.whole && complete && x >= x0 && x + f.block_w <= x0 + w;
            std::uint32_t some = 0, all = 0;
            for (std::uint32_t i = 0; i < 4; ++i) {
                const std::uint32_t top = y + i * row;
                if (top + row <= y0 || top >= y0 + h) continue;
                some |= 1u << i;
                if (wide && top >= y0 && top + row <= y0 + h) all |= 1u << i;
            }
            u.blocks.push_back(entry(block, some, all));
        }
}

// ---- the render thread's copy of what the stream says

struct Path {
    bool active = false, eop = false, plain = false;
    std::uint32_t nloop = 0, loop = 0, nreg = 0, reg = 0, flg = 0;
    std::uint64_t regs = 0;
};

constexpr unsigned kRegs = 0x55;

struct Registers {
    Path paths[4];
    std::uint64_t value[kRegs] = {};
    bool set[kRegs] = {};
    std::uint64_t privileged[16] = {};
    bool privileged_set[16] = {};
    bool transfer = false;  // `g_upload` still takes data
    int last_clut = 0;      // the context whose TEX0 loaded the palette last
};

Registers g_now;
Upload g_upload;
std::uint64_t g_sent_privileged[16] = {};
// Which uploads a block's bytes come from, as one number: by the stream, and by what the renderer was given.
using Origins = std::array<std::uint64_t, kBlocks>;
Origins g_origin{}, g_given{};
struct Boundary {
    std::uint64_t frame = ~0ull;
    Registers registers;
    Upload upload;
    std::unique_ptr<Origins> origin;
};
Boundary g_boundary[kKept];

// Every upload of which something may still be seen, oldest first. The games send the same textures every frame: equal ones share
// their bytes.
struct Entry {
    std::uint64_t frame;
    std::shared_ptr<const Upload> upload;
};
std::deque<Entry> g_log;
std::unordered_map<std::uint64_t, std::weak_ptr<const Upload>> g_known;
std::size_t g_log_checked = 0;
std::uint64_t g_frame = 0;
Mode g_mode = kIdle;
bool g_behind = false;  // behind: GS memory and registers are not what the stream says

void note(Origins &o, const Upload &u) {
    for (const std::uint32_t e : u.blocks) {
        std::uint64_t &b = o[block_of(e)];
        b = whole(e) == 15 ? u.id : std::rotl(b, 5) * 0x9FB21C651E98DF25ull + u.id;
    }
}

// Forgets uploads of which nothing is left in GS memory, whatever frame is asked back.
void clean() {
    static Columns covered;
    static std::vector<char> dead;
    static std::unordered_set<std::uint64_t> seen;
    covered.none();
    seen.clear();
    dead.assign(g_log.size(), 0);
    std::size_t gone = 0;
    for (std::size_t i = g_log.size(); i-- > 0;) {
        const Upload &u = *g_log[i].upload;
        if (g_mode != kIdle && g_log[i].frame + kWindow > g_frame) continue;
        bool alive = false;
        for (const std::uint32_t e : u.blocks) alive = alive || (touched(e) & ~covered.of[block_of(e)]);
        const bool complete = u.data.size() >= u.want;
        // The same rectangle written once more: also where it is smaller than a column.
        if (alive && complete) alive = seen.insert((u.buf * 0x9E3779B185EBCA87ull ^ u.pos) * 0xC2B2AE3D27D4EB4Full ^ u.reg).second;
        if (!alive) {
            dead[i] = 1;
            ++gone;
            continue;
        }
        for (const std::uint32_t e : u.blocks) covered.set(block_of(e), whole(e));
    }
    if (gone) {
        std::size_t to = 0;
        for (std::size_t i = 0; i < g_log.size(); ++i) {
            if (dead[i]) continue;
            if (to != i) g_log[to] = std::move(g_log[i]);
            ++to;
        }
        g_log.erase(g_log.begin() + static_cast<std::ptrdiff_t>(to), g_log.end());
        std::erase_if(g_known, [](const auto &k) { return k.second.expired(); });
    }
    g_log_checked = g_log.size();
}

// The transfer under way is over, with these bytes.
void keep(const std::uint8_t *data, std::size_t size) {
    g_now.transfer = false;
    if (!size) return;
    const std::uint64_t id = content(g_upload, data, size);
    std::weak_ptr<const Upload> &known = g_known[id];
    std::shared_ptr<const Upload> u = known.lock();
    if (!u) {
        auto fresh = std::make_shared<Upload>();
        fresh->buf = g_upload.buf, fresh->pos = g_upload.pos, fresh->reg = g_upload.reg, fresh->want = g_upload.want;
        fresh->id = id;
        fresh->data.assign(data, data + size);
        cover(*fresh);
        known = u = std::move(fresh);
    }
    note(g_origin, *u);
    if (g_mode != kSkip) note(g_given, *u);
    g_log.push_back({g_mode == kIdle ? 0 : g_frame, std::move(u)});
    g_upload.data.clear();
    if (g_log.size() > g_log_checked + 4096) clean();
}

void finish_upload() {
    if (g_now.transfer) keep(g_upload.data.data(), g_upload.data.size());
}

void image(const std::uint8_t *data, std::size_t bytes) {
    if (!g_now.transfer) return;
    if (g_upload.data.empty() && bytes >= g_upload.want) return keep(data, g_upload.want);
    const std::size_t take = std::min<std::size_t>(bytes, g_upload.want - g_upload.data.size());
    g_upload.data.insert(g_upload.data.end(), data, data + take);
    if (g_upload.data.size() >= g_upload.want) finish_upload();
}

// Packets of this side go the way of the stream itself (wide.hpp).
void give(int path, const std::vector<std::uint8_t> &packet) {
    if (!packet.empty()) gif::render(path, packet.data(), static_cast<std::uint32_t>(packet.size() / 16));
}

void put(std::vector<std::uint8_t> &out, std::uint64_t lo, std::uint64_t hi) {
    const std::uint64_t q[2] = {lo, hi};
    const auto *b = reinterpret_cast<const std::uint8_t *>(q);
    out.insert(out.end(), b, b + 16);
}

void write(std::uint32_t r, std::uint64_t v) {
    if (r >= kRegs) return;
    if (r == 0x54) return image(reinterpret_cast<const std::uint8_t *>(&v), 8);
    if (r == 0x53) {
        finish_upload();
        const std::uint32_t dir = static_cast<std::uint32_t>(v) & 3u;
        if (dir == 0) {
            g_upload.buf = g_now.value[0x50];
            g_upload.pos = g_now.value[0x51];
            g_upload.reg = g_now.value[0x52];
            const std::uint64_t pixels = (g_upload.reg & 0xFFFu) * ((g_upload.reg >> 32) & 0xFFFu);
            g_upload.want = static_cast<std::uint32_t>((pixels * format(static_cast<std::uint32_t>(g_upload.buf >> 56) & 0x3Fu).bits + 7) / 8);
            g_upload.data.clear();
            g_now.transfer = g_upload.want != 0;
        } else if (dir == 2 && g_mode == kSkip && observer()) {
            // A copy inside GS memory (neither game makes one in a fight): done at once, frame drawn or not.
            std::vector<std::uint8_t> packet;
            put(packet, 4u | 0x8000u | 1ull << 60, 0xE);
            for (std::uint32_t reg = 0x50; reg < 0x53; ++reg) put(packet, g_now.value[reg], reg);
            put(packet, v, 0x53);
            give(3, packet);
        }
        return;
    }
    if (r == 0x16 || r == 0x17) {  // TEX2 is a part of TEX0
        constexpr std::uint64_t kPart = 0xFFFFFFE003F00000ull;
        std::uint64_t &tex0 = g_now.value[r - 0x10];
        tex0 = (tex0 & ~kPart) | (v & kPart);
        if (v >> 61) g_now.last_clut = r & 1;
        return;
    }
    if ((r == 0x06 || r == 0x07) && v >> 61) g_now.last_clut = r & 1;
    g_now.value[r] = v;
    g_now.set[r] = true;
}

// Registers that only belong to the next vertex, in both packed and register-list form.
constexpr bool of_vertex(std::uint32_t r) { return (r >= 1 && r <= 5) || (r >= 10 && r <= 13) || r == 15; }

void follow(int path, const std::uint8_t *data, std::uint32_t qwc) {
    Path &p = g_now.paths[path];
    for (std::uint32_t i = 0; i < qwc;) {
        const std::uint8_t *at = data + static_cast<std::size_t>(i) * 16;
        std::uint64_t q[2];
        if (!p.active) {
            std::memcpy(q, at, 16);
            p.nloop = static_cast<std::uint32_t>(q[0]) & 0x7FFFu;
            p.eop = (q[0] >> 15) & 1u;
            p.flg = static_cast<std::uint32_t>(q[0] >> 58) & 3u;
            p.nreg = static_cast<std::uint32_t>(q[0] >> 60) & 0xFu;
            if (!p.nreg) p.nreg = 16;
            p.regs = q[1];
            p.loop = p.reg = 0;
            p.active = p.nloop != 0;
            p.plain = true;
            for (std::uint32_t r = 0; r < p.nreg; ++r) {
                const std::uint32_t reg = static_cast<std::uint32_t>(p.regs >> (r * 4)) & 0xFu;
                p.plain = p.plain && (of_vertex(reg) || (p.flg == 1 && reg == 14));
            }
            if (((q[0] >> 46) & 1u) && p.flg == 0) write(0x00, (q[0] >> 47) & 0x7FFu);
            ++i;
            continue;
        }
        if (p.flg >= 2) {
            const std::uint32_t run = std::min(qwc - i, p.nloop - p.loop);
            image(at, static_cast<std::size_t>(run) * 16);
            p.loop += run;
            i += run;
            if (p.loop >= p.nloop) p.active = false;
            continue;
        }
        const std::uint64_t done = static_cast<std::uint64_t>(p.loop) * p.nreg + p.reg, all = static_cast<std::uint64_t>(p.nloop) * p.nreg;
        const std::uint32_t half = p.flg == 1 ? 2 : 1;
        const std::uint32_t run = static_cast<std::uint32_t>(std::min<std::uint64_t>((all - done + half - 1) / half, qwc - i));
        const std::uint64_t used = std::min<std::uint64_t>(static_cast<std::uint64_t>(run) * half, all - done);
        if (!p.plain) {
            std::uint32_t reg = p.reg;
            for (std::uint64_t n = 0; n < used; ++n) {
                const std::uint32_t r = static_cast<std::uint32_t>(p.regs >> (reg * 4)) & 0xFu;
                if (++reg == p.nreg) reg = 0;
                if (p.flg == 0) {
                    if (r == 14) {
                        std::memcpy(q, at + n * 16, 16);
                        write(static_cast<std::uint32_t>(q[1]) & 0xFFu, q[0]);
                    } else if (!of_vertex(r)) {
                        std::memcpy(q, at + n * 16, 8);
                        write(r, q[0]);
                    }
                } else if (r != 14 && !of_vertex(r)) {
                    std::memcpy(q, at + n * 8, 8);
                    write(r, q[0]);
                }
            }
        }
        p.loop = static_cast<std::uint32_t>((done + used) / p.nreg);
        p.reg = static_cast<std::uint32_t>((done + used) % p.nreg);
        if (done + used == all) p.active = false;
        i += run;
    }
}

void send_upload(std::vector<std::uint8_t> &out, std::uint64_t buf, std::uint64_t pos, std::uint64_t reg, const std::uint8_t *data, std::size_t bytes) {
    put(out, 4u | 1ull << 60, 0xE);
    put(out, buf, 0x50);
    put(out, pos, 0x51);
    put(out, reg, 0x52);
    put(out, 0, 0x53);
    const std::size_t size = (bytes + 15) / 16 * 16;
    for (std::size_t at = 0; at < size;) {
        const std::size_t run = std::min<std::size_t>(size - at, 0x7FFFu * 16u), have = std::min(run, bytes - at);
        put(out, run / 16 | (at + run == size ? 0x8000u : 0u) | 2ull << 58, 0);
        out.insert(out.end(), data + at, data + at + have);
        out.insert(out.end(), run - have, 0);
        at += run;
    }
    ++g_stats.resent;
    g_stats.resent_bytes += bytes;
}

// The blocks `from`..`to` (entries of one row) of an upload, or all of it.
void send_part(std::vector<std::uint8_t> &out, const Upload &u, std::size_t from, std::size_t to) {
    const Format f = format(static_cast<std::uint32_t>(u.buf >> 56) & 0x3Fu);
    const std::uint32_t x0 = static_cast<std::uint32_t>(u.pos >> 32) & 0x7FFu, y0 = static_cast<std::uint32_t>(u.pos >> 48) & 0x7FFu;
    const std::uint32_t w = static_cast<std::uint32_t>(u.reg) & 0xFFFu, h = static_cast<std::uint32_t>(u.reg >> 32) & 0xFFFu;
    const std::uint32_t row = (x0 % f.block_w + w + f.block_w - 1) / f.block_w;  // blocks in a row
    const std::uint32_t bx = x0 / f.block_w, by = y0 / f.block_h;
    const std::uint32_t left = std::max(x0, (bx + static_cast<std::uint32_t>(from % row)) * f.block_w), right = std::min(x0 + w, (bx + static_cast<std::uint32_t>(to % row) + 1) * f.block_w);
    const std::uint32_t top = std::max(y0, (by + static_cast<std::uint32_t>(from / row)) * f.block_h), bottom = std::min(y0 + h, (by + static_cast<std::uint32_t>(from / row) + 1) * f.block_h);
    const std::size_t pitch = static_cast<std::size_t>(w) * f.bits / 8, skip = static_cast<std::size_t>(left - x0) * f.bits / 8, wide = static_cast<std::size_t>(right - left) * f.bits / 8;
    static std::vector<std::uint8_t> part;
    part.clear();
    for (std::uint32_t y = top; y < bottom; ++y) {
        const std::size_t at = (y - y0) * pitch + skip;
        part.insert(part.end(), u.data.begin() + static_cast<std::ptrdiff_t>(at), u.data.begin() + static_cast<std::ptrdiff_t>(at + wide));
    }
    constexpr std::uint64_t kPlace = 0x07FF07FF00000000ull;
    send_upload(out, u.buf, (u.pos & ~kPlace) | static_cast<std::uint64_t>(left) << 32 | static_cast<std::uint64_t>(top) << 48, (right - left) | static_cast<std::uint64_t>(bottom - top) << 32, part.data(), part.size());
}

// A part can be cut out: every row and every block starts at a whole byte, and nothing is missing.
bool can_cut(const Upload &u) {
    const Format f = format(static_cast<std::uint32_t>(u.buf >> 56) & 0x3Fu);
    const std::uint32_t x0 = static_cast<std::uint32_t>(u.pos >> 32) & 0x7FFu, w = static_cast<std::uint32_t>(u.reg) & 0xFFFu;
    return u.data.size() >= u.want && (f.bits != 4 || (!(x0 & 1u) && !(w & 1u)));
}

// Sends the blocks again that the renderer has from other uploads than the stream: exactly those. The blocks beside them may
// hold something drawn since, which an upload sent as a whole would cover.
void send_blocks(std::vector<std::uint8_t> &out) {
    static Columns open;
    open.none();
    for (std::uint32_t b = 0; b < kBlocks; ++b)
        if (g_origin[b] != g_given[b]) open.set(b, 15);
    if (!open.count) return;
    static std::vector<std::pair<std::size_t, std::uint32_t>> parts;  // upload, entry; newest upload first
    parts.clear();
    for (std::size_t i = g_log.size(); i-- > 0 && open.count;) {
        const Upload &u = *g_log[i].upload;
        for (std::uint32_t n = 0; n < u.blocks.size(); ++n) {
            const std::uint32_t e = u.blocks[n];
            if (!(open.of[block_of(e)] & touched(e))) continue;
            parts.push_back({i, n});
            open.clear(block_of(e), whole(e));
        }
    }
    for (std::size_t end = parts.size(); end;) {
        std::size_t begin = end - 1;
        while (begin && parts[begin - 1].first == parts[end - 1].first) --begin;
        const Upload &u = *g_log[parts[begin].first].upload;
        if (end - begin == u.blocks.size() || !can_cut(u)) {
            send_upload(out, u.buf, u.pos, u.reg, u.data.data(), u.data.size());
        } else {
            const std::uint32_t bw = format(static_cast<std::uint32_t>(u.buf >> 56) & 0x3Fu).block_w;
            const std::uint32_t row = ((static_cast<std::uint32_t>(u.pos >> 32) & 0x7FFu) % bw + (static_cast<std::uint32_t>(u.reg) & 0xFFFu) + bw - 1) / bw;
            for (std::size_t i = begin; i < end;) {
                std::size_t last = i;
                while (last + 1 < end && parts[last + 1].second == parts[last].second + 1 && parts[last + 1].second % row) ++last;
                send_part(out, u, parts[i].second, parts[last].second);
                i = last + 1;
            }
        }
        end = begin;
    }
    g_given = g_origin;
}

// GS memory and registers become what the stream says they are at this boundary.
void sync() {
    g_behind = false;
    Observer *o = observer();
    if (!o) return;
    const double t0 = now_us();
    o->reset_paths();
    wide::reset_paths();
    static std::vector<std::uint8_t> packet;
    packet.clear();
    send_blocks(packet);
    // Registers. The palette is loaded by the write of TEX0, from the memory just put right: the context that loaded last goes last.
    static const std::uint32_t kOrder[] = {0x1A, 0x18, 0x19, 0x1C, 0x22, 0x3B, 0x3D, 0x08, 0x09, 0x14, 0x15, 0x34, 0x35, 0x36, 0x37, 0x40, 0x41, 0x42, 0x43,
                                           0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4A, 0x4B, 0x4C, 0x4D, 0x4E, 0x4F, 0x50, 0x51, 0x52};
    std::vector<std::uint8_t> regs;
    std::uint32_t n = 0;
    const auto reg = [&](std::uint32_t r) {
        if (g_now.set[r]) put(regs, g_now.value[r], r), ++n;
    };
    put(regs, 0, 0x3F), ++n;  // what was read from GS memory before is old now
    for (const std::uint32_t r : kOrder) reg(r);
    reg(0x06u + static_cast<std::uint32_t>(1 - g_now.last_clut));
    reg(0x06u + static_cast<std::uint32_t>(g_now.last_clut));
    reg(0x1B);
    reg(0x00);
    if (n) {
        put(packet, n | 0x8000u | 1ull << 60, 0xE);
        packet.insert(packet.end(), regs.begin(), regs.end());
    }
    if (g_now.transfer) {
        const std::size_t have = g_upload.data.size() / 16 * 16;
        put(packet, 1u | 0x8000u | 1ull << 60, 0xE);
        put(packet, 0, 0x53);
        for (std::size_t at = 0; at < have; at += 0x7FF0u * 16u) {
            const std::size_t run = std::min<std::size_t>(have - at, 0x7FF0u * 16u);
            put(packet, run / 16 | 0x8000u | 2ull << 58, 0);
            packet.insert(packet.end(), g_upload.data.begin() + static_cast<std::ptrdiff_t>(at), g_upload.data.begin() + static_cast<std::ptrdiff_t>(at + run));
        }
    }
    give(3, packet);
    for (int path = 1; path < 4; ++path) {
        const Path &p = g_now.paths[path];
        if (!p.active) continue;
        ++g_stats.unclean;
        if (p.reg) continue;  // in the middle of a loop: the rest of this packet is lost
        std::vector<std::uint8_t> tag;
        put(tag, (p.nloop - p.loop) | (p.eop ? 0x8000u : 0u) | static_cast<std::uint64_t>(p.flg) << 58 | static_cast<std::uint64_t>(p.nreg & 15u) << 60, p.regs);
        give(path, tag);
    }
    for (std::uint32_t i = 0; i < 16; ++i)
        if (g_now.privileged_set[i] && g_sent_privileged[i] != g_now.privileged[i]) o->privileged(0x12000000u + i * 16, g_sent_privileged[i] = g_now.privileged[i]);
    const double took = now_us() - t0;
    g_stats.sync_us += took;
    g_stats.sync_max_us = std::max(g_stats.sync_max_us, took);
}

// ---- VU1's side

struct VuBoundary {
    std::uint64_t frame = ~0ull;
    std::vector<std::uint8_t> state;
};
VuBoundary g_vu_boundary[kKept];
Mode g_vu_mode = kIdle;
std::uint64_t g_vu_frame = 0;

void vu_side(state::Stream &s) {
    s.set_version(11);
    vu::vu1_state(s);
    vif::vu_side_state(s);
    gif::vu_side_state(s);
}

std::uint64_t hash(const std::vector<std::uint8_t> &v) {
    std::uint64_t h = 0xCBF29CE484222325ull;
    for (const std::uint8_t b : v) h = (h ^ b) * 0x100000001B3ull;
    return h;
}

}

void enable() { g_on = true; }
bool on() { return g_on; }
const Stats &stats() { return g_stats; }

void gif(int path, const std::uint8_t *data, std::uint32_t qwc) {
    const double t0 = now_us();
    follow(path, data, qwc);
    g_stats.track_us += now_us() - t0;
    if (g_mode != kSkip) gif::render(path, data, qwc);
}

void gif_reset() {
    for (Path &p : g_now.paths) p = Path{};
}

void privileged(std::uint32_t address, std::uint64_t value) {
    Observer *o = observer();
    if (address >= 0x12000100u) {
        if (o && g_mode != kSkip) o->privileged(address, value);
        return;
    }
    const std::uint32_t i = (address >> 4) & 15u;
    g_now.privileged[i] = value;
    g_now.privileged_set[i] = true;
    if (o && g_mode != kSkip) o->privileged(address, g_sent_privileged[i] = value);
}

void gs_reset() {
    finish_upload();
    g_now = Registers{};
}

void frame(std::uint64_t f, Mode mode) {
    g_frame = f;
    if (mode == kIdle) {
        for (Boundary &b : g_boundary) b.frame = ~0ull;
        g_mode = kIdle;
        if (g_behind) sync();
        clean();
        return;
    }
    g_mode = mode;
    ++g_stats.frames;
    if (g_behind && mode != kSkip) sync();
    Boundary &b = g_boundary[f % kKept];
    b.frame = f;
    b.registers = g_now;
    if (g_now.transfer) b.upload = g_upload;
    if (!b.origin) b.origin = std::make_unique<Origins>();
    *b.origin = g_origin;
    if (f % 8 == 0) {
        const double t0 = now_us();
        clean();
        g_stats.clean_us += now_us() - t0;
    }
    g_stats.kept = g_log.size();
}

void back(std::uint64_t f) {
    Boundary &b = g_boundary[f % kKept];
    if (b.frame != f) {
        if (!g_stats.missing++) std::fprintf(stderr, "[show] frame %llu is not kept by the renderer's side\n", static_cast<unsigned long long>(f));
        return;
    }
    ++g_stats.backs;
    g_frame = f;
    g_mode = kSkip;  // until the frame that follows says what it is
    finish_upload();
    while (!g_log.empty() && g_log.back().frame >= f) g_log.pop_back();
    g_now = b.registers;
    if (g_now.transfer) g_upload = b.upload;
    g_origin = *b.origin;
    for (Boundary &other : g_boundary)
        if (other.frame != ~0ull && other.frame > f) other.frame = ~0ull;
    g_behind = true;
}

bool shown() { return g_mode == kLive || g_mode == kIdle; }

void vu_frame(std::uint64_t f, Mode mode) {
    if (mode == kIdle) {
        for (VuBoundary &b : g_vu_boundary) b.frame = ~0ull;
        g_vu_mode = kIdle;
        return;
    }
    const double t0 = now_us();
    g_vu_mode = mode;
    g_vu_frame = f;
    VuBoundary &b = g_vu_boundary[f % kKept];
    b.frame = f;
    state::BufferWriter w(b.state);
    vu_side(w);
    g_stats.vu_save_us += now_us() - t0;
    ++g_stats.vu_saves;
    // Lab: T5_VU_HASH=<file>: VU1 at every live boundary.
    static std::FILE *file = [] {
        const char *name = std::getenv("T5_VU_HASH");
        return name ? std::fopen(name, "w") : nullptr;
    }();
    if (file && mode == kLive) std::fprintf(file, "%llu %016llx\n", static_cast<unsigned long long>(f), static_cast<unsigned long long>(hash(b.state)));
}

void vu_back(std::uint64_t f) {
    VuBoundary &b = g_vu_boundary[f % kKept];
    if (b.frame != f) {
        if (!g_stats.vu_missing++) std::fprintf(stderr, "[show] frame %llu is not kept on the VU thread\n", static_cast<unsigned long long>(f));
        return;
    }
    const double t0 = now_us();
    g_vu_frame = f;
    state::Reader r(b.state.data(), b.state.size());
    vu_side(r);
    for (VuBoundary &other : g_vu_boundary)
        if (other.frame != ~0ull && other.frame > f) other.frame = ~0ull;
    g_stats.vu_load_us += now_us() - t0;
    ++g_stats.vu_loads;
    g_vu_mode = kSkip;  // until the frame that follows says what it is
}

bool vu_skipping() { return g_vu_mode == kSkip; }

void report() {
    if (!g_on || !g_stats.frames) return;
    g_stats.kept_bytes = 0;
    for (const auto &[id, upload] : g_known)
        if (const auto u = upload.lock()) g_stats.kept_bytes += u->data.size();
    const Stats &s = g_stats;
    const auto per = [](double total, std::uint64_t n) { return n ? total / static_cast<double>(n) : 0.0; };
    std::fprintf(stderr, "[show] %llu corrections drawn, %llu frames; a frame: VU1 copy %.3f ms, GS stream followed %.3f ms (%.3f of it forgetting); a correction: VU1 %.3f ms, GS %.3f ms (most %.3f), %.1f uploads (%.0f KB) again\n",
                 static_cast<unsigned long long>(s.backs), static_cast<unsigned long long>(s.frames), per(s.vu_save_us, s.vu_saves) / 1000, per(s.track_us + s.clean_us, s.frames) / 1000, per(s.clean_us, s.frames) / 1000,
                 per(s.vu_load_us, s.vu_loads) / 1000, per(s.sync_us, s.backs) / 1000, s.sync_max_us / 1000, per(static_cast<double>(s.resent), s.backs),
                 per(static_cast<double>(s.resent_bytes), s.backs) / 1024);
    std::fprintf(stderr, "[show] uploads kept %llu (%.1f MB), boundaries inside a packet %llu, frames not kept %llu\n", static_cast<unsigned long long>(s.kept),
                 static_cast<double>(s.kept_bytes) / 1048576, static_cast<unsigned long long>(s.unclean), static_cast<unsigned long long>(s.missing + s.vu_missing));
}

}
