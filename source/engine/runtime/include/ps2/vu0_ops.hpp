// SPDX-License-Identifier: GPL-3.0-or-later
// What translated VU0 microprograms (vurecomp --vu0) are written in, and how they are registered.
// VU0 programs are started by the EE (VCALLMS) and their results are game state, so they use the PS2 number format
// exactly as the reference interpreter does (ps2::fp, four lanes at a time through ps2::vu::wide), never host floats.
#pragma once

#include "vu_ops.hpp"

namespace ps2::vu0 {

using ProgramFn = void (*)(Vu0Regs &r, std::uint8_t *mem);

// A program is one entry into one content of the 4 KiB micro memory: its timing (Q, flags) depends on instructions
// around the ones it runs, so the whole image names it.
struct Program {
    std::uint64_t image;
    std::uint32_t entry;
    std::uint32_t flags;
    ProgramFn function;
};
// The program may call leave() (a register jump to a place it was not translated for): the caller keeps a copy of
// registers and memory and runs the call again in the interpreter.
inline constexpr std::uint32_t kMayLeave = 1u;

void register_programs(const Program *programs, std::uint32_t count);
void leave();
[[noreturn]] void broken(std::uint32_t pc);

inline std::uint64_t image_hash(const std::uint8_t *code) {
    std::uint64_t h = 0xCBF29CE484222325ull;
    for (std::uint32_t i = 0; i < 4096u; ++i) h = (h ^ code[i]) * 0x100000001B3ull;
    return h;
}

}

namespace ps2::vuops0 {
PS2_ISA_BEGIN

using vuops::v4u;
typedef std::int64_t s4 __attribute__((vector_size(32)));

PS2_VU_INLINE v4u xadd(v4u a, v4u b) { return vu::wide::add(a, b); }
PS2_VU_INLINE v4u xsub(v4u a, v4u b) { return vu::wide::add(a, b ^ fp::kSign); }
PS2_VU_INLINE v4u xmul(v4u a, v4u b) { return vu::wide::mul(a, b); }
PS2_VU_INLINE v4u xmadd(v4u acc, v4u a, v4u b) { return vu::wide::add(acc, vu::wide::mul(a, b)); }
PS2_VU_INLINE v4u xmsub(v4u acc, v4u a, v4u b) { return vu::wide::add(acc, vu::wide::mul(a, b) ^ fp::kSign); }
// A vector register of a translated program, in both forms it is used in: `w`, the PS2's bits, and `d`, the same four
// values as binary64 (denormals are zero there, as in all PS2 arithmetic; exponent 255 is an ordinary exponent). Every
// function below keeps the two equal, and the compiler drops the form nobody reads. A chain of MADDs then stays in
// binary64: cutting a result to the PS2's 24 bits is one AND there, instead of a conversion there and back per
// operation. The results are those of vu::wide::add and mul, bit for bit (tests/vu/wide_test.cpp).
struct F {
    using q4 = vu::wide::q4;
    using d4 = vu::wide::d4;
    v4u w;
    d4 d;

