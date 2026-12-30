// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 IronGS Core contributors
//
// IronProfile: the numbers of a line, a clock set to zero in the middle of it, the cause of a long VBlank, and what is null.
#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>

#include "ironprofile.hpp"

using namespace coregs::ironprofile;

static int failures = 0;
static void check(bool ok, const char *what) {
  if (ok) return;
  ++failures;
  std::printf("FAIL: %s\n", what);
}

static std::string lines(const char *api) {
  const std::filesystem::path path = std::filesystem::temp_directory_path() / (std::string("ironprofile_fixture_") + api + ".jsonl");
  {
    Profile profile(path, api, "A \"card\"", 0, 0);
    Sample s;
    double gs = 0.0;
    for (int i = 0; i <= 90; ++i) {  // one whole line and a half
      s.gs_ms = gs;
      profile.vblank(s);
      s.at_ms += i == 30 ? 50.0 : 1000.0 / 60.0;
      gs = i == 40 ? 2.0 : gs + 2.0;  // the stage clocks start again
      if (i == 30) s.gpu_wait_ms += 40.0;
      s.draws += 10;
      s.barriers += 3;
      s.pass_ms += 1.0;
    }
  }
  std::ifstream in(path, std::ios::binary);
  const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  in.close();
  std::error_code ignored;
  std::filesystem::remove(path, ignored);
  return text;
}

int main() {
  const std::string vulkan = lines("vulkan"), d3d11 = lines("d3d11");
  const auto has = [](const std::string &text, const char *what) { return text.find(what) != std::string::npos; };
  check(std::count(vulkan.begin(), vulkan.end(), '\n') == 3, "a heading, a line per 60 VBlanks and the rest at the end");
  check(has(vulkan, "\"gs_ms\":2.000") && has(vulkan, "\"draws\":10.0") && has(vulkan, "\"barriers\":3.0") && has(vulkan, "\"pass_ms\":1.000"), "means per VBlank");
  check(has(vulkan, "\"cause\":\"waiting for the GPU\"") && has(vulkan, "\"worst\":{\"wall_ms\":50.00"), "the longest VBlank and its cause");
  check(has(vulkan, "\"cause\":\"none\""), "no cause where nothing was late");
  check(has(vulkan, "'card'"), "a name with quotes");
  check(has(d3d11, "\"barriers\":null") && has(d3d11, "\"pass_ms\":null"), "what Direct3D 11 does not have is null, not zero");
  Sample did;
  check(!std::strcmp(Profile::cause(16.7, did), "none") && !std::strcmp(Profile::cause(20.0, did), "none"), "at its pace");
  check(!std::strcmp(Profile::cause(40.0, did), "outside the GS"), "nothing of the renderer");
  did.gs_ms = 30.0;
  check(!std::strcmp(Profile::cause(40.0, did), "GS thread"), "the GS thread");
  did.present_wait_ms = 25.0;
  check(!std::strcmp(Profile::cause(40.0, did), "waiting for the presentation"), "the presentation");
  check(memory_now(0, 0).resident > 1u << 20, "the process's memory");
  std::printf("ironprofile: %d failures\n", failures);
  return failures != 0;
}
