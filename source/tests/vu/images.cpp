// SPDX-License-Identifier: GPL-3.0-or-later
#include "cases.hpp"
#include <filesystem>
#include <format>
#include <fstream>
#include <set>
#include <stdexcept>
namespace fs = std::filesystem;
void check(const std::string &, std::uint64_t, std::uint64_t) { throw std::logic_error("unexpected check during generation"); }
int main(int argc, char **argv) {
    if (argc != 2) return 2;
    const auto cases = vt::corpus();
    for (int unit : {0,1}) {
#ifndef HAVE_VU0
        if (!unit) continue;
#endif
        fs::path dir = fs::path(argv[1]) / (unit ? "in1" : "in0");
        fs::create_directories(dir);
        std::set<std::uint64_t> seen;
        for (const auto &c : cases) {
            if (!(c.units & (1 << unit))) continue;
            std::uint8_t code[16384];
            const auto key = vt::encode(c, unit, code);
            if (!seen.insert(key).second) {
                if (c.name.starts_with("random/")) throw std::logic_error("duplicate " + c.name);
                continue;
            }
            const auto stem = std::format("{:016X}", key);
            if (!std::ofstream(dir / (stem + (unit ? "_0000.bin" : ".bin")), std::ios::binary)
                     .write(reinterpret_cast<const char *>(code), unit ? 16384 : 4096)) return 1;
            if (!unit && !(std::ofstream(dir / (stem + ".txt")) << "0000\n")) return 1;
        }
    }
}
