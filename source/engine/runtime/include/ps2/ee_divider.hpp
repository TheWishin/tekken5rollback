// SPDX-License-Identifier: GPL-3.0-or-later
// The divide and root unit of the EE's FPU (DIV.S, SQRT.S, RSQRT.S).
//
// The console works out one digit (-1, 0 or 1) per step, keeps the remainder as a sum and a carry word and picks the
// next digit from an estimate of it. It does not correct the last remainder, so a result is the cut-off quotient or
// one step above it. Cutting off is not enough: Tekken Tag Tournament takes a texture's size from log(width) / log(2),
// which cut off gives 5 for 64 and 6 for 128, and every light effect showed a quarter of its picture.
//
// The digit rule follows TellowKrinkle's description of the unit for the PCSX2 project (GPL-3.0-or-later). Checked
// against the console results published in ps2autotests (tests/cpu/ee_fpu), some of them in tests/ee/fpu.cpp.
#pragma once

#include "fpu.hpp"

#include <cstdint>

namespace ps2::fp {
PS2_ISA_BEGIN

// The estimate of the remainder that the next digit is taken from (the binary point is between bits 24 and 25).
inline std::int32_t estimate(std::uint32_t sum, std::uint32_t carry) {
    return static_cast<std::int32_t>(((sum & 0xFF000000u) + carry) | (sum & 0x00FFFFFFu));
}

// 25 digits of a / b, both mantissas with the leading one at bit 23. The masks stand for the digit: `pos` is all ones
// for 1, `neg` for -1. After a 0 the estimate looks at the words as they were, not at their sum without a divisor.
inline std::uint32_t quotient_digits(std::uint32_t a, std::uint32_t b) {
    b <<= 2;
    std::uint32_t sum = a << 2, carry = 0, quotient = 0;
    std::uint32_t pos = ~0u, neg = 0;  // the first digit is always 1
    for (int i = 0; i < 25; ++i) {
        quotient = quotient * 2 - pos + neg;
        const std::uint32_t any = pos | neg, add = (~b & pos) | (b & neg);
        carry -= pos;
        const std::uint32_t half = sum ^ carry;
        const std::uint32_t next_sum = half ^ add, next_carry = ((half & add) | (sum & carry)) << 1;
        const std::int32_t t = estimate(sum ^ ((sum ^ next_sum) & any), carry ^ ((carry ^ next_carry) & any));
        pos = static_cast<std::uint32_t>((0x7FFFFF - t) >> 31);
        neg = static_cast<std::uint32_t>((t + 0x1000000) >> 31);
        sum = next_sum << 1;
        carry = next_carry << 1;
    }
    return quotient;
}

// 25 digits of the root of x (leading one of the result at bit 25).
inline std::uint32_t root_digits(std::uint32_t x) {
    std::uint32_t sum = mantissa(x) << ((x & 0x800000u) ? 1 : 2), carry = 0, root = 0;
    std::uint32_t pos = ~0u, neg = 0;
    for (int i = 0; i < 25; ++i) {
        const std::uint32_t step = neg - pos;
        const std::uint32_t adjust = root + (step << (24 - i));
        root += step << (25 - i);
        const std::uint32_t any = pos | neg, add = (~adjust & pos) | (adjust & neg);
        carry -= pos;
        const std::uint32_t half = sum ^ carry;
        const std::uint32_t next_sum = half ^ add, next_carry = ((half & add) | (sum & carry)) << 1;
        const std::int32_t t = estimate(sum ^ ((sum ^ next_sum) & any), carry ^ ((carry ^ next_carry) & any));
        pos = static_cast<std::uint32_t>((0x7FFFFF - t) >> 31);
        neg = static_cast<std::uint32_t>((t + 0x1000000) >> 31);
        sum = next_sum << 1;
        carry = next_carry << 1;
    }
    return root;
}

// a and b are neither zero nor denormal. The digits are worked out one by one only where they can matter: an exact
// quotient is exact on the console too, and of a quotient with 25 bits the last one is dropped.
inline std::uint32_t ee_quotient(std::uint32_t a, std::uint32_t b) {
    const std::uint32_t sign = (a ^ b) & kSign;
    const std::uint32_t ma = mantissa(a), mb = mantissa(b);
    const int e = static_cast<int>(exponent(a)) - static_cast<int>(exponent(b)) + 126;
    const std::uint64_t n = static_cast<std::uint64_t>(ma) << 24;
    const auto cut = static_cast<std::uint32_t>(static_cast<double>(n) / static_cast<double>(mb));
    const bool exact = static_cast<std::uint64_t>(cut) * mb == n;
    if (cut >> 24) return pack(sign, e + 1, (exact || !(cut & 1u) ? cut : quotient_digits(ma, mb)) >> 1);
    return pack(sign, e, exact ? cut : quotient_digits(ma, mb));
}

inline Result ee_div(std::uint32_t a, std::uint32_t b) {
    a = flush(a);
    b = flush(b);
    const std::uint32_t sign = (a ^ b) & kSign;
    if (!(b & kAbs)) return {sign | kAbs, true};
    if (!(a & kAbs)) return {sign, false};
    return {ee_quotient(a, b), false};
}

inline std::uint32_t ee_sqrt(std::uint32_t a) {
    a = flush(a) & kAbs;
    if (!a) return 0;
    return (((exponent(a) + 127u) >> 1) << 23) | ((root_digits(a) >> 2) & 0x7FFFFFu);
}

inline Result ee_rsqrt(std::uint32_t a, std::uint32_t b) {
    a = flush(a);
    b = flush(b) & kAbs;
    if (!b) return {(a & kSign) | kAbs, true};
    if (!(a & kAbs)) return {a & kSign, false};
    return {ee_quotient(a, ee_sqrt(b)), false};
}

PS2_ISA_END
}
