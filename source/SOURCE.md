# Corresponding source of Tekken 5 Rollback and Tekken Tag Rollback 0.1.0-beta.4

This archive holds the complete corresponding source of the programs in the two player downloads
of version 0.1.0-beta.4 (Windows x64): the game program `ps2play.exe`, the translators `eerecomp.exe`
and `vurecomp.exe`, the disc reader `t5disc.exe`, the build tools, and also the launcher, its start
program and the lobby client.

- Licence: GNU General Public License version 3 or later for the programs (`LICENSE`,
  `tools/player/licenses/PROJECT.txt`); parts under Apache-2.0 (`LICENSE-Apache-2.0.txt`, `NOTICE`); MIT for `launcher/` and `lobby/ps2lobby/`; the upstream
  licences in `UPSTREAM.md`, `release/THIRD_PARTY_NOTICES.md`, `release/legal/` and inside
  `third_party/`.
- Built from commit `58d8e7bca245fe9458ca488881be53136d62a559` of the project's tree.
- `third_party/` holds the sources of what the game program is linked with: SDL3, SPIRV-Cross,
  Vulkan-Headers and glslang as they were built, and IronGS Core (the renderer, Apache-2.0) as its
  author published it with Tekken 4 Native Recomp 0.3.0, with our changes from
  `host/patches/irongs/` already in it. The renderer's four static libraries in the program are
  built from exactly these files. Its own CMake project makes them; `T5_IRONGS_PREBUILT` in
  `host/CMakeLists.txt` names the folder with them and with the public headers.
  The libraries' test suites, reference outputs, samples and platform projects for other systems
  are left out; they are not needed to build and are upstream at the commits in
  `third_party/VERSIONS.txt`.
- To build the programs: `docs/BETA_TREE.md` (Visual Studio 2022 Build Tools for the C++ runtime
  and Windows SDK, LLVM/Clang, CMake, Ninja; `devtools/build_player.cmd`). To make the player
  folders and zips: `tools/player/package_release.py` and `tools/player/README.md`. The player's
  own build of the game code: `tools/player/build_game.py`.
- Not in here, on purpose: any game, disc image, BIOS or code translated from a game (it is made on
  the player's PC from the player's own disc), and the lobby server, which is a separate program
  that is not distributed.
