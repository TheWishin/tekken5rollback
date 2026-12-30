# Portable tools and launcher notices

Both Windows packages use the same tools. This inventory covers the input to
`tools/player/package_release.py` for the 0.1.0 betas. It is a release checklist.
The final Windows archives and their dependency lists still need inspection.

## What travels with the game

| Component and evidence | Terms and files to keep |
|---|---|
| Launcher, native start stub, updater and lobby client, adapted through Tekken 4 Online from T5DR Online | MIT. Keep `licenses/Launcher-MIT.txt`, `licenses/Lobby-MIT.txt`, `launcher/NOTICE.txt` and source headers. Paths in the older credits refer to upstream. Preserve the additional OpenRecomp-FGC MIT notice in `launcher/ps2_controls_ini.py`. Include the stub C, manifest and generator in source. Exclude the private server. |
| Icons, fonts and integrations | The stub builder draws its own icons. The launcher and lobby use installed Windows fonts, including Segoe UI, Consolas and local Japanese and Korean families. No font files, external art pack, Discord SDK or Python site packages were found in these inputs. Keep Python's own icons, Tk image credits and notices with the runtime. For SDL's embedded font see [graphics](GRAPHICS.md). |
| Player build scripts | GPL-3.0-or-later per file. Include all scripts and their sources. The generated DLL belongs on each player's PC. |
| LLVM 23.1.3, `clang-cl.exe`, `lld-link.exe` and 322 Clang resource files under `lib/clang/23` | Apache-2.0 WITH LLVM-exception. Keep `licenses/LLVM.txt`, including the legacy licence and exceptions, and all notices in headers. The compiler and linker run separately. The player build uses `-nostdinc`, selected project and Clang headers and `/nodefaultlib`. There is no Visual Studio or SDK installation in this payload. |
| Compression and XML in LLVM | Both binaries contain zlib 1.3.2 deflate and inflate credits. Both contain Zstandard diagnostics. The linker also contains libxml2 parser diagnostics. Check linked components against the exact LLVM build. Retain the zlib, Zstandard (BSD-3-Clause option) and libxml2 (MIT with file-specific exceptions) notices below as applicable. |
| CPython 3.12.10 for Windows x64, standard library, native extensions, launchers, virtual environment stubs and icons | Keep `python/LICENSE.txt` and `licenses/Python.txt` in full, including PSF-2.0, historic BeOpen, CNRI and CWI terms, documentation examples and the Windows conditions. The project bundles a selected portable tree with `python312._pth` for isolated imports. Preserve the original notices in each library file, including cookies, logging, optparse, platform, profiling, tracing, uu, ElementTree, XML-RPC and ctypes helpers. |
| CPython compression, maths and XML | libbzip2 1.0.8 (bzip2 licence in Python.txt), zlib 1.3.1 (zlib licence in Python-zlib.txt), liblzma in `_lzma.pyd` (verify revision), libmpdec 2.5.1 in `_decimal.pyd` (BSD-2-Clause, `licenses/libmpdec-BSD-2-Clause.txt`), Expat 2.7.1 in `pyexpat.pyd` (MIT). Check the precise upstream notices for bundled Unicode data and any statically compiled code too. |
| Other CPython libraries | OpenSSL 3.0.16 (`libcrypto-3.dll`, `libssl-3.dll`, Apache-2.0), libffi (`libffi-8.dll`, MIT) and SQLite 3.49.1 (`sqlite3.dll`, public domain). Keep the Apache and libffi texts in Python.txt. Check the exact OpenSSL distribution for any additional notices. |
| Tcl and Tk 8.6.15 and Tix 8.4.3 | Tcl/Tk and Tix permissive terms in Python.txt, `licenses/Tk.txt` and `licenses/Tix.txt`. Keep `python/tcl/tk8.6/license.terms` and image README. The payload includes DDE and registry extensions, time zone data, message catalogues, encodings, demos, import and stub libraries and the nmake helper. Check Tcl's bundled libraries, MinGW runtime provenance of the helper, and Tix's reference to `docs/license.html_lib`. |
| Microsoft runtime | Python contains `vcruntime140.dll` and `vcruntime140_1.dll` 14.42.34438.0 and Microsoft code in the Windows binaries. The native launcher uses MSVC `/MT`. Review the exact MSVC version, applicable redistribution terms and list of permitted files for each build. Audit every additional DLL passed to the packager with `--dll`. |

