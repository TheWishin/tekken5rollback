# The execution profile of game.dll

`games/<game>/profile.proftext` says how often each part of the translated code ran in five training fights. The
player's build (`tools/player/compiler.py`) hands it to Clang, which then inlines and lays out the code for the paths
that really run. The profile never changes a result, only the speed: without it, or with one that no longer fits, the
build works as before and is slower.

* The file holds function names (addresses), structure hashes and counts, checked by `tools/player/profile_guide.py`
  in the training, in the release packaging and in the player's build. The same file fits AVX2, SSE4.1 and SSE2.
* It is part of the build id: a changed profile builds game.dll again.
* The player's compiler has no `llvm-profdata`, so `profile_guide.py` writes Clang's binary form itself.

Train again when the translators (`eerecomp`, `vurecomp`) or the headers they use changed: functions whose shape
changed have another hash and are compiled without counts until then.

1. Build a training game.dll from the translated sources with the player's flags plus
   `-fprofile-instr-generate -mllvm -enable-value-profiling=false` (not for `engine/gamedll/game_dll.cpp`), linked with
   `tools/pgo/pgo_rt.c`, `/entry:ps2g_train_entry` and LLVM's `clang_rt.profile-x86_64.lib`.
2. `python -B tools/pgo/train.py <game> --t5run <exe> --dll <training dll> --boot <boot file> --disc <iso> --out <folder>`
   plays the fights with forced corrections and writes `<folder>/profile.proftext`.
3. Copy it to `games/<game>/profile.proftext`. Translated code, DLLs and `.profraw` files stay out of the repository.
