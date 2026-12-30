// SPDX-License-Identifier: GPL-3.0-or-later
// Check the GIF state stream without a game, worker threads or a renderer.
#include "gs/gif.hpp"
#include "gs/gs.hpp"
#include "gs/queue.hpp"
#include "ps2/state.hpp"

#include <cstdint>
#include <cstdio>
#include <vector>

namespace {
using namespace ps2;
constexpr std::uint64_t packet[] = {
    (1ull << 60) | 0x8001, 0xe, // one packed A+D, end of packet
    0xffffffff00001234ull, 0x60, // SIGNAL with all ID bits enabled
};
const auto *bytes = reinterpret_cast<const std::uint8_t *>(packet);
using Buffer = std::vector<std::uint8_t>;

Buffer save() {
    state::Writer writer;
    writer.set_version(11);
    gif::state(writer);
    return std::move(writer.out);
}

void restore(const Buffer &snapshot) {
    state::Reader reader(snapshot.data(), snapshot.size());
    reader.set_version(11);
    gif::state(reader);
}

bool signalled() { return (gs::read_privileged(0x12001000) & 1) != 0; }
}

int main() {
    gs::reset();
    gif::reset();
    gif::set_path3_masked(true);
    gif::transfer(3, bytes, 2);
    const auto held = save();
    if (signalled()) return std::fprintf(stderr, "SIGNAL passed the PATH3 mask\n"), 1;
    gif::set_path3_masked(false);
    if (!signalled()) return std::fprintf(stderr, "PATH3 did not deliver SIGNAL\n"), 1;
    gs::write_privileged(0x12001000, 1);
    restore(held);
    if (signalled() || !(gif::read(0x10003020) & 2)) return std::fprintf(stderr, "bad masked restore\n"), 1;
    gif::set_path3_masked(false);
    const bool replayed = signalled();
    if (!replayed) std::fprintf(stderr, "PATH3 lost held SIGNAL on restore\n");

    // Execute the VU producer synchronously. The first qword leaves its PATH1
    // scanner waiting for A+D. drop_held resets that scanner but leaves the
    // render parser untouched. PATH3 is empty and unmasked for both saves.
    gif::reset();
    gs::queue::role() = gs::queue::Role::Vu;
    gif::transfer(1, bytes, 1);
    gs::queue::role() = gs::queue::Role::Emulation;
    const auto partial = save();
    gif::drop_held();
    const bool distinct = save() != partial;
    restore(partial);
    const bool restored = save() == partial;
    if (!distinct || !restored) std::fprintf(stderr, "PATH1 scanner did not round-trip\n");
    return !(replayed && distinct && restored);
}
