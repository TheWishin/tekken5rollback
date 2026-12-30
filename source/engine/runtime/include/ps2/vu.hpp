// Modified by the Rollback project on 2026-12-30. Based on Tekken 5 Native Recomp v0.2.0 patches 0019,0037 to ps2-web-recomp (Apache-2.0).
#pragma once

#include "cpu.hpp"
#include "fpu.hpp"

#include <cstdint>

namespace ps2::vu {
#ifdef PS2_COP2_CHECK
void cop2_check(unsigned op, unsigned dest, bool same, const Reg128 &s, const Reg128 &t);
#endif
PS2_ISA_BEGIN

inline bool lane(unsigned dest, int i) { return dest & (8u >> i); }

template <typename F>
inline void apply(Vu0Regs &v, unsigned dest, unsigned fd, F f) {
    Reg128 r = v.vf[fd];
    for (int i = 0; i < 4; ++i)
        if (lane(dest, i)) r.w[i] = f(i);
    if (fd) v.vf[fd] = r;
}

// A zero or maximum result alone cannot distinguish an exact value from
// underflow or saturation. Carry the final operation's range masks to MAC.
struct RangeFlags {
    u32x4 under{}, over{};
};

inline void macro_flags(Vu0Regs &v, const Reg128 &r, unsigned dest, const RangeFlags &range) {
    std::uint32_t mac = 0;
    for (int i = 0; i < 4; ++i) {
        if (!lane(dest, i)) continue;
        const std::uint32_t bit = 3u - static_cast<std::uint32_t>(i);
        const std::uint32_t x = r.w[i];
        if (!(x & 0x7F800000u)) mac |= 1u << bit;
        if (x & 0x80000000u) mac |= 1u << (bit + 4);
        if (range.under[i]) mac |= 1u << (bit + 8);
        if (range.over[i]) mac |= 1u << (bit + 12);
    }
    v.mac = mac;
    std::uint32_t status = v.status & 0xFF0u;
    if (mac & 0x000Fu) status |= 0x1u;
    if (mac & 0x00F0u) status |= 0x2u;
    if (mac & 0x0F00u) status |= 0x4u;
    if (mac & 0xF000u) status |= 0x8u;
    status |= (status & 0xFu) << 6;
    v.status = (status & ~0x30u) | (v.status & 0x30u);
}

// COP2 arithmetic. reference() is the PS2 number format written plainly on integers; vector() gives the same bits four
// lanes at a time. It uses binary64 only where the result is exact whatever the host's rounding mode (a product of two
// 24-bit significands has 48 bits, and a sum is aligned and cut first as the PS2 does), then cuts the bit pattern.
// PS2_COP2_REFERENCE builds with the plain one; PS2_COP2_CHECK runs both, compares them and counts the operations.
enum class Op : unsigned { Add, Sub, Mul, Madd, Msub };

template <Op op>
inline Reg128 reference(const Reg128 &old, const Reg128 &acc, const Reg128 &s, const Reg128 &t, unsigned dest, RangeFlags *range = nullptr) {
    Reg128 r = old;
    for (int i = 0; i < 4; ++i) {
        if (!lane(dest, i)) continue;
        constexpr bool accumulate = op == Op::Madd || op == Op::Msub;
        auto a = accumulate ? acc.w[i] : s.w[i];
        auto b = accumulate ? fp::mul(s.w[i], t.w[i]) : t.w[i];
        if constexpr (op == Op::Sub || op == Op::Msub) b ^= fp::kSign;
        r.w[i] = op == Op::Mul ? fp::mul(a, b) : fp::add(a, b);
        if (!range) continue;
        const auto mag = r.w[i] & fp::kAbs;
        if constexpr (op == Op::Mul) {
            const auto product = std::uint64_t{fp::mantissa(a)} * fp::mantissa(b);
            range->under[i] = 0u - (!mag && fp::exponent(a) && fp::exponent(b));
            range->over[i] = 0u - (fp::exponent(a) + fp::exponent(b) + (product >> 47) > 255 + 127);
        } else {
            // Equal opposite magnitudes cancel exactly. Only a carry out
            // of exponent 255 can overflow the aligned addition.
            const bool same_sign = !((a ^ b) & fp::kSign);
            a = fp::flush(a) & fp::kAbs;
            b = fp::flush(b) & fp::kAbs;
            if (a < b) std::swap(a, b);
            range->under[i] = 0u - (!mag && a != b);
            const auto d = fp::exponent(a) - fp::exponent(b);
            range->over[i] = 0u - (same_sign && fp::exponent(a) == 255 && d < 24 &&
                                    fp::mantissa(a) + (fp::mantissa(b) >> d) >= 0x1000000u);
        }
    }
    return r;
}

namespace wide {
typedef std::uint32_t u4 __attribute__((vector_size(16)));
typedef std::int32_t s4 __attribute__((vector_size(16)));
typedef std::uint64_t q4 __attribute__((vector_size(32)));
typedef double d4 __attribute__((vector_size(32)));

struct D {
    d4 v;
};

inline u4 get(const Reg128 &r) {
    u4 v;
    __builtin_memcpy(&v, &r, 16);
    return v;
}
inline u4 all(std::uint32_t x) { return u4{x, x, x, x}; }
inline u4 select(u4 a, u4 b, u4 mask) { return (a & ~mask) | (b & mask); }

// PS2 single -> binary64: exact, exponent 255 included; denormals are zero.
__attribute__((always_inline)) inline D widen(u4 x) {
#ifdef __AVX2__
    // The sign goes along with the sign extension: exponent and fraction to their places, the bias, and nothing but the
    // sign where the exponent is 0.
    typedef std::int64_t w4 __attribute__((vector_size(32)));
    const q4 at = ((q4)__builtin_convertvector((s4)x, w4) << 29) & 0x8FFFFFFFE0000000ull;
    const q4 zero = (q4)((at & 0x0FF0000000000000ull) == 0u);
    return {(d4)((at + (896ull << 52)) & ~(zero >> 1))};
#endif
    const u4 mag = x & fp::kAbs;
    const u4 normal = (u4)((s4)mag > (s4)all(0x7FFFFFu));
    const q4 m = __builtin_convertvector(mag & normal, q4) << 29;
    const q4 bias = __builtin_convertvector(normal & 896u, q4) << 52;
    const q4 sign = __builtin_convertvector(x & fp::kSign, q4) << 32;
    return {(d4)((m + bias) | sign)};
}

// |r| -> PS2 magnitude, cut. Below 2^-126 it is zero; from 2^129 on it is the largest number.
__attribute__((always_inline)) inline u4 narrow(D r, RangeFlags *range) {
    const q4 bits = (q4)r.v & 0x7FFFFFFFFFFFFFFFull;
    const u4 high = __builtin_convertvector(bits >> 32, u4);  // the exponent decides: no 64-bit comparison
    const u4 mag = __builtin_convertvector(bits >> 29, u4) - 0xC0000000u;  // the low 32 bits of (bits >> 29) - (896 << 23)
    const u4 small = (u4)((s4)high < (s4)all(0x38100000u));
    const u4 over = (u4)((s4)high >= (s4)all(0x48000000u));
    if (range) {
        // All nonzero intermediate values are normal binary64 numbers.
        range->under = small & (u4)(high != 0u);
        range->over = over;
    }
    return (mag & ~small & ~over) | (over & fp::kAbs);
}

__attribute__((always_inline)) inline u4 mul(u4 a, u4 b, RangeFlags *range = nullptr) {
    return narrow({widen(a).v * widen(b).v}, range) | ((a ^ b) & fp::kSign);
}

__attribute__((always_inline)) inline u4 add(u4 a, u4 b, RangeFlags *range = nullptr) {  // nullptr: the VU0 microprograms (vu0_ops.hpp) keep their own flags
    const u4 ma = a & fp::kAbs, mb = b & fp::kAbs;
    const u4 swap = (u4)((s4)mb > (s4)ma);
    const u4 big = select(a, b, swap), little = select(b, a, swap);
    const u4 d = ((big & fp::kAbs) >> 23) - ((little & fp::kAbs) >> 23);
    // One guard bit: the PS2 drops the d - 1 low bits of the smaller operand before adding. Beyond 24 nothing is left.
#ifdef __AVX2__
    const u4 unit = all(1u) << (select(d - 1u, all(0), (u4)(d == 0u)) & 31u);
#else  // no shift by lane in SSE: 2^n through the exponent of a float
    const u4 n = select(d - 1u, all(0), (u4)(d == 0u)) & 31u;
    typedef float f4 __attribute__((vector_size(16)));
    const u4 unit = (u4)__builtin_convertvector((f4)((select(n, all(24), (u4)((s4)n > (s4)all(24))) + 127u) << 23), s4);
#endif
    const u4 keep = (0u - unit) & (u4)((s4)d < (s4)all(25));
    const D sum{widen(big).v + widen((little & keep) | (little & fp::kSign)).v};
    const u4 mag = narrow(sum, range);
    // The sign is the larger operand's. An exact zero is negative only for (-0) + (-0).
    const u4 nothing = (u4)__builtin_convertvector((q4)(sum.v == d4{}), u4);
    return mag | (select(big, a & b, nothing) & fp::kSign);
}

// The same two operations on values that stay binary64 (what widen() gives, and every result of cut()).
inline constexpr std::uint64_t kSign64 = 0x8000000000000000ull;
typedef std::int64_t l4 __attribute__((vector_size(32)));

// Any binary64 result -> the PS2's number: cut to 24 bits, zero below 2^-126, the largest number from 2^129 on.
__attribute__((always_inline)) inline d4 cut(d4 r) {
    constexpr double kLargest = 0x1.FFFFFEp128, kSmallest = 0x1p-126;
    const d4 top = {kLargest, kLargest, kLargest, kLargest}, least = {kSmallest, kSmallest, kSmallest, kSmallest};
    d4 m = (d4)((q4)r & 0x7FFFFFFFE0000000ull);
    m = m < top ? m : top;
    return (d4)(((q4)m & (q4)(m >= least)) | ((q4)r & kSign64));
}

// The sum before the cut. One guard bit, as in add(): of the smaller operand the bits below half a unit of the larger
// one's last place are dropped first. A distance of 0 or 1 drops nothing (bits 0..28 are zero), from 25 on nothing is left.
__attribute__((always_inline)) inline d4 sum(d4 a, d4 b) {
    const d4 ma = (d4)((q4)a & ~kSign64), mb = (d4)((q4)b & ~kSign64);
    const auto swap = mb > ma;
    const d4 big = swap ? b : a, little = swap ? a : b;
    const q4 e = (((q4)big & ~kSign64) >> 52) - (((q4)little & ~kSign64) >> 52);
    const q4 far = (q4)((l4)e > (l4){24, 24, 24, 24}), all_bits = q4{0u, 0u, 0u, 0u} - (1ull << 28);
#ifdef __AVX2__
    const q4 keep = (q4)__builtin_ia32_psllv4di((l4)all_bits, (l4)e) & ~far;  // a count of 64 and more gives zero
#else
    const q4 keep = (all_bits << (e & ~far)) & ~far;
#endif
    return big + (d4)((q4)little & keep);
}
}

template <Op op>
__attribute__((always_inline)) inline Reg128 vector(const Reg128 &old, const Reg128 &acc, const Reg128 &s, const Reg128 &t, unsigned dest, RangeFlags *range = nullptr) {
    using namespace wide;
    const u4 a = get(s), b = get(t);
    u4 r;
    if constexpr (op == Op::Mul) r = mul(a, b, range);
    else {
        d4 x = widen(a).v, y = widen(b).v;
        if constexpr (op == Op::Madd || op == Op::Msub) {
            y = cut(x * y);
            x = widen(get(acc)).v;
        }
        if constexpr (op == Op::Sub || op == Op::Msub) y = (d4)((q4)y ^ kSign64);
        const D total{sum(x, y)};
        r = narrow(total, range) | (__builtin_convertvector((q4)total.v >> 32, u4) & fp::kSign);
    }
    const u4 mask{dest & 8u ? ~0u : 0u, dest & 4u ? ~0u : 0u, dest & 2u ? ~0u : 0u, dest & 1u ? ~0u : 0u};
    r = select(get(old), r, mask);
    Reg128 out;
    __builtin_memcpy(&out, &r, 16);
    return out;
}

// macro_flags() with the four lanes tested at once.
__attribute__((always_inline)) inline void vector_flags(Vu0Regs &v, const Reg128 &r, unsigned dest, const RangeFlags &range) {
#ifdef __SSE2__
    using namespace wide;
    static constexpr std::uint8_t kReversed[16] = {0, 8, 4, 12, 2, 10, 6, 14, 1, 9, 5, 13, 3, 11, 7, 15};
    typedef float f4 __attribute__((vector_size(16)));
    const auto bits = [dest](u4 m) -> std::uint32_t { return kReversed[__builtin_ia32_movmskps((f4)m)] & dest; };
    const u4 x = get(r), mag = x & fp::kAbs;
    const std::uint32_t z = bits((u4)((s4)mag < (s4)all(0x800000u))), s = bits(x);
    const std::uint32_t u = bits(range.under), o = bits(range.over);
    v.mac = z | (s << 4) | (u << 8) | (o << 12);
    std::uint32_t status = (v.status & 0xFF0u) | (z ? 1u : 0u) | (s ? 2u : 0u) | (u ? 4u : 0u) | (o ? 8u : 0u);
    status |= (status & 0xFu) << 6;
    v.status = (status & ~0x30u) | (v.status & 0x30u);
#else
    macro_flags(v, r, dest, range);
#endif
}

template <Op op>
__attribute__((always_inline)) inline Reg128 compute(Vu0Regs &v, const Reg128 &old, const Reg128 &s, const Reg128 &t, unsigned dest) {
    RangeFlags range;
#if defined(PS2_COP2_REFERENCE)
    const Reg128 r = reference<op>(old, v.acc, s, t, dest, &range);
    macro_flags(v, r, dest, range);
#elif defined(PS2_COP2_CHECK)
    const std::uint32_t status = v.status;
    const Reg128 fast = vector<op>(old, v.acc, s, t, dest, &range);
    vector_flags(v, fast, dest, range);
    const std::uint32_t mac = v.mac, fast_status = v.status;
    v.status = status;
    const Reg128 r = reference<op>(old, v.acc, s, t, dest, &range);
    macro_flags(v, r, dest, range);
    cop2_check(static_cast<unsigned>(op), dest, r.d[0] == fast.d[0] && r.d[1] == fast.d[1] && mac == v.mac && fast_status == v.status, s, t);
#else
    const Reg128 r = vector<op>(old, v.acc, s, t, dest, &range);
    vector_flags(v, r, dest, range);
#endif
    return r;
}

template <Op op>
inline void to_vf(Vu0Regs &v, unsigned dest, unsigned fd, const Reg128 &s, const Reg128 &t) {
    const Reg128 r = compute<op>(v, v.vf[fd], s, t, dest);
    if (fd) v.vf[fd] = r;
}
template <Op op>
inline void to_acc(Vu0Regs &v, unsigned dest, const Reg128 &s, const Reg128 &t) {
    v.acc = compute<op>(v, v.acc, s, t, dest);
}

inline Reg128 splat(std::uint32_t t) {
    Reg128 r;
    r.w[0] = r.w[1] = r.w[2] = r.w[3] = t;
    return r;
}
// (y, z, x): the operands of the outer product.
inline Reg128 rotated(const Reg128 &s, int x, int y, int z) {
    Reg128 r;
    r.w[0] = s.w[x];
    r.w[1] = s.w[y];
    r.w[2] = s.w[z];
    r.w[3] = 0;
    return r;
}

inline void add(Vu0Regs &v, unsigned dest, unsigned fd, unsigned fs, unsigned ft) { to_vf<Op::Add>(v, dest, fd, v.vf[fs], v.vf[ft]); }
inline void addbc(Vu0Regs &v, unsigned dest, unsigned fd, unsigned fs, std::uint32_t t) { to_vf<Op::Add>(v, dest, fd, v.vf[fs], splat(t)); }
inline void sub(Vu0Regs &v, unsigned dest, unsigned fd, unsigned fs, unsigned ft) { to_vf<Op::Sub>(v, dest, fd, v.vf[fs], v.vf[ft]); }
inline void subbc(Vu0Regs &v, unsigned dest, unsigned fd, unsigned fs, std::uint32_t t) { to_vf<Op::Sub>(v, dest, fd, v.vf[fs], splat(t)); }
inline void mul(Vu0Regs &v, unsigned dest, unsigned fd, unsigned fs, unsigned ft) { to_vf<Op::Mul>(v, dest, fd, v.vf[fs], v.vf[ft]); }
inline void mulbc(Vu0Regs &v, unsigned dest, unsigned fd, unsigned fs, std::uint32_t t) { to_vf<Op::Mul>(v, dest, fd, v.vf[fs], splat(t)); }
inline void madd(Vu0Regs &v, unsigned dest, unsigned fd, unsigned fs, unsigned ft) { to_vf<Op::Madd>(v, dest, fd, v.vf[fs], v.vf[ft]); }
inline void maddbc(Vu0Regs &v, unsigned dest, unsigned fd, unsigned fs, std::uint32_t t) { to_vf<Op::Madd>(v, dest, fd, v.vf[fs], splat(t)); }
inline void msub(Vu0Regs &v, unsigned dest, unsigned fd, unsigned fs, unsigned ft) { to_vf<Op::Msub>(v, dest, fd, v.vf[fs], v.vf[ft]); }
inline void msubbc(Vu0Regs &v, unsigned dest, unsigned fd, unsigned fs, std::uint32_t t) { to_vf<Op::Msub>(v, dest, fd, v.vf[fs], splat(t)); }

inline void max(Vu0Regs &v, unsigned dest, unsigned fd, unsigned fs, unsigned ft) {
    apply(v, dest, fd, [&](int i) { return fp::max(v.vf[fs].w[i], v.vf[ft].w[i]); });
}
inline void maxbc(Vu0Regs &v, unsigned dest, unsigned fd, unsigned fs, std::uint32_t t) {
    apply(v, dest, fd, [&](int i) { return fp::max(v.vf[fs].w[i], t); });
}
inline void mini(Vu0Regs &v, unsigned dest, unsigned fd, unsigned fs, unsigned ft) {
    apply(v, dest, fd, [&](int i) { return fp::min(v.vf[fs].w[i], v.vf[ft].w[i]); });
}
inline void minibc(Vu0Regs &v, unsigned dest, unsigned fd, unsigned fs, std::uint32_t t) {
    apply(v, dest, fd, [&](int i) { return fp::min(v.vf[fs].w[i], t); });
}

inline void adda(Vu0Regs &v, unsigned dest, unsigned fs, unsigned ft) { to_acc<Op::Add>(v, dest, v.vf[fs], v.vf[ft]); }
inline void addabc(Vu0Regs &v, unsigned dest, unsigned fs, std::uint32_t t) { to_acc<Op::Add>(v, dest, v.vf[fs], splat(t)); }
inline void suba(Vu0Regs &v, unsigned dest, unsigned fs, unsigned ft) { to_acc<Op::Sub>(v, dest, v.vf[fs], v.vf[ft]); }
inline void subabc(Vu0Regs &v, unsigned dest, unsigned fs, std::uint32_t t) { to_acc<Op::Sub>(v, dest, v.vf[fs], splat(t)); }
inline void mula(Vu0Regs &v, unsigned dest, unsigned fs, unsigned ft) { to_acc<Op::Mul>(v, dest, v.vf[fs], v.vf[ft]); }
inline void mulabc(Vu0Regs &v, unsigned dest, unsigned fs, std::uint32_t t) { to_acc<Op::Mul>(v, dest, v.vf[fs], splat(t)); }
inline void madda(Vu0Regs &v, unsigned dest, unsigned fs, unsigned ft) { to_acc<Op::Madd>(v, dest, v.vf[fs], v.vf[ft]); }
inline void maddabc(Vu0Regs &v, unsigned dest, unsigned fs, std::uint32_t t) { to_acc<Op::Madd>(v, dest, v.vf[fs], splat(t)); }
inline void msuba(Vu0Regs &v, unsigned dest, unsigned fs, unsigned ft) { to_acc<Op::Msub>(v, dest, v.vf[fs], v.vf[ft]); }
inline void msubabc(Vu0Regs &v, unsigned dest, unsigned fs, std::uint32_t t) { to_acc<Op::Msub>(v, dest, v.vf[fs], splat(t)); }

inline void opmula(Vu0Regs &v, unsigned fs, unsigned ft) { to_acc<Op::Mul>(v, 14u, rotated(v.vf[fs], 1, 2, 0), rotated(v.vf[ft], 2, 0, 1)); }
inline void opmsub(Vu0Regs &v, unsigned fd, unsigned fs, unsigned ft) { to_vf<Op::Msub>(v, 14u, fd, rotated(v.vf[fs], 1, 2, 0), rotated(v.vf[ft], 2, 0, 1)); }

inline void abs(Vu0Regs &v, unsigned dest, unsigned ft, unsigned fs) {
    apply(v, dest, ft, [&](int i) { return v.vf[fs].w[i] & fp::kAbs; });
}
inline void move(Vu0Regs &v, unsigned dest, unsigned ft, unsigned fs) {
    apply(v, dest, ft, [&](int i) { return v.vf[fs].w[i]; });
}
inline void mr32(Vu0Regs &v, unsigned dest, unsigned ft, unsigned fs) {
    const Reg128 s = v.vf[fs];
    apply(v, dest, ft, [&](int i) { return s.w[(i + 1) & 3]; });
}
inline void ftoi(Vu0Regs &v, unsigned dest, unsigned ft, unsigned fs, int fraction) {
    apply(v, dest, ft, [&](int i) { return fp::to_fixed(v.vf[fs].w[i], fraction); });
}
inline void itof(Vu0Regs &v, unsigned dest, unsigned ft, unsigned fs, int fraction) {
    apply(v, dest, ft, [&](int i) { return fp::from_fixed(v.vf[fs].sw[i], fraction); });
}

inline void clip(Vu0Regs &v, unsigned fs, unsigned ft) {
    const std::int32_t w = fp::key(v.vf[ft].w[3] & fp::kAbs);
    std::uint32_t flags = 0;
    for (int i = 0; i < 3; ++i) {
        const std::int32_t x = fp::key(v.vf[fs].w[i]);
        if (x > w) flags |= 1u << (i * 2);
        if (x < -w) flags |= 2u << (i * 2);
    }
    v.clip = ((v.clip << 6) | flags) & 0xFFFFFFu;
}

inline void div(Vu0Regs &v, std::uint32_t s, std::uint32_t t) {
    const fp::Result r = fp::div(s, t);
    v.q = r.value;
    v.status = (v.status & ~0x30u) | (r.invalid ? 0x20u : 0u);
}
inline void sqrt(Vu0Regs &v, std::uint32_t t) { v.q = fp::sqrt(t); }
inline void rsqrt(Vu0Regs &v, std::uint32_t s, std::uint32_t t) {
    const fp::Result r = fp::rsqrt(s, t);
    v.q = r.value;
    v.status = (v.status & ~0x30u) | (r.invalid ? 0x20u : 0u);
}

inline void mfir(Vu0Regs &v, unsigned dest, unsigned ft, unsigned is) {
    const std::uint32_t value = static_cast<std::uint32_t>(static_cast<std::int32_t>(static_cast<std::int16_t>(v.vi[is])));
    apply(v, dest, ft, [&](int) { return value; });
}

inline void set_vi(Vu0Regs &v, unsigned index, std::uint32_t value) {
    if (index) v.vi[index] = static_cast<std::uint16_t>(value);
}

inline std::uint32_t rand_next(std::uint32_t r) {
    const std::uint32_t bit = ((r >> 4) ^ (r >> 22)) & 1u;
    return ((r << 1) | bit) & 0x7FFFFFu;
}

PS2_ISA_END
}
