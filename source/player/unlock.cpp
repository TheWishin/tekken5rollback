// SPDX-License-Identifier: GPL-3.0-or-later
#include "unlock.hpp"

#include <cstring>

namespace ps2g::unlock {
namespace {

uint16_t r16(const uint8_t *ram, uint32_t a) { uint16_t v; std::memcpy(&v, ram + a, 2); return v; }
uint32_t r32(const uint8_t *ram, uint32_t a) { uint32_t v; std::memcpy(&v, ram + a, 4); return v; }
void w16(uint8_t *ram, uint32_t a, uint16_t v) { std::memcpy(ram + a, &v, 2); }
void w32(uint8_t *ram, uint32_t a, uint32_t v) { std::memcpy(ram + a, &v, 4); }

// Tekken 5, SLUS-21059 v1.00.
// 0x465B68: 80 fighter models of 36 bytes (u16 select id, u16 costume, ...); the word at +0x20 is the routine that
// answers "can this one be chosen?" (0x218BB8 calls it). 0x218AC0 answers 1, 0x218AB8 answers 0, 0x2D1828 asks the
// save's list of earned fighters and 0x2D18A8 the Devil Within flag (Devil Jin). 0x218AE8 builds the mask of
// selectable fighters and their costume counts from these answers at every start of a mode; every select screen and
// the opponent draw read that mask. The stage table at 0x466AC8 (12 bytes a stage, select answer at +4) uses
// 0x21D848 for 1 and 0x21D858 for the same Devil Within flag (stages 8, 15, 16).
// The two save-dependent answers are replaced by "1" in these tables. The tables are program data and never part
// of a save; the save's own counters and flags are left alone, so the game goes on earning fighters by itself.

// Jinpachi has no cell. On the select screens where people pick both fighters (VS and Practice) he shares Heihachi's:
// cross and square stay Heihachi, circle is the man and triangle the demon, the way the game itself keeps Eddy with
// Christie. A fighter's costumes are a list of models at 0x3ABF88 + 8 * select id (address, u16 count, u16 how many can
// be chosen). The longer list goes into the unused bytes between two parts of the program; everywhere else, and so for
// the opponents the game draws, the entry is the game's own.
void jinpachi(uint8_t *ram) {
    constexpr uint32_t entry = 0x3ABF88 + 8 * 13, own = 0x152B90, longer = 0x130DE0, answer = 0x465B68 + 0x20;
    constexpr uint32_t scene = 0x3A885C, mode = 0x3A83C0, yes = 0x218AC0, no = 0x218AB8;
    const uint32_t list = r32(ram, entry);
    if ((list != own && list != longer) || r32(ram, own) != 34 || r32(ram, own + 4) != 35) return;
    const uint32_t m = r32(ram, mode);
    const uint32_t at = r32(ram, scene);
    const bool open = (at == 7 && m == 3) || (at == 6 && m == 7);
    if (open == (list == longer)) return;
    constexpr uint32_t models[4] = {34, 35, 75, 77};
    for (int i = 0; i < 4; ++i) w32(ram, longer + 4 * i, open ? models[i] : 0);
    w32(ram, entry, open ? longer : own);
    w16(ram, entry + 4, open ? 4 : 2);
    w16(ram, entry + 6, open ? 4 : 2);
    w32(ram, answer + 36 * 75, open ? yes : no);
    w32(ram, answer + 36 * 77, open ? yes : no);
}
bool tekken5(uint8_t *ram) {
    constexpr uint32_t models = 0x465B68, stages = 0x466AC8;
    constexpr uint32_t yes = 0x218AC0, no = 0x218AB8, earned = 0x2D1828, devil = 0x2D18A8;
    constexpr uint32_t stageYes = 0x21D848, stageNo = 0x21D850, stageDevil = 0x21D858;
    // The program is in memory when every answer is one of the four known routines.
    for (int i = 0; i < 80; ++i) {
        const auto p = r32(ram, models + 36 * i + 0x20);
        if (p != yes && p != no && p != earned && p != devil) return false;
    }
    jinpachi(ram);
    bool changed = false;
    for (int i = 0; i < 80; ++i) {
        const auto at = models + 36 * i + 0x20;
        const auto p = r32(ram, at);
        // "0" is also the answer of the extra costumes (a fighter's third, Eddy as Christie's third and fourth) and of the
        // four Jinpachi models, which no cell of the select screen shows; 79 belongs to no fighter.
        if (p == earned || p == devil || (p == no && i < 75)) w32(ram, at, yes), changed = true;
    }
    for (int stage = 0; stage < 20; ++stage) {
        const auto at = stages + 12 * stage + 4;
        const auto p = r32(ram, at);
        if (p != stageYes && p != stageNo && p != stageDevil) return changed;
    }
    for (int stage = 0; stage < 20; ++stage) {
        const auto at = stages + 12 * stage + 4;
        if (r32(ram, at) == stageDevil) w32(ram, at, stageYes), changed = true;
    }
    return changed;
}

// Tekken Tag Tournament, SLUS-20001 v2.00.
// A select screen copies its cell order (one fighter id a cell, 55 = random) into a grid of 12-byte cells: byte +5
// "cell in use", u16 +6 the fighter id or 54 for a fighter the save has not earned (0x3C9778 for the 36 cells at
// 0x440A68, order at 0x520460; 0x354BE0 for the 41 cells at 0x4562F0, order at 0x522AD0). The earned list itself
// (0x43B968) is put together from the save, so it is left alone: only a grid that has just been filled gets the ids
// of its locked cells back. The two side cells of the first grid (34, 35) are linked into the cursor's paths the way
// the game does it when its own flag for them is set.
bool tag_grid(uint8_t *ram, uint32_t grid, uint32_t order, int count) {
    bool locked = false;
    for (int c = 0; c < count; ++c) {
        const uint16_t id = ram[order + c], shown = r16(ram, grid + 12 * c + 6);
        if (ram[grid + 12 * c + 5] > 1) return false;
        if (shown == id) continue;
        if (shown != 54 || id > 33) return false;
        locked = true;
    }
    if (!locked) return false;
    for (int c = 0; c < count; ++c)
        if (r16(ram, grid + 12 * c + 6) == 54) w16(ram, grid + 12 * c + 6, ram[order + c]);
    return true;
}

bool tag(uint8_t *ram) {
    constexpr uint32_t grid = 0x440A68;
    bool changed = tag_grid(ram, grid, 0x520460, 36);
    changed |= tag_grid(ram, 0x4562F0, 0x522AD0, 41);
    // Filled, and the side cells closed: what 0x3C983C writes.
    bool filled = true;
    for (int c = 0; c < 36 && filled; ++c) filled = r16(ram, grid + 12 * c + 6) == ram[0x520460 + c];
    if (filled && ram[grid + 0xE6] == 0x24 && ram[grid + 0x13A] == 0x24 && ram[grid + 0x199] == 0x24 &&
        ram[grid + 0x1A5] == 0x24 && !ram[grid + 0x19D] && !ram[grid + 0x1A9]) {
        ram[grid + 0xE6] = 0x22;
        ram[grid + 0x1A5] = 0x1A;
        ram[grid + 0x13A] = 0x23;
        ram[grid + 0x199] = 0x13;
        ram[grid + 0x19D] = ram[grid + 0x1A9] = 1;
        changed = true;
    }
    return changed;
}

}

bool frame(const std::string &game, uint8_t *ram) {
    if (game == "t5ps2") return tekken5(ram);
    if (game == "tag1") return tag(ram);
    return false;
}

}
