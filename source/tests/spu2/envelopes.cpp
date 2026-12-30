// SPDX-License-Identifier: GPL-3.0-or-later
// Guest-visible envelope and sweep levels at the runtime's 32-sample boundaries.
#include "iop/iop.hpp"
#include "iop/spu2.hpp"

#include <cstdint>
#include <cstdio>

namespace {
using namespace ps2::iop;
constexpr std::uint32_t core = 0x1f900000;
int failures = 0;

void expect(unsigned got, unsigned want, const char *message) {
    if (got == want) return;
    std::fprintf(stderr, "FAIL %s, got %u, expected %u\n", message, got, want);
    ++failures;
}

void batch() { run(32 * 768 * kClockDivider); }

void voice(unsigned index, std::uint16_t adsr1, std::uint16_t adsr2 = 0) {
    const auto reg = core + index * 16;
    write16(reg + 4, 0x1000);
    write16(reg + 6, adsr1);
    write16(reg + 8, adsr2);
    write16(core + 0x1c2 + index * 12, 0x6000);
}

unsigned env(unsigned index) { return read16(core + index * 16 + 0xa); }
}

int main() {
    reset();
    // Repeating ADPCM block of +16384. Voice 1's raw ring is half its ENVX.
    spu2::ram()[0x6000] = 0x0700;
    for (unsigned n = 1; n < 8; ++n) spu2::ram()[0x6000 + n] = 0x4444;
    voice(0, 0x100f); // attack +896 per sample
    voice(1, 0x000f); // fast attack, one decay step, increasing sustain
    voice(2, 0x900f); // same rate as 0 with exponential slowdown
    voice(3, 0x440f); // one +7 step every 64 samples
    voice(4, 0x000f, 0x20); // exponential release
    write16(core, 0x802c); // left sweep +7 per sample
    write16(core + 2, 0x2000);
    write16(core + 0x1a0, 31);
    run(kClockDivider); // IOP events run when the target passes their deadline.
    batch();
    expect(env(0), 32 * 896, "linear attack");
    expect(env(2), 29 * 896, "attack slows above 0x6000");
    expect(env(3), 0, "slow attack waiting");
    expect(read16(core + 0xc), 32 * 7, "left sweep");
    expect(read16(core + 0xe), 0x4000, "right fixed gain");
    const auto *raw = spu2::ram() + 0x400 + 32;
    expect(raw[0], 7168, "first attack step");
    expect(raw[2], 16383, "peak");
    // Decay halves the peak, with a possible one-unit rounding difference.
    expect(raw[3] == 8191 || raw[3] == 8192, true, "decay");
    expect(raw[5], 16383, "rising sustain reaches peak again");
    expect(env(1), 32767, "sustain clamps");

    write16(core + 0x18, 0x4b00); // falling sustain, -8 per sample
    write16(core + 0x1a4, 0x11);
    batch();
    expect(env(0), 0, "linear release reaches silence");
    expect(env(1), 32767 - 32 * 8, "falling sustain");
    expect(env(3), 7, "slow attack across batches");
    expect(env(4), 0, "exponential release reaches silence");

    write16(core + 0x1a0, 9);
    batch();
    expect(env(0), 32 * 896, "retrigger restarts attack");
    expect(env(3), 0, "retrigger clears slow attack counter and level");
    return failures ? 1 : 0;
}
