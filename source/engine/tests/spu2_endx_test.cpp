// ENDX around a key-on, as a sound driver sees it: a one-shot sample ends (ENDX 1, ENVX 0); keying the voice on again
// clears its ENDX at once, before the voice has produced anything, and only that voice's; ENDX comes back when the new
// sound ends.
#include "iop/iop.hpp"
#include "iop/spu2.hpp"

#include <cstdint>
#include <cstdio>

namespace {
constexpr std::uint32_t kCore = 0x1F900000u;
constexpr std::uint32_t kSample = 0x5000u;
int failures = 0;

void check(bool ok, const char *message) {
    if (ok) return;
    std::fprintf(stderr, "FAIL: %s\n", message);
    ++failures;
}

std::uint32_t endx() { return ps2::iop::spu2::read(kCore + 0x340, 2); }
std::uint32_t envx(int voice) { return ps2::iop::spu2::read(kCore + static_cast<std::uint32_t>(voice) * 16 + 0xA, 2); }
void key_on(std::uint32_t mask) { ps2::iop::spu2::write(kCore + 0x1A0, mask, 2); }
void play_ms(int ms) { ps2::iop::run(static_cast<std::uint64_t>(ms) * 294912u); }

void voice(int v) {
    const std::uint32_t at = kCore + static_cast<std::uint32_t>(v) * 16;
    ps2::iop::spu2::write(at + 0, 0x3FFF, 2);
    ps2::iop::spu2::write(at + 2, 0x3FFF, 2);
    ps2::iop::spu2::write(at + 4, 0x1000, 2);
    ps2::iop::spu2::write(at + 6, 0x00FF, 2);
    ps2::iop::spu2::write(at + 8, 0x5FCD, 2);
    const std::uint32_t address = kCore + 0x1C0 + static_cast<std::uint32_t>(v) * 12;
    ps2::iop::spu2::write(address, kSample >> 16, 2);
    ps2::iop::spu2::write(address + 2, kSample & 0xFFFF, 2);
}
}

int main() {
    ps2::iop::reset();
    ps2::iop::spu2::reset();
    // 40 blocks (about 23 ms at 48 kHz) of a square wave; the last one ends without repeating.
    std::uint16_t *ram = ps2::iop::spu2::ram();
    for (std::uint32_t b = 0; b < 40; ++b) {
        std::uint16_t *w = ram + kSample + b * 8;
        w[0] = static_cast<std::uint16_t>(0x0004u | (b == 39 ? 0x0100u : 0u));
        for (int i = 1; i < 8; ++i) w[i] = i & 1 ? 0x7777 : 0x8888;
    }
    voice(0);
    voice(1);
    key_on(3);
    play_ms(10);
    check(!(endx() & 3), "ENDX is clear while both voices sound");
    check(envx(0) && envx(1), "both envelopes are up");
    play_ms(40);
    check((endx() & 3) == 3, "ENDX is set when the one-shot samples end");
    check(!envx(0) && !envx(1), "the ended voices are silent");
    key_on(1);
    check(!(endx() & 1), "KON clears ENDX at once");
    check(endx() & 2, "KON leaves the other voices' ENDX alone");
    play_ms(10);
    check(!(endx() & 1) && envx(0), "the new sound plays with ENDX clear");
    play_ms(40);
    check((endx() & 3) == 3 && !envx(0), "ENDX is set again when the new sound ends");
    std::printf("spu2_endx: %d failures\n", failures);
    return failures ? 1 : 0;
}