    PS2_VU_INLINE F() {}
    PS2_VU_INLINE F(v4u x) : w(x), d(vu::wide::widen(x).v) {}
    PS2_VU_INLINE F(v4u x, d4 y) : w(x), d(y) {}
    PS2_VU_INLINE F(const Reg128 &r) : F(vuops::vload(r)) {}
    PS2_VU_INLINE operator v4u() const { return w; }
    PS2_VU_INLINE operator Reg128() const {
        Reg128 r;
        vuops::vstore(r, w);
        return r;
    }
};

using vu::wide::kSign64;

// The PS2's bits of a value that is exactly one of its numbers.
PS2_VU_INLINE v4u pack(F::d4 d) {
    const F::q4 bits = (F::q4)d;
    const v4u high = __builtin_convertvector(bits >> 32, v4u), low = __builtin_convertvector(bits >> 29, v4u);
    const v4u some = (v4u)((high & 0x7FFFFFFFu) != 0u);
    return ((low - 0xC0000000u) & some) | (high & fp::kSign);
}
PS2_VU_INLINE F exact(F::d4 d) { return F(pack(d), d); }

using vu::wide::cut;
PS2_VU_INLINE F::d4 dmul(F::d4 a, F::d4 b) { return cut(a * b); }
PS2_VU_INLINE F::d4 dadd(F::d4 a, F::d4 b) { return cut(vu::wide::sum(a, b)); }

PS2_VU_INLINE F xload(const std::uint8_t *q) {
    v4u v;
    std::memcpy(&v, q, 16);
    return F(v);
}
PS2_VU_INLINE F vload(const F &f) { return f; }
PS2_VU_INLINE void vstore(F &f, const F &x) { f = x; }
template <int lane>
PS2_VU_INLINE F xbc(const F &f) {
    return F(__builtin_shufflevector(f.w, f.w, lane, lane, lane, lane), __builtin_shufflevector(f.d, f.d, lane, lane, lane, lane));
}
PS2_VU_INLINE F xyzx(const F &f) { return F(__builtin_shufflevector(f.w, f.w, 1, 2, 0, 3), __builtin_shufflevector(f.d, f.d, 1, 2, 0, 3)); }
PS2_VU_INLINE F xzxy(const F &f) { return F(__builtin_shufflevector(f.w, f.w, 2, 0, 1, 3), __builtin_shufflevector(f.d, f.d, 2, 0, 1, 3)); }
PS2_VU_INLINE F xsplat(std::uint32_t x) { return F(vuops::vsplat(x)); }
PS2_VU_INLINE F xsel(const F &old, const F &now, v4u mask) {
    const F::q4 wide = (F::q4)__builtin_convertvector((vuops::v4i)mask, s4);
    return F(vuops::vsel(old.w, now.w, mask), (F::d4)(((F::q4)now.d & wide) | ((F::q4)old.d & ~wide)));
}
PS2_VU_INLINE F xadd(const F &a, const F &b) { return exact(dadd(a.d, b.d)); }
PS2_VU_INLINE F xsub(const F &a, const F &b) { return exact(dadd(a.d, (F::d4)((F::q4)b.d ^ kSign64))); }
PS2_VU_INLINE F xmul(const F &a, const F &b) { return exact(dmul(a.d, b.d)); }
PS2_VU_INLINE F xmadd(const F &acc, const F &a, const F &b) { return exact(dadd(acc.d, dmul(a.d, b.d))); }
PS2_VU_INLINE F xmsub(const F &acc, const F &a, const F &b) { return exact(dadd(acc.d, (F::d4)((F::q4)dmul(a.d, b.d) ^ kSign64))); }

// MAX and MINI order the bits (vuops::vorder); the binary64 form follows the lanes chosen. T is F or N.
template <class T>
PS2_VU_INLINE T xpick(const T &a, const T &b, vuops::v4i first) {
    const F::q4 wide = (F::q4)__builtin_convertvector(first, s4);
    return T(vuops::vsel(b.w, a.w, (v4u)first), (F::d4)(((F::q4)a.d & wide) | ((F::q4)b.d & ~wide)));
}
template <class T>
PS2_VU_INLINE T xabs(const T &a) { return T(a.w & fp::kAbs, (F::d4)((F::q4)a.d & ~kSign64)); }
// fp::to_fixed and fp::from_fixed: every step is exact but the cut to 24 bits.
PS2_VU_INLINE v4u to_fixed(F::d4 x, int fraction) {
    const double scale = static_cast<double>(1u << fraction);
    const F::d4 low = {-2147483648., -2147483648., -2147483648., -2147483648.}, high = {2147483647., 2147483647., 2147483647., 2147483647.};
    x = x * F::d4{scale, scale, scale, scale};
    x = x < high ? x : high;
    x = x > low ? x : low;
    return (v4u)__builtin_convertvector(x, vuops::v4i);
}
PS2_VU_INLINE F::d4 from_fixed(v4u x, int fraction) {
    const double scale = 1. / static_cast<double>(1u << fraction);
    return (F::d4)((F::q4)(__builtin_convertvector((vuops::v4i)x, F::d4) * F::d4{scale, scale, scale, scale}) & 0xFFFFFFFFE0000000ull);
}
PS2_VU_INLINE F vmax(const F &a, const F &b) { return xpick(a, b, vuops::vorder(a.w) >= vuops::vorder(b.w)); }
PS2_VU_INLINE F vmin(const F &a, const F &b) { return xpick(a, b, vuops::vorder(a.w) <= vuops::vorder(b.w)); }
PS2_VU_INLINE F vabs(const F &a) { return xabs(a); }
PS2_VU_INLINE v4u xftoi(const F &x, int fraction) { return to_fixed(x.d, fraction); }
PS2_VU_INLINE F xitof(const F &x, int fraction) { return exact(from_fixed(x.w, fraction)); }

// The same register while every number the program calculates with is zero or in [2^-36, 2^44): no result can leave
// the range where a PS2 number, a binary32 number and its binary64 form are the same value, so the conversions are the
// processor's own and a result is only cut, never clamped or flushed. Range looks at the numbers that came from
// outside (registers, memory, Q, I); vurecomp proves the bounds of all others and asks for a check where it cannot.
// When one check fails, the call has not changed anything yet and runs again on F.
struct N {
    v4u w;
    F::d4 d;

