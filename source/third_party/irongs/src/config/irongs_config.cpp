// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 IronGS Core contributors
#include "config/irongs_config.hpp"

#include <cstdlib>
#include <cstring>

#include "platform/hw_platform.hpp"

namespace irongs::config {
namespace {

constexpr SwitchInfo kSwitches[] = {
#define IRONGS_SWITCH(name, category, kind, default_on) {#name, Category::category, Kind::kind, default_on != 0},
#include "irongs_switches.def"
#undef IRONGS_SWITCH
};
static_assert(sizeof kSwitches / sizeof kSwitches[0] == static_cast<std::size_t>(Switch::count_));

Lookup &CurrentLookup() {
  static Lookup lookup;
  return lookup;
}

PathLookup &CurrentPathLookup() {
  static PathLookup lookup;
  return lookup;
}

}  // namespace

const SwitchInfo &Info(Switch s) { return kSwitches[static_cast<std::size_t>(s)]; }

const SwitchInfo *Find(const char *name) {
  for (const SwitchInfo &info : kSwitches) {
    if (std::strcmp(info.name, name) == 0) return &info;
  }
  return nullptr;
}

void SetLookup(Lookup lookup) { CurrentLookup() = std::move(lookup); }
void SetPathLookup(PathLookup lookup) { CurrentPathLookup() = std::move(lookup); }

const char *Raw(Switch s) {
  const char *name = Info(s).name;
  const Lookup &lookup = CurrentLookup();
  return lookup ? lookup(name) : std::getenv(name);  // the only environment read of the renderer
}

bool Flag(Switch s) {
  const char *text = Raw(s);
  return text != nullptr ? std::strcmp(text, "0") != 0 : Info(s).default_on;
}

bool Is(Switch s, const char *value) {
  const char *text = Raw(s);
  return text != nullptr && std::strcmp(text, value) == 0;
}

const std::filesystem::path::value_type *Path(Switch s) {
  const char *name = Info(s).name;
  const PathLookup &lookup = CurrentPathLookup();
  return lookup ? lookup(name) : ::coregs::platform::GetPathEnvironment(name);
}

bool Reporting() {
  return Raw(Switch::COREGS_PERF) || Raw(Switch::COREGS_HW_PROFILE_EVERY) || Raw(Switch::COREGS_HW_PROFILE_FILE) || Raw(Switch::COREGS_MTVU_REPORT_EVERY);
}

}  // namespace irongs::config
