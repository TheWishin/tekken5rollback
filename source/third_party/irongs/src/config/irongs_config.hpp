// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 IronGS Core contributors
//
// G2.1: the one place the renderer reads its switches. Every COREGS_* switch is declared once in
// irongs_switches.def with its category (production, diagnostic, experiment), its kind and, for typed switches, its
// default. The renderer never calls getenv: it asks this registry, which asks one lookup function. By default the
// lookup is the process environment, so behaviour is unchanged; a host may install another source (a settings file,
// its own UI) before the renderer is created, so the core does not depend on environment variables.
//
//   Raw(Switch::X)   the text of X, or nullptr when unset: exactly what getenv("X") returned before G2.1
//   Flag(Switch::X)  unset -> the declared default; set -> any value but "0" is on (only for kind flag)
//   Path(Switch::X)  the value as a filesystem path string (UTF-16 on Windows), or nullptr
//   Is(Switch::X, v) set to exactly v
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>

namespace irongs::config {

enum class Category : std::uint8_t { production, diagnostic, experiment };
enum class Kind : std::uint8_t { raw, flag, typed_options };  // typed_options: parsed by coregs::parse_options

enum class Switch : std::uint16_t {
#define IRONGS_SWITCH(name, category, kind, default_on) name,
#include "irongs_switches.def"
#undef IRONGS_SWITCH
  count_
};

struct SwitchInfo {
  const char *name;
  Category category;
  Kind kind;
  bool default_on;  // kind flag: the value when unset
};

const SwitchInfo &Info(Switch s);
const SwitchInfo *Find(const char *name);  // nullptr for a name that is not declared

using Lookup = std::function<const char *(const char *name)>;
using PathLookup = std::function<const std::filesystem::path::value_type *(const char *name)>;
// Install another source. Call before the renderer is created; not thread-safe against readers. An empty function
// puts the process environment back.
void SetLookup(Lookup lookup);
void SetPathLookup(PathLookup lookup);

const char *Raw(Switch s);
bool Flag(Switch s);
bool Is(Switch s, const char *value);
const std::filesystem::path::value_type *Path(Switch s);
bool Reporting();  // a performance report is asked for: the clocks that cost something run

}  // namespace irongs::config
