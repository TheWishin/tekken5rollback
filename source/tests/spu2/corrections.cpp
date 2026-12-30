// SPDX-License-Identifier: GPL-3.0-or-later
// Frames that are run again after a correction leave the SPU2 exactly as the same frames run once: what the output remembers of
// the wrong past (sounds that play on, sounds that start late) must never reach the machine. The capture rings in SPU2 memory
// hold the mix of the last ticks, so a voice mixed twice shows there and nowhere else.
#include "iop/iop.hpp"
#include "iop/spu2.hpp"
#include "ps2/rollback.hpp"
#include "ps2/state.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>

namespace {
namespace spu = ps2::iop::spu2;
constexpr unsigned kBase = 0x1f900000;
constexpr unsigned kSamples = 0x35000, kSampleWords = 0x200;  // outside the capture rings, 64 blocks each
constexpr unsigned kSampleCount = 6, kVoices = 12;
constexpr unsigned kWritten = 0x2800;  // words: the capture rings and the input areas
constexpr unsigned kSlices = 5, kTicks = 5;
constexpr unsigned kFrames = 1500, kDepth = 9;

struct Key {
    std::uint8_t slice, core, voice, sample;
    std::uint16_t pitch;
    bool on;
    bool operator==(const Key &) const = default;
};
using Pad = std::vector<Key>;  // what the game does with the sound in one frame

struct Snapshot {
    std::vector<std::uint8_t> state;
    std::vector<std::uint16_t> memory;
    bool operator==(const Snapshot &) const = default;
};

void put(unsigned offset, unsigned value) { spu::write(kBase + offset, value, 2); }

void start_machine() {
    ps2::iop::reset();
    std::mt19937 random(7);
    std::uint16_t *ram = spu::ram();
    for (unsigned s = 0; s < kSampleCount; ++s)
        for (unsigned b = 0; b < kSampleWords / 8; ++b) {
            std::uint16_t *block = ram + kSamples + s * kSampleWords + b * 8;
            const bool last = b + 1 == kSampleWords / 8, loops = s & 1u;
            const unsigned flags = (!b && loops ? 4u : 0u) | (last ? (loops ? 3u : 1u) : 0u);
            block[0] = static_cast<std::uint16_t>(flags << 8 | (random() % 5) << 4 | (3 + random() % 6));
            for (int i = 1; i < 8; ++i) block[i] = static_cast<std::uint16_t>(random());
        }
    for (unsigned core = 0; core < 2; ++core) {
        const unsigned regs = core * 0x400, master = 0x760 + core * 0x28;
        for (const unsigned gate : {0x188u, 0x190u}) put(regs + gate, 0xffff), put(regs + gate + 2, 0xff);
        put(regs + 0x198, 0xccc);
        put(master, 0x3000), put(master + 2, 0x3000);
        put(master + 8, 0x7fff), put(master + 0xa, 0x7fff);
    }
}

void run(const Pad &pad) {
    for (unsigned slice = 0; slice < kSlices; ++slice) {
        for (const Key &k : pad) {
            if (k.slice != slice) continue;
            const unsigned regs = k.core * 0x400u, voice = regs + k.voice * 16u, from = kSamples + k.sample * kSampleWords;
            if (k.on) {
                put(regs + 0x1c0 + k.voice * 12, from >> 16), put(regs + 0x1c2 + k.voice * 12, from & 0xffff);
                put(voice, 0x0800), put(voice + 2, 0x0a00);
                put(voice + 4, k.pitch);
                put(voice + 6, 0x00ff), put(voice + 8, 0x1fc8);
            }
            put(regs + (k.on ? 0x1a0u : 0x1a4u) + 2 * (k.voice / 16), 1u << (k.voice % 16));
        }
        ps2::iop::run(std::uint64_t{kTicks} * 32 * 768 * ps2::iop::kClockDivider);
    }
}

Snapshot save() {
    Snapshot s;
    ps2::state::BufferWriter writer(s.state);
    writer.set_version(11);
    writer.set_rollback(true);
    ps2::iop::state(writer);
    s.memory.assign(spu::ram(), spu::ram() + kWritten);
    return s;
}

void load(const Snapshot &s) {
    std::copy(s.memory.begin(), s.memory.end(), spu::ram());
    ps2::state::Reader reader(s.state.data(), s.state.size());
    reader.set_version(11);
    reader.set_rollback(true);
    ps2::iop::state(reader);
}

Pad keys(std::mt19937 &random) {
    Pad pad;
    if (random() % 100 < 45)
        for (unsigned n = 1 + random() % 4; n--;)
            pad.push_back({static_cast<std::uint8_t>(random() % kSlices), static_cast<std::uint8_t>(random() % 2), static_cast<std::uint8_t>(random() % kVoices),
                           static_cast<std::uint8_t>(random() % kSampleCount), static_cast<std::uint16_t>(0x300 + random() % 0x1400), random() % 5 != 0});
    return pad;
}
}

int main(int argc, char **argv) {
    std::mt19937 random(argc > 1 ? static_cast<unsigned>(std::atoi(argv[1])) : 20001u);
    std::vector<Pad> truth(kFrames), guess(kFrames);
    for (unsigned f = 0; f < kFrames; ++f) {
        truth[f] = keys(random);
        // A wrong guess: nothing happens, something else happens, or it happens a frame off.
        switch (random() % 6) {
        case 0: guess[f].clear(); break;
        case 1: guess[f] = keys(random); break;
        case 2: guess[f] = f ? truth[f - 1] : Pad{}; break;
        default: guess[f] = truth[f]; break;
        }
    }

    std::vector<Snapshot> once;  // every frame run one time, with the right keys
    start_machine();
    ps2::rollback::set_silent(false);
    for (unsigned f = 0; f < kFrames; ++f) {
        once.push_back(save());
        run(truth[f]);
    }

    std::vector<Snapshot> kept(kFrames + 1);
    start_machine();
    load(once[0]);  // also what a reset leaves alone, as the time
    unsigned corrections = 0, again = 0, state = 0, memory = 0, first = 0;
    unsigned right = 0;  // the frames before this one have run with the true keys
    for (unsigned f = 0; f < kFrames; ++f) {
        kept[f] = save();
        const unsigned lag = 1 + random() % kDepth, known = f > lag ? f - lag : 0;  // the true keys up to here have arrived
        for (; right < known; kept[right++] = {}) {
            if (!(guess[right] == truth[right])) {
                guess[right] = truth[right];
                ++corrections;
                load(kept[right]);
                ps2::rollback::set_silent(true);
                for (unsigned k = right; k < f; ++k) {
                    run(guess[k]);
                    kept[k + 1] = save();
                    ++again;
                }
                ps2::rollback::set_silent(false);
            }
            const Snapshot &is = kept[right + 1], &want = once[right + 1];
            if (is == want) continue;
            if (!(state + memory)) first = right + 1;
            ++(is.state != want.state ? state : memory);
        }
        run(guess[f]);
    }
    std::printf("SPU2 corrections: %u corrections, %u frames run again, %u frames with another state, %u with another memory only (first %u)\n", corrections, again, state, memory, first);
    return corrections < 100 || state || memory;
}
