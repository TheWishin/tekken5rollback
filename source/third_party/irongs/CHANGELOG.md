# Changelog

All notable changes to IronGS. IronGS is a fork of CoreGS 7b9a763c; see [IRONGS.md](IRONGS.md) for
provenance. "Default on" changes follow the GS hardware rules and can be turned off for A/B with the
named switch set to `0`; "lab" changes are off by default and are not part of the validated renderer.

## IronGS Core 0.1.0-rc.2 — 2026-12-21 (local candidate, not published)

### Fixed

- **IronPresent, Direct3D:** the rc.1 cushion saw only pictures replaced at the display, not those the GS thread could not hand
  over while it held a picture back. With a presenter slower than the refresh (the ROG Ally X's DX11: 316 of 338 losses "queue
  full", the cushion up 78 % of the time) it stayed up for good and only moved the losses to the door. It now counts both and
  gives up where it does not help; while it is up one more picture may be on its way. `COREGS_HW_PRESENT_CUSHION=g6` is the A/B.
- **IronCaps:** Direct3D 12 and 11 asked for a card by name (`COREGS_HW_ADAPTER`) that is not there now say so, as Vulkan did,
  instead of taking the fastest in silence.
- **Memory:** the list of blocks a texture reads was kept once per texture key, palette included, and never freed: a game that
  animates palettes made a new copy of the same list each time. It is now kept once per place in GS memory, with a 16 MiB
  limit. The pictures do not change, and in Tekken 5 the memory saved is too small to measure.

### Added

- The presenter's log line counts arrivals within half a refresh, waits for the display over a refresh and the longest copy into
  the swapchain: what tells the causes of lost pictures apart on a machine where a test cannot be watched.
- `COREGS_HW_PRESENT_SLOW_SHOW_US` (experiment, off): a slower way to the display, to reproduce that machine on another
  (`bench/g6/present_bench.cpp`, with `BENCH_LATE_EVERY` and `BENCH_LATE_MS` for a GS thread that falls behind).

## IronGS Core 0.1.0-rc.1 — 2026-12-20 (local candidate, not published)

IronGS Core counts its own versions, from IronGS 0.2.0 (below). `coregs/version.h` and `coregs::version()` name it.

### Added

- **Direct3D 12 (IronDX12GS) and Direct3D 11 (IronDX11GS)** beside Vulkan (IronVKGS): one front end, the same picture.
- **IronPresent**: the game's clock never waits for the display; pictures not shown are counted by cause.
- **IronCaps** (`coregs/caps.h`, `irongs_caps`): what each API and card offers; automatic choice, or the one asked for or an error.
- **IronProfile** (`COREGS_HW_PROFILE_FILE`): one telemetry for the three APIs.
- Fractional internal scale (x1.25, x1.5, x1.75).

### Changed

- Upload rings are shared by the submissions in flight, descriptor pools grow as they are needed and the texture cache has a
  budget: Vulkan uses about 530 MiB of RAM in Tekken 4 and 5 at x1.25 instead of about 1,450.
- The Direct3D presenter keeps one picture in hand while the GPU's times are irregular, instead of dropping pictures.
- The GPU tests of the core also build and run on Linux.

### Fixed

- A change of internal scale in write-back mode could lose the device under load: a fence that was already signalled.
- Display shadows in write-back mode were copied from outside their image at scales above 1.
- Closing or resizing the window waited up to half a second for each picture still queued.
- A damaged Vulkan pipeline cache is found and compiled again instead of being handed to the driver.

## 0.2.0 — 2026-12-12

Consolidation of the work done after 0.1.0 into the generic core.

### Fixed (default on)

- **Display source by containment** (`COREGS_CORE2_DISPLAY_CONTAIN`, `=0` restores the 0.1.0
  lookup): a display circuit whose base has no target of its own reads from a target of the same
  class, width and page height that starts whole page rows before it and holds every shown row and
  column.
- **Present blit barrier**: a TRANSFER→TRANSFER barrier between the clear and the blit of the
  presentation image (a write-after-write hazard reported by the Vulkan synchronization validation).
- **Scaled sprites on the native grid** (scale > 1 only; `COREGS_CORE2_SPRITE_ALIGN`): sprite edges
  move to the block boundary of the GS coverage, with U/V extrapolated along the sprite's own mapping,
  so strips that meet at half-pixel edges leave no seams at scale.
- **Texture edge clamp at scale** (scale > 1 only; `COREGS_CORE2_SPRITE_UVCLAMP` per batch,
  `COREGS_CORE2_SPRITE_UVCLAMP_SPRITE` per sprite): the edge sub-pixels of an FST memory-texture sprite
  no longer sample texels the GS never weights (dark lines at mirrored sprite seams).
- **Per-sprite clamp only for quads**: a batch with a draw that is not one 6-vertex quad (FST triangle
  strips) no longer asks the pixel stage for the per-sprite clamp, which read the real S/T bits as
  texel limits.

### Added (opt-in)

- `COREGS_CORE2_PRESENT_FILTER=lanczos`: forces the separable Lanczos-2 present resample when the
  frame grows.

### Lab (off by default)

- `PAIR_MERGE`: conservative merge of alternating single-sprite batch pairs with disjoint pixels.
- `OVER_PERSIST` (+ `OVER_REFRESH`, which only acts with it): exact reuse of over-target texture
  decodes across VBlanks, with revalidation and eviction after 120 VBlanks without a hit.
- `TRIAD_MERGE`, `F13_CENSUS`: merge and census of three-pass material triads.
- `TILE_SHADOW`, `LEVEL_ORDER`: ordering experiments for devices without interlock (closed: no gain).
- `TRI_COMPUTE`, `TRI_PRECISION`, `TRI_PASS`, `TRI_TILE`: textured triangles drawn by a compute
  tile rasterizer without interlock (exact, closed for performance and power).
- `EFFECT_1X`: small effect targets kept at 1x for profiles that do not set it (closed).
- `DISPLAY_TRACE`, `COREGS_FRONTEND_E4_CENSUS`, `COREGS_HW_SCALED_DIAG`: diagnostics.
- GPU exactness fixtures `hw_gpu_material3`, `hw_gpu_tile_raster`, `hw_gpu_tri_raster` (run by name,
  not in CTest).

### Housekeeping

- Comments of the generic core no longer name games or internal projects; SPDX headers on the
  lab shaders; this changelog; docs/FEATURES.md lists every switch and its state.
- CI also runs on `candidate/*` branches.

## 0.1.0 — 2026-12-08

First IronGS release (from CoreGS 7b9a763c).

- Foundation: official Vulkan-Headers, dynamic Vulkan loading, ARM64 scalar column store, optional
  GT4 reference profile, glslang pin, pinned LLVM 23.1.4 in the Windows CI.
- Writes ordered after texture reads of a target (IN-541); full-range vertex X/Y (IN-542).
- GPU time in `render_counters` (IN-543); presentation wait split by call, present thread A/B (IN-544).
- Exact palette memos (IN-546, IN-547, `COREGS_CLUT_DECODE_MEMO` read on first use) and partial-block
  GPU store A/B (IN-545).
- Progressive capture of a field built by one full-frame copy (`COREGS_CORE2_PROGRESSIVE_CAPTURE`,
  IN-548).
