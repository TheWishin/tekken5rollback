// SPDX-License-Identifier: GPL-3.0-or-later
// The 16:9 filter on made-up drawing packets. cl /std:c++20 /EHsc /I engine/runtime/src tests/player/wide_test.cpp engine/runtime/src/gs/wide.cpp
#include "gs/wide.hpp"

#include <cstdio>
#include <cstring>
#include <vector>

using namespace ps2::gs;
using Packet = std::vector<std::uint64_t>;

namespace {
int errors = 0;
void check(bool pass, const char *message) {
    if (!pass) std::fprintf(stderr, "FAIL: %s\n", message), ++errors;
}

constexpr int kX = 1728, kY = 1824;
constexpr std::uint64_t kTextured = 1 << 4;

void put(Packet &p, std::uint32_t reg, std::uint64_t v) { p.push_back(v), p.push_back(reg); }
Packet begin() { return {0, 0xE}; }
Packet setup() {
    Packet p = begin();
    put(p, 0x1A, 1), put(p, 0x4C, 10ull << 16), put(p, 0x4E, 0x118), put(p, 0x40, 639ull << 16 | 447ull << 48);
    put(p, 0x18, std::uint64_t(kX * 16) | std::uint64_t(kY * 16) << 32);
    return p;
}
std::uint64_t at(int x, int y, std::uint64_t z = 5) {
    return std::uint64_t((x + kX) * 16) | std::uint64_t((y + kY) * 16) << 16 | z << 32;
}
Packet send(Packet p) {
    p[0] = (p.size() / 2 - 1) | 0x8000u | 1ull << 60;
    Packet out(p.size());
    std::memcpy(out.data(), wide::filter(2, reinterpret_cast<const std::uint8_t *>(p.data()), std::uint32_t(p.size() / 2)), p.size() * 8);
    return out;
}
// The X of the n-th register from the end, in pixels.
double x_of(const Packet &p, int n) { return double(p[p.size() - 2 * n] & 0xFFFF) / 16 - kX; }
std::uint32_t blank() {
    const std::uint8_t *packet = nullptr;
    return wide::vblank(packet);
}
Packet sprite(int x0, int y0, int x1, int y1, std::uint64_t attributes = 0) {
    Packet p = begin();
    put(p, 0, 6 | attributes), put(p, 5, at(x0, y0)), put(p, 5, at(x1, y1));
    return send(p);
}
void stage(std::uint64_t attributes = kTextured) {
    Packet p = begin();
    for (int i = 0; i < 40; ++i)
        for (int x : {-60, 620}) put(p, 0, 3 | attributes), put(p, 5, at(x, 100, 1)), put(p, 5, at(x + 80, 100, 2)), put(p, 5, at(x, 200, 3));
    send(p);
}
}

