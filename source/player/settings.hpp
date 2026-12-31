// SPDX-License-Identifier: GPL-3.0-or-later
// What the launcher decides for a start of the game. Everything comes from environment variables with the prefix PS2G_
// (notes/INTERFACES.md): the program has no settings file and no menu of its own.
#pragma once

#include <string>

namespace ps2g {

struct Settings {
    std::string resolution = "native";  // PS2G_INTERNAL_RES lowest|lower|native|1080p|1440p|4k|auto
    bool fullscreen = false;            // PS2G_FULLSCREEN
    std::string aspect = "4:3";         // PS2G_ASPECT 4:3|16:9|stretched (F9 changes it in the game)
    bool vsync = true;                  // PS2G_VSYNC
    std::string filter = "smooth";      // PS2G_FILTER sharp|smooth
    bool fxaa = true;                   // PS2G_AA fxaa|off: edges smoothed on the finished picture
    std::string renderer = "auto";      // PS2G_RENDERER auto|vulkan|d3d12|d3d11|software
    int volume = 100;                   // PS2G_VOLUME 0..100
    bool mute = false;                  // PS2G_AUDIO_MUTE
    bool background = false;            // PS2G_WINDOW_BACKGROUND: the window never takes the focus (tests)
    std::string controls;               // PS2G_CONTROLS; empty: <root>\save\controls.ini
    bool fps = false;                   // PS2G_FPS
    bool unlock_all = false;            // PS2G_UNLOCK_ALL: every fighter selectable offline (player/unlock.hpp)
    std::string iso;                    // PS2G_ISO: the player's disc image
    std::string fight;                  // PS2G_FIGHT
    std::string ctl_dir;                // PS2G_CTL_DIR
    std::string language;               // PS2G_LANG en|de|es|fr|pt-BR|ja|ko; empty: the one Windows is shown in
    bool session = false;               // PS2G_NET is set: closing the window ends a match (exit code 7)
    bool dialogs = true;                // PS2G_NO_DIALOGS=1, or background: problems go to the log only
    int audio_ms = 40;                  // PS2G_AUDIO_MS 20..200: sound waiting to be played, target
    int width = 0, height = 0;          // PS2G_WINDOW_SIZE=<w>x<h>; 0: three times the PS2's picture
    int x = 0, y = 0;                   // PS2G_WINDOW_POS=<x>,<y> (tests: off the screen)
    bool placed = false;
    bool hidden = false;                // --prepare: the window is never shown
};

// Reads the environment. A value that is not understood keeps its default and adds a line to `notes` (for the log).
Settings read_settings(std::string &notes);

// The internal resolution as the renderer's scale (whole steps, 1 = the PS2's own) for a screen `screen_height` high.
// `integrated`: the graphics card shares the processor's memory; "auto" then stops at the 1080p step.
int scale_of(const std::string &resolution, int screen_height, bool integrated);
// The renderer's COREGS_HW_SCALE for that setting: "1".."8", or "0.5" and "0.75" (only the 3D part is smaller).
std::string scale_text(const std::string &resolution, int screen_height, bool integrated);

}