The tools run as separate programs. Their inclusion in one archive does not
change their licences to GPL. Keep all Windows distribution conditions specific
to Microsoft code. Python.txt spells out the required protections for that code,
including downstream terms, intact notices, platform, branding and use limits.
Do not impose extra restrictions on GPL-covered source or executables. Review
linked runtime code separately, including the GPL system library exception
where applicable. A copy of a Build Tools licence from a different build
cannot establish redistribution rights.

## Local verification and staging

Use the exact `Tekken4-Online-v0.1.7-Windows-x64.zip` passed to the packager.
No executable from that archive needs to run. From the source root in PowerShell,
set `$t4` to that archive and `$dest` to the clean staging root. Run before
archiving and scanning. Use the same notices for a separate source export.

```powershell
python -B release/licenses/tools/stage.py --t4 $t4 --check-only
python -B release/licenses/tools/stage.py --t4 $t4 --dest $dest
python -B release/licenses/tools/stage.py --t4 $t4 --dest $dest --check-only --verify-tools
```

The verifier pins names and file contents for all 1,769 Python and 324 LLVM
files using SHA-256. `LLVM.txt`, `Python.txt`, `Tk.txt`, `Launcher-MIT.txt` and `Lobby-MIT.txt` match the packager's five tool and
client texts byte for byte. `Python-zlib.txt` takes the complete
zlib 1.3.1 header notice from `LICENSES/zlib.txt`, omitting the older bundle's
preface. `Tix.txt` is the Tix part of `python/LICENSE.txt`. `libmpdec-BSD-2-Clause.txt`
is kept beside the script. No other multimedia library from that bundle is selected by this step.

The following extra arguments select **reference texts** from local software
distributions. Use them for input review first. Once verified against the actual
build, pass them to staging and verification too. No binaries from these
reference distributions belong in the zip.

```powershell
$extra = "$env:ProgramFiles/Git/mingw64/share/licenses"
$credits = "$env:ProgramFiles/Microsoft VS Code/LICENSES.chromium.html"
python -B release/licenses/tools/stage.py --t4 $t4 --check-only --extra $extra --chromium $credits
```

The directory supplies `Expat.txt`, `LLVM-zlib.txt`, `Zstandard.txt`,
`liblzma-0BSD.txt` and `tzdata.txt`. The local credits supply `libxml2.txt`.
These copies are hash-pinned. A matching hash verifies the text, not its
applicability. Check the exact library revisions and any file-specific notices.

## Two checks on the portable Python tree

* The native `_decimal.pyd` contains the libmpdec version string 2.5.1.
  The companion `_pydecimal.py` is a separate implementation. Its Python
  licence does not cover libmpdec. The notice comes from the licence page of the
  Python 3.12.10 documentation, the same version as the extension, and is staged
  as `licenses/libmpdec-BSD-2-Clause.txt`.
* The Tix notice refers to the HTML Library. Of 244 files in `tix8.4.3`,
  only five contained “html”, all in demo options, links or build comments.
  No HTML library file or `HMparse_html`, `HMrender` or `HMtag_` symbol was
  found anywhere in the bundled Tcl tree. Keep the full Tix notice.
  No separate HTML Library implementation was identified. Check this against
  the Tix source before treating that additional licence as applicable.

**Before publication**, resolve the outstanding component checks, confirm the
Microsoft distribution conditions and reconcile the final binary inventory.
Do not treat a successful script run as legal clearance.
