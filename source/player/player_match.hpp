// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "pads/pads.hpp"
#include "settings.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace ps2g {

// The emulation thread owns a Match. Window events must continue to run during
// the handshake, an input stall and the wait for a rematch.
class Match {
public:
    Match();
    ~Match();
    bool start(const Settings &settings, const std::string &game, std::function<bool()> closing, bool can_go_back = true);
    // While the graphics are still being prepared, before the first frame. False: the match is over already.
    bool preparing(bool still);
    bool direct() const;
    // On entry the local devices, on return the inputs to give to each PS2 port.
    // False requests a stop at this VBlank. Read exit_code() for the reason.
    bool frame(std::uint32_t frame, pads::State ports[2]);
    bool fast() const;
    bool paced() const;  // the session itself waits for each frame's time (a rollback fight)
    int exit_code() const;
    void stop();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}
