# Third-party notices

**Tekken 5 Rollback and Tekken Tag Rollback · 0.1.0-beta.1**

These are independent open-source ports by TheWishin.
The game program uses the GNU General Public License, version 3. Keep each file's original
licence and attribution. Files marked “or later” keep that permission. The separate launcher
and lobby client are MIT-licensed. The player supplies the original disc. No licence to the games,
their data, trademarks or locally translated code is granted here.

Thanks to TellowKrinkle and the PCSX2 project, ps2autotests, the ps2-web-recomp, Tekken5NativeRecomp, Tekken 4 Native Recomp, Play!,
IronGS Core, IronGS, CoreGS, GT4Recomp and SDL contributors. The upstream notices are
reproduced for attribution. Descriptions of previous releases, including discs, embedded game
code, bundled files, downloads and licensing choices, describe those projects at the time.

## Where the terms are

Open the `licenses/` folder at the top of the distribution. Read the
[changes notice](APACHE_CHANGES.md) along with the unedited notices.
The more detailed inventories below include optional and build-only components.

| Component | Terms and notice files |
|---|---|
| Game host, project changes and build scripts | GPL v3 or later · `GPL-3.0.md`, `PROJECT.txt` |
| Controller code (`player/pads/`), taken over from the author's own Tekken 4 port | GPL v3 or later, granted by its author TheWishin · `GPL-3.0.md`, `PROJECT.txt` |
| ps2-web-recomp translators and runtime, Play! decoding tables | MIT and BSD-2-Clause · `ps2-web-recomp-MIT.txt`, `Play-BSD-2-Clause.txt` |
| Divide and square-root rule of the PS2 processor (`engine/runtime/include/ps2/ee_divider.hpp`) | GPL v3 or later · `GPL-3.0.md`; written from TellowKrinkle's description of the unit for the PCSX2 project |
| Published console results used as test values (`tests/ee/fpu.cpp`, in the source archive only) | Facts from the ps2autotests project (`tests/cpu/ee_fpu`); no code of it is included |
| Tekken5NativeRecomp host, disc tools and patches, including earlier Tekken 4 work | Apache-2.0 · `Apache-2.0.txt`, `Tekken5NativeRecomp-NOTICE.txt`, `Tekken4NativeRecomp-NOTICE.txt` |
| Earlier transport, launcher and lobby client | MIT · `LICENSE-MIT-tekken4_net.txt`, `Launcher-MIT.txt`, `Lobby-MIT.txt`, plus the launcher source notices |
| IronGS Core, CoreGS and GT4Recomp lineage, stb_image, xxHash and FidelityFX FSR1 | Apache-2.0, MIT and BSD-2-Clause · `IronGS-Apache-2.0.txt`, `IronGS-NOTICE.txt`, `Engine-THIRD-PARTY.txt` |
| SDL3 including HIDAPI, yuv2rgb, debug font, Unicode data and bundled headers | Zlib and component terms · `SDL3-Zlib.txt`, `SDL3-Additional.txt`, `Engine-THIRD-PARTY.txt` |
| Graphics headers, shader tools and optional compiler | `Vulkan-Headers.txt`, `glslang.txt`, `SPIRV-Cross.txt`, `DirectXShaderCompiler.txt` |
| Clang, lld and resource headers | Apache-2.0 with LLVM exceptions and included notices · `LLVM.txt` |
| Portable Python, Tcl/Tk, its libraries and Microsoft runtime terms | `Python.txt`, `Tk.txt`, `Python-zlib.txt` and retained files under `python/` |
| libmpdec 2.5.1, inside `python/DLLs/_decimal.pyd` | BSD-2-Clause, Copyright (c) 2008-2020 Stefan Krah · `libmpdec-BSD-2-Clause.txt` |
| Tix 8.4.3, in `python/tcl/tix8.4.3/` | Tix terms, Copyright (c) 1993-1999 Ioi Kim Lam, 2000-2001 Tix Project Group, 2004 ActiveState · `Tix.txt`, `Tk.txt` |

[Engine and tools](legal/ENGINE.md) · [Graphics, audio and input](legal/GRAPHICS.md) ·
[Portable toolchain, fonts and launcher](legal/TOOLS.md)

The complete matching source is the separate file named in `SOURCE.md`, offered at the same
place as the player download.
The licence texts contain the applicable warranty disclaimers. Tekken is a trademark of
Bandai Namco Entertainment. This project is independent of Bandai Namco and Sony.
