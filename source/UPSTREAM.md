# Where the code comes from (local project, nothing published yet)

| Folder | From | Commit | Licence |
|---|---|---|---|
| `engine/` | snuri00/ps2-web-recomp plus the 44 engine patches of Tekken5NativeRecomp (0002..0047) | 36006f70 + T5NR v0.2.0 | MIT (patches Apache-2.0) |
| `host/`, `src/`, `tools/`, `tests/`, `data/`, `docs/` | Isaaki87/Tekken5NativeRecomp, without launcher and IronCheats | v0.2.0 (7fe2669) | Apache-2.0, see `NOTICE` |
| renderer (not in this folder; our patches: `host/patches/irongs/`) | IronGS Core 0.1.0-rc.2 from the published Tekken4NativeRecomp v0.3.0 source | 8e8dccbc | Apache-2.0 |

Ours (GPL-3.0-or-later): `host/rewind_test.*`, changes marked in the git history from the second commit on.

Rules: no game data and no translated game code in this folder, ever. No code, text or symbol files from TekkenTagDecomp (decompiled game code, AGPL):
facts only, in our own words. No finished exe or engine of the other projects.
