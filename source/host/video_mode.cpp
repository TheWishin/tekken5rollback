// Modified by the Rollback project on 2026-12-30. Based on Tekken 5 Native Recomp v0.2.0 (Apache-2.0).
// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 Tekken 5 Native Recomp contributors
#include "video_mode.hpp"

namespace t5 {

bool VideoMode::choose(const std::string &name) {
    // Accept legacy settings. SLUS_210.59 starts in NTSC (screen at [0x3E38AC], mode +0x5C = 6).
    if (name != "ntsc" && name != "pal50" && name != "pal60" && name != "525p") return false;
    progressive_ = name == "525p";
    return true;
}

std::vector<std::string> VideoMode::arguments() const {
    return progressive_ ? std::vector<std::string>{"vga"} : std::vector<std::string>{};
}

}
