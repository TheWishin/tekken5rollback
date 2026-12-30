# IronGS

IronGS is a generic, reusable PlayStation 2 GS renderer for static recompilation and emulator-style
hosts: native Vulkan, fragment shader interlock as the primary path, Apache-2.0. It is an independent
fork of CoreGS; it is not affiliated with or endorsed by the CoreGS / GT4Recomp authors. It was first
developed as the renderer of a PS2 native recompilation project and is maintained as an independent
library: the core holds no game code, no game data and no per-game rule (per-game rules live only in
profiles, see docs/PROFILES.md).

## Provenance

| Item | Value |
|---|---|
| Upstream | https://github.com/moesuito/coregs |
| Base commit | `7b9a763c0cddd98ed425ca9c1de51481745834ff` (tag `coregs-base-7b9a763c`), full history kept |
| MIT lineage | gt4-staticrecomp `ebfe1ca5…` (release/1.3.0-rc15) → coregs `f8cb046b` (MIT) → relicensed Apache-2.0 in `4b11f0a7` |
| Licence | Apache-2.0 for IronGS changes and new files; inherited files keep their headers; MIT notice of the lineage in NOTICE |
| Audit | Done at the fork (F2.1): lineage, headers, automated similarity against PCSX2 v2.8.2 and paraLLEl-GS. No material risk found; a result without matches is not a legal guarantee. |

Clean-room rule (inherited from CoreGS CONTRIBUTING.md and kept): contributors to IronGS do not read
the source of PCSX2, GSdx, paraLLEl-GS, ARMSX2 or any other emulator renderer. PCSX2 is used only as
an external oracle (pictures, never code). No GPL code may enter IronGS.

## Changes from CoreGS 7b9a763c

The list of changes by version is in [CHANGELOG.md](CHANGELOG.md). The foundation (F2) changed only
the build and portability, never the rendering:

- **Khronos headers**: `IRONGS_VULKAN_HEADERS_DIR` points at the official Vulkan-Headers
  (pinned `vulkan-sdk-1.4.363.0`); no Vulkan SDK needed.
- **Dynamic loading**: the libraries never link a Vulkan loader (`hw_gs_vulkan_loader` resolves
  every entry point at run time). Fixtures and tools that call prototypes directly link
  `coregs_vulkan_loader`; on Windows without the SDK, CMake generates `vulkan-1.lib` from the system
  loader's exports with `llvm-readobj` + `llvm-dlltool`. They are skipped when no loader library exists.
- **ARM64**: the SSE2 column store in `core2_upload.cpp` is compiled only on x86; other architectures
  (or `IRONGS_NO_SIMD`) use a byte-exact scalar equivalent.
- **GT4 profile optional**: `IRONGS_BUILD_PROFILE_GT4` (default = tests on). The profile is kept only
  as the reference the inherited fixtures exercise; game hosts never link it.
- **glslang pin**: the pin mechanism is unchanged; the pinned hash is passed by the build script
  (glslang 16.7.0 release binary).
- Identity: project name `IronGS`, this file, NOTICE header and README banner.

The public interface (`include/coregs/*.h`, `coregs::GameProfile`) is unchanged: it is independent of
any game. The namespace and target names stay `coregs` to keep the diff against upstream minimal.

## Defaults and experimental switches

Every renderer change since the fork either fixes a hardware rule (on by default, with an `=0` switch
for A/B) or is an experiment that stays **off by default** behind a `COREGS_CORE2_*` environment
variable. The full table, with the state of each experiment, is in
[docs/FEATURES.md](docs/FEATURES.md#experimental-switches). A host that sets none of them gets the
validated renderer.

## Build

Standalone, with clang (or clang-cl) and Ninja:

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DIRONGS_VULKAN_HEADERS_DIR=<Vulkan-Headers>/include \
  -DCOREGS_GLSLANG=<glslangValidator> -DCOREGS_GLSLANG_SHA256=<pin>
cmake --build build
ctest --test-dir build --output-on-failure -j1
```

Without `IRONGS_VULKAN_HEADERS_DIR` the Vulkan SDK is used, as in upstream (see README "Building
details"). GPU fixtures need a Vulkan device with fragment shader interlock; run CTest serially
(`-j1`) on a real GPU: parallel GPU fixtures contend for the device. The lab exactness fixtures that
are not in CTest run by name: `coregs_pixel_gpu_tests hw_gpu_material3 hw_gpu_tile_raster
hw_gpu_tri_raster`.

## Branches

`main` is the validated line. Candidate branches (`candidate/*`) run the same CI as `main` before
`main` moves to them by fast-forward; history is never rewritten.