    PS2_VU_INLINE N() {}
    PS2_VU_INLINE N(v4u x) : w(x), d(__builtin_convertvector((vuops::v4f)x, F::d4)) {}
    PS2_VU_INLINE N(v4u x, F::d4 y) : w(x), d(y) {}
    PS2_VU_INLINE N(const Reg128 &r) : N(vuops::vload(r)) {}
    PS2_VU_INLINE operator v4u() const { return w; }
    PS2_VU_INLINE operator Reg128() const {
        Reg128 r;
        vuops::vstore(r, w);
        return r;
    }
};
struct Range {
    v4u bad{};
    // `lanes`: 8 is x, 1 is w. A denormal counts as outside.
    PS2_VU_INLINE void need(v4u x, unsigned lanes) {
        constexpr std::uint32_t kLow = (127u - 36u) << 23, kSpan = (80u << 23) - 1u;
        const v4u on{lanes & 8u ? ~0u : 0u, lanes & 4u ? ~0u : 0u, lanes & 2u ? ~0u : 0u, lanes & 1u ? ~0u : 0u};
        const v4u mag = x & fp::kAbs;
        const v4u out = (v4u)((vuops::v4i)(mag - (kLow + 0x80000000u)) > (vuops::v4i)vuops::vsplat(kSpan ^ 0x80000000u));
        bad |= out & (v4u)(mag != 0u) & on;
    }
    // The w of a register alone: games keep small integers there, which are denormals and count as zero.
    PS2_VU_INLINE void need_w(N &f) {
        const v4u tiny = (v4u)((vuops::v4i)(f.w & fp::kAbs) < (vuops::v4i)vuops::vsplat(0x800000u)) & v4u{0u, 0u, 0u, ~0u};
        need(f.w & ~tiny, 1u);
        f.d = (F::d4)((F::q4)f.d & ~((F::q4)__builtin_convertvector((vuops::v4i)tiny, s4) & ~kSign64));
    }
    PS2_VU_INLINE bool any() const { return __builtin_reduce_or(bad) != 0; }
};
PS2_VU_INLINE N plain(F::d4 d) { return N((v4u)__builtin_convertvector(d, vuops::v4f), d); }
PS2_VU_INLINE F::d4 trim(F::d4 d) { return (F::d4)((F::q4)d & 0xFFFFFFFFE0000000ull); }
PS2_VU_INLINE N nload(const std::uint8_t *q) {
    v4u v;
    std::memcpy(&v, q, 16);
    return N(v);
}
PS2_VU_INLINE N vload(const N &f) { return f; }
PS2_VU_INLINE void vstore(N &f, const N &x) { f = x; }
template <int lane>
PS2_VU_INLINE N xbc(const N &f) {
    return N(__builtin_shufflevector(f.w, f.w, lane, lane, lane, lane), __builtin_shufflevector(f.d, f.d, lane, lane, lane, lane));
}
PS2_VU_INLINE N xyzx(const N &f) { return N(__builtin_shufflevector(f.w, f.w, 1, 2, 0, 3), __builtin_shufflevector(f.d, f.d, 1, 2, 0, 3)); }
PS2_VU_INLINE N xzxy(const N &f) { return N(__builtin_shufflevector(f.w, f.w, 2, 0, 1, 3), __builtin_shufflevector(f.d, f.d, 2, 0, 1, 3)); }
PS2_VU_INLINE N nsplat(std::uint32_t x) { return N(vuops::vsplat(x)); }
PS2_VU_INLINE N xsel(const N &old, const N &now, v4u mask) { return xpick(now, old, (vuops::v4i)mask); }
PS2_VU_INLINE N xadd(const N &a, const N &b) { return plain(trim(vu::wide::sum(a.d, b.d))); }
PS2_VU_INLINE N xsub(const N &a, const N &b) { return plain(trim(vu::wide::sum(a.d, (F::d4)((F::q4)b.d ^ kSign64)))); }
PS2_VU_INLINE N xmul(const N &a, const N &b) { return plain(trim(a.d * b.d)); }
PS2_VU_INLINE N xmadd(const N &acc, const N &a, const N &b) { return plain(trim(vu::wide::sum(acc.d, trim(a.d * b.d)))); }
PS2_VU_INLINE N xmsub(const N &acc, const N &a, const N &b) { return plain(trim(vu::wide::sum(acc.d, (F::d4)((F::q4)trim(a.d * b.d) ^ kSign64)))); }
PS2_VU_INLINE N vmax(const N &a, const N &b) { return xpick(a, b, vuops::vorder(a.w) >= vuops::vorder(b.w)); }
PS2_VU_INLINE N vmin(const N &a, const N &b) { return xpick(a, b, vuops::vorder(a.w) <= vuops::vorder(b.w)); }
PS2_VU_INLINE N vabs(const N &a) { return xabs(a); }
PS2_VU_INLINE v4u xftoi(const N &x, int fraction) { return to_fixed(x.d, fraction); }
PS2_VU_INLINE N xitof(const N &x, int fraction) { return plain(from_fixed(x.w, fraction)); }

// vuops::clip_value and vuops::vflags, the lanes tested at once.
PS2_VU_INLINE std::uint32_t clip0(const Vu0Regs &r, v4u s, std::uint32_t w) {
    const std::uint32_t mag = w & fp::kAbs, least = 0x7FFFFFu;  // denormals are zero on both sides
    const v4u out = (v4u)((vuops::v4i)(s & fp::kAbs) > (vuops::v4i)vuops::vsplat(mag > least ? mag : least));
    const v4u above{1u, 4u, 16u, 0u}, below{2u, 8u, 32u, 0u};
    return ((r.clip << 6) | __builtin_reduce_or(out & vuops::vsel(above, below, (v4u)((vuops::v4i)s >> 31)))) & 0xFFFFFFu;
}
PS2_VU_INLINE void flags0(Vu0Regs &r, v4u x, unsigned dest) {
#ifdef __SSE2__
    static constexpr std::uint8_t kReversed[16] = {0, 8, 4, 12, 2, 10, 6, 14, 1, 9, 5, 13, 3, 11, 7, 15};
    const auto bits = [dest](v4u m) -> std::uint32_t { return kReversed[__builtin_ia32_movmskps((vuops::v4f)m)] & dest; };
    const std::uint32_t z = bits((v4u)((x & 0x7F800000u) == 0u)), s = bits(x), o = bits((v4u)((x & fp::kAbs) == fp::kAbs));
    r.mac = z | (s << 4) | (o << 12);
    const std::uint32_t now = (z ? 0x1u : 0u) | (s ? 0x2u : 0u) | (o ? 0x8u : 0u);
    r.status = (r.status & 0xFF0u) | now | (now << 6);
#else
    vuops::vflags(r, x, dest);
#endif
}

// vuops::LazyFlags on the binary64 form: z, s and o are the lanes' smallest magnitude, their signs, their largest magnitude.
struct LazyFlags0 {
    F::d4 least{1., 1., 1., 1.}, most{};
    F::q4 signs{}, zeros{};
    v4u last{};
    std::uint32_t dest = 0;
    bool pending = false;

