// Modified by the Rollback project on 2026-12-30. Based on Tekken 5 Native Recomp v0.2.0 (Apache-2.0).
// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 Tekken 5 Native Recomp contributors
// The USA disc starts at 60 Hz. No screen object changes are needed at VBlank.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace t5 {

class VideoMode {
public:
    bool choose(const std::string &name);        // ntsc or 525p
    std::vector<std::string> arguments() const;  // for ps2::boot(), after the program's name
    void step(std::uint64_t) {}
    bool pending() const { return false; }

private:
    bool progressive_ = false;
};

}
