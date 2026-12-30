// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <string>

namespace net {

struct Command {
    std::string cmd, fight, match, session, result_path;
    std::uint64_t seq = 0;
};

// Single simulation-thread reader. The launcher atomically replaces cmd.json,
// incrementing seq for each command and waiting for that seq in status.json.
class Control {
public:
    bool open(const std::string &directory);
    bool enabled() const { return !dir_.empty(); }
    bool poll(Command &command);
    bool closing();  // Also checks while waiting, preserving a pending fight.
    void status(const std::string &phase, std::uint64_t frame, int wins1, int wins2, int ping,
                const std::string &error = {}, const std::string &match = {},
                // Once the two games have settled them: "rollback" or "delay", and the input delay in frames.
                const std::string &netcode = {}, int delay = 0);

    // "preparing" while this PC still compiles its shaders, empty later: a launcher then takes the wait for no fault.
    void graphics(const std::string &state) { graphics_ = state; }

private:
    std::string graphics_;
    void read_command();
    std::filesystem::path dir_;
    std::chrono::steady_clock::time_point next_read_{}, next_write_{};
    std::string last_status_, input_error_;
    Command pending_;
    std::uint64_t seq_ = 0;
    bool quit_ = false, claimed_ = false;
};

}
