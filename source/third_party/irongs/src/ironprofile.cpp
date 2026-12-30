// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 IronGS Core contributors
#include "ironprofile.hpp"

#include <algorithm>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dxgi1_4.h>
#include <psapi.h>
#else
#include <unistd.h>
#endif

namespace coregs::ironprofile {

#ifdef _WIN32
Memory memory_now(std::uint32_t vendor, std::uint32_t device) {
  Memory m;
  PROCESS_MEMORY_COUNTERS_EX counters{};
  counters.cb = sizeof counters;
  if (K32GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS *>(&counters), sizeof counters)) {
    m.resident = counters.WorkingSetSize;
    m.committed = counters.PrivateUsage;
  }
  // DXGI counts the process whatever API it draws with, Vulkan too. The adapter is kept: one question costs microseconds.
  static IDXGIAdapter3 *adapter = nullptr;
  static bool asked = false;
  if (!asked) {
    asked = true;
    const HMODULE dxgi = LoadLibraryExW(L"dxgi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    using Create = HRESULT(WINAPI *)(REFIID, void **);
    const auto create = dxgi ? reinterpret_cast<Create>(reinterpret_cast<void *>(GetProcAddress(dxgi, "CreateDXGIFactory1"))) : nullptr;
    IDXGIFactory1 *factory = nullptr;
    if (create && SUCCEEDED(create(__uuidof(IDXGIFactory1), reinterpret_cast<void **>(&factory)))) {
      IDXGIAdapter1 *candidate = nullptr;
      for (UINT i = 0; !adapter && factory->EnumAdapters1(i, &candidate) == S_OK; ++i) {
        DXGI_ADAPTER_DESC1 desc{};
        candidate->GetDesc1(&desc);
        if (desc.VendorId == vendor && desc.DeviceId == device) candidate->QueryInterface(__uuidof(IDXGIAdapter3), reinterpret_cast<void **>(&adapter));
        candidate->Release();
      }
      factory->Release();
    }
  }
  if (adapter) {
    DXGI_QUERY_VIDEO_MEMORY_INFO info{};
    if (SUCCEEDED(adapter->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &info))) m.gpu_local = info.CurrentUsage;
    if (SUCCEEDED(adapter->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_NON_LOCAL, &info))) m.gpu_system = info.CurrentUsage;
  }
  return m;
}
#else
Memory memory_now(std::uint32_t, std::uint32_t) {
  Memory m;
  if (std::FILE *f = std::fopen("/proc/self/statm", "r")) {
    unsigned long long size = 0, resident = 0, shared = 0, text = 0, lib = 0, data = 0;
    if (std::fscanf(f, "%llu %llu %llu %llu %llu %llu", &size, &resident, &shared, &text, &lib, &data) == 6) {
      const auto page = static_cast<std::uint64_t>(sysconf(_SC_PAGESIZE));
      m.resident = resident * page;
      m.committed = data * page;
    }
    std::fclose(f);
  }
  return m;
}
#endif

Profile::Profile(const std::filesystem::path &path, std::string api, std::string card, std::uint32_t vendor, std::uint32_t device)
    : api_(std::move(api)), vendor_(vendor), device_(device) {
#ifdef _WIN32
  file_ = _wfopen(path.c_str(), L"w");
#else
  file_ = std::fopen(path.c_str(), "w");
#endif
  if (!file_) {
    std::fprintf(stderr, "[ironprofile] COREGS_HW_PROFILE_FILE cannot be written\n");
    return;
  }
  std::replace(card.begin(), card.end(), '"', '\'');
  std::replace(card.begin(), card.end(), '\\', '/');
  std::fprintf(file_, "{\"ironprofile\":1,\"api\":\"%s\",\"card\":\"%s\",\"vblanks_per_line\":%d}\n", api_.c_str(), card.c_str(), kEvery);
}

Profile::~Profile() {
  if (!file_) return;
  if (since_ > 0) line(last_);
  std::fclose(file_);
}

Sample Profile::difference(const Sample &now, const Sample &before) {
  // A counter that went back was set to zero in between (the stage clocks are, at every [core2] line).
  const auto less = [](auto a, auto b) { return a >= b ? a - b : a; };
  Sample d;
  d.at_ms = now.at_ms - before.at_ms;
#define IRONPROFILE_FIELD(name) d.name = less(now.name, before.name)
  IRONPROFILE_FIELD(gs_ms); IRONPROFILE_FIELD(gpu_wait_ms); IRONPROFILE_FIELD(gpu_ms); IRONPROFILE_FIELD(pass_ms);
  IRONPROFILE_FIELD(present_wait_ms); IRONPROFILE_FIELD(compile_ms); IRONPROFILE_FIELD(draws); IRONPROFILE_FIELD(batches);
  IRONPROFILE_FIELD(generic_batches); IRONPROFILE_FIELD(dispatches); IRONPROFILE_FIELD(barriers); IRONPROFILE_FIELD(render_passes);
  IRONPROFILE_FIELD(submits); IRONPROFILE_FIELD(ring_waits); IRONPROFILE_FIELD(texture_decodes); IRONPROFILE_FIELD(readbacks);
  IRONPROFILE_FIELD(readback_pixels); IRONPROFILE_FIELD(images_created); IRONPROFILE_FIELD(shaders_compiled); IRONPROFILE_FIELD(shown);
  IRONPROFILE_FIELD(not_shown); IRONPROFILE_FIELD(left_out); IRONPROFILE_FIELD(held); IRONPROFILE_FIELD(hidden);
#undef IRONPROFILE_FIELD
  return d;
}

