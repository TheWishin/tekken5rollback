// SPDX-License-Identifier: GPL-3.0-or-later
// The renderer's shaders are compiled once on every PC: half a minute on a fast one, for the big drawing programs of
// Vulkan alone. They are kept in <root>/game/graphics (and by the driver). The launcher has that done ahead of the
// first game with `ps2play --root <root> --game <id> --prepare`, the last step of BUILD GAME. A game that finds
// nothing prepared does it itself, on a thread of its own, while it already answers its opponent.
#pragma once

#include <filesystem>
#include <string>

namespace ps2g {

struct Settings;
class Video;

namespace graphics {

constexpr int kNoGraphics = 13, kTooLong = 15, kGameRuns = 16;  // exit codes of --prepare, 0: everything is ready

// Before Video::start: where the compiled shaders are kept.
void use_folder(const std::filesystem::path &root);
// Video::start_renderer; when a preparation runs right now, after its big part. False: no usable graphics.
bool open(Video &video, const Settings &settings);
// All of --prepare: a window that is never shown, everything a fight draws with compiled and kept. The exit code.
int prepare(Video &video, Settings settings, const std::string &game);

}
}
