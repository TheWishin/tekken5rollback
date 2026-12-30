// SPDX-License-Identifier: GPL-3.0-or-later
// Synthetic ADPCM and voice register checks at the SPU2's 32-frame boundaries.
#include "iop/iop.hpp"
#include "iop/spu2.hpp"
#include "ps2/state.hpp"

#include <cstdint>
#include <cstdio>

namespace {
namespace spu = ps2::iop::spu2;
constexpr unsigned base = 0x1f900000;
constexpr unsigned sample = 0x35000; // SPU word address, outside capture rings
int failures = 0;

void expect(const char *what, int got, int want) {
    if (got == want) return;
    std::fprintf(stderr, "%s got %d, expected %d\n", what, got, want);
    ++failures;
}

void put(unsigned offset, unsigned value) { spu::write(base + offset, value, 2); }
unsigned get(unsigned offset) { return spu::read(base + offset, 2); }
unsigned address(unsigned offset) { return (get(offset) << 16) | get(offset + 2); }

void start(unsigned core, unsigned voice, unsigned pitch) {
    unsigned regs = core * 0x400 + voice * 16;
    unsigned ssa = core * 0x400 + 0x1c0 + voice * 12;
    put(ssa, sample >> 16);
    put(ssa + 2, sample & 0xffff);
    put(regs + 4, pitch);
    put(regs + 6, 0x00ff);
    put(core * 0x400 + 0x1a0 + 2 * (voice / 16), 1u << (voice % 16));
}

void batch() {
    // The scheduler dispatches events strictly before the target cycle.
    ps2::iop::run((32 * 768 + (ps2::iop::cycles() == 0)) * ps2::iop::kClockDivider);
}

void decode() {
    // First eight samples after attack gain (14336, 28672, then 32767).
    // Input nibbles 7,1,-1,-8,2,-4,6,2. Predictor history starts at zero.
    // Filter 0 has shift 0, the others shift 1. Rows 2-4 include saturation.
    constexpr int pcm[][8] = {
        {12544, 3584, -4096, -32767, 8191, -16384, 24575, 8191},
        {6272, 13552, 12471, -4691, -302, -8475, 4342, 8167},
        {6272, 24332, 32766, 19899, 13230, -586, 484, 5443},
        {6272, 21000, 22381, -2737, -19330, -32767, -21276, -323},
        {6272, 25704, 32766, 18537, 8714, -8958, -12958, -12207},
        {12544, 14336, 4095, 0, -4096, -18432, -32767, -12288}, // half rate, filter 0
    };
    for (unsigned row = 0; row < 6; ++row) {
        ps2::iop::reset();
        auto *ram = spu::ram();
        ram[sample] = row && row < 5 ? (row << 4) | 1 : 0;
        ram[sample + 1] = 0x8f17;
        ram[sample + 2] = 0x26c2;
        start(0, 1, row == 5 ? 0x800 : 0x1000);
        batch();
        // Voice 1's capture ring starts at word 0x400. Tick one writes slot 32.
        for (unsigned i = 0; i < 8; ++i)
            expect("voice 1 capture", static_cast<std::int16_t>(ram[0x420 + i]), pcm[row][i]);
        expect("NAX after 32 frames", address(0x1d4), sample + (row == 5 ? 5 : 10));
    }
}

void loop() {
    ps2::iop::reset();
    auto *ram = spu::ram();
    ram[sample + 8] = 0x0400;  // loop start
    ram[sample + 16] = 0x0300; // end and repeat
    start(1, 23, 0x1000);
    start(0, 0, 0);
    constexpr unsigned lsax = 0x400 + 0x1c0 + 23 * 12 + 4;
    batch();
    expect("LSAX from block flag", address(lsax), sample + 8);
    batch();
    expect("prefetched end does not set ENDX", get(0x742), 0);
    batch();
    expect("voice 23 ENDX", get(0x742), 0x80);
    expect("repeat returns to second block plus 12 samples", address(lsax + 4), sample + 12);
    expect("repeat stays audible", get(0x57a), 32767);
    expect("zero pitch holds NAX", address(0x1c8), sample + 1);
    put(0x742, 0);
    batch();
    expect("ENDX cleared during next loop", get(0x742), 0);
    batch();
    expect("ENDX latches again", get(0x742), 0x80);

    ps2::iop::reset();
    start(0, 0, 0xffff);
    batch();
    // Pitch saturates to 0x3fff. 127 whole samples = four blocks plus 15.
    expect("pitch cap", address(0x1c8), sample + 36);
}

void restore(const ps2::state::Writer &writer) {
    ps2::state::Reader reader(writer.out.data(), writer.out.size());
    reader.set_version(writer.version());
    spu::state(reader);
}

void settling() {
    ps2::iop::reset();
    put(0x19a, 0x8000);
    put(0x59a, 0x8000);
    for (int i = 0; i < 15; ++i) expect("core 0 initially busy", get(0x344), 0);
    ps2::state::Writer writer;
    writer.set_version(11);
    spu::state(writer);
    expect("last busy poll", get(0x344), 0);
    expect("core 0 ready", get(0x344), 0x80);
    restore(writer);
    expect("reloaded last busy poll", get(0x344), 0);
    expect("reloaded core 0 ready", get(0x344), 0x80);
    expect("core 1 still busy", get(0x744), 0);
    ps2::iop::reset();
    expect("reset discards pending busy polls", get(0x744), 0x80);
}

unsigned overwritten_header(bool reload) {
    ps2::iop::reset();
    spu::ram()[sample + 8] = 0x0100;
    start(0, 0, 0x1000);
    batch();
    // The second block has been decoded. A transfer now replaces its header.
    put(0x1a8, sample >> 16);
    put(0x1aa, (sample + 8) & 0xffff);
    put(0x1ac, 0);
    if (reload) {
        ps2::state::Writer writer;
        writer.set_version(11);
        spu::state(writer);
        restore(writer);
    }
    batch();
    return (get(0x340) << 16) | get(0x00a);
}
}

int main() {
    decode();
    loop();
    settling();
    const unsigned uninterrupted = overwritten_header(false);
    expect("uninterrupted ENDX and ENVX", uninterrupted, 0x10000);
    expect("reloaded ENDX and ENVX", overwritten_header(true), uninterrupted);
    std::printf("SPU2 voices: %d failures\n", failures);
    return failures != 0;
}
