// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 IronGS Core contributors
//
// irongs_caps [auto|vulkan|d3d12|d3d11] [card]: what this machine offers IronGS Core (JSON on stdout) and what would be used
// (stderr). Exit 1 when what is asked for cannot be used. Changes nothing.
#include <cstdio>

#include "coregs/caps.h"
#include "coregs/version.h"

int main(int argc, char **argv) {
  std::fprintf(stderr, "%s\n", coregs::version());
  const auto reports = coregs::caps::probe_all();
  std::fputs(coregs::caps::json(reports).c_str(), stdout);
  const auto choice = coregs::caps::choose(reports, argc > 1 ? argv[1] : "", argc > 2 ? argv[2] : "");
  if (choice.ok) std::fprintf(stderr, "%s on %s%s%s\n", coregs::caps::name(choice.api), choice.adapter.c_str(), choice.explanation.empty() ? "" : "; ", choice.explanation.c_str());
  else std::fprintf(stderr, "ERROR: %s\n", choice.explanation.c_str());
  return choice.ok ? 0 : 1;
}
