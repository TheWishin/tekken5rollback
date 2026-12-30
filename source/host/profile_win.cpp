// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 Tekken 5 Native Recomp contributors
#include "profile_win.hpp"

#include "ps2/rollback.hpp"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dbghelp.h>
#include <timeapi.h>
#include <tlhelp32.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <map>
#include <mutex>
#include <set>
#include <thread>
#include <vector>

namespace t5::profile {

namespace {

constexpr int kDepth = 24;
struct Sample {
    DWORD thread;
    bool silent;  // a frame run again after a rollback (the emulation thread's state)
    int depth;
    DWORD64 pc[kDepth];
};

std::vector<Sample> samples;
std::map<DWORD, std::string> names;
std::mutex names_mutex;
std::atomic<bool> running{false};
std::thread sampler;

// Nothing here may allocate or lock between SuspendThread and ResumeThread: the stopped thread may hold the heap.
void sample(HANDLE thread, DWORD id) {
    Sample s;
    s.thread = id, s.depth = 0, s.silent = ps2::rollback::silent();
    alignas(16) CONTEXT c;
    c.ContextFlags = CONTEXT_FULL;
    if (SuspendThread(thread) == static_cast<DWORD>(-1)) return;
    if (GetThreadContext(thread, &c)) {
        while (s.depth < kDepth && c.Rip) {
            s.pc[s.depth++] = c.Rip;
            DWORD64 base = 0;
            const PRUNTIME_FUNCTION f = RtlLookupFunctionEntry(c.Rip, &base, nullptr);
            if (!f) {
                DWORD64 ret = 0;
                SIZE_T got = 0;
                if (s.depth > 1 || !ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void *>(c.Rsp), &ret, 8, &got)) break;
                c.Rip = ret, c.Rsp += 8;
                continue;
            }
            void *data = nullptr;
            DWORD64 frame = 0;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, f, &c, &data, &frame, nullptr);
        }
    }
    ResumeThread(thread);
    if (s.depth && samples.size() < samples.capacity()) samples.push_back(s);
}

void loop() {
    timeBeginPeriod(1);
    const DWORD self = GetCurrentThreadId(), process = GetCurrentProcessId();
    std::map<DWORD, HANDLE> threads;
    for (int tick = 0; running; ++tick) {
        if (tick % 500 == 0) {
            const HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
            THREADENTRY32 e{};
            e.dwSize = sizeof e;
            for (BOOL ok = Thread32First(snap, &e); ok; ok = Thread32Next(snap, &e))
                if (e.th32OwnerProcessID == process && e.th32ThreadID != self && !threads.count(e.th32ThreadID))
                    if (const HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, e.th32ThreadID)) threads[e.th32ThreadID] = h;
            CloseHandle(snap);
        }
        for (const auto &[id, h] : threads) sample(h, id);
        std::this_thread::sleep_for(std::chrono::microseconds(500));
    }
    for (const auto &[id, h] : threads) CloseHandle(h);
}

std::string symbol(DWORD64 pc) {
    alignas(SYMBOL_INFO) char buffer[sizeof(SYMBOL_INFO) + 512];
    auto *info = reinterpret_cast<SYMBOL_INFO *>(buffer);
    info->SizeOfStruct = sizeof(SYMBOL_INFO), info->MaxNameLen = 511;
    IMAGEHLP_MODULE64 m{};
    m.SizeOfStruct = sizeof m;
    const bool module = SymGetModuleInfo64(GetCurrentProcess(), pc, &m);
    DWORD64 off = 0;
    const bool system = module && m.SymType == SymExport && (!_stricmp(m.ModuleName, "ntdll") || !_stricmp(m.ModuleName, "KERNEL32") || !_stricmp(m.ModuleName, "KERNELBASE"));
    if (module && (m.SymType == SymPdb || system) && SymFromAddr(GetCurrentProcess(), pc, &off, info)) return info->Name;
    return module ? std::string("[") + m.ModuleName + "]" : "?";
}

}

void name_thread(const char *name) {
    const std::lock_guard lock(names_mutex);
    names[GetCurrentThreadId()] = name;
}

void start() {
    samples.reserve(4'000'000);
    running = true;
    sampler = std::thread(loop);
}

void write_part(const std::string &path, bool silent);

void write(const std::string &path) {
    if (!running.exchange(false)) return;
    sampler.join();
    write_part(path, false);
    if (std::any_of(samples.begin(), samples.end(), [](const Sample &s) { return s.silent; })) write_part(path + ".silent", true);
}

