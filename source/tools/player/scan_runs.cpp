// SPDX-License-Identifier: GPL-3.0-or-later
// Developer-only helper for scan_release.py. Little-endian binary input.
// The helper never writes any reference or candidate bytes.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <vector>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

namespace {
using Bytes = std::vector<unsigned char>;
constexpr uint32_t common = 1u << 31;
constexpr size_t width = 16;

#ifndef SCAN_LIBRARY
void read_exact(void* data, size_t size) {
    if (size && fread(data, 1, size, stdin) != size)
        throw std::runtime_error("short input");
}
uint64_t number() {
    uint64_t n;
    read_exact(&n, sizeof n);
    return n;
}
#endif
uint64_t hash16(const unsigned char* p) {
    uint64_t a, b;
    std::memcpy(&a, p, 8);
    std::memcpy(&b, p + 8, 8);
    uint64_t h = (a * 0x9e3779b97f4a7c15ULL) ^ (b * 0xc2b2ae3d27d4eb4fULL);
    h ^= h >> 29;
    h *= 0x165667b19e3779f9ULL;
    return h ^ (h >> 32);
}

// A hash collision only causes another probe. All matches use a full memcmp.
// Positions are one-based so zero denotes an empty slot. Only index windows
// strictly inside one reference, even when the two files touch in memory.
struct Index {
    Bytes refs{0};
    std::vector<uint32_t> table;
    std::vector<size_t> starts;

    uint32_t& find(const unsigned char* p) {
        size_t i = hash16(p) & (table.size() - 1);
        while (uint32_t v = table[i]) {
            if (!std::memcmp(p, refs.data() + (v & ~common), width)) break;
            i = (i + 1) & (table.size() - 1);
        }
        return table[i];
    }

#ifndef SCAN_LIBRARY
    void build() {
        auto count = number(), size = number();
        if (!count || size >= common - 1) throw std::runtime_error("reference size out of range");
        refs.reserve(size + 1);
        while (count--) {
            const auto n = number();
            const size_t start = refs.size();
            if (n > size + 1 - start) throw std::runtime_error("invalid reference length");
            starts.push_back(start);
            refs.resize(start + n);
            read_exact(refs.data() + start, n);
        }
        if (refs.size() != size + 1) throw std::runtime_error("invalid total length");
        seal();
    }
#endif

    void seal() {
        const auto size = refs.size()-1;
        if (starts.empty() || size >= common-1) throw std::runtime_error("invalid reference set");
        starts.push_back(refs.size());
        size_t slots = 1;
        while (slots < size / 4 + 2) slots *= 2;
        table.resize(slots);
        size_t used = 0;
        for (size_t j = 1; j < starts.size(); ++j) {
            for (auto i = starts[j-1]; i + width <= starts[j]; ++i) {
                auto& v = find(refs.data() + i);
                if (v) continue;
                v = static_cast<uint32_t>(i);
                if (++used * 4 >= table.size() * 3) {
                    std::vector<uint32_t> old(table.size()*2);
                    table.swap(old);
                    for (auto pos : old)
                        if (pos) find(refs.data() + pos) = pos;
                }
            }
        }
    }

    // Rule L, low information. A window is no evidence of copied material when
    // at most eight of its sixteen bytes are content.
    //  L1 periodic: it repeats with a period of eight bytes or less (zero runs,
    //     fill bytes, one repeated number). Eight bytes determine all sixteen,
    //     however long the run is.
    //  L2 few values: it can be written in at most 64 bits as (which positions
    //     hold its most frequent byte) + (which of its other values each other
    //     position holds) + (the list of its values):
    //         log2 C(16,m) + (16-m) log2(k-1) + 8k <= 64
    //     for k different byte values, the most frequent one m times. That is
    //     every window with up to four different values (padding around small
    //     numbers, steps of a counting table). L2 only decides short runs: a
    //     run of matching windows longer than 32 bytes is a table or a picture
    //     and stays a match, however few values it has.
    static bool periodic(const unsigned char* p) {
        for (size_t period = 1; period <= 8; ++period)
            if (!std::memcmp(p, p + period, width - period)) return true;
        return false;
    }

    static bool few(const unsigned char* p) {
        // log2 of C(16, m), in thousandths of a bit, rounded up.
        static const uint32_t choose[17] = {0, 4000, 6907, 9130, 10830, 12093, 12968, 13482, 13652,
                                            13482, 12968, 12093, 10830, 9130, 6907, 4000, 0};
        static const uint32_t log2k[17] = {0, 0, 1000, 1585, 2000, 2322, 2585, 2808, 3000,
                                           3170, 3322, 3460, 3585, 3701, 3808, 3907, 4000};
        unsigned char seen[width];
        size_t counts[width] = {}, k = 0, most = 0;
        for (size_t i = 0; i < width; ++i) {
            size_t j = 0;
            while (j < k && seen[j] != p[i]) ++j;
            if (j == k) seen[k++] = p[i];
            most = std::max(most, ++counts[j]);
        }
        return choose[most] + (width - most) * log2k[k - 1] + 8000 * k <= 64000;
    }

    static constexpr size_t short_run = 32;

