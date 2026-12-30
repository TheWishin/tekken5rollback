// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 IronGS Core contributors
//
// IronProfile (G6): one telemetry for the three backends. COREGS_HW_PROFILE_FILE=<path> writes a line of JSON per second of
// game (60 VBlanks) with the same names whatever the API; without it nothing here is created and a VBlank pays one test of a
// null pointer. The counters are the ones the renderer keeps anyway; the clocks inside the GS thread (gs_ms) and the GPU's
// timestamps per draw pass run only while a report is asked for, and cost what docs/INTEGRATION.md says.
//
// Not comparable between APIs (the line has null there, or the number means another thing):
//   barriers       Direct3D 11 has none to count: the driver orders the unordered access by itself, inside gpu_ms
//   pass_ms        the same: no time per draw pass on Direct3D 11
//   render_passes  Direct3D 11: changes of the output views
//   submits        Direct3D 11: what the renderer ends; the driver may send the work to the GPU earlier
//   gpu_ms         first to last command of each submission: waits between them count, the presentation's copy does not
#pragma once

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>

namespace coregs::ironprofile {

struct Memory {  // bytes; 0: this system does not say
  std::uint64_t resident = 0, committed = 0;   // the whole process
  std::uint64_t gpu_local = 0, gpu_system = 0;  // of this process on the card `vendor`:`device`, in its memory and in the system's
};
Memory memory_now(std::uint32_t vendor, std::uint32_t device);

// Totals since the start, taken at the end of a VBlank.
struct Sample {
  double at_ms = 0;  // a monotonic clock
  double gs_ms = 0;  // the GS thread inside the renderer, its waits included
  double gpu_wait_ms = 0, gpu_ms = 0, pass_ms = 0, present_wait_ms = 0, compile_ms = 0;
  std::uint64_t draws = 0, batches = 0, generic_batches = 0, dispatches = 0, barriers = 0, render_passes = 0, submits = 0, ring_waits = 0;
  std::uint64_t texture_decodes = 0, readbacks = 0, readback_pixels = 0, images_created = 0, shaders_compiled = 0;
  std::uint64_t shown = 0, not_shown = 0, left_out = 0, held = 0, hidden = 0;
};

class Profile {
public:
  static constexpr int kEvery = 60;
  Profile(const std::filesystem::path &path, std::string api, std::string card, std::uint32_t vendor, std::uint32_t device);
  ~Profile();
  Profile(const Profile &) = delete;
  Profile &operator=(const Profile &) = delete;
  bool ok() const { return file_ != nullptr; }
  void vblank(const Sample &now);
  // Why one VBlank took long, from what it did: for the longest of each line. A likely cause, not a proof.
  static const char *cause(double wall_ms, const Sample &did);
  static Sample difference(const Sample &now, const Sample &before);

private:
  void line(const Sample &now);
  std::FILE *file_ = nullptr;
  std::string api_;
  std::uint32_t vendor_ = 0, device_ = 0;
  Sample first_, last_, worstDid_;
  double worst_ = 0.0, gsSum_ = 0.0;
  std::uint64_t vblanks_ = 0;
  int since_ = 0;
  bool started_ = false;
};

}  // namespace coregs::ironprofile
