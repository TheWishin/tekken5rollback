// SPDX-License-Identifier: GPL-3.0-or-later
// The two-form vector register of the translated VU0 programs (ps2/vu0_ops.hpp, F) against vu::wide and vuops::LazyFlags,
// bit for bit: chains of operations on random patterns, with the exponents close together, at the ends, or anywhere.
// Then N, the form for numbers in Range, against F, and the conversions, CLIP and the flags against the lane by lane code.
//   clang++ -std=c++20 -O2 -ffp-contract=off [-march=x86-64-v3] -I engine/runtime/include tests/vu/wide_test.cpp
#include "ps2/vu0_ops.hpp"

#include <cstdio>
#include <cstdlib>

using namespace ps2;
using vuops::v4u;

namespace {
std::uint64_t g_state = 0x9E3779B97F4A7C15ull;
std::uint32_t rnd() {
    g_state ^= g_state << 13;
    g_state ^= g_state >> 7;
    g_state ^= g_state << 17;
    return static_cast<std::uint32_t>(g_state >> 16);
}
std::uint32_t value(std::uint32_t middle) {
    const std::uint32_t how = rnd() & 15u, r = rnd();
    std::uint32_t mantissa = r & 0x7FFFFFu, e = (rnd() >> 8) & 255u;
    if (how < 10) e = (middle + rnd() % 53u - 26u) & 255u;
    else if (how == 10) e = rnd() & 1u ? 255u - (rnd() & 3u) : rnd() & 3u;
    else if (how == 11) return r & 0x80000000u;
    if ((rnd() & 7u) == 0) mantissa = rnd() & 1u ? 0x7FFFFFu : 0u;
    if ((rnd() & 7u) == 0) mantissa = 1u << (rnd() % 23u);
    return (r & 0x80000000u) | (e << 23) | mantissa;
}
v4u values(std::uint32_t middle) { return v4u{value(middle), value(middle), value(middle), value(middle)}; }
bool same(v4u a, v4u b) { return !__builtin_reduce_or(a ^ b); }

std::uint64_t g_bad = 0;
void check(const char *what, v4u want, const vuops0::F &got) {
    const v4u again = vuops0::pack(got.d), flushed = vuops0::pack(vuops0::F(want).d);
    if (same(want, got.w) && same(again, flushed)) return;
    if (++g_bad > 10) return;
    std::printf("%s: want %08X %08X %08X %08X got %08X %08X %08X %08X (binary64 form %08X %08X %08X %08X)\n", what, want[0], want[1], want[2], want[3], got.w[0], got.w[1], got.w[2], got.w[3],
                again[0], again[1], again[2], again[3]);
}

void check(const char *what, const vuops0::F &want, const vuops0::N &got) { check(what, want.w, vuops0::F(got.w, got.d)); }

// Zero or in [2^-36, 2^44), the ends included.
v4u near_values() {
    v4u v{};
    for (int i = 0; i < 4; ++i) {
        const std::uint32_t r = rnd(), how = rnd() & 15u, mantissa = how < 4 ? (how & 1u ? 0x7FFFFFu : 0u) : r & 0x7FFFFFu;
        v[i] = how == 15u ? r & 0x80000000u : (r & 0x80000000u) | ((91u + (how & 4u ? rnd() % 80u : 20u + rnd() % 40u)) << 23) | mantissa;
    }
    return v;
}

template <class T>
void conversions(v4u a, v4u b) {
    using namespace vuops0;
    const T ta(a), tb(b);
    v4u high{}, low{}, fixed[4], number[4];
    static constexpr int kFraction[4] = {0, 4, 12, 15};
    for (int i = 0; i < 4; ++i) {
        const std::int64_t x = fp::key(a[i]), y = fp::key(b[i]);
        high[i] = x >= y ? a[i] : b[i], low[i] = x <= y ? a[i] : b[i];
        for (int k = 0; k < 4; ++k) fixed[k][i] = fp::to_fixed(a[i], kFraction[k]), number[k][i] = fp::from_fixed(a[i] ^ b[3 - i], kFraction[k]);
    }
    const v4u bits = a ^ __builtin_shufflevector(b, b, 3, 2, 1, 0);
    check("abs", F(a & fp::kAbs), F(v4u(vabs(ta))));
    const v4u got[8] = {xftoi(ta, 0), xftoi(ta, 4), xftoi(ta, 12), xftoi(ta, 15), xitof(T(bits), 0), xitof(T(bits), 4), xitof(T(bits), 12), xitof(T(bits), 15)};
    for (int k = 0; k < 8; ++k)
        if (const v4u want = k < 4 ? fixed[k] : number[k - 4]; !same(want, got[k]) && ++g_bad <= 10)
            std::printf("conversion %d: %08X %08X %08X %08X want %08X %08X %08X %08X got %08X %08X %08X %08X\n", k, a[0], a[1], a[2], a[3], want[0], want[1], want[2], want[3], got[k][0], got[k][1], got[k][2], got[k][3]);
    const T most = vmax(ta, tb), least = vmin(ta, tb);
    const v4u order = vuops::vmax(a, b), other = vuops::vmin(a, b);
    if ((!same(order, most.w) || !same(other, least.w)) && ++g_bad <= 10) std::printf("max/min: %08X %08X\n", a[0], b[0]);
    check("max", F(order), F(most.w, most.d));
    check("min", F(other), F(least.w, least.d));
}

void one_result(v4u x, v4u y) {
    Vu0Regs a{}, b{};
    a.clip = b.clip = rnd() & 0xFFFFFFu, a.status = b.status = rnd() & 0xFFFu;
    const unsigned dest = rnd() & 15u;
    Reg128 s;
    vuops::vstore(s, x);
    a.clip = vuops::clip_value(a, s, y[0]), b.clip = vuops0::clip0(b, x, y[0]);
    vuops::vflags(a, x, dest), vuops0::flags0(b, x, dest);
    if ((a.clip != b.clip || a.mac != b.mac || a.status != b.status) && ++g_bad <= 10)
        std::printf("clip %06X %06X mac %X %X status %X %X\n", a.clip, b.clip, a.mac, b.mac, a.status, b.status);
}

// What Range::need says, against its definition.
void range(v4u x) {
    vuops0::Range every, w;
    const unsigned lanes = rnd() & 15u;
    every.need(x, lanes);
    vuops0::N n(x);
    w.need_w(n);
    bool want = false, in = true;
    for (int i = 0; i < 4; ++i) {
        const std::uint32_t mag = x[i] & fp::kAbs, e = mag >> 23;
        const bool ok = mag == 0 || (e >= 91u && e < 171u);
        want = want || (((lanes << i) & 8u) && !ok);
        if (i == 3) in = ok || e == 0;
    }
    const bool zero = (x[3] & 0x7F800000u) != 0 || n.d[3] == 0.;
    if ((every.any() != want || w.any() == in || !zero) && ++g_bad <= 10) std::printf("range %08X %08X %08X %08X\n", x[0], x[1], x[2], x[3]);
}

// The EE's macro operations: value, MAC and STATUS against the scalar definition (vu::reference).
template <vu::Op op>
void macro(const char *what, v4u s, v4u t, v4u acc) {
    Reg128 rs, rt, ra, old{};
    vuops::vstore(rs, s), vuops::vstore(rt, t), vuops::vstore(ra, acc);
    const unsigned dest = rnd() & 15u;
    vu::RangeFlags fw, fg;
    const Reg128 want = vu::reference<op>(old, ra, rs, rt, dest, &fw), got = vu::vector<op>(old, ra, rs, rt, dest, &fg);
    Vu0Regs vw{}, vg{};
    vu::macro_flags(vw, want, dest, fw);
    vu::vector_flags(vg, got, dest, fg);
    if (same(vuops::vload(want), vuops::vload(got)) && vw.mac == vg.mac && vw.status == vg.status) return;
    if (++g_bad <= 10) std::printf("%s: want %08X %08X %08X %08X mac %X, got %08X %08X %08X %08X mac %X\n", what, want.w[0], want.w[1], want.w[2], want.w[3], vw.mac, got.w[0], got.w[1], got.w[2], got.w[3], vg.mac);
}
}