int main() {
    Packet p = setup();
    check(send(p)[2] == p[2] && !blank(), "a host that never asks");

    wide::want(false);
    send(setup()), blank();
    p = begin(), put(p, 0, 6), put(p, 5, at(100, 100)), put(p, 5, at(200, 200));
    const Packet same = send(p);
    check(std::memcmp(same.data() + 2, p.data() + 2, (p.size() - 2) * 8) == 0 && !blank(), "4:3 changes nothing");

    wide::want(true);
    check(!wide::on() && !blank() && wide::on(), "the change waits for the vertical blank");
    send(setup());
    p = sprite(0, 10, 100, 60, kTextured);
    check(x_of(p, 2) == 80 && x_of(p, 1) == 155, "a sprite keeps its shape around the centre");
    p = sprite(0, 0, 640, 448);
    check(x_of(p, 2) == 0 && x_of(p, 1) == 640, "a fill covers the sides");
    p = sprite(64, 0, 128, 448);
    check(x_of(p, 2) == 64 && x_of(p, 1) == 128, "a column of a fill stays");
    p = begin(), put(p, 0, 4);
    for (int i = 0; i < 4; ++i) put(p, 5, at(i & 1 ? 640 : 0, i & 2 ? 448 : 0));
    p = send(p);
    check(x_of(p, 4) == 0 && x_of(p, 3) == 640 && x_of(p, 1) == 640, "a fill of two triangles covers the sides");
    check(blank() > 0, "no stage: black sides");

    stage(0);
    check(blank() > 0, "3D without textures (the loading game) does not open them");
    stage();
    check(!blank(), "a stage opens the sides");
    for (int i = 0; i < 11; ++i) sprite(0, 10, 100, 60), check(!blank(), "one frame without it does not close them");
    p = begin();
    for (int i = 0; i < 40; ++i) put(p, 0, 3 | kTextured), put(p, 5, at(100, 100, 1)), put(p, 5, at(180, 100, 2)), put(p, 5, at(100, 200, 3));
    for (int i = 0; i < 40; ++i) send(p), check(!blank(), "nor does a fighter before an empty sky");
    for (int i = 0; i < 11; ++i) sprite(0, 10, 100, 60), check(!blank(), "nor a few frames without anything");
    sprite(0, 10, 100, 60);
    check(blank() > 0, "many do");

    p = begin(), put(p, 0x40, 100ull | 199ull << 16 | 447ull << 48);
    p = send(p);
    check((p[2] & 0x7FF) == 155 && (p[2] >> 16 & 0x7FF) == 229, "a window inside the picture is squeezed with it");
    p = begin(), put(p, 0x4C, 4ull << 16), put(p, 0x40, 255ull << 16 | 255ull << 48), put(p, 0, 6), put(p, 5, at(0, 0)), put(p, 5, at(50, 50));
    p = send(p);
    check(x_of(p, 1) == 50, "a small target (shadows) is left alone");

    // A glow: the picture small, blurred and back over the picture.
    const auto texture = [](std::uint64_t base, std::uint64_t width, std::uint64_t size) { return base | width << 14 | size << 26 | size << 30; };
    p = begin(), put(p, 6, texture(0, 10, 10)), put(p, 0x4C, 300 | 5ull << 16), put(p, 0, 6 | kTextured), put(p, 5, at(0, 0)), put(p, 5, at(320, 224));
    send(p);
    p = begin(), put(p, 0x4C, 10ull << 16), put(p, 0x40, 639ull << 16 | 447ull << 48), put(p, 6, texture(9600, 5, 9)), put(p, 0, 6 | kTextured), put(p, 5, at(32, 0)), put(p, 5, at(64, 32));
    p = send(p);
    check(x_of(p, 2) == 32 && x_of(p, 1) == 64, "a small copy of the picture goes back to where it was");
    p = begin(), put(p, 6, texture(9700, 5, 9)), put(p, 0, 6 | kTextured), put(p, 5, at(32, 0)), put(p, 5, at(64, 32));
    p = send(p);
    check(x_of(p, 2) == 104 && x_of(p, 1) == 128, "another texture does not");

    // A picture drawn once and copied to the display ever after.
    for (int i = 0; i < 20; ++i) blank();
    p = begin(), put(p, 6, texture(0, 10, 10)), put(p, 0x4C, 140 | 10ull << 16), put(p, 0, 6 | kTextured), put(p, 5, at(0, 0)), put(p, 5, at(320, 224));
    p = send(p);
    check(x_of(p, 2) == 0 && x_of(p, 1) == 320, "a copy of an old picture is not squeezed again");

    // A long strip, before and after both sides are known to be drawn: every vertex the same.
    for (int round = 0; round < 2; ++round) {
        send(setup());
        if (round) stage();
        std::vector<std::uint64_t> strip{20 | 0x8000u | 2ull << 60 | 1ull << 46 | (4ull | kTextured) << 47, 0x51};
        for (int i = 0; i < 20; ++i)
            strip.insert(strip.end(), {7, 7, std::uint64_t((kX + 20 * i) * 16) | std::uint64_t((kY + i % 2 * 50) * 16) << 32, std::uint64_t(i)});
        const auto *out = wide::filter(1, reinterpret_cast<const std::uint8_t *>(strip.data()), 41);
        bool right = true;
        for (int i = 0; i < 20; ++i) {
            std::uint32_t v[4];
            std::memcpy(v, out + 16 + 32 * i, 16);
            right = right && v[0] == 7;
            std::memcpy(v, out + 32 + 32 * i, 16);
            right = right && v[0] == std::uint32_t((kX + 80 + 15 * i) * 16) && v[1] == std::uint32_t((kY + i % 2 * 50) * 16);
        }
        check(right, "a long strip is squeezed vertex by vertex");
    }

    // The same packet in two pieces, the second one in the middle of a loop.
    send(setup());
    std::uint64_t q[8] = {2 | 0x8000u | 2ull << 60 | 1ull << 46 | 6ull << 47, 0x55, 0, 0, 0, 0, 0, 0};
    q[2] = std::uint64_t(kX * 16) | std::uint64_t(kY * 16) << 32, q[4] = std::uint64_t((kX + 100) * 16) | std::uint64_t((kY + 50) * 16) << 32;
    std::uint16_t x = 0;
    wide::filter(1, reinterpret_cast<std::uint8_t *>(q), 2);
    std::memcpy(&x, wide::filter(1, reinterpret_cast<std::uint8_t *>(q + 4), 1), 2);
    check(x == (kX + 155) * 16, "a loop over two transfers");

    wide::want(false);
    blank();
    check(!wide::on(), "back to 4:3");
    std::printf(errors ? "wide: %d errors\n" : "wide: PASS\n", errors);
    return errors != 0;
}
