// SPDX-License-Identifier: GPL-3.0-or-later
// The boundary between the player program (ps2play.exe, t5run.exe: the engine, no game code) and game.dll (the code
// translated from the player's own disc, compiled on the player's PC by tools/player/build_game.py).
//
// game.dll imports nothing. The host hands it one table when it registers it: where the guest memories and the
// write-watch range are, and the functions of the runtime the translated code calls (host_api.inc, in that order).
// The translated code is compiled from the same headers as the host (engine/runtime/include/ps2), in their game-DLL
// view (PS2_GAME_DLL): registers go through the Cpu reference every unit gets, memory through the slots.
#pragma once

#include <stdint.h>

#define PS2G_ABI 1u

#define PS2G_RAM_SLOT 0u   // main memory wherever the host keeps it (static array or allocation): through the slot
#define PS2G_RAM_FIXED 1u  // main memory at one host address known when the code was compiled (PS2_RAM_FIXED)

#define PS2G_OK 0
#define PS2G_ERR_ABI 1        // another PS2G_ABI, or a table of another size
#define PS2G_ERR_LAYOUT 2     // Cpu, Vu0Regs or UnitInfo have another size in the host
#define PS2G_ERR_RAM 3        // the code was compiled for main memory at another place
#define PS2G_ERR_FUNCTIONS 4  // the host offers fewer functions than the code calls

#ifdef __cplusplus
extern "C" {
#endif

typedef struct Ps2gGameInfo {
    uint32_t abi;             // PS2G_ABI of the sources game.dll was compiled from
    uint32_t size;            // sizeof(Ps2gGameInfo)
    uint32_t cpu_size;        // sizeof(ps2::Cpu), sizeof(ps2::Vu0Regs), sizeof(ps2::UnitInfo) as the code sees them
    uint32_t vu_size;
    uint32_t unit_size;
    uint32_t ram_mode;        // PS2G_RAM_*
    uint64_t ram_address;     // PS2G_RAM_FIXED: the address
    uint32_t isa;             // what the code needs from the processor: 0 SSE2, 1 SSE4.1, 2 AVX2
    uint32_t host_functions;  // how many functions of host_api.inc the code was compiled for
    uint32_t has_vu1;         // 1: translated VU1 programs inside
    uint32_t has_vu0;         // 1: translated VU0 programs inside (formerly reserved, 0)
    const char *game;         // "t5ps2", "tag1"
    const char *build_id;     // 16 hexadecimal digits, the same text as game\build_id.txt
} Ps2gGameInfo;

typedef void (*Ps2gFunction)(void);

typedef struct Ps2gHost {
    uint32_t abi;             // PS2G_ABI of the host
    uint32_t size;            // sizeof(Ps2gHost)
    uint32_t cpu_size;
    uint32_t vu_size;
    uint32_t unit_size;
    uint32_t function_count;
    uint8_t *ram;             // 32 MiB main memory (+ the guard the engine keeps behind it)
    uint8_t *spr;             // 16 KiB scratchpad
    bool *watch_on;           // the host's write-watch switch and range (ps2/memory.hpp)
    uint32_t *watch_base;
    uint32_t *watch_end;
    const Ps2gFunction *functions;
} Ps2gHost;

// The two exports of game.dll.
typedef const Ps2gGameInfo *(*Ps2gGameInfoFn)(void);
typedef int (*Ps2gGameRegisterFn)(const Ps2gHost *host);  // PS2G_OK or PS2G_ERR_*; registers the units and VU programs

#ifdef __cplusplus
}
#endif
