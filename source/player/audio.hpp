// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>

union SDL_Event;

namespace ps2g {
struct Settings;

class Audio {
public:
    Audio();
    ~Audio();
    void start(const Settings &settings); // main thread, before running the EE
    void event(const SDL_Event &event);
    void pump(bool silent); // EE thread at VBlank. Discard fast-forward audio.
    void simulate_loss();   // exercises the device removal and recovery path
    void stop();            // main thread, after joining the EE

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}
