// SPDX-License-Identifier: GPL-3.0-or-later
// Exercise the SIO2 FIFOs. All writes go to a memory-only callback.
#include "iop/sio2.hpp"
#include "ps2/state.hpp"
#include "ps2/system.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string_view>
#include <vector>

namespace {
namespace sio = ps2::iop::sio2;
using Bytes = std::vector<std::uint8_t>;

void check(bool ok, const char *message) {
    if (!ok) {
        std::fprintf(stderr, "card test failed: %s\n", message);
        std::exit(1);
    }
}

Bytes command(const Bytes &input, unsigned count, unsigned port = 2) {
    sio::write(0x1F808268, 0x0C);
    sio::write(0x1F808200, port | (static_cast<unsigned>(input.size()) << 8) | (count << 18));
    for (auto byte : input) sio::write(0x1F808260, byte);
    Bytes reply(count);
    for (auto &byte : reply) byte = static_cast<std::uint8_t>(sio::read(0x1F808264));
    return reply;
}

void seek(std::uint8_t op, std::uint8_t page) {
    check(command({0x81, op, page, 0, 0, 0, page}, 9) ==
              Bytes{0xFF, 0xFF, 0, 0, 0, 0, 0, 0x2B, 0x55}, "seek acknowledgement");
}

void put(std::uint8_t page, std::uint8_t value) {
    seek(0x22, page);
    check(command({0x81, 0x42, 1, value, value}, 7) ==
              Bytes{0xFF, 0xFF, 0, 0, 0, 0x2B, 0x55}, "write acknowledgement");
}

void restore(const ps2::state::Writer &snapshot) {
    ps2::state::Reader reader(snapshot.out.data(), snapshot.out.size());
    sio::state(reader);
}
} // namespace

int main(int argc, char **argv) {
    sio::reset();
    check(command({0x81, 0x26}, 13) == Bytes(13, 0xFF) &&
              (sio::read(0x1F80826C) & 0x1C000u) == 0x1C000u, "no card");
    unsigned calls = 0;
    ps2::g_options.store_memcard = [&](const std::uint8_t *data, std::size_t size) {
        check(size == 528 * 0x4000 && data[15 * 528] == 0xA5 &&
                  data[16 * 528] == 0xFF && data[31 * 528] == 0xFF &&
                  data[32 * 528] == 0xC3, "raw page stride and erase block boundaries");
        return ++calls != 1;
    };
    ps2::g_options.memcard_path = "synthetic-card-must-be-absent.ps2";
    check(!std::filesystem::exists(ps2::g_options.memcard_path), "fixture path in use");
    sio::reset();
    check(command({0x81, 0x26}, 13) ==
              Bytes{0xFF, 0xFF, 0x2B, 0, 2, 16, 0, 0, 0x40, 0, 0, 0x52, 0x55}, "geometry and XOR");
    check(command({0x81, 0x26}, 13, 3) == Bytes(13, 0xFF), "second slot empty");
    put(15, 0xA5);
    put(16, 0x12);
    put(31, 0x34);
    put(32, 0xC3);
    seek(0x21, 16);
    command({0x81, 0x82}, 4);
    check(sio::card_dirty(), "dirty on mutation");
    for (unsigned tick = 1; tick <= 100; ++tick) {
        sio::flush_cards();
        check(calls == tick / 50 && sio::card_dirty() == (tick < 100), "50-frame retry after failure");
    }
    seek(0x23, 15);
    ps2::state::Writer snapshot;
    sio::state(snapshot);
    const Bytes expected{0xFF, 0xFF, 0, 0x2B, 0xA5, 0xFF, 0x5A, 0x55};
    check(command({0x81, 0x43, 2}, 8) == expected, "read payload and XOR");
    command({0x81, 0x27, 0x66}, 5);
    check(command({0x81, 0x28}, 5)[3] == 0x66, "custom terminator");
    restore(snapshot);
    check(command({0x81, 0x43, 2}, 8) == expected, "restored cursor and terminator");

    // Optional rollback probe. Offline snapshots can intentionally keep newer card contents.
    if (argc == 2 && std::string_view(argv[1]) == "--snapshot") {
        put(15, 0xCE);
        restore(snapshot);
        check(command({0x81, 0x43, 2}, 8) == expected, "speculative write survived rollback");
        check(!sio::card_dirty(), "speculative dirty bit survived rollback");
    }
    return 0;
}
