// SPDX-License-Identifier: GPL-3.0-or-later
// VU0 microprograms translated ahead of time (vurecomp --vu0), looked up by the content of the micro memory and the
// entry. Anything not registered runs in the reference interpreter, and so does a call the translation does not
// cover (see call()). The translated code must give the interpreter's bits: PS2_VU0_CHECK=1 proves it call by call.
#include "vu0_programs.hpp"

#include "hw.hpp"
#include "vu_micro.hpp"

#include "ps2/system.hpp"
#include "ps2/vu0_ops.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <unordered_map>

__attribute__((weak)) void register_generated_vu0() {}

namespace ps2::vu0 {

namespace {

struct Image {
    std::uint64_t hash = 0;
    ProgramFn function[512] = {};
    std::uint8_t may_leave[512] = {};
    std::uint8_t recorded[512] = {};
};

struct Settings {
    bool interpret = false, check = false, stats = false, timed = false;
    std::string record;
    // Anything but the plain call of a translated program
    bool slow = false;
};

std::map<std::pair<std::uint64_t, std::uint32_t>, Program> g_table;
std::unordered_map<std::uint64_t, std::unique_ptr<Image>> g_images;
Image *g_image = nullptr;
std::uint32_t g_generation = 0;  // vu::generation() starts at 1: the first call always looks
Settings g_settings;
bool g_left = false;
Counts g_counts;

struct Report {
    struct Row {
        std::uint64_t count = 0, first_call = 0;
        std::string example;
    };
    std::map<std::tuple<std::uint64_t, std::uint32_t, std::string>, Row> mismatches;
    std::map<std::pair<std::uint64_t, std::uint32_t>, std::uint64_t> missing;
    ~Report() {
        if (!g_settings.stats && !g_settings.check && g_settings.record.empty()) return;
        std::fprintf(stderr, "[vu0] %llu translated calls, %llu interpreted (%llu of them left a translated program), %llu micro memory images hashed %llu times, %zu programs registered\n",
                     static_cast<unsigned long long>(g_counts.translated), static_cast<unsigned long long>(g_counts.interpreted), static_cast<unsigned long long>(g_counts.left),
                     static_cast<unsigned long long>(g_counts.images), static_cast<unsigned long long>(g_counts.hashed), g_table.size());
        std::fprintf(stderr, "[vu0] data accesses outside qwords 0..255 in the interpreter: %llu\n", static_cast<unsigned long long>(vu::vu0_outside_accesses()));
        int lines = 0;
        for (const auto &[k, n] : missing)
            if (lines++ < 40) std::fprintf(stderr, "[vu0] interpreted: image %016llX entry %04X, %llu calls\n", static_cast<unsigned long long>(k.first), k.second, static_cast<unsigned long long>(n));
        if (!g_settings.check) return;
        std::fprintf(stderr, "[vu0-check-final] checked %llu calls, %llu mismatches\n", static_cast<unsigned long long>(g_counts.checked), static_cast<unsigned long long>(g_counts.mismatches));
        for (const auto &[k, r] : mismatches)
            std::fprintf(stderr, "[vu0-check-final] image %016llX entry %04X field %s: %llu mismatches, first at call %llu: %s\n", static_cast<unsigned long long>(std::get<0>(k)),
                         std::get<1>(k), std::get<2>(k).c_str(), static_cast<unsigned long long>(r.count), static_cast<unsigned long long>(r.first_call), r.example.c_str());
    }
} g_report;

void refresh() {
    static const bool once = [] {
        register_generated_vu0();
        Settings &s = g_settings;
        s.interpret = std::getenv("PS2_VU0_INTERPRET") != nullptr;
        s.check = std::getenv("PS2_VU0_CHECK") != nullptr;
        s.stats = std::getenv("PS2_VU0_STATS") != nullptr;
        s.timed = time_vu_programs();
        if (const char *dir = std::getenv("PS2_VU0_RECORD")) s.record = dir;
        s.slow = s.interpret || s.check || s.timed;
        return true;
    }();
    (void)once;
    g_generation = vu::generation(0);
    ++g_counts.hashed;
    const std::uint64_t hash = image_hash(g_vu0_code);
    if (g_image && g_image->hash == hash) return;
    std::unique_ptr<Image> &slot = g_images[hash];
    if (!slot) {
        slot = std::make_unique<Image>();
        slot->hash = hash;
        for (auto it = g_table.lower_bound({hash, 0u}); it != g_table.end() && it->first.first == hash; ++it) {
            slot->function[(it->second.entry & 4095u) >> 3] = it->second.function;
            slot->may_leave[(it->second.entry & 4095u) >> 3] = (it->second.flags & kMayLeave) != 0;
        }
        ++g_counts.images;
    }
    g_image = slot.get();
}

// Translated programs take vf0 = (0, 0, 0, 1) and vi0 = 0 as constants. The interpreter reads what is in the register
// file for the first instruction; nothing in the machine writes other values there, but if it ever happens the call
// goes to the interpreter.
bool usual_constants(const Vu0Regs &r) { return r.vf[0].d[0] == 0 && r.vf[0].d[1] == 0x3F80000000000000ull && r.vi[0] == 0; }

void record(std::uint32_t index) {
    if (g_image->recorded[index]) return;
    g_image->recorded[index] = 1;
    namespace fs = std::filesystem;
    const fs::path dir = g_settings.record;
    std::error_code ec;
    fs::create_directories(dir, ec);
    const std::string stem = std::format("{:016X}", g_image->hash);
    const fs::path image = dir / (stem + ".bin");
    if (!fs::exists(image)) std::ofstream(image, std::ios::binary).write(reinterpret_cast<const char *>(g_vu0_code), 4096);
    std::ofstream(dir / (stem + ".txt"), std::ios::app) << std::format("{:04X}\n", index * 8u);
}

std::string difference(const Vu0Regs &a, const std::uint8_t *a_mem, const Vu0Regs &b, const std::uint8_t *b_mem) {
    for (int i = 0; i < 32; ++i)
        for (int l = 0; l < 4; ++l)
            if (a.vf[i].w[l] != b.vf[i].w[l]) return std::format("vf{}.{} translated {:08X} interpreter {:08X}", i, "xyzw"[l], a.vf[i].w[l], b.vf[i].w[l]);
    for (int l = 0; l < 4; ++l)
        if (a.acc.w[l] != b.acc.w[l]) return std::format("acc.{} translated {:08X} interpreter {:08X}", "xyzw"[l], a.acc.w[l], b.acc.w[l]);
    for (int i = 0; i < 16; ++i)
        if (a.vi[i] != b.vi[i]) return std::format("vi{} translated {:04X} interpreter {:04X}", i, a.vi[i], b.vi[i]);
    const std::pair<const char *, std::pair<std::uint32_t, std::uint32_t>> words[] = {
        {"q", {a.q, b.q}}, {"p", {a.p, b.p}}, {"i", {a.i, b.i}}, {"r", {a.r, b.r}}, {"mac", {a.mac, b.mac}},
        {"status", {a.status, b.status}}, {"clip", {a.clip, b.clip}}, {"cmsar0", {a.cmsar0, b.cmsar0}}, {"tpc", {a.tpc, b.tpc}}};
    for (const auto &[name, v] : words)
        if (v.first != v.second) return std::format("{} translated {:08X} interpreter {:08X}", name, v.first, v.second);
    for (int i = 0; i < 4096; i += 4) {
        std::uint32_t x, y;
        std::memcpy(&x, a_mem + i, 4);
        std::memcpy(&y, b_mem + i, 4);
        if (x != y) return std::format("mem qword {:02X} word {} translated {:08X} interpreter {:08X}", i / 16, (i / 4) & 3, x, y);
    }
    return {};
}

// Negative control (PS2_VU0_CHECK_INJECT=<vf|vi|acc|q|mac|status|clip|tpc|mem>:<n>[,...]): spoil the translated result
// of the n-th checked call once, to show that the comparison catches that kind of error.
void inject_fault(Vu0Regs &r, std::uint8_t *mem) {
    static const std::map<std::uint64_t, std::string> faults = [] {
        std::map<std::uint64_t, std::string> out;
        const char *e = std::getenv("PS2_VU0_CHECK_INJECT");
        for (std::string spec = e ? e : ""; !spec.empty();) {
            const std::size_t comma = spec.find(','), colon = spec.find(':');
            if (colon < comma) out[std::strtoull(spec.c_str() + colon + 1, nullptr, 10)] = spec.substr(0, colon);
            spec = comma == std::string::npos ? std::string() : spec.substr(comma + 1);
        }
        return out;
    }();
    const auto fault = faults.find(g_counts.checked + 1);
    if (fault == faults.end()) return;
    const std::string &kind = fault->second;
    if (kind == "vf") r.vf[31].w[3] ^= 1u;
    else if (kind == "vi") r.vi[15] ^= 1u;
    else if (kind == "acc") r.acc.w[0] ^= 1u;
    else if (kind == "q") r.q ^= 1u;
    else if (kind == "mac") r.mac ^= 1u;
    else if (kind == "status") r.status ^= 0x40u;
    else if (kind == "clip") r.clip ^= 1u;
    else if (kind == "tpc") r.tpc ^= 8u;
    else if (kind == "mem") mem[4095] ^= 0x80u;
    std::fprintf(stderr, "[vu0-check] injected a %s fault into checked call %llu\n", kind.c_str(), static_cast<unsigned long long>(g_counts.checked + 1));
}

void interpreted(std::uint32_t address, std::uint32_t index, bool missing) {
    ++g_counts.interpreted;
    if (missing) {
        if (g_settings.stats || g_settings.check) ++g_report.missing[{g_image->hash, index * 8u}];
        if (!g_settings.record.empty()) record(index);
    }
    vu::run_reference(0, address);
}

void slow_call(std::uint32_t address, std::uint32_t index, ProgramFn function) {
    static std::uint8_t before_mem[4096], translated_mem[4096];
    Vu0Regs &r = g_cpu.vu0;
    const auto start = g_settings.timed ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
    if (!function || g_settings.interpret || !usual_constants(r)) {
        interpreted(address, index, !function);
    } else {
        const Vu0Regs before = r;
        std::memcpy(before_mem, g_vu0_mem, 4096);
        g_left = false;
        function(r, g_vu0_mem);
        const bool left = g_left;
        if (left) {
            ++g_counts.left;
            r = before;
            std::memcpy(g_vu0_mem, before_mem, 4096);
            interpreted(address, index, false);
        } else {
            ++g_counts.translated;
            if (g_settings.check) {
                inject_fault(r, g_vu0_mem);
                const Vu0Regs translated = r;
                std::memcpy(translated_mem, g_vu0_mem, 4096);
                r = before;
                std::memcpy(g_vu0_mem, before_mem, 4096);
                vu::run_reference(0, address);
                ++g_counts.checked;
                const std::string diff = difference(translated, translated_mem, r, g_vu0_mem);
                if (!diff.empty()) {
                    std::string field = diff.substr(0, diff.find(' '));
                    Report::Row &row = g_report.mismatches[{g_image->hash, index * 8u, field}];
                    if (!row.count++) {
                        row.first_call = g_counts.checked;
                        row.example = diff;
                    }
                    if (++g_counts.mismatches <= 20)
                        std::fprintf(stderr, "[vu0-check] MISMATCH image %016llX entry %04X call %llu: %s\n", static_cast<unsigned long long>(g_image->hash), index * 8u,
                                     static_cast<unsigned long long>(g_counts.checked), diff.c_str());
                }
            }
        }
    }
    if (g_settings.timed)
        add_subsystem_ns(Subsystem::vu0_micro, static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start).count()));
}

}

void register_programs(const Program *programs, std::uint32_t count) {
    for (std::uint32_t i = 0; i < count; ++i)
        if (programs[i].function) g_table[{programs[i].image, programs[i].entry & 4095u}] = programs[i];
}

void leave() { g_left = true; }

void broken(std::uint32_t pc) {
    std::fprintf(stderr, "[vu0] translated program of image %016llX ran into 0x%04X, which it was not translated for\n", static_cast<unsigned long long>(g_image ? g_image->hash : 0), pc);
    std::abort();
}

Counts counts() { return g_counts; }

void call(std::uint32_t address) {
    if (vu::generation(0) != g_generation) refresh();
    const std::uint32_t index = (address & 4095u) >> 3;
    const ProgramFn function = g_image->function[index];
    if (g_settings.slow || !function || g_image->may_leave[index] || !usual_constants(g_cpu.vu0)) {
        slow_call(address, index, function);
        return;
    }
    ++g_counts.translated;
    function(g_cpu.vu0, g_vu0_mem);
}

}
