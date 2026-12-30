// SPDX-License-Identifier: GPL-3.0-or-later
// Synthetic ADMA samples through the two cores, reverb work area and final DAC.
#include "iop/iop.hpp"
#include "iop/spu2.hpp"
#include "ps2/state.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {
namespace spu = ps2::iop::spu2;
int failures = 0;
std::vector<std::int16_t> pcm;

void check(bool ok, const char *what) {
    if (!ok) {
        std::fprintf(stderr, "FAIL %s\n", what);
        ++failures;
    }
}

void reg(unsigned offset, unsigned value) { spu::write(0x1F900000u + offset, value, 2); }

void reset() {
    ps2::iop::reset();
    spu::reset();
    spu::set_sink([](const std::int16_t *samples, std::size_t n) {
        pcm.insert(pcm.end(), samples, samples + 2 * n);
    });
}

void input(int core, std::int16_t left, std::int16_t right, bool impulse = false) {
    std::int16_t planes[2][256]{};
    for (int i = 0; i < 256; ++i) {
        if (impulse && i != 1) continue;
        planes[0][i] = left;
        planes[1][i] = right;
    }
    constexpr unsigned src = 0x100000;
    std::memcpy(ps2::iop::ram_ptr(src), planes, sizeof planes);
    reg(0x1B0 + 0x400 * core, 1u << core);
    spu::dma(core, src, sizeof planes / 4, true, -1);
}

void render(unsigned batches = 1) {
    pcm.clear();
    // The scheduler processes events strictly before its target.
    ps2::iop::run((batches * 32 * 768 + 1) * ps2::iop::kClockDivider);
    check(pcm.size() == batches * 64, "32 stereo frames per tick");
}

bool constant(int left, int right) {
    for (std::size_t i = 0; i < pcm.size(); ++i)
        if (pcm[i] != (i % 2 ? right : left)) return false;
    return true;
}

void mixer() {
    reset();
    input(0, 8192, -8192);
    input(1, 24576, -24576);
    for (unsigned base : {0x760u, 0x788u}) {
        reg(base, 0x2000);     // MVOL = 1/2
        reg(base + 2, 0x2000);
        reg(base + 12, 0x4000); // BVOL = 1/2
        reg(base + 14, 0x4000);
    }
    reg(0x790, 0x4000); // AVOL = +1/2 left, -1/2 right
    reg(0x792, 0xC000);
    reg(0x198, 0xC0);  // core 0 dry input
    reg(0x598, 0xCC);  // core 1 dry input and core 0
    render();
    check(constant(6656, -5632), "add signed external and local inputs before master gain");
    reg(0x598, 0x84);
    render();
    check(constant(6144, 512), "left local only, right external only");
    reg(0x598, 0);
    render();
    check(constant(0, 0), "core 0 cannot bypass core 1");

    reg(0x598, 0xCC);
    reg(0x792, 0x4000);
    reg(0x794, 0x7FFF);
    reg(0x796, 0x7FFF);
    reg(0x760, 0x4000); // -1 master and -1 BVOL cancel on core 0
    reg(0x762, 0x4000);
    reg(0x76C, 0x8000);
    reg(0x76E, 0x8000);
    reg(0x790, 0x7FFF);
    reg(0x792, 0x7FFF);
    render();
    check(constant(16383, -16384), "full-scale input with signed gains");
}

void reverb() {
    reset();
    input(1, 16384, 16384, true);
    reg(0x598, 0x20);  // left wet only
    reg(0x59A, 0x80);  // enable effect
    reg(0x6E0, 15);
    reg(0x6E2, 0xFF00);
    reg(0x73C, 15);
    auto *work = spu::ram() + 0xFFF00;
    work[16] = 0x1234;
    reg(0x6E6, 1); // both all-pass stages are unit delays with zero gain
    reg(0x6EA, 1);
    reg(0x6F2, 32); // mLSAME = mLCOMB1 = 0, mRSAME = mRCOMB1 = 32
    reg(0x6FA, 32);
    reg(0x70E, 64);
    reg(0x712, 96);
    reg(0x72E, 128);
    reg(0x732, 160);
    reg(0x736, 192);
    reg(0x73A, 224);
    // BVOL, input coefficient, IIR, comb 1 and EVOL each halve the signal.
    for (unsigned off : {0x794, 0x796, 0x7AC, 0x7AE, 0x79C, 0x79E, 0x78C, 0x78E}) reg(off, 0x4000);
    reg(0x788, 0x2000);
    reg(0x78A, 0x2000);
    render();
    // The odd impulse meets just the center FIR tap at sample 20 (work index 10).
    check(work[9] == 0 && work[10] == 1024 && work[11] == 512, "decimation and IIR feedback");
    check(work[15] == 32 && work[16] == 0x1234, "16 work steps per 32 frames");
    check(work[128 + 10] == 512 && work[192 + 11] == 512, "comb attenuation and first delay");
    check(work[32 + 10] == 0, "right wet route closed");
    ps2::state::Writer saved;
    saved.set_version(10);
    ps2::iop::state(saved);
    render();
    // Delay by two 24 kHz steps then 19 samples to the output FIR center.
    check(pcm.size() == 64 && pcm[2 * (43 - 32)] == 128, "interpolation, EVOL and MVOL");
    for (std::size_t i = 1; i < pcm.size(); i += 2) check(pcm[i] == 0, "wet channel isolation");
    const auto expected = pcm;
    const std::vector<std::uint16_t> expected_work(work, work + 256);
    reg(0x59A, 0);
    render(2);
    check(std::equal(expected_work.begin(), expected_work.end(), work), "disable freezes work RAM");
    check(pcm.size() == 128 && std::all_of(pcm.end() - 32, pcm.end(), [](auto x) { return x == 0; }),
          "disabled effect drains the output filter");
    ps2::state::Reader load(saved.out.data(), saved.out.size());
    load.set_version(10);
    ps2::iop::state(load);
    render();
    check(expected == pcm, "mid-tail restore reproduces every PCM sample");
    check(std::equal(expected_work.begin(), expected_work.end(), spu::ram() + 0xFFF00), "replay writes identical work RAM");
}
} // namespace

int main() {
    mixer();
    reverb();
    spu::set_sink({});
    return failures ? 1 : 0;
}
