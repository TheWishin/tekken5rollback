// SPDX-License-Identifier: GPL-3.0-or-later
#include "hw.hpp"
#include "iop/iop.hpp"
#include "iop/sif.hpp"
#include "ps2/disc.hpp"
#include "ps2/memory.hpp"
#include "ps2/state.hpp"
#include "ps2/system.hpp"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {
using namespace ps2;
using Word = std::uint32_t;
constexpr Word list = 0x2000, packet = 0x3000, incoming = 0x4000, result = 0x5000, payload = 0x6000;
constexpr Word bind = 0x80000009, call = 0x8000000a, rend = 0x80000008;
constexpr Word server = 0x4321, sif0 = 1u << 5;
int failures = 0;

void check(bool ok, const char *what) {
    if (!ok) {
        std::fprintf(stderr, "FAIL SIF %s\n", what);
        ++failures;
    }
}

void descriptor(Word at, Word from, Word to, Word size) {
    st32(at, from);
    st32(at + 4, to);
    st32(at + 8, size);
    st32(at + 12, 0);
}

template <std::size_t N>
void command(const Word (&words)[N]) {
    std::memcpy(g_ram + packet, words, sizeof words);
    descriptor(list, packet, sif::get_reg(2), sizeof words);
    sif::set_dma(list, 1);
}

state::Writer capture() {
    state::Writer w;
    w.set_version(11);
    sif::state(w);
    return w;
}

void restore(const state::Writer &w) {
    state::Reader r(w.out.data(), w.out.size());
    r.set_version(w.version());
    sif::state(r);
}

void transfers() {
    sif::reset();
    set_budget(g_cpu, 1000);
    descriptor(list, payload, 0x8000, 17);
    st32(payload + 28, 0x12345678);
    iop::set_ram32(0x8020, 0xcafebabe);
    const Word id = sif::set_dma(list, 1);
    check(iop::ram32(0x801c) == 0x12345678 && iop::ram32(0x8020) == 0xcafebabe,
          "DMA rounds up to one final complete quadword");
    const auto saved = capture();
    sif::set_dma(list, 1); // Discard this later transfer and its completion deadline.
    restore(saved);
    g_cpu.budget -= 289;
    check(sif::dma_stat(id) == 0, "busy just before 256 + 2*17 cycles");
    --g_cpu.budget;
    check(sif::dma_stat(id) == -1, "rewound DMA completes on its original cycle");
}

void rpc() {
    iop::reset();
    hw::dmac_set_mask(5, true);
    command({20, 0, 0x80000002, 0, incoming});
    command({36, 0, bind, 0, 10, 11, 12, 13, server});
    check(!(hw::dmac_pending() & sif0), "bind waits for registration");
    sif::register_hle_server(server, [](Word method, Word args, Word size, Word out, Word capacity) {
        check(method == 7 && args == payload && size == 4 && out == result && capacity == 4, "HLE arguments");
        st32(out, ld32(args) + 1);
        return true;
    });
    check((hw::dmac_pending() & sif0) && ld32(incoming) == 48 && ld32(incoming + 8) == rend &&
          ld32(incoming + 24) == 12 && ld32(incoming + 28) == 13 && ld32(incoming + 32) == bind,
          "bind completion and SIF0 IRQ carry the waiting RPC and client IDs");
    const Word token = ld32(incoming + 36);
    const Word buffer = ld32(incoming + 40);
    hw::dmac_ack(5);
    st32(payload, 99);
    descriptor(list, payload, buffer, 4);
    sif::set_dma(list, 1);
    command({56, 0, call, 0, 10, 11, 14, 13, 7, 4, result, 4, 1, token});
    check(ld32(result) == 100, "return bytes visible before notification");
    // Leave the EE receive slot occupied through the 50 us HLE latency.
    g_cpu.budget -= 15000;
    sync_iop();
    check(!(hw::dmac_pending() & sif0) && ld32(incoming + 24) == 12, "no overwrite before packet acknowledgement");
    const auto pending = capture();
    for (int pass = 0; pass < 2; ++pass) {
        if (pass) restore(pending);
        st32(incoming + 24, 0);
        sif::packet_processed();
        check((hw::dmac_pending() & sif0) && ld32(incoming + 24) == 14 && ld32(incoming + 32) == call,
              "ack delivers exactly the next queued reply, also after reload");
        hw::dmac_ack(5);
        sif::packet_processed();
        check(!(hw::dmac_pending() & sif0), "no duplicate IRQ");
    }
    command({56, 0, call, 0, 10, 11, 15, 13, 7, 4, result, 4, 1, token});
    g_cpu.budget -= 14000;
    sync_iop();
    check(!(hw::dmac_pending() & sif0), "no early HLE completion");
    g_cpu.budget -= 1000;
    sync_iop();
    check((hw::dmac_pending() & sif0) && ld32(incoming + 24) == 15, "HLE completion after 50 us");
    hw::dmac_ack(5);
    sif::packet_processed();
}

void reboot_version() {
    // Minimal in-memory disc index and reboot image containing a different LOADFILE tag.
    constexpr Word sector = disc::kSector;
    std::vector<std::uint8_t> image(19 * sector);
    auto *pvd = image.data() + 16 * sector;
    std::memcpy(pvd, "\x01" "CD001", 6);
    pvd[80] = 19;
    pvd[158] = 17;
    pvd[167] = 8;
    auto *entry = pvd + sector;
    entry[0] = 38;
    entry[2] = 18;
    entry[10] = 16;
    entry[32] = 5;
    std::memcpy(entry + 33, "IMAGE", 5);
    std::memcpy(entry + sector, "PsIIloadfile1234", 16);
    disc::open("synthetic", image.size(), [image](std::uint64_t off, void *out, std::size_t n) {
        if (off > image.size() || n > image.size() - off) return std::size_t{0};
        std::memcpy(out, image.data() + off, n);
        return n;
    });
    const auto saved = capture();
    constexpr char path[] = "boot IMAGE";
    st32(packet + 16, sizeof path);
    std::memcpy(g_ram + packet + 24, path, sizeof path);
    descriptor(list, packet, 0, 24 + sizeof path);
    sif::set_dma(list, 1);
    const auto version_is = [](const char *text) {
        command({56, 0, call, 0, 1, 2, 3, 4, 255, 0, result, 4, 1, 0x80000006u ^ 0xacacacacu});
        return std::memcmp(g_ram + result, text, 4) == 0;
    };
    check(version_is("1234"), "reboot image changes LOADFILE version");
    restore(saved);
    check(version_is("3000"), "rollback restores pre-reboot LOADFILE version");
}
}

int main() {
    transfers();
    rpc();
    reboot_version();
    return failures ? 1 : 0;
}
