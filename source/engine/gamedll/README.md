<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
# game.dll built on the player's PC

`ps2play.exe` and `t5run.exe` built with `-DT5_GAME_DLL=ON` hold the engine and no game code. The code translated
from the player's own disc (EE units, VU programs) is compiled there into `game\game.dll` by
`tools/player/build_game.py` with the bundled clang and lld only.

Configure the host with `-DT5_GAME_DLL=ON` and build target `t5run` for the console.
For the windowed program, merge the player module and build target `ps2play` with
`-DPS2PLAY=ON -DT5_PLAY=OFF -DPS2PLAY_GAME=tag1` or `-DPS2PLAY_GAME=t5ps2`.
The legacy T5_PLAY target has a different command line and retains its own name.
The installed programs under `bin/runtime` load `game/game.dll` relative to the installation root and check
its embedded build ID against `game/build_id.txt` before starting the machine. A development host outside
`bin/runtime` looks beside its executable. Set `PS2G_GAME_DLL` to the full DLL path to test an individual build.

| File | Compiled | What |
|---|---|---|
| `ps2g_abi.h` | both sides | the two exports of game.dll and the table the host hands over |
| `host_api.inc` | both sides | the runtime functions translated code may call, by index; append only |
| `host_loader.cpp` | host | loads game.dll by its full path, checks it, fills the table |
| `game_dll.cpp` | player's PC | exports, the data slots, one jump per runtime function, `__chkstk` |
| `include/` | player's PC | the few standard headers the engine's public headers need: no Visual Studio, no SDK |

How translated code reaches the machine, and what it costs:

- **Registers**: through the `Cpu &` every unit is called with, exactly as in the linked build.
- **Main memory, scratchpad, write-watch range**: `ps2/memory.hpp` declares the five data as imported when
  `PS2_GAME_DLL` is defined, so the compiler reads their addresses from a slot (`__imp_...`), a load it treats as
  constant and hoists. game.dll defines the slots itself and fills them from the host's table, so the code does not
  care whether the host keeps main memory in a static array or in an allocation. With `PS2_RAM_FIXED` (main memory
  at one host address) the address is a constant in the code and the host is checked against it when it registers.
- **Runtime functions**: a direct call to a jump through the table (`jmp [table+8*i]`).
- **C library** (`memcpy`, `sqrt`, `atan2f`, ...): the host's, through the same table: one implementation.

game.dll imports nothing and has no C or C++ runtime. Link with `/nodefaultlib /noentry` so missing
functions fail the build. Compile the bridge itself for baseline x64 so the host can inspect its ISA
requirements before registration. When merging rollback, allocate pointer-mode memory before calling
`register_translated` and keep its address stable for the lifetime of the registered code.
