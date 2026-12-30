// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../host/audit.hpp"
#include <string>

namespace ps2g {

// Test hooks. Install after boot, sample before reading live devices and stop
// after the last emulation thread has joined.
class Audit {
public:
    bool start(const std::string &press_file, const std::string &directory, const std::string &image, bool vu_thread);
    void frame();
    void stop();

private:
    t5::Audit audit_;
    bool active_ = false;
};

}
