// SPDX-License-Identifier: GPL-3.0-or-later
// A disc image that cannot be read for a moment, and one that is gone.
//   clang++ -std=c++20 -Iengine/runtime/include tests/disc_test.cpp engine/runtime/src/disc.cpp
#include "ps2/disc.hpp"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace ps2 {
std::string g_why;
void halt(const std::string &reason) { g_why = reason; }
}

int main() {
    using namespace ps2;
    int errors = 0, fails = 0;
    const auto check = [&](bool pass, const char *what) {
        if (!pass) ++errors, std::fprintf(stderr, "FAIL: %s\n", what);
    };
    constexpr std::size_t size = 64 * disc::kSector;
    disc::open("test", size, [&](std::uint64_t offset, void *out, std::size_t count) -> std::size_t {
        if (fails > 0) return --fails, 0;
        if (offset >= size) return 0;
        const std::size_t n = offset + count > size ? static_cast<std::size_t>(size - offset) : count;
        std::memset(out, 0x5A, n);
        return n;
    });
    g_why.clear();
    std::vector<std::uint8_t> data(2 * disc::kSector);
    fails = 3;
    check(disc::read(8, 2, data.data()) && data[0] == 0x5A && data.back() == 0x5A, "a fault of a moment is read again");
    check(g_why.empty(), "and the game goes on");
    check(disc::read(63, 2, data.data()) && data[disc::kSector - 1] == 0x5A && !data.back() && g_why.empty(), "beyond the end of the image: zeros, as before");
    fails = 1000;
    disc::read(8, 2, data.data());
    check(!g_why.empty(), "an image that is gone ends the game");
    std::printf("%s\n", errors ? "FAILED" : "OK");
    return errors != 0;
}
