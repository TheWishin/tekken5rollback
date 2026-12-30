// SPDX-License-Identifier: GPL-3.0-or-later
// The part of game.dll that is not translated code: its two exports, the slots through which the translated code
// reaches the host's memories, and one small jump per runtime function (host_api.inc). Compiled on the player's PC
// with the bundled clang, like the translated code, from the same headers (ps2g_abi.h, engine/runtime/include/ps2 in
// their PS2_GAME_DLL view) and without any C or C++ library: game.dll imports nothing.
//
// The builder defines PS2G_GAME, PS2G_BUILD_ID and the PS2G_HAS_VU* flags for this file only.
#include "ps2/generated.hpp"
#include "ps2/vu_ops.hpp"
#ifdef PS2G_HAS_VU0
#include "ps2/vu0_ops.hpp"
#define PS2G_VU0_API
#endif

#include "ps2g_abi.h"

#ifndef PS2_GAME_DLL
#error "game_dll.cpp belongs to game.dll: compile it with -DPS2_GAME_DLL"
#endif

void register_generated_code();
void register_generated_vu();
#ifdef PS2G_HAS_VU0
void register_generated_vu0();
#endif

namespace {

constexpr std::uint32_t kHostFunctions = 0
#define X(index, ret, name, params, args) +1
#include "host_api.inc"
#undef X
    ;

Ps2gFunction g_functions[kHostFunctions];

}

// One jump per runtime function.
#define X(index, ret, name, params, args) \
    ret name params { return reinterpret_cast<ret (*) params>(g_functions[index]) args; }
#define X_NORETURN(index, ret, name, params, args) \
    ret name params { reinterpret_cast<ret (*) params>(g_functions[index]) args; __builtin_unreachable(); }
#include "host_api.inc"
#undef X_NORETURN
#undef X

// The slots the translated code loads the host's data through (memory.hpp declares the five as imported data, which
// makes the compiler read their addresses from __imp_<name>; here these are ours to fill).
extern "C" {
void *ps2g_slot_ram __asm__("__imp_?g_ram@ps2@@3PAEA") = nullptr;
void *ps2g_slot_spr __asm__("__imp_?g_spr@ps2@@3PAEA") = nullptr;
void *ps2g_slot_watch_on __asm__("__imp_?g_watch_on@ps2@@3_NA") = nullptr;
void *ps2g_slot_watch_base __asm__("__imp_?g_watch_base@ps2@@3IA") = nullptr;
void *ps2g_slot_watch_end __asm__("__imp_?g_watch_end@ps2@@3IA") = nullptr;

// What a C runtime would bring. Floating point is in use; nothing runs at exit (the process ends with the game).
int _fltused = 0x9875;
int atexit(void (*)(void)) { return 0; }

// Stack probe for frames over a page, the contract of the C runtime's __chkstk: probe from the caller's RSP down,
// keep every register but R10 and R11, leave RSP alone.
__attribute__((naked)) void __chkstk(void) {
    __asm__ volatile("subq   $16, %rsp\n\t"
                     "movq   %r10, (%rsp)\n\t"
                     "movq   %r11, 8(%rsp)\n\t"
                     "xorq   %r11, %r11\n\t"
                     "leaq   24(%rsp), %r10\n\t"
                     "subq   %rax, %r10\n\t"
                     "cmovbq %r11, %r10\n\t"
                     "movq   %gs:0x10, %r11\n\t"
                     "cmpq   %r11, %r10\n\t"
                     "jae    2f\n\t"
                     "andw   $0xF000, %r10w\n\t"
                     "1:\n\t"
                     "leaq   -0x1000(%r11), %r11\n\t"
                     "movb   $0, (%r11)\n\t"
                     "cmpq   %r11, %r10\n\t"
                     "jne    1b\n\t"
                     "2:\n\t"
                     "movq   (%rsp), %r10\n\t"
                     "movq   8(%rsp), %r11\n\t"
                     "addq   $16, %rsp\n\t"
                     "ret");
}

#ifndef PS2G_GAME
#define PS2G_GAME "unknown"
#endif
#ifndef PS2G_BUILD_ID
#define PS2G_BUILD_ID "0000000000000000"
#endif
#ifndef PS2G_ISA
#define PS2G_ISA 0
#endif

__declspec(dllexport) const Ps2gGameInfo *ps2g_game_info(void) {
    static const Ps2gGameInfo info = {
        PS2G_ABI,
        sizeof(Ps2gGameInfo),
        sizeof(ps2::Cpu),
        sizeof(ps2::Vu0Regs),
        sizeof(ps2::UnitInfo),
#if defined(PS2_RAM_FIXED)
        PS2G_RAM_FIXED,
        static_cast<std::uint64_t>(ps2::kRamHostAddress),
#else
        PS2G_RAM_SLOT,
        0,
#endif
        PS2G_ISA,
        kHostFunctions,
#ifdef PS2G_HAS_VU1
        1,
#else
        0,
#endif
#ifdef PS2G_HAS_VU0
        1,
#else
        0,
#endif
        PS2G_GAME,
        PS2G_BUILD_ID,
    };
    return &info;
}

__declspec(dllexport) int ps2g_game_register(const Ps2gHost *host) {
    if (!host || host->abi != PS2G_ABI || host->size != sizeof(Ps2gHost)) return PS2G_ERR_ABI;
    if (host->cpu_size != sizeof(ps2::Cpu) || host->vu_size != sizeof(ps2::Vu0Regs) || host->unit_size != sizeof(ps2::UnitInfo)) return PS2G_ERR_LAYOUT;
    if (host->function_count < kHostFunctions || !host->functions) return PS2G_ERR_FUNCTIONS;
#if defined(PS2_RAM_FIXED)
    if (reinterpret_cast<std::uintptr_t>(host->ram) != ps2::kRamHostAddress) return PS2G_ERR_RAM;
#else
    if (!host->ram) return PS2G_ERR_RAM;
    ps2g_slot_ram = host->ram;
#endif
    ps2g_slot_spr = host->spr;
    ps2g_slot_watch_on = host->watch_on;
    ps2g_slot_watch_base = host->watch_base;
    ps2g_slot_watch_end = host->watch_end;
    for (std::uint32_t i = 0; i < kHostFunctions; ++i) {
        if (!host->functions[i]) return PS2G_ERR_FUNCTIONS;
        g_functions[i] = host->functions[i];
    }
    register_generated_code();
#ifdef PS2G_HAS_VU1
    register_generated_vu();
#endif
#ifdef PS2G_HAS_VU0
    register_generated_vu0();
#endif
    return PS2G_OK;
}
}
