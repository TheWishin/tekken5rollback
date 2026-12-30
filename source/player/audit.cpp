// SPDX-License-Identifier: GPL-3.0-or-later
#include "audit.hpp"
#include "ps2/system.hpp"

#include <cstdio>
#include <fstream>
#include <utility>
#include <vector>

namespace ps2g {

bool Audit::start(const std::string &press_file, const std::string &directory, const std::string &image, bool vu_thread) {
    // The engine applies these presses before on_vblank, just as in t5run.
    if (!press_file.empty()) {
        std::ifstream input(press_file);
        std::vector<ps2::Press> presses;
        unsigned number = 0;
        for (std::string line; std::getline(input, line);) {
            ++number;
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty() || line.front() == '#') continue;
            ps2::Press press{};
            if (!ps2::parse_press(line, press)) {
                std::fprintf(stderr, "[test] invalid press at line %u\n", number);
                return false;
            }
            presses.push_back(press);
        }
        if (!input.eof() || input.bad()) {
            std::fputs("[test] could not read --press-file\n", stderr);
            return false;
        }
        ps2::g_options.presses = std::move(presses);
    }
    if (directory.empty() && image.empty()) return true;
    t5::AuditOptions options;
    options.out = directory;
    options.image = image;
    options.vu_thread = vu_thread;
    if (directory.empty() || image.empty() || !audit_.open(options)) {
        std::fputs("[test] --audit needs a writable output folder and --image needs the translated ELF image\n", stderr);
        return false;
    }
    active_ = true;
    return true;
}

void Audit::frame() {
    if (active_) audit_.vblank();
}

void Audit::stop() {
    if (!active_) return;
    ps2::set_diagnostics(nullptr, 0, 0);
    audit_.report();
    active_ = false;
}

}
