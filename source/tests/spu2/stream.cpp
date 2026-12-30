// SPDX-License-Identifier: GPL-3.0-or-later
// Exercise the guest MMIO path, including the IOP scheduler and DMA controller.
#include "iop/iop.hpp"
#include "iop/spu2.hpp"
#include "ps2/state.hpp"

#include <cstdint>
#include <cstdio>
#include <vector>

namespace {
using namespace ps2::iop;
constexpr std::uint32_t core0 = 0x1f900000, core1 = core0 + 0x400, info = core0 + 0x7c2;
constexpr std::uint32_t dma4 = 0x1f8010c0, dma7 = 0x1f801500, start = 0x01000000;
constexpr std::uint32_t istat = 0x1f801070, dicr2 = 0x1f801574, source = 0x10000;
constexpr unsigned batch = 32 * 768; // 32 samples at 48 kHz, in IOP cycles
int failures = 0;

void check(bool ok, const char *message) {
    if (!ok) {
        std::fprintf(stderr, "FAIL %s\n", message);
        ++failures;
    }
}

void address(std::uint32_t reg, std::uint32_t word) {
    write16(reg, static_cast<std::uint16_t>(word >> 16));
    write16(reg + 2, static_cast<std::uint16_t>(word));
}

void transfer(std::uint32_t port, std::uint32_t from, std::uint32_t bcr, bool upload) {
    write32(port, from);
    write32(port + 4, bcr);
    write32(port + 8, start | 0x200u | (upload ? 1u : 0u));
}

void advance(unsigned clocks) { run(clocks * kClockDivider); }

void wrapped_transfer() {
    reset();
    address(core0 + 0x19c, 0xfffff);
    address(core1 + 0x19c, 0);
    write16(core0 + 0x19a, 0x40);
    write16(core1 + 0x19a, 0x40);
    address(core0 + 0x1a8, 0xffffe);
    write32(source, 0x12345678);
    write32(source + 4, 0x87654321);
    transfer(dma4, source, 2, true);
    check(spu2::ram()[0xfffff] == 0x1234 && spu2::ram()[0] == 0x4321, "upload wraps SPU RAM");
    check(read16(core0 + 0x1a8) == 0 && read16(core0 + 0x1aa) == 2, "TSA counts halfwords");
    check(read16(info) == 12 && (read32(istat) & 512), "both cores watch one transfer and raise line 9");
    write16(core0 + 0x19a, 0);
    check(read16(info) == 8, "acknowledging one core leaves the other latched");
    write16(core1 + 0x19a, 0);
    write32(istat, ~512u);
    advance(65);
    check(!(read32(dma4 + 8) & start), "normal DMA completes");
    address(core1 + 0x1a8, 0xffffe);
    transfer(dma7, source + 8, 2, false);
    check(read32(source + 8) == 0x12345678 && read32(source + 12) == 0x87654321, "core 1 reads back core 0 DMA");
    address(core0 + 0x1a8, 0xfffff);
    write16(core0 + 0x19a, 0x40);
    write16(core0 + 0x1ac, 0xabcd);
    check(read16(info) == 4 && (read32(istat) & 512) && spu2::ram()[0xfffff] == 0xabcd &&
          read16(core0 + 0x1aa) == 0, "manual transfer wraps and re-arms IRQ");
}

void auto_dma(bool cancel) {
    reset();
    std::vector<std::int16_t> pcm;
    spu2::set_sink([&](const std::int16_t *samples, std::size_t frames) {
        pcm.insert(pcm.end(), samples, samples + 2 * frames);
    });
    // Each 1 KiB chunk is planar. Two successive half-gains give an exact quarter.
    for (int i = 0; i < 768; ++i) {
        const unsigned at = source + (i / 256) * 1024 + (i % 256) * 2;
        write16(at, static_cast<std::uint16_t>(4 * (i + 1)));
        write16(at + 512, static_cast<std::uint16_t>(-4 * (i + 1)));
    }
    write32(core0 + 0x788, 0x20002000); // core 1 MVOL
    write32(core0 + 0x794, 0x40004000); // core 1 BVOL
    write16(core1 + 0x198, 0xc0);
    write16(core1 + 0x1b0, 2);
    address(core1 + 0x19c, 0x2420);
    write16(core1 + 0x19a, 0x40);
    transfer(dma7, source, (3u << 16) | 256u, true);
    advance(batch + 1);
    check(read16(info) == 0 && pcm.size() == 64, "input IRQ waits for consumption of slot 32");
    advance(batch);
    check(read16(info) == 8 && (read32(istat) & 512), "second batch reaches IRQA");
    if (cancel) write32(dma7 + 8, 0);
    ps2::state::Writer snapshot;
    snapshot.set_version(10);
    state(snapshot);
    const auto prefix = pcm.size();
    advance(6 * batch);
    check(bool(read32(dma7 + 8) & start) == !cancel, "last chunk queued, completion still pending");
    advance(32);
    check(!(read32(dma7 + 8) & start) && bool(read32(dicr2) & (1u << 24)) == !cancel,
          "only a completed transfer signals DMA7");
    advance(17 * batch);
    check(pcm.size() == 1600, "25 batches reach the sink");
    const int audible = cancel ? 512 : 768;
    for (int i = 0; i < 800 && pcm.size() == 1600; ++i) {
        const int value = i < audible ? i + 1 : 0;
        if (pcm[2 * i] != value || pcm[2 * i + 1] != -value) {
            std::fprintf(stderr, "FAIL AutoDMA cancel=%d frame=%d got %d/%d expected %d/%d\n",
                         int(cancel), i, pcm[2 * i], pcm[2 * i + 1], value, -value);
            ++failures;
            break;
        }
    }
    const auto reference = pcm;
    pcm.resize(prefix);
    ps2::state::Reader restore(snapshot.out.data(), snapshot.out.size());
    restore.set_version(10);
    state(restore);
    advance(23 * batch + 32);
    check(pcm == reference && bool(read32(dicr2) & (1u << 24)) == !cancel, "mid-stream restore reproduces PCM and DMA IRQ");
    spu2::set_sink({});
}

void mirrored_input() {
    reset();
    write16(core0 + 0x1b0, 1);
    // A single aligned chunk spans the IOP RAM mirror. The right plane starts at zero.
    for (unsigned i = 0; i < 256; ++i) {
        write16(kRamSize - 512 + i * 2, 0x1234);
        write16(i * 2, 0x5678);
    }
    transfer(dma4, kRamSize - 512, 256, true);
    check(spu2::ram()[0x20ff] == 0x1234 && spu2::ram()[0x2200] == 0x5678 &&
          spu2::ram()[0x22ff] == 0x5678, "AutoDMA wraps a split chunk at the IOP RAM mirror");
}
}

int main() {
    wrapped_transfer();
    auto_dma(false);
    auto_dma(true);
    mirrored_input();
    return failures ? 1 : 0;
}
