// LazyFlags (vurecomp's lazy MAC/STATUS) against vflags applied instruction by instruction: after any sequence of
// results and dest masks, flush() must leave the same MAC and STATUS, whatever STATUS held before (sticky bits, the
// D/I bits 0x30 and their sticky 0xC00 included), and an empty flush must change nothing.
// Usage: vu_lazy_flags_test [sequences, default 2000000] [seed]
#include "ps2/vu_ops.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>

namespace {

std::uint64_t g_state = 0x2545F4914F6CDD1Dull;
std::uint32_t next() {
    g_state ^= g_state << 13;
    g_state ^= g_state >> 7;
    g_state ^= g_state << 17;
    return static_cast<std::uint32_t>(g_state >> 16);
}

std::uint32_t lane() {
    switch (next() % 6) {
    case 0: return next() & 0x807FFFFFu;              // zero exponent
    case 1: return (next() & 0x80000000u) | 0x7FFFFFFFu;  // overflow pattern
    case 2: return next() & 0x80000000u;              // signed zero
    default: return next();
    }
}

}

int main(int argc, char **argv) {
    using namespace ps2::vuops;
    const unsigned long long count = argc > 1 ? std::strtoull(argv[1], nullptr, 10) : 2000000ull;
    if (argc > 2) g_state = std::strtoull(argv[2], nullptr, 10) | 1u;
    unsigned long long failures = 0;
    for (unsigned long long n = 0; n < count; ++n) {
        ps2::Vu0Regs a{}, b{};
        a.mac = b.mac = next() & 0xFFFFu;
        a.status = b.status = next() & 0xFFFu;
        LazyFlags lz;
        const unsigned length = next() % 9;  // 0: an empty flush
        for (unsigned k = 0; k < length; ++k) {
            const v4u x{lane(), lane(), lane(), lane()};
            const unsigned d = 1u + next() % 15u;
            vflags(a, x, d);
            lz.add(x, d);
        }
        lz.flush(b);
        lz.flush(b);  // a second flush is a no-op
        if (a.mac != b.mac || a.status != b.status) {
            if (++failures <= 10)
                std::fprintf(stderr, "FAIL sequence %llu (length %u): mac %04x/%04x status %03x/%03x\n", n, length, a.mac, b.mac, a.status, b.status);
        }
    }
    std::printf("vu_lazy_flags: %llu sequences, %llu failures\n", count, failures);
    return failures ? 1 : 0;
}
