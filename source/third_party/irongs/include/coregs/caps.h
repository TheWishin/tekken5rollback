// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 IronGS Core contributors
//
// IronCaps: what each graphics API of this machine offers IronGS Core, in one form for the three backends, and which one is
// used. A launcher calls probe() and choose() to fill its menu; Renderer::init() follows the same rules by itself.
//
// The rules: an API asked for by name is used or refused with the reason, never replaced. Asked for "auto" (or nothing), the
// first of kAutomaticOrder with a compatible card is used: capabilities decide, not the card's maker.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace coregs::caps {

enum class Api : std::uint8_t { vulkan, d3d12, d3d11 };
inline constexpr Api kAutomaticOrder[] = {Api::vulkan, Api::d3d12, Api::d3d11};
const char *name(Api api);                     // "vulkan", "d3d12", "d3d11": the values of COREGS_HW_API
bool parse(const std::string &text, Api &api);  // false: not one of them

struct Adapter {
  std::string name, driver;
  std::uint32_t vendor_id = 0, device_id = 0;
  std::string missing;             // what the backend needs and this card lacks; empty: compatible
  bool compatible() const { return missing.empty(); }
  bool software = false;           // drawn by the CPU (WARP, lavapipe): never chosen while there is anything else
  bool integrated = false;         // one memory for the CPU and the GPU
  std::uint32_t api_version[2] = {};   // Vulkan's version, or the Direct3D feature level
  std::uint32_t shader_model[2] = {};  // Direct3D only
  bool ordered_pixels = false;     // fragment shader interlock, or rasterizer ordered views
  bool float16 = false;
  std::uint32_t wave_size[2] = {};  // subgroup (wave) size, least and most; 0: no such operations, or unknown
  std::uint64_t local_memory = 0, local_budget = 0;  // bytes the GPU reads fast; the budget is 0 when the system does not say
  std::uint64_t system_budget = 0;
  std::uint32_t max_image = 0;
  bool tearing = false;            // the system can present without waiting for the display: what a variable refresh needs
  bool shown_times = false;        // it tells when a picture reached the display
};

struct Report {
  Api api = Api::vulkan;
  bool built = false;              // this build has the backend
  std::string problem;             // why there is no list of cards (no driver, an old system)
  std::vector<Adapter> adapters;   // in the order the backend prefers them
  const Adapter *best(const std::string &wanted = {}) const;  // the card the backend would use, null when none is compatible
  std::string refusal() const;     // why best() is null
};

// Asks the drivers; nothing stays open. Some tens of milliseconds per API.
Report probe(Api api);
std::vector<Report> probe_all();

struct Choice {
  bool ok = false;
  Api api = Api::vulkan;
  bool automatic = false;
  std::string adapter;
  std::string explanation;  // ok: what was left behind and why, empty for the first choice. Not ok: the error for the player.
};
// `wanted`: an API's name, "auto" or empty. `adapter`: a card's name, empty for the best one.
Choice choose(const std::vector<Report> &reports, const std::string &wanted, const std::string &adapter = {});

std::string json(const std::vector<Report> &reports);

}  // namespace coregs::caps
