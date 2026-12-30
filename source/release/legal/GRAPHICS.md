# Graphics, sound and input notices for both Windows builds

Thanks to the IronGS Core, IronGS, CoreGS and GT4Recomp contributors for the renderer, and to the SDL community for the window, controllers and sound.

This inventory follows `player/CMakeLists.txt`, `host/CMakeLists.txt`, the published renderer's `src/CMakeLists.txt` and `src/shaders/CMakeLists.txt`, and the local dependency sources. The release tool accepts extra DLLs. Check the final archive and linker inputs before publishing. A notice file alone cannot establish what was shipped.

## Linked into the player

| Component | Licence and attribution in the staged `licenses/` folder |
|---|---|
| IronGS Core 0.1.0-rc.2, revision `8e8dccbc`, from the Tekken 4 Native Recomp 0.3.0 source archive, with one file changed by us (`host/patches/irongs/`) | Apache-2.0. Keep `IronGS-Apache-2.0.txt` and the complete `IronGS-NOTICE.txt`. The latter carries all three stacked notices, including the earlier MIT grant for the CoreGS and GT4Recomp lineage. |
| IronGS texture replacement code | stb_image under MIT, also offered as public domain. xxHash under BSD-2-Clause. Both notices are in `IronGS-NOTICE.txt`. Preserve both vendor headers. |
| IronGS presentation shader based on AMD FidelityFX Super Resolution 1.0 | MIT. Keep the full grant and disclaimer in `Engine-THIRD-PARTY.txt` alongside the renderer notice. |
| Vulkan-Headers, header revision 363 in the local renderer build | Use Apache-2.0 for the included Vulkan headers where dual licensed. Keep the headers, `Vulkan-Headers.txt` and the Apache text. SDL's own Vulkan headers are revision 282. |
| SDL 3.4.22, static target `SDL3::SDL3-static` | Zlib. Keep `SDL3-Zlib.txt` and source headers. Document any modifications to SDL. The player build disables SDL's GPU and camera options when creating the target. |
| HIDAPI and yuv2rgb inside SDL | BSD-3-Clause. Choose the BSD option for HIDAPI. `Engine-THIRD-PARTY.txt` carries both notices. Preserve all original licence choices in the source tree. |

### Other code and data inside SDL

`SDL3-Additional.txt` collects the embedded notices. This covers optional backends and source-only fallbacks too. A static linker can omit unused objects.

* SDL_gfx rotation, controller identification, Steam controller definitions, Steam Deck, SInput, Zuiki, wheel and haptic support, Windows raw input, a surface helper and a sort implementation carry Zlib notices. Keep the individual file headers.
* Mesa OpenGL declarations, Khronos platform and OpenGL ES headers, DirectX 12 headers and the imKStoUCS key conversion use MIT or equivalent grants. EGL, the Vulkan and video headers and some Khronos platform headers use Apache-2.0. OpenVR's C API header uses BSD-3-Clause.
* SDL has its own stb_image copy (MIT or public domain) and miniz (public domain dedication). The fdlibm math routines carry the SunPro permission notice.
* The 8×8 debug font in `src/render/SDL_render_debug_font.h` credits public domain VGA glyphs. Keep the font attribution and the SDL wrapper's Zlib notice. No separate font installation is needed for this component.
* SDL's case folding lookup tables use Unicode Character Database 15.1.0 data. Keep the data attribution and Unicode License v3 with them. The table generator originated in PhysicsFS under Zlib. Preserve `build-scripts/casefolding.txt` and `build-scripts/makecasefoldhashtable.pl` with the SDL source.
* SDL documents public domain contributions in its CRC and MurmurHash3 routines, floating-point conversion, time calculations, Windows entry code, infinity checks and allocation fallback. Its PDCLib string and search fallbacks cite CC0 or the public domain. Keep those comments in the corresponding source.

The listed permissive terms can accompany a combined GPLv3 player if their notices and conditions are retained. The original grants remain in effect for those components. Mark changed Apache files individually. Any different source or extra linked component needs a fresh check.

## Shader generation and runtime libraries

The player links `coregs`, `coregs_gpu`, `coregs_core` and `coregs_shaders`. Those include the renderer's own shaders. The local build used glslang 16.7.0 for SPIR-V, SPIRV-Cross for HLSL and the Windows SDK's DXC and FXC for Direct3D 12 and 11. These are build tools. Keep `glslang.txt` (upstream composite terms) and `SPIRV-Cross.txt` (Apache-2.0) for reference. Do not include SDK executables or assume that these two notices cover redistribution of a compiler distribution.

The renderer uses the system Vulkan loader, DXGI, Direct3D and the Windows shader compiler where available. Windows also supplies the player's system APIs such as WinMM, HID, SetupAPI, DirectInput and BCrypt. Leave these on the system.

**Check any optional DXC DLL separately.** The Direct3D 12 backend looks for `dxcompiler.dll` beside the player by default. It has built-in shaders for the public scales with default early tests. Other combinations can require runtime compilation. Test the intended settings without the DLL before omitting it.

`DirectXShaderCompiler.txt` is the upstream notice for DXC 1.9.0.5512, revision `01b62ad47`, from Vulkan SDK 1.4.363.1. It covers LLVM's University of Illinois/NCSA grant, Miniz, support routines, Unicode ConvertUTF, MD5 and regstrlcpy. Its final section explicitly concerns build and test dependencies. The notice refers to an upstream package. It does not identify a DLL selected by the release script.

If shipping a DLL, confirm its provenance, revision, actual third-party terms and right to redistribute. Review the Unicode terms and the GPL corresponding-source implications of runtime linkage. Include matching source and build instructions for any covered library. Omit an uncleared DLL. Check `dxil.dll`, Agility SDK components, Visual C++ redistributables and any further DLLs separately if present. No blanket compatibility finding applies to them.

## Staging and source checks

1. Run `python -B release/licenses/graphics/stage.py --references <inputs> --check-only` to check the local notice inputs in memory. The input root contains `read/t4nr_030_source` and `work/ext`. The helper reads no game files. It checks the exact licence texts against reviewed hashes. A changed file needs review before updating its hash.
2. At release assembly use `--dest <staging-root>` in place of `--check-only`. This preserves the original copyright lines and grants in the distribution. The helper provides the seven graphics texts named by `release_notices.py`, plus `SDL3-Additional.txt` and `glslang.txt`. It refuses conflicting files. Include these nine texts in the binary and source distributions before final scanning.
3. Include the precise IronGS and SDL sources used, all changes, headers, vendored files, shader sources, generation scripts, configuration and reproducible build instructions. Record the exact tool revisions, header versions, compiler options and any override of the renderer's glslang pin. The local renderer build used `COREGS_GLSLANG_PIN=OFF`. Capture the actual tool hash for the release. Test a clean rebuild without a private SDK folder or private libraries.
4. Check the renderer's `NOTICE` against the published source archive. Retain its full text even where a host uses only part of the renderer. Never substitute private renderer builds, a prior game's executable or generated game files.