int main(int argc, char **argv) {
    const std::uint64_t rounds = argc > 1 ? std::strtoull(argv[1], nullptr, 10) : 20'000'000ull;
    using vuops0::F;
    std::uint64_t flags = 0;
    for (std::uint64_t n = 0; n < rounds; ++n) {
        const std::uint32_t middle = rnd() & 255u;
        const v4u a = values(middle), b = values(127u), c = values(middle);
        const F fa(a), fb(b), fc(c);
        check("add", vuops0::xadd(a, c), vuops0::xadd(fa, fc));
        check("sub", vuops0::xsub(a, c), vuops0::xsub(fa, fc));
        check("mul", vuops0::xmul(a, b), vuops0::xmul(fa, fb));
        // A transform's chain: the results stay in binary64 between the operations.
        const v4u p = vuops0::xmul(a, b), q = vuops0::xmadd(p, c, b), r = vuops0::xmsub(q, a, a), s = vuops0::xadd(r, c);
        const F fp = vuops0::xmul(fa, fb), fq = vuops0::xmadd(fp, fc, fb), fr = vuops0::xmsub(fq, fa, fa), fs = vuops0::xadd(fr, fc);
        check("mul", p, fp);
        check("madd", q, fq);
        check("msub", r, fr);
        check("sum", s, fs);
        if (n % 2 == 0) {
            using vuops0::N;
            const v4u ka = near_values(), kb = near_values(), kc = near_values();
            const F la(ka), lb(kb), lc(kc), lp = vuops0::xmul(la, lb), lq = vuops0::xmadd(lp, lc, lb), lr = vuops0::xmsub(lq, la, lc), ls = vuops0::xsub(lr, lc);
            const N na(ka), nb(kb), nc(kc), np = vuops0::xmul(na, nb), nq = vuops0::xmadd(np, nc, nb), nr = vuops0::xmsub(nq, na, nc), ns = vuops0::xsub(nr, nc);
            check("near add", vuops0::xadd(la, lc), vuops0::xadd(na, nc));
            check("near sub", vuops0::xsub(la, lc), vuops0::xsub(na, nc));
            check("near mul", lp, np);
            check("near madd", lq, nq);
            check("near msub", lr, nr);
            check("near sum", ls, ns);
            Vu0Regs rf{}, rn{};
            rf.status = rn.status = rnd() & 0xFFFu;
            const unsigned d1 = rnd() & 15u, d2 = rnd() & 15u;
            vuops0::LazyFlags0 zf, zn;
            zf.add(lp, d1), zf.add(ls, d2), zf.flush(rf);
            zn.add(np, d1), zn.add(ns, d2), zn.flush(rn);
            if ((rf.mac != rn.mac || rf.status != rn.status) && ++g_bad <= 10) std::printf("near flags: want %X %X got %X %X\n", rf.mac, rf.status, rn.mac, rn.status);
            conversions<N>(ka, kb);
            conversions<F>(a, c);
            conversions<F>(b, values(140u));
            one_result(a, c), one_result(s, a), one_result(ka, kc);
            range(a), range(ka);
        }
        const v4u lanes = {rnd() & 1u ? ~0u : 0u, rnd() & 1u ? ~0u : 0u, rnd() & 1u ? ~0u : 0u, rnd() & 1u ? ~0u : 0u};
        check("select", vuops::vsel(q, s, lanes), vuops0::xsel(fq, fs, lanes));
        check("lane", vuops::vsplat(s[2]), vuops0::xbc<2>(fs));
        macro<vu::Op::Add>("macro add", a, c, s);
        macro<vu::Op::Sub>("macro sub", a, c, s);
        macro<vu::Op::Mul>("macro mul", a, b, s);
        macro<vu::Op::Madd>("macro madd", a, b, c);
        macro<vu::Op::Msub>("macro msub", a, b, q);
        if (n % 4 == 0) {
            vuops::LazyFlags old;
            vuops0::LazyFlags0 now;
            Vu0Regs ro{}, rn{};
            ro.status = rn.status = rnd() & 0xFFFu;
            const unsigned d1 = 1 + rnd() % 15u, d2 = 1 + rnd() % 15u, d3 = 1 + rnd() % 15u;
            old.add(p, d1), old.add(q, d2), old.add(s, d3);
            now.add(fp, d1), now.add(fq, d2), now.add(fs, d3);
            old.flush(ro), now.flush(rn);
            ++flags;
            if ((ro.mac != rn.mac || ro.status != rn.status) && ++g_bad <= 10) std::printf("flags: want %X %X got %X %X\n", ro.mac, ro.status, rn.mac, rn.status);
        }
    }
    std::printf("%llu rounds of 14 operations, %llu of the flags: %llu different\n", static_cast<unsigned long long>(rounds), static_cast<unsigned long long>(flags), static_cast<unsigned long long>(g_bad));
    return g_bad ? 1 : 0;
}
