// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 IronGS Core contributors
//
// G2.3: when a constant fill of a whole target may become a clear of its images (IN-494), as a rule of the GS with no
// graphics API in it, so every GsDevice decides it the same way and a CPU test can pin it down.
#pragma once

#include <cstdint>

namespace coregs::core2 {

struct WholeClearFields {  // the pixel-state fields the rule reads (gpu::gpufield names)
  std::uint32_t ate = 0, atst = 1, afail = 0;  // alpha test
  std::uint32_t fbmsk = 0, format = 0, dither = 0, fba = 0;
  std::uint32_t ztest = 0, ztst = 1, zmsk = 1, zformat = 0;
};

struct WholeClearPlan {
  bool onlyDepth = false;         // alpha test NEVER with ZB_ONLY: only depth is written
  bool writesFrame = false;
  bool batchWritesDepth = false;  // what core2_fill.comp does: ZTE on, ZMSK off
  bool depthClearable = false;    // that depth can be cleared with the frame: own image, same size, exact format
  bool plain = false;             // the fill equals clearing the images it writes
  bool wholeWords = false;        // every byte of the frame is written: the frame can be cleared
};

// `depthSeparateSameSize`: the depth image is not the frame's own image and has the frame's size. `clearTopZero`: a
// Z24 word may be cleared with its top byte zero (IN-494, =2).
inline WholeClearPlan PlanWholeClear(const WholeClearFields &f, bool depthSeparateSameSize, bool clearTopZero) {
  WholeClearPlan p;
  p.onlyDepth = f.ate != 0 && f.atst == 0u && f.afail == 2u;  // NEVER, ZB_ONLY
  const bool testPasses = f.ate == 0 || f.atst == 1u || p.onlyDepth;
  p.writesFrame = f.fbmsk != 0xFFFFFFFFu && !p.onlyDepth;
  // G2.3: "writes depth" and "its depth can be cleared" are two questions. IN-494 asked them as one, so a batch whose depth
  // image was a different size, or the frame's own image, counted as writing no depth: the frame was cleared and the
  // depth writes of the fill were lost (Tekken 5 after the sun scene: later draws failed their depth tests, black).
  p.batchWritesDepth = f.ztest != 0 && f.zmsk == 0;
  const bool writesDepth = p.batchWritesDepth && f.ztst == 1u && depthSeparateSameSize;
  p.depthClearable = writesDepth && (f.zformat == 0u || (f.zformat == 1u && clearTopZero));
  p.plain = f.dither == 0 && f.fba == 0 && testPasses && f.format == 0u && (f.ztest == 0 || f.ztst == 1u) &&
            (!p.batchWritesDepth || p.depthClearable);
  p.wholeWords = f.fbmsk == 0 && p.writesFrame;
  return p;
}

}  // namespace coregs::core2