void write_part(const std::string &path, bool silent) {
    SymSetOptions(SYMOPT_UNDNAME | SYMOPT_LOAD_LINES);
    static const bool ready = SymInitialize(GetCurrentProcess(), nullptr, TRUE);
    if (!ready) return;
    std::map<DWORD64, std::string> cache;
    const auto name = [&](DWORD64 pc) -> const std::string & {
        auto &s = cache[pc];
        if (s.empty()) s = symbol(pc);
        return s;
    };
    struct Row { std::uint64_t self = 0, inclusive = 0; };
    std::map<DWORD, std::map<std::string, Row>> rows;
    std::map<DWORD, std::uint64_t> total;
    for (const Sample &s : samples) {
        if (s.silent != silent) continue;
        ++total[s.thread];
        auto &t = rows[s.thread];
        ++t[name(s.pc[0])].self;
        std::set<std::string> seen;
        for (int i = 0; i < s.depth; ++i)
            if (seen.insert(name(s.pc[i])).second) ++t[name(s.pc[i])].inclusive;
    }
    std::FILE *f = std::fopen(path.c_str(), "w");
    if (!f) return;
    for (const auto &[id, n] : total) {
        std::uint64_t idle = 0;
        for (const auto &[what, row] : rows[id])
            if (what.starts_with("NtWait") || what.starts_with("ZwWait") || what.starts_with("NtRemoveIo") || what.starts_with("NtDelay")) idle += row.self;
        if (idle * 1000 > n * 995) continue;  // a thread that only waits
        std::fprintf(f, "thread %lu %s: %llu samples\n", id, names.count(id) ? names[id].c_str() : "", static_cast<unsigned long long>(n));
        std::vector<std::pair<std::string, Row>> v(rows[id].begin(), rows[id].end());
        for (int pass = 0; pass < 2; ++pass) {
            std::sort(v.begin(), v.end(), [pass](const auto &a, const auto &b) { return pass ? a.second.inclusive > b.second.inclusive : a.second.self > b.second.self; });
            std::fprintf(f, pass ? " inclusive\n" : " self\n");
            for (std::size_t i = 0; i < v.size() && i < 70; ++i)
                std::fprintf(f, "  %6.2f%%  %s\n", 100.0 * static_cast<double>(pass ? v[i].second.inclusive : v[i].second.self) / static_cast<double>(n), v[i].first.c_str());
        }
    }
    // Who calls the functions that cost most.
    std::map<std::pair<std::string, std::string>, std::uint64_t> callers;
    for (const Sample &s : samples)
        if (s.silent == silent && s.depth > 2) ++callers[{name(s.pc[0]), name(s.pc[1]) + " < " + name(s.pc[2])}];
    std::vector<std::pair<std::uint64_t, std::pair<std::string, std::string>>> pairs;
    for (const auto &[key, n] : callers) pairs.push_back({n, key});
    std::sort(pairs.rbegin(), pairs.rend());
    std::fprintf(f, "callers\n");
    for (std::size_t i = 0; i < pairs.size() && i < 200; ++i)
        std::fprintf(f, "  %llu %s <- %s\n", static_cast<unsigned long long>(pairs[i].first), pairs[i].second.first.c_str(), pairs[i].second.second.c_str());
    // Where inside the functions of this program the samples fall, as addresses for llvm-objdump (image base + RVA).
    std::map<std::pair<DWORD, DWORD64>, std::uint64_t> at;
    const DWORD64 image = reinterpret_cast<DWORD64>(GetModuleHandleW(nullptr));
    for (const Sample &s : samples)
        if (s.silent == silent) ++at[{s.thread, s.pc[0]}];
    std::vector<std::pair<std::uint64_t, std::pair<DWORD, DWORD64>>> hot;
    for (const auto &[key, n] : at) hot.push_back({n, key});
    std::sort(hot.rbegin(), hot.rend());
    std::fprintf(f, "addresses\n");
    for (std::size_t i = 0; i < hot.size() && i < 40000; ++i) {
        const auto [thread, pc] = hot[i].second;
        IMAGEHLP_LINE64 line{};
        line.SizeOfStruct = sizeof line;
        DWORD off = 0;
        const bool known = SymGetLineFromAddr64(GetCurrentProcess(), pc, &off, &line);
        std::fprintf(f, "  %llu %s %llX %s %s:%lu\n", static_cast<unsigned long long>(hot[i].first), names.count(thread) ? names[thread].c_str() : "-",
                     static_cast<unsigned long long>(pc - image + 0x140000000ull), name(pc).c_str(), known ? line.FileName : "", known ? line.LineNumber : 0ul);
    }
    std::fclose(f);
}

}
