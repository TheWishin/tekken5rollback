// vfix (PS2 float to host float: clamp |x| to the largest finite value, flush denormals to a signed zero) against
// its integer definition, for all 2^32 inputs. On x86 also under DAZ/FTZ and the four rounding modes (MXCSR), which
// must not change it. A wrong variant (NaN kept by swapping the comparison) must be caught.
// Usage: vu_vfix_test [step, default 1: every input; a larger step samples]
#include "ps2/vu_ops.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#if defined(__x86_64__) || defined(_M_X64) || defined(__i386__)
#include <xmmintrin.h>
#define VFIX_TEST_MXCSR 1
#endif

namespace {

using ps2::vuops::v4f;
using ps2::vuops::v4i;
using ps2::vuops::v4u;

// The definition: integer minimum, then denormals (exponent 0) to zero, sign kept.
std::uint32_t reference(std::uint32_t x) {
    std::uint32_t a = x & 0x7FFFFFFFu;
    if (a > 0x7F7FFFFFu) a = 0x7F7FFFFFu;
    if (a < 0x00800000u) a = 0;
    return (x & 0x80000000u) | a;
}

// Negative control: `top < a ? top : a` lets a NaN through.
__attribute__((noinline)) v4u wrong(v4u x) {
    const v4f a = (v4f)(x & 0x7FFFFFFFu), top = (v4f)(v4i){0x7F7FFFFF, 0x7F7FFFFF, 0x7F7FFFFF, 0x7F7FFFFF};
    const v4f clamped = top < a ? top : a;
    const v4i normal = clamped >= (v4f)(v4i){0x00800000, 0x00800000, 0x00800000, 0x00800000};
    return (x & 0x80000000u) | ((v4u)clamped & (v4u)normal);
}

__attribute__((noinline)) v4u under_test(v4u x) { return ps2::vuops::vfix(x); }

template <typename F>
unsigned long long sweep(F f, std::uint64_t step, const char *what) {
    unsigned long long bad = 0;
    for (std::uint64_t i = 0; i < (1ull << 32); i += 4 * step) {
        const std::uint32_t b = static_cast<std::uint32_t>(i);
        const v4u x{b, b + 1u, b + 2u, b + 3u};
        const v4u r = f(x);
        for (int k = 0; k < 4; ++k)
            if (r[k] != reference(x[k]) && ++bad <= 3) std::fprintf(stderr, "%s: %08X -> %08X, expected %08X\n", what, x[k], r[k], reference(x[k]));
    }
    return bad;
}

}

int main(int argc, char **argv) {
    const std::uint64_t step = argc > 1 ? std::strtoull(argv[1], nullptr, 10) : 1u;
    unsigned long long failures = 0;
#ifdef VFIX_TEST_MXCSR
    const unsigned saved = _mm_getcsr();
    for (unsigned daz_ftz : {0x0000u, 0x8040u})
        for (unsigned rc = 0; rc < 4; ++rc) {
            _mm_setcsr(0x1F80u | daz_ftz | (rc << 13));
            const unsigned long long bad = sweep(under_test, step, "vfix");
            std::printf("vu_vfix: MXCSR %04X, %llu differences\n", 0x1F80u | daz_ftz | (rc << 13), bad);
            failures += bad;
        }
    _mm_setcsr(saved);
#else
    failures += sweep(under_test, step, "vfix");
#endif
    const unsigned long long control = sweep(wrong, step < 1024 ? step : 1024, "negative control (expected)");
    std::printf("vu_vfix: negative control %llu differences (must be > 0)\n", control);
    if (!control) ++failures;
    std::printf("vu_vfix: %llu failures\n", failures);
    return failures ? 1 : 0;
}
