// SPDX-License-Identifier: GPL-3.0-or-later
// The snapshot ring of rollback.hpp.
//
// Memory is kept as an undo log, not as whole copies. `mirror` is the three memories as of the newest snapshot. save() asks which
// pages were written since (tracked.hpp), moves the mirror's old copy of each into the log of the snapshot before, and brings the
// mirror up to date: two page copies per written page, nothing else. rewind(G) walks the logs from G on: the first copy of a page
// met there is the page as G had it. The rest of the machine goes through state::Stream into a buffer each snapshot keeps.
#include "ps2/rollback.hpp"

#include "iop/sio2.hpp"
#include "gs/queue.hpp"
#include "skips.hpp"
#include "tracked.hpp"

#include "ps2/state.hpp"
#include "ps2/system.hpp"

#ifdef __SSE2__
#include <emmintrin.h>
#endif

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <vector>

namespace ps2::rollback {

// system.cpp
void machine(state::Stream &s);
bool vu_thread();
namespace detail {
bool g_silent = false;
}

namespace {

using tracked::kPage;

double now_us() { return std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

inline std::uint64_t rotl(std::uint64_t v, int r) { return (v << r) | (v >> (64 - r)); }
constexpr std::uint64_t kP1 = 0x9E3779B185EBCA87ull, kP2 = 0xC2B2AE3D27D4EB4Full, kP3 = 0x165667B19E3779F9ull;

inline std::uint64_t finish(std::uint64_t h) {
    h ^= h >> 33;
    h *= kP2;
    h ^= h >> 29;
    h *= kP3;
    h ^= h >> 32;
    return h;
}

// Four lanes of multiply and rotate over 8-byte words: the same value on every PC, and fast enough for hundreds of pages a frame.
std::uint64_t hash_bytes(const std::uint8_t *data, std::size_t size, std::uint64_t seed) {
    std::uint64_t a = seed + kP1 + kP2, b = seed + kP2, c = seed, d = seed - kP1;
    std::size_t i = 0;
    for (; i + 32 <= size; i += 32) {
        std::uint64_t w[4];
        std::memcpy(w, data + i, 32);
        a = rotl(a + w[0] * kP2, 31) * kP1;
        b = rotl(b + w[1] * kP2, 31) * kP1;
        c = rotl(c + w[2] * kP2, 31) * kP1;
        d = rotl(d + w[3] * kP2, 31) * kP1;
    }
    std::uint64_t h = rotl(a, 1) + rotl(b, 7) + rotl(c, 12) + rotl(d, 18) + size;
    for (; i < size; ++i) h = rotl(h ^ (data[i] * kP3), 11) * kP1;
    return finish(h);
}

struct Section {
    const char *name;
    std::size_t at;
};

struct SnapWriter : state::BufferWriter {
    SnapWriter(std::vector<std::uint8_t> &out, std::vector<Section> &sections) : BufferWriter(out), out_(out), sections_(sections) { sections_.clear(); }
    void section(const char *name) override { sections_.push_back({name, out_.size()}); }
    std::vector<std::uint8_t> &out_;
    std::vector<Section> &sections_;
};

struct Snap {
    std::uint64_t frame = 0;
    std::vector<std::uint8_t> state;
    std::vector<Section> sections;
    std::uint64_t log_begin = 0, log_count = 0;  // the pages written between this snapshot and the next, as this one had them
    std::uint64_t card_writes = 0;
};

struct Ring {
    bool ready = false;
    std::vector<Snap> snaps;
    std::vector<std::uint8_t> spare;
    std::vector<Section> spare_sections;
    unsigned first = 0, count = 0;
    // The log: records in the order they were made, in a circle. log_tail..log_head are alive.
    std::size_t log_capacity = 0;
    std::uint8_t *log_data = nullptr;
    std::vector<std::uint32_t> log_page;
    std::uint64_t log_head = 0, log_tail = 0;
    // Memory, as pages numbered through all blocks.
    std::size_t blocks = 0, pages = 0;
    std::uint8_t *base[2] = {};
    std::size_t first_page[2] = {}, block_pages[2] = {};
    bool watched[2] = {};
    std::uint8_t *mirror = nullptr;
    std::vector<std::uint32_t> dirty, scratch, stamp;
    std::uint32_t stamp_now = 0;
    // Page hashes, brought up to date only when a hash is asked for.
    std::vector<std::uint64_t> page_hash;
    std::vector<std::uint8_t> stale;
    std::vector<std::uint32_t> stale_list;
    std::uint64_t total = 0;
    Stats stats;

    Snap &snap(unsigned i) { return snaps[(first + i) % snaps.size()]; }
    std::uint8_t *ram(std::size_t page) {
        const std::size_t b = blocks > 1 && page >= first_page[1] ? 1 : 0;
        return base[b] + (page - first_page[b]) * kPage;
    }
    void mark_stale(std::uint32_t page) {
        if (stale[page]) return;
        stale[page] = 1;
        stale_list.push_back(page);
    }
    void evict() {
        const Snap &s = snap(0);
        log_tail = s.log_begin + s.log_count;
        first = (first + 1) % snaps.size();
        --count;
        ++stats.evicted;
    }
    // The pages written since the last call (or since forget()), into `dirty`. Pages of display lists are nobody's business: they
    // are not kept, not brought back and not hashed (skips.hpp). Main memory is the first block.
    std::size_t collect() {
        const std::size_t all = collect_all();
        std::size_t n = 0;
        for (std::size_t i = 0; i < all; ++i)
            if (!skips::list_page(dirty[i])) dirty[n++] = dirty[i];
        return n;
    }
    std::size_t collect_all() {
        std::size_t n = 0;
        for (std::size_t b = 0; b < blocks; ++b) {
            if (watched[b]) {
                const std::size_t got = tracked::written(b, scratch.data());
                for (std::size_t i = 0; i < got; ++i) dirty[n++] = static_cast<std::uint32_t>(first_page[b] + scratch[i]);
            } else {
                // No watch on this block: what differs from the mirror was written.
                const std::uint8_t *m = mirror + first_page[b] * kPage;
                for (std::size_t i = 0; i < block_pages[b]; ++i)
                    if (std::memcmp(base[b] + i * kPage, m + i * kPage, kPage) != 0) dirty[n++] = static_cast<std::uint32_t>(first_page[b] + i);
            }
        }
        return n;
    }
    void forget() {
        for (std::size_t b = 0; b < blocks; ++b)
            if (watched[b]) tracked::forget(b);
    }
};

Ring g;
std::function<void(state::Stream &)> g_match;

std::uint64_t page_term(std::uint32_t page, std::uint64_t h) { return finish(h + page * kP1); }

// A written page: its old copy goes from the mirror to the log and the new one to the mirror, in one pass. False when the
// page holds what it held before (the write watch knows of writes, not of changes): then nothing was changed.
bool take_page(std::uint8_t *log, std::uint8_t *mirror, const std::uint8_t *ram) {
#ifdef __SSE2__
    std::size_t at = 0;
    const auto differs = [&] {
        int same = 0xFFFF;
        for (std::size_t i = 0; i < 64; i += 16)
            same &= _mm_movemask_epi8(_mm_cmpeq_epi8(_mm_load_si128(reinterpret_cast<const __m128i *>(mirror + at + i)), _mm_load_si128(reinterpret_cast<const __m128i *>(ram + at + i))));
        return same != 0xFFFF;
    };
    while (at < kPage && !differs()) at += 64;
    if (at == kPage) return false;
    if (log) std::memcpy(log, mirror, kPage);
    for (; at < kPage; at += 64)
        if (differs()) std::memcpy(mirror + at, ram + at, 64);
    return true;
#else
    if (std::memcmp(mirror, ram, kPage) == 0) return false;
    if (log) std::memcpy(log, mirror, kPage);
    std::memcpy(mirror, ram, kPage);
    return true;
#endif
}

void *reserve(std::size_t bytes) {
    void *p = std::calloc(bytes / kPage + 1, kPage);
    if (!p) {
        std::fprintf(stderr, "[rollback] no memory for %zu MB\n", bytes >> 20);
        std::abort();
    }
    return p;
}

}

bool init(unsigned snapshots, std::size_t log_megabytes) {
    skips::enable();
    if (g.ready) return true;
    if (!vu_thread()) {
        std::fprintf(stderr, "[rollback] needs VU1 on its own thread\n");
        return false;
    }
    if (!state::kClearsPadding) {
        std::fprintf(stderr, "[rollback] built with a compiler that cannot clear padding: two PCs would not have the same states\n");
        return false;
    }
    if (snapshots < 2) snapshots = 2;
    if (snapshots > 64) snapshots = 64;
    g.snaps.resize(snapshots);
    g.blocks = tracked::block_count();
    for (std::size_t b = 0; b < g.blocks; ++b) {
        const tracked::Block &k = tracked::block(b);
        g.base[b] = k.base;
        g.block_pages[b] = k.pages;
        g.watched[b] = k.watched;
        g.first_page[b] = g.pages;
        g.pages += k.pages;
    }
    g.mirror = static_cast<std::uint8_t *>(reserve(g.pages * kPage));
    g.forget();
    for (std::size_t b = 0; b < g.blocks; ++b) std::memcpy(g.mirror + g.first_page[b] * kPage, g.base[b], g.block_pages[b] * kPage);
    g.dirty.resize(g.pages);
    g.scratch.resize(g.pages);
    g.stamp.assign(g.pages, 0);
    g.page_hash.assign(g.pages, 0);
    g.stale.assign(g.pages, 0);
    g.stale_list.reserve(g.pages);
    for (std::uint32_t p = 0; p < g.pages; ++p) {
        if (skips::list_page(p)) std::memset(g.mirror + static_cast<std::size_t>(p) * kPage, 0, kPage);  // two PCs may have other lists by now
        g.total += page_term(p, 0);
        g.mark_stale(p);
    }
    g.log_capacity = std::max<std::size_t>(log_megabytes << 20, 2 * g.pages * kPage) / kPage;
    g.log_data = static_cast<std::uint8_t *>(reserve(g.log_capacity * kPage));
    g.log_page.resize(g.log_capacity);
    g.ready = true;
    std::fprintf(stderr, "[rollback] %u snapshots, %zu pages of memory (%s), log %zu MB\n", snapshots, g.pages,
                 g.watched[0] && g.blocks == 1 ? "watched for writes" : "main memory compared, not watched", g.log_capacity * kPage >> 20);
    return true;
}

bool ready() { return g.ready; }

void new_fight(std::function<void(state::Stream &)> match) {
    g_match = std::move(match);
    g.count = g.first = 0;
    g.log_head = g.log_tail = 0;
    set_silent(false);
    gs::queue::end_frames();
}

bool has(std::uint64_t frame) {
    for (unsigned i = 0; i < g.count; ++i)
        if (g.snap(i).frame == frame) return true;
    return false;
}

bool save(std::uint64_t frame) {
    if (!g.ready) return false;
    if (g.count && g.snap(g.count - 1).frame >= frame) {
        std::fprintf(stderr, "[rollback] save(%llu) after %llu\n", static_cast<unsigned long long>(frame), static_cast<unsigned long long>(g.snap(g.count - 1).frame));
        return false;
    }
    const double t0 = now_us();
    // The rest of the machine first: if it cannot be saved here, nothing has changed.
    try {
        SnapWriter w(g.spare, g.spare_sections);
        machine(w);
        if (g_match) g_match(w);
    } catch (const std::exception &e) {
        std::fprintf(stderr, "[rollback] cannot save frame %llu: %s\n", static_cast<unsigned long long>(frame), e.what());
        return false;
    }
    skips::boundary();
    const double ts = now_us();
    const std::size_t n = g.collect();
    const double t1 = now_us();
    // Room in the log for the old copies; if this many pages cannot be kept, there is nothing older to go back to.
    while (g.count && g.log_head - g.log_tail + n > g.log_capacity) g.evict();
    const bool log = g.count != 0;
    std::size_t changed = 0;
    if (log) {
        Snap &before = g.snap(g.count - 1);
        before.log_begin = g.log_head;
    }
    for (std::size_t i = 0; i < n; ++i) {
        const std::uint32_t page = g.dirty[i];
        const std::size_t at = static_cast<std::size_t>(g.log_head % g.log_capacity);
        if (!take_page(log ? g.log_data + at * kPage : nullptr, g.mirror + static_cast<std::size_t>(page) * kPage, g.ram(page))) continue;
        if (log) {
            g.log_page[at] = page;
            ++g.log_head;
        }
        g.mark_stale(page);
        ++changed;
    }
    if (log) g.snap(g.count - 1).log_count = g.log_head - g.snap(g.count - 1).log_begin;
    const double t2 = now_us();
    if (g.count == g.snaps.size()) g.evict();
    Snap &s = g.snap(g.count);
    s.sections.swap(g.spare_sections);
    s.state.swap(g.spare);  // buffers go round: once each has grown to the state's size nothing is allocated
    s.frame = frame;
    s.log_begin = g.log_head;
    s.log_count = 0;
    s.card_writes = iop::sio2::card_writes();
    ++g.count;
    const double t3 = now_us();
    Stats &st = g.stats;
    ++st.saves;
    st.pages_saved += changed;
    if (changed > st.pages_max) st.pages_max = static_cast<std::uint32_t>(changed);
    st.state_bytes = static_cast<std::uint32_t>(s.state.size());
    st.save_watch_us += t1 - ts;
    st.save_copy_us += t2 - t1;
    st.save_state_us += (ts - t0) + (t3 - t2);
    st.save_us += t3 - t0;
    return true;
}

bool rewind(std::uint64_t frame) {
    if (!g.ready) return false;
    unsigned at = g.count;
    for (unsigned i = 0; i < g.count; ++i)
        if (g.snap(i).frame == frame) at = i;
    if (at == g.count) {
        std::fprintf(stderr, "[rollback] frame %llu is not kept\n", static_cast<unsigned long long>(frame));
        return false;
    }
    Snap &target = g.snap(at);
    if (target.card_writes != iop::sio2::card_writes()) {
        std::fprintf(stderr, "[rollback] the memory card was written after frame %llu\n", static_cast<unsigned long long>(frame));
        return false;
    }
    const double t0 = now_us();
    const std::size_t n = g.collect();
    if (++g.stamp_now == 0) {
        std::fill(g.stamp.begin(), g.stamp.end(), 0);
        ++g.stamp_now;
    }
    std::size_t restored = 0;
    for (unsigned i = at; i + 1 < g.count; ++i) {
        const Snap &s = g.snap(i);
        for (std::uint64_t r = 0; r < s.log_count; ++r) {
            const std::size_t slot = static_cast<std::size_t>((s.log_begin + r) % g.log_capacity);
            const std::uint32_t page = g.log_page[slot];
            if (g.stamp[page] == g.stamp_now) continue;  // a later copy: the page changed again after the frame we want
            g.stamp[page] = g.stamp_now;
            const std::uint8_t *old = g.log_data + slot * kPage;
            std::memcpy(g.mirror + static_cast<std::size_t>(page) * kPage, old, kPage);
            std::memcpy(g.ram(page), old, kPage);
            g.mark_stale(page);
            ++restored;
        }
    }
    // Written since the newest snapshot and in no log: the mirror has them as every snapshot from the target on did.
    for (std::size_t i = 0; i < n; ++i) {
        const std::uint32_t page = g.dirty[i];
        if (g.stamp[page] == g.stamp_now) continue;
        std::memcpy(g.ram(page), g.mirror + static_cast<std::size_t>(page) * kPage, kPage);
        ++restored;
    }
    g.forget();  // those writes were ours
    gs::queue::go_back(frame);
    g.log_head = target.log_begin;
    target.log_count = 0;
    g.count = at + 1;
    const double t1 = now_us();
    try {
        state::Reader r(target.state.data(), target.state.size());
        machine(r);
        if (g_match) g_match(r);
    } catch (const std::exception &e) {
        std::fprintf(stderr, "[rollback] cannot go back to frame %llu: %s\n", static_cast<unsigned long long>(frame), e.what());
        halt("rollback failed");
        return false;
    }
    const double t2 = now_us();
    Stats &st = g.stats;
    ++st.rewinds;
    st.pages_restored += restored;
    st.rewind_pages_us += t1 - t0;
    st.rewind_state_us += t2 - t1;
    st.rewind_us += t2 - t0;
    return true;
}

void set_silent(bool on) {
    if (on == detail::g_silent) return;
    detail::g_silent = on;
}

std::uint64_t hash() {
    if (!g.ready || !g.count) return 0;
    const double t0 = now_us();
    for (const std::uint32_t page : g.stale_list) {
        const std::uint64_t h = hash_bytes(g.mirror + static_cast<std::size_t>(page) * kPage, kPage, 0);
        g.total += page_term(page, h) - page_term(page, g.page_hash[page]);
        g.page_hash[page] = h;
        g.stale[page] = 0;
    }
    g.stale_list.clear();
    const Snap &s = g.snap(g.count - 1);
    const std::uint64_t h = finish(g.total + hash_bytes(s.state.data(), s.state.size(), kP3));
    ++g.stats.hashes;
    g.stats.hash_us += now_us() - t0;
    return h;
}

std::string parts() {
    if (!g.ready || !g.count) return "";
    hash();
    std::string text;
    const auto add = [&text](const char *name, std::uint64_t h) {
        char t[64];
        std::snprintf(t, sizeof t, "%s%s=%016llx", text.empty() ? "" : " ", name, static_cast<unsigned long long>(h));
        text += t;
    };
    std::uint64_t memory[3] = {};
    const std::uint8_t *iop = tracked::iop_ram(), *spu2 = reinterpret_cast<const std::uint8_t *>(tracked::spu2_ram());
    for (std::uint32_t p = 0; p < g.pages; ++p) {
        const std::uint8_t *at = g.ram(p);
        const auto in = [at](const std::uint8_t *base) { return at >= base && at < base + (2u << 20) + tracked::kSlack; };
        memory[in(iop) ? 1 : in(spu2) ? 2 : 0] += page_term(p, g.page_hash[p]);
    }
    add("ram", finish(memory[0])), add("iop_ram", finish(memory[1])), add("spu2_ram", finish(memory[2]));
    const Snap &s = g.snap(g.count - 1);
    for (std::size_t i = 0; i < s.sections.size(); ++i) {
        const std::size_t end = i + 1 < s.sections.size() ? s.sections[i + 1].at : s.state.size();
        add(s.sections[i].name, hash_bytes(s.state.data() + s.sections[i].at, end - s.sections[i].at, 0));
    }
    return text;
}

bool dump_state(const std::string &path, bool memory) {
    if (!g.ready || !g.count) return false;
    const Snap &s = g.snap(g.count - 1);
    std::FILE *f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    bool ok = std::fwrite(s.state.data(), 1, s.state.size(), f) == s.state.size();
    ok = std::fclose(f) == 0 && ok;
    if (!(f = std::fopen((path + ".txt").c_str(), "w"))) return false;
    for (const Section &x : s.sections) std::fprintf(f, "%zu %s\n", x.at, x.name);
    ok = std::fclose(f) == 0 && ok;
    hash();
    if (!(f = std::fopen((path + ".pages").c_str(), "wb"))) return false;
    ok = std::fwrite(g.page_hash.data(), 8, g.pages, f) == g.pages && ok;
    ok = std::fclose(f) == 0 && ok;
    if (!memory) return ok;
    if (!(f = std::fopen((path + ".ram").c_str(), "wb"))) return false;
    ok = std::fwrite(g.mirror, kPage, g.pages, f) == g.pages && ok;
    return std::fclose(f) == 0 && ok;
}

bool verify() {
    if (!g.ready) return false;
    hash();
    std::size_t differ = 0, wrong = 0;
    std::uint64_t total = 0;
    for (std::uint32_t page = 0; page < g.pages; ++page) {
        const std::uint8_t *m = g.mirror + static_cast<std::size_t>(page) * kPage;
        if (!skips::list_page(page) && std::memcmp(m, g.ram(page), kPage) != 0 && !differ++) std::fprintf(stderr, "[rollback] page %u was written and not seen\n", page);
        const std::uint64_t h = hash_bytes(m, kPage, 0);
        if (h != g.page_hash[page]) ++wrong;
        total += page_term(page, h);
    }
    if (differ || wrong || total != g.total) std::fprintf(stderr, "[rollback] verify: %zu pages differ from memory, %zu page hashes wrong\n", differ, wrong);
    return !differ && !wrong && total == g.total;
}

const Stats &stats() { return g.stats; }
void reset_stats() { g.stats = Stats{}; }

Pads pads() {
    Pads p;
    for (int pad = 0; pad < 2; ++pad) {
        p.buttons[pad] = iop::sio2::buttons(pad);
        for (int a = 0; a < 4; ++a) p.axes[pad][a] = iop::sio2::axis(pad, a);
    }
    return p;
}

void set_pads(const Pads &p) {
    for (int pad = 0; pad < 2; ++pad) {
        iop::sio2::set_buttons(pad, p.buttons[pad]);
        for (int a = 0; a < 4; ++a) iop::sio2::set_axis(pad, a, p.axes[pad][a]);
    }
}

}
