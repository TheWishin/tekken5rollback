# Notice of changes · 2026-12-30

TheWishin's Tekken 5 Rollback and Tekken Tag Rollback projects modified material from
Tekken5NativeRecomp v0.2.0, including earlier Tekken 4 Native Recomp work and Apache-2.0
patches to ps2-web-recomp. The upstream releases are separate projects. The following
changes describe this port through 0.1.0-beta.1.

- Adapted disc validation, extraction and translation metadata for the supported USA releases.
  Added game-specific profiles, recipes and entry points.
- Changed build rules, host and runtime interfaces so player-generated code loads from a local
  library. Added a Windows player, local compilation pipeline and separate per-game launchers.
- Adapted host timing, state handling, input, video and audio integration to support offline play,
  repeatable simulation, match drivers and online sessions. Added network checks and tests.
- Integrated the published IronGS Core source with the host. The renderer's own layered
  notices remain in force. The host adaptations do not imply upstream renderer support.
- Changed one renderer file, `src/hw_gs_backend.cpp`: an upload image that gets replaced stays
  until the graphics card has finished with it. The patch is in `host/patches/irongs/`. The word
  "unmodified" beside IronGS Core in the upstream notice describes the upstream release.
- Replaced the upstream release layout and player instructions. The original release contents
  described in historical notices are outside this distribution.

See the [engine patch map](licenses/engine/patched.json) for the imported patch numbers by file.
The [original digest list](licenses/engine/t5nr.json) identifies the inherited project baseline.
Changed Apache-licensed source files also carry individual change notices in the release export.
Retain the complete upstream licences, notices and copyright statements identified in
[Third-party notices](THIRD_PARTY_NOTICES.md).
