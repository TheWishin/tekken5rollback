// SPDX-License-Identifier: GPL-3.0-or-later
// Host side of the game.dll boundary (ps2g_abi.h): loads the translated code the player's PC built and registers it.
#pragma once

#include <string>

namespace ps2g {

struct Game {
    std::string path, game, build_id;
    unsigned isa = 0;  // 0 SSE2, 1 SSE4.1, 2 AVX2
    bool has_vu1 = false;
};

// Empty path: the environment's PS2G_GAME_DLL, then the installed game/game.dll for a bin/runtime host,
// otherwise game.dll beside the development host. On false nothing was registered. Windows only.
bool load_game(const std::string &path, Game &out, std::string &error);

}
