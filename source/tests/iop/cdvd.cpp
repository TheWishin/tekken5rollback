// SPDX-License-Identifier: GPL-3.0-or-later
// Synthetic CDVDMAN calls and CDVDFSV requests through the real SIF DMA path.
#include "iop/kernel.hpp"
#include "iop/sif.hpp"
#include "ps2/disc.hpp"
#include "ps2/memory.hpp"
#include "ps2/state.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {
namespace io = ps2::iop;
namespace kernel = io::kernel;
using u32 = std::uint32_t;
constexpr u32 sector = ps2::disc::kSector;
constexpr u32 buffer = 0x70000, result = 0x3000;
int failures = 0;

void check(bool ok, const char *message) {
    if (!ok) {
        std::fprintf(stderr, "FAIL %s\n", message);
        ++failures;
    }
}

void advance(std::uint64_t ticks) {
    io::run(ticks * io::kClockDivider);
}

u32 cd(u32 id, u32 a = 0, u32 b = 0, u32 c = 0) {
    io::Cpu cpu{};
    cpu.r[4] = a;
    cpu.r[5] = b;
    cpu.r[6] = c;
    io::call_hle(cpu, id);
    return cpu.r[2];
}

void rpc(u32 server, u32 method, u32 lsn = 0, u32 count = 0, u32 cmd = 0) {
    constexpr u32 args = 0x2000, packet = 0x2100, dma = 0x2200;
    const u32 params[] = {lsn, count, buffer, cmd};
    const u32 call[] = {56, 0, 0x8000000a, 0, 0, 0, 0, 0, method, sizeof params,
                        result, 16, 0, server ^ 0xacacacac};
    const u32 list[] = {args, 0xdeadbef0, sizeof params, 0,
                        packet, ps2::sif::get_reg(2), sizeof call, 0};
    std::memcpy(ps2::g_ram + args, params, sizeof params);
    std::memcpy(ps2::g_ram + packet, call, sizeof call);
    std::memcpy(ps2::g_ram + dma, list, sizeof list);
    std::memset(ps2::g_ram + result, 0xff, 16);
    ps2::sif::set_dma(dma, 2);
}
} // namespace

int main() {
    io::reset();
    // Obtain dispatch IDs by name, then reinstall the original handlers.
    const auto read = io::register_hle("cdvdman", 6, {});
    const auto seek = io::register_hle("cdvdman", 7, {});
    const auto sync = io::register_hle("cdvdman", 11, {});
    const auto clock = io::register_hle("cdvdman", 24, {});
    kernel::install_cdvd();

    // A primary volume descriptor at 16, a second at 48, no directories.
    std::vector<std::uint8_t> image(64 * sector);
    std::memcpy(image.data() + 16 * sector, "\x01" "CD001", 6);
    image[16 * sector + 80] = 48;
    std::memcpy(image.data() + 48 * sector, "\x01" "CD001", 6);
    std::fill_n(image.data() + 20 * sector, sector, 0x51);
    std::fill_n(image.data() + 21 * sector, sector, 0x92);
    bool ready = false;
    auto reader = [&](std::uint64_t offset, void *out, std::size_t size) -> std::size_t {
        if (!size || offset >= image.size()) return 0;
        size = std::min(size, image.size() - static_cast<std::size_t>(offset));
        std::memcpy(out, image.data() + offset, size);
        return size;
    };
    ps2::disc::open("dual", image.size(), reader);
    check(ps2::disc::layer1_start() == 32, "dual-layer base");
    image[48 * sector] = 0;
    ps2::disc::open("single", image.size(), reader, [&](std::uint64_t, std::size_t) { return ready; });
    check(ps2::disc::layer1_start() == 0, "new medium clears previous layer base");

    std::memset(io::ram_ptr(buffer), 0xcc, 2 * sector + 1);
    check(cd(read, 20, 2, buffer) == 1, "read accepted");
    check(cd(seek, 30) == 0 && cd(read, 22, 1, buffer) == 0, "busy rejects concurrent commands");
    check(cd(sync, 1) == 1 && cd(sync, 17) == 1, "both poll modes busy");
    // Idle IOP runs a half-open interval. A job at the endpoint runs next slice.
    advance(14745 + 2 * 9216 + 1); // floor(400 us) + 2 * floor(250 us) at 36.864 MHz
    check(cd(sync, 1) && io::read8(buffer) == 0xcc, "unready probe defers read");
    ready = true;
    advance(36864 - 1);
    check(cd(sync, 1) && io::read8(buffer) == 0xcc, "one millisecond retry is pending");
    advance(1);
    check(!cd(sync, 1) && std::memcmp(io::ram_ptr(buffer), image.data() + 20 * sector, 2 * sector) == 0,
          "read completes exactly on retry");
    check(io::read8(buffer + 2 * sector) == 0xcc, "no overrun");
    check(cd(seek, 20) == 1, "seek accepted after read");
    advance(14745);
    check(cd(sync, 1) == 1, "seek pending at slice endpoint");
    advance(1);
    check(cd(sync, 1) == 0, "seek completes");

    constexpr u32 sCommand = 0x80000593, nCommand = 0x80000595;
    ps2::g_options.rtc = 946684799; // 1999-12-31 23:59:59 UTC
    const std::uint8_t jst[] = {0, 0x59, 0x59, 8, 0, 1, 1, 0};
    check(cd(clock, buffer) == 1 && std::memcmp(io::ram_ptr(buffer), jst, sizeof jst) == 0,
          "CDVDMAN RTC carries the date through Japanese New Year");
    rpc(sCommand, 1);
    check(ps2::ld32(result) == 1 && std::memcmp(ps2::g_ram + result + 4, jst, sizeof jst) == 0,
          "CDVDFSV RTC returns the same date");

    rpc(nCommand, 9, 20, 0, 1); // start
    check(ps2::ld32(result) == 1, "stream start");
    ps2::state::Writer saved;
    kernel::cdvdfsv_state(saved);
    for (int pass = 0; pass < 2; ++pass) {
        if (pass) {
            ps2::state::Reader load(saved.out.data(), saved.out.size());
            kernel::cdvdfsv_state(load);
        }
        rpc(sCommand, 12);
        check(ps2::ld32(result) == 0x12, "stream active");
        for (u32 lsn = 20; lsn <= 21; ++lsn) {
            std::memset(ps2::g_ram + buffer, 0xcc, sector + 1);
            rpc(nCommand, 9, 0, 1, 2); // read from cursor
            check(ps2::ld32(result) == 1, "stream returns sector count");
            advance(14745 + 7372); // CDVDFSV uses 200 us per sector
            check(ps2::ld8(buffer) == 0xcc, "EE data pending at slice endpoint");
            advance(1);
            check(std::memcmp(ps2::g_ram + buffer, image.data() + lsn * sector, sector) == 0 &&
                      ps2::ld8(buffer + sector) == 0xcc, "stream position, payload and transfer length");
        }
        rpc(nCommand, 9, 0, 0, 3); // stop
        rpc(sCommand, 12);
        check(ps2::ld32(result) == 0x0a, "stream stopped");
    }
    return failures ? 1 : 0;
}
