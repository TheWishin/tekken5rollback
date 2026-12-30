# Corresponding source and licence review · 0.1.0-beta.1

Applies separately to Tekken 5 Rollback and Tekken Tag Rollback for Windows x64.
This is an engineering review of the available sources and planned package. It is a
checklist for every release, written before the first one. Go through the points below before publishing.

## Can the game program use GPL version 3?

| Scope | Finding |
|---|---|
| Linked engine, host, networking, translators and renderer | Yes for the reviewed MIT, BSD-2-Clause, BSD-3-Clause, Zlib, Apache-2.0 and GPLv3 components under their stated conditions. Retain grants, disclaimers, attribution, notices and Apache terms including the patent provisions. Apache-2.0 can be combined this way under GPLv3. Do not offer the combined work under GPLv2-only. |
| Controller code | Yes, version 3 or later. `player/pads/` comes from the author's own Tekken 4 port. TheWishin owns it and grants GPL-3.0-or-later, stated in each file and in `licenses/PROJECT.txt`. Preserve the grants on individual files. |
| SDL and graphics dependencies | Retain the licensed choice for each dual-licensed part, including HIDAPI's BSD option. Verify the exact static libraries, shader sources and embedded notices. Check any changes to IronGS against the published baseline. A private engine archive cannot supply corresponding source. |
| Launcher, lobby client and portable tools | Separate processes can retain their own MIT, Python, Tcl/Tk, LLVM and other terms. Include their notices. Check any code or headers incorporated into a GPL program separately. Do not copy GPL code into an MIT-only client. |
| Windows and optional libraries | Review runtime linkage and redistribution separately. Verify the System Libraries definition in GPLv3 §1 for each excluded dependency. Do not assume a DLL qualifies just because Windows can load it. Audit static runtime code, redistributables and optional DXC. Leave uncleared DLLs out. |
| Games | This analysis covers the port only. Players supply the original disc and generate the game code locally. No licence or distribution rights to that material are implied. |

See [engine](legal/ENGINE.md), [graphics](legal/GRAPHICS.md) and [tools](legal/TOOLS.md)
for the file-level evidence and unresolved provenance. The embedded text of GPLv3 is
`licenses/GPL-3.0.md` in a staged distribution. Read §§1, 4–6, 7 and 10 alongside the
other licences. This is a release checklist, not a legal opinion.

## Source archive contents

Offer the exact, machine-readable preferred form for making changes alongside the binaries
at the same download location, without an extra fee. Keep the access instructions with
the download and the matching source available while offering that version. Also include
the reviewed tree under `source/` as the player packager expects. A repository snapshot
with missing dependencies or a reference to an inaccessible checkout is insufficient.

- Include the exact revision and local changes, a per-game build manifest, supported target
  and architecture, tool versions, configuration and a clean build and install recipe.
  Preserve all source headers, SPDX declarations, dated modification notices, copyright
  and no-warranty notices, the full GPL, original Apache LICENSE and NOTICE, combined
  attribution and every applicable component text. Make GPL coverage and exceptions clear
  at the archive root. Preserve the historical Apache file as an upstream licence.
- Include `engine/` with EE, VU and any VU0 support, patched runtime, public and private
  build headers, generated-code interface and its generator, DLL bridge and loader,
  `host/`, `src/`, `player/`, `match/`, `net/`, the game's profile and recipes,
  disc reader, `tools/player/`, additional extraction scripts and all required metadata.
  Include rollback and state code used to build the shipped targets.
- Include the exact published `irongs/` source, its vendors, shader sources, compilation
  and embedding scripts, SDL3 and other non-system linked libraries with modifications.
  Provide sources and build rules for any linked code required by the GPL, including
  specially designed shared libraries. Keep the actual shader compiler versions and flags.
- Include launcher and stub source, icons or generators, manifests, the lobby client and
  language files. Include all build, installation and packaging controls, CMake files,
  toolchain configuration, ABI descriptions, linker options, scripts to produce the
  release and instructions to regenerate anything omitted. Document general-purpose
  external build tools and all required inputs. Provide any GPL-required Installation
  Information if distributing with a qualifying User Product. Never distribute signing keys.
- Build and install the public source independently, using the documented dependencies.
  Prove that a clean rebuild can produce the shipped programs without a disc, private
  source folders, private libraries or a prebuilt game library. Test the separate local
  player build with a supported personal ISO. Match all program and dependency versions
  to the binary manifest and reproduce the flows in the release notes.

## Exclusions and open checks

1. Exclude the private lobby server, deployment and admin tools, personal settings, account
   data, secrets, logs, memory cards and test output. Keep the client/server protocol
   interface needed to build the client. Exclude every disc byte, extracted image, BIOS,
   artwork from the games, generated game unit, instruction listing, prebuilt game archive,
   `game.dll`, private build and translated executable. Use only independently created
   metadata. Review the disc loader constant and any instruction checks before publication.
2. The notices of libmpdec 2.5.1 (in `_decimal.pyd`) and Tix 8.4.3 (in `python/tcl/`) are
   `licenses/libmpdec-BSD-2-Clause.txt` and `licenses/Tix.txt`. Check that both are in the zip.
   Check optional reference texts against the linked revisions. Confirm Microsoft
   distribution conditions for Python and every compiler runtime. Keep those terms scoped
   to those files. If terms conflict with GPL rights for any combined binary, fix the
   dependency or obtain permission before shipping.
3. Compare link maps and actual DLL imports with the component lists. Account for every
   file passed to the packager, including additional DLLs, images, fonts and helpers.
   Confirm the disc tool build recipe, all change notices and source
   completeness. Confirm no unsupported dependency has appeared during integration.
4. Scan both final archives, including their decompressed contents, for private material
   and translated output. Review transformed data manually too. Resolve every finding
   before signing. A successful scan or the presence of three source folders cannot
   establish that the archive is complete or cleared.

[Packaging steps](README.md) · [Third-party notices](THIRD_PARTY_NOTICES.md)