const char *Profile::cause(double wall_ms, const Sample &did) {
  if (wall_ms < 18.0 || (wall_ms > 19.0 && wall_ms < 21.5)) return "none";  // at the pace of 60 or 50 Hz
  const double half = 0.4 * wall_ms;
  if (did.present_wait_ms > half) return "waiting for the presentation";
  if (did.gpu_wait_ms > half) return did.ring_waits != 0 ? "waiting for the GPU: transfer ring full" : did.readbacks != 0 ? "waiting for the GPU: reading a picture back" : "waiting for the GPU";
  if (did.gs_ms > half) return did.images_created > 8 ? "GS thread: new images" : did.texture_decodes > 64 ? "GS thread: textures" : "GS thread";
  return "outside the GS";  // the game's code, its clock, the disc, or another program
}

void Profile::vblank(const Sample &now) {
  if (!file_) return;
  ++vblanks_;
  if (!started_) {
    started_ = true;
    first_ = last_ = now;
    return;
  }
  const Sample did = difference(now, last_);
  if (did.at_ms > worst_) {
    worst_ = did.at_ms;
    worstDid_ = did;
  }
  // Summed VBlank by VBlank: these clocks are set to zero at every [core2] line.
  gsSum_ += did.gs_ms;
  last_ = now;
  if (++since_ >= kEvery) line(now);
}

void Profile::line(const Sample &now) {
  const double n = std::max(since_, 1);
  const Sample d = difference(now, first_);
  const Memory m = memory_now(vendor_, device_);
  const auto u = [](std::uint64_t v) { return static_cast<unsigned long long>(v); };
  const bool d3d11 = api_ == "d3d11";
  char barriers[32] = "null", passes[32] = "null";
  if (!d3d11) {
    std::snprintf(barriers, sizeof barriers, "%.1f", static_cast<double>(d.barriers) / n);
    std::snprintf(passes, sizeof passes, "%.3f", d.pass_ms / n);
  }
  std::fprintf(file_,
               "{\"vblank\":%llu,\"wall_ms\":%.3f,\"gs_ms\":%.3f,\"gpu_wait_ms\":%.3f,\"gpu_ms\":%.3f,\"pass_ms\":%s,\"present_wait_ms\":%.3f,"
               "\"draws\":%.1f,\"batches\":%.1f,\"generic_batches\":%llu,\"dispatches\":%.1f,\"barriers\":%s,\"render_passes\":%.1f,\"submits\":%.2f,\"ring_waits\":%llu,"
               "\"texture_decodes\":%llu,\"readbacks\":%llu,\"readback_kib\":%llu,\"images_created\":%llu,\"shaders_compiled\":%llu,\"compile_ms\":%.1f,"
               "\"shown\":%llu,\"not_shown\":%llu,\"left_out\":%llu,\"held\":%llu,\"hidden\":%llu,"
               "\"resident_mib\":%llu,\"committed_mib\":%llu,\"gpu_local_mib\":%llu,\"gpu_system_mib\":%llu,"
               "\"worst\":{\"wall_ms\":%.2f,\"gs_ms\":%.2f,\"gpu_wait_ms\":%.2f,\"present_wait_ms\":%.2f,\"cause\":\"%s\"}}\n",
               u(vblanks_), d.at_ms / n, gsSum_ / n, d.gpu_wait_ms / n, d.gpu_ms / n, passes, d.present_wait_ms / n, static_cast<double>(d.draws) / n,
               static_cast<double>(d.batches) / n, u(d.generic_batches), static_cast<double>(d.dispatches) / n, barriers, static_cast<double>(d.render_passes) / n,
               static_cast<double>(d.submits) / n, u(d.ring_waits), u(d.texture_decodes), u(d.readbacks), u(d.readback_pixels * 4u / 1024u), u(d.images_created),
               u(d.shaders_compiled), d.compile_ms, u(d.shown), u(d.not_shown), u(d.left_out), u(d.held), u(d.hidden), u(m.resident >> 20), u(m.committed >> 20),
               u(m.gpu_local >> 20), u(m.gpu_system >> 20), worst_, worstDid_.gs_ms, worstDid_.gpu_wait_ms, worstDid_.present_wait_ms, cause(worst_, worstDid_));
  std::fflush(file_);
  first_ = now;
  gsSum_ = 0.0;
  worst_ = 0.0;
  since_ = 0;
}

}  // namespace coregs::ironprofile