    PS2_VU_INLINE void add(const F &x, unsigned d) {
        const F::q4 on{d & 8u ? ~0ull : 0ull, d & 4u ? ~0ull : 0ull, d & 2u ? ~0ull : 0ull, d & 1u ? ~0ull : 0ull};
        const F::d4 one{1., 1., 1., 1.};
        const F::q4 some = (F::q4)x.d & on;
        const F::d4 mag = (F::d4)((some & ~kSign64) | ((F::q4)one & ~on));
        signs |= some;
        least = mag < least ? mag : least;
        most = mag > most ? mag : most;
        last = x.w;
        dest = d;
        pending = true;
    }
    // In the range of N no result is the largest number.
    PS2_VU_INLINE void add(const N &x, unsigned d) {
        const F::q4 on{d & 8u ? ~0ull : 0ull, d & 4u ? ~0ull : 0ull, d & 2u ? ~0ull : 0ull, d & 1u ? ~0ull : 0ull};
        zeros |= (F::q4)(x.d == F::d4{}) & on;
        signs |= (F::q4)x.d & on;
        last = x.w;
        dest = d;
        pending = true;
    }
    PS2_VU_INLINE void flush(Vu0Regs &r) {
        if (!pending) return;
        pending = false;
        flags0(r, last, dest);
        constexpr double kLargest = 0x1.FFFFFEp128;
        const F::d4 top = {kLargest, kLargest, kLargest, kLargest};
        const std::uint32_t sticky = (__builtin_reduce_or((F::q4)(least == F::d4{}) | zeros) ? 0x1u : 0u) | (__builtin_reduce_or(signs & kSign64) ? 0x2u : 0u) |
                                     (__builtin_reduce_or((F::q4)(most == top)) ? 0x8u : 0u);
        r.status |= sticky << 6;
        least = F::d4{1., 1., 1., 1.};
        most = F::d4{};
        signs = zeros = F::q4{};
    }
};

// VU0 data memory: 256 qwords. Addresses past it wrap, as in the interpreter.
PS2_VU_INLINE std::uint8_t *qword0(std::uint8_t *mem, std::uint32_t index) { return mem + (index & 255u) * 16u; }

PS2_ISA_END
}
