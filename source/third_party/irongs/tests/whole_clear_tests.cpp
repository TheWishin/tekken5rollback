// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 IronGS Core contributors
//
// G2.3: the whole-target clear rule (core2_whole_clear.hpp). Synthetic pixel states only, no game data. The first case is
// the Tekken 5 sun-scene batch reduced to its fields: before the fix PlanWholeClear (then inline in core2_gpu.cpp) said
// "plain" for it and the frame was cleared without the depth the fill writes.
#include <cstdio>
#include <cstring>

#include "core2/core2_whole_clear.hpp"

using coregs::core2::PlanWholeClear;
using coregs::core2::WholeClearFields;

static int failures = 0;
static void expect(bool ok, const char *what) {
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\n", what);
    ++failures;
  }
}

static WholeClearFields depth_writing_fill() {
  WholeClearFields f;  // black CT32 fill, alpha test off, ZTE on, ZTST ALWAYS, ZMSK off, Z24
  f.ztest = 1, f.ztst = 1, f.zmsk = 0, f.zformat = 1;
  return f;
}

static void depth_image_of_another_size_is_not_cleared() {
  const auto p = PlanWholeClear(depth_writing_fill(), /*depthSeparateSameSize=*/false, /*clearTopZero=*/true);
  expect(p.batchWritesDepth, "the batch writes depth");
  expect(!p.depthClearable, "a depth image of another size (or the frame's own) cannot be cleared with the frame");
  expect(!p.plain, "so the fill must draw it: not a whole clear");
}

static void z24_at_1x_is_not_cleared() {
  const auto p = PlanWholeClear(depth_writing_fill(), true, /*clearTopZero=*/false);
  expect(!p.depthClearable && !p.plain, "Z24 without the top-byte allowance: the fill draws it");
}

static void matching_depth_is_cleared() {
  const auto p = PlanWholeClear(depth_writing_fill(), true, true);
  expect(p.depthClearable && p.plain && p.wholeWords, "same-size separate Z24 depth with =2: frame and depth cleared");
  WholeClearFields z32 = depth_writing_fill();
  z32.zformat = 0;
  const auto q = PlanWholeClear(z32, true, false);
  expect(q.depthClearable && q.plain, "Z32: always exact");
}

static void no_depth_write_is_cleared() {
  WholeClearFields f = depth_writing_fill();
  f.zmsk = 1;  // depth masked: only the frame
  const auto p = PlanWholeClear(f, false, false);
  expect(!p.batchWritesDepth && p.plain && p.wholeWords, "ZMSK on: a colour clear whatever the depth image");
  f = WholeClearFields{};
  f.ztest = 0;
  expect(PlanWholeClear(f, false, false).plain, "ZTE off: a colour clear");
}

static void other_rules_unchanged() {
  WholeClearFields f;
  f.dither = 1;
  expect(!PlanWholeClear(f, true, true).plain, "dither: drawn");
  f = WholeClearFields{};
  f.fbmsk = 0x00FFFFFFu;
  const auto p = PlanWholeClear(f, true, true);
  expect(p.plain && !p.wholeWords && p.writesFrame, "alpha lane only: plain, not whole words");
  f = WholeClearFields{};
  f.ate = 1, f.atst = 0, f.afail = 2;  // NEVER, ZB_ONLY
  expect(PlanWholeClear(f, true, true).onlyDepth && !PlanWholeClear(f, true, true).writesFrame, "ZB_ONLY writes no frame");
}

int main(int argc, char **argv) {
  struct Case { const char *name; void (*run)(); } cases[] = {
      {"depth_image_of_another_size", depth_image_of_another_size_is_not_cleared},
      {"z24_at_1x", z24_at_1x_is_not_cleared},
      {"matching_depth", matching_depth_is_cleared},
      {"no_depth_write", no_depth_write_is_cleared},
      {"other_rules", other_rules_unchanged}};
  for (const Case &c : cases) {
    if (argc < 2 || std::strcmp(argv[1], c.name) == 0) c.run();
  }
  std::printf("%s\n", failures ? "FAILED" : "ok");
  return failures ? 1 : 0;
}