    // mark: 0 scan; 1 public material (rule P), marks every window it shares
    // with a reference; 2 translator text (rule T), marks only windows whose
    // reference is translated code (position >= translated), never the disc.
    void scan(const unsigned char* bytes, size_t size, int mark, uint64_t* out,
              uint64_t* spans = nullptr, size_t cap = 0) {
        size_t raw = 0, hits = 0, first = 0, origin = 0, longest = 0, lows = 0, count = 0;
        size_t run = 0, start = 0, run_origin = 0;
        bool all_few = true;
        auto close = [&] {
            if (!run) return;
            if (all_few && run + width - 1 <= short_run) {
                lows += run;
            } else {
                if (!hits) {
                    first = start;
                    origin = run_origin;
                }
                hits += run;
                longest = std::max(longest, run);
                if (spans && count < cap) {
                    spans[3 * count] = start;
                    spans[3 * count + 1] = run;
                    spans[3 * count + 2] = run_origin;
                }
                ++count;
            }
            run = 0;
            all_few = true;
        };
        for (size_t i = 0; i + width <= size; ++i) {
            auto& v = find(bytes + i);
            if (v) ++raw;
            if (v && (mark == 1 || (mark == 2 && (v & ~common) >= translated))) v |= common;
            if (!v || (v & common)) {
                close();
            } else if (periodic(bytes + i)) {
                ++lows;
                close();
            } else {
                if (!run++) {
                    start = i;
                    run_origin = v;
                }
                all_few = all_few && few(bytes + i);
            }
        }
        close();
        auto ref = hits ? std::upper_bound(starts.begin(), starts.end(), origin) - starts.begin() - 1 : 0;
        out[0] = raw;
        out[1] = hits;
        out[2] = first;
        out[3] = ref;
        out[4] = hits ? origin - starts[ref] : 0;
        out[5] = longest ? longest + width - 1 : 0;
        out[6] = lows;
        out[7] = std::min(count, cap);
    }

    // One-based position where the references of translated code begin.
    uint64_t translated = ~uint64_t{0} >> 1;

    // Reference file and offset of a one-based position from a span triple.
    void locate(uint64_t position, uint64_t* out) const {
        auto ref = std::upper_bound(starts.begin(), starts.end(), position) - starts.begin() - 1;
        out[0] = ref;
        out[1] = position - starts[ref];
    }
};
} // namespace

#ifdef SCAN_LIBRARY
// Optional Windows developer DLL. Python lends one immutable buffer per call.
// A reference copy stays owned by the index, and exceptions never cross the ABI.
extern "C" {
__declspec(dllexport) Index* scan_create(size_t total) noexcept {
    if (total >= common-1) return nullptr;
    Index* index = nullptr;
    try {
        index = new Index;
        index->refs.reserve(total + 1);
        return index;
    } catch (...) {
        delete index;
        return nullptr;
    }
}
__declspec(dllexport) int scan_add(Index* index, const unsigned char* p, size_t n) noexcept {
    if (!index->table.empty() || n > common-1-index->refs.size()) return 0;
    try {
        index->starts.push_back(index->refs.size());
        index->refs.insert(index->refs.end(), p, p+n);
        return 1;
    } catch (...) { return 0; }
}
__declspec(dllexport) int scan_seal(Index* index) noexcept {
    if (!index->table.empty()) return 0;
    try {
        index->seal();
        return 1;
    } catch (...) { return 0; }
}
__declspec(dllexport) int scan_compare(Index* index, const unsigned char* p, size_t n,
                                       int mark, uint64_t* out) noexcept {
    if (index->table.empty() || n > (1u << 29)) return 0;
    if (mark < 0 || mark > 2) return 0;
    index->scan(p, n, mark, out);
    return 1;
}
// References from this index on are translated code (rule T may mark only those).
__declspec(dllexport) int scan_translated(Index* index, size_t ref) noexcept {
    if (index->table.empty() || ref >= index->starts.size()) return 0;
    index->translated = index->starts[ref];
    return 1;
}

// As scan_compare without marking, and lists up to cap unexplained spans.
__declspec(dllexport) int scan_list(Index* index, const unsigned char* p, size_t n,
                                    uint64_t* out, uint64_t* spans, size_t cap) noexcept {
    if (index->table.empty() || n > (1u << 29)) return 0;
    index->scan(p, n, 0, out, spans, cap);
    for (size_t i = 0; i < out[7]; ++i) {
        uint64_t where[2];
        index->locate(spans[3 * i + 2] & ~static_cast<uint64_t>(common), where);
        spans[3 * i + 2] = (where[0] << 32) | where[1];
    }
    return 1;
}
__declspec(dllexport) void scan_destroy(Index* index) noexcept { delete index; }
}
#else
int main() {
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
#endif
    try {
        Index index;
        index.build();
        puts("READY");
        fflush(stdout);
        Bytes bytes;
        for (;;) {
            const auto kind = number();
            if (!kind) return 0;
            const auto size = number();
            if (kind == 4) {   // size is the index of the first reference of translated code
                if (size >= index.starts.size()) throw std::runtime_error("invalid reference index");
                index.translated = index.starts[size];
                continue;
            }
            if (kind > 3 || size > (1u << 29)) throw std::runtime_error("invalid scan request");
            bytes.resize(size);
            read_exact(bytes.data(), bytes.size());
            uint64_t result[8];
            index.scan(bytes.data(), bytes.size(), kind == 1 ? 1 : kind == 3 ? 2 : 0, result);
            for (const auto value : result) printf("%llu ", static_cast<unsigned long long>(value));
            putchar('\n');
            fflush(stdout);
        }
    } catch (const std::exception& e) {
        fprintf(stderr, "scan_runs: %s\n", e.what());
        return 2;
    }
}
#endif
