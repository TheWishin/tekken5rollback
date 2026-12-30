// SPDX-License-Identifier: GPL-3.0-or-later
// VU0 macro helpers called by the EE translator. Results and flags are visible
// immediately here, including Q (the macro WAITQ emits no code).
#include "checks.hpp"
#include "ps2/vu.hpp"

#include <bit>
#include <cstdint>
#include <string>

namespace {
using ps2::Reg128;
using ps2::Vu0Regs;
namespace vu = ps2::vu;
using Word = std::uint32_t;

Reg128 words(Word x, Word y, Word z, Word w) {
    Reg128 r{};
    r.w[0] = x;
    r.w[1] = y;
    r.w[2] = z;
    r.w[3] = w;
    return r;
}

Word exact(int n) { return std::bit_cast<Word>(static_cast<float>(n)); }

void lanes(const std::string &name, const Reg128 &actual, const Reg128 &expected) {
    for (unsigned k = 0; k < 4; ++k) check(name + "." + "xyzw"[k], actual.w[k], expected.w[k]);
}

// Use small, nonzero integers so the independent answer needs no floating
// point model. Only exact cancellation can produce zero here, always +0.
template<vu::Op op>
void arithmetic(const std::string &name, auto vf, auto bc, auto acc, auto abc) {
    constexpr int s[] = {2, -3, 5, -7}, t[] = {-4, 2, -1, 3, 6, -5}, a[] = {-8, 6, 5, 21};
    for (int src = -1; src < 6; ++src) {
        for (unsigned mask = 0; mask < 16; ++mask) {
            for (bool to_acc : {false, true}) {
                Vu0Regs r{};
                r.i = exact(t[4]);
                r.q = exact(t[5]);
                r.status = 0x83f;
                for (unsigned k = 0; k < 4; ++k) {
                    r.vf[1].w[k] = exact(s[k]);
                    r.vf[2].w[k] = exact(t[k]);
                    r.acc.w[k] = exact(a[k]);
                }
                // Write over Ft to check broadcasting before any lane changes.
                Reg128 expected = to_acc ? r.acc : r.vf[2];
                Word mac = 0;
                for (int k = 0; k < 4; ++k) {
                    const Word bit = 8u >> k;
                    if (!(mask & bit)) continue;
                    const int b = t[src < 0 ? k : src];
                    int n;
                    if constexpr (op == vu::Op::Add) n = s[k] + b;
                    if constexpr (op == vu::Op::Sub) n = s[k] - b;
                    if constexpr (op == vu::Op::Mul) n = s[k] * b;
                    if constexpr (op == vu::Op::Madd) n = a[k] + s[k] * b;
                    if constexpr (op == vu::Op::Msub) n = a[k] - s[k] * b;
                    expected.w[k] = exact(n);
                    if (n == 0) mac |= bit;
                    if (n < 0) mac |= bit << 4;
                }
                const Word zs = ((mac & 15) ? 1 : 0) | ((mac & 240) ? 2 : 0);
                if (src < 0) {
                    if (to_acc) acc(r, mask, 1, 2);
                    else vf(r, mask, 2, 1, 2);
                } else {
                    const Word b = src == 5 ? r.q : src == 4 ? r.i : r.vf[2].w[src];
                    if (to_acc) abc(r, mask, 1, b);
                    else bc(r, mask, 2, 1, b);
                }
                const auto id = name + (to_acc ? "A" : "") + "vxyzwiq"[src + 1] + "/" + std::to_string(mask);
                lanes(id, to_acc ? r.acc : r.vf[2], expected);
                check(id + " MAC", r.mac, mac);
                check(id + " STATUS", r.status, 0x830 | zs | (zs << 6));
            }
        }
    }
}

// Cross signed zeros, discarded denormals, guard-bit boundaries, exponent
// 255 (finite on the PS2) and saturation. Exercise both paths in every build.
template<vu::Op op>
void compare_paths(const std::string &name) {
    constexpr Word edge[] = {
        0, 0x80000000, 1, 0x807fffff, 0x00800000, 0x80800001, 0x33000000, 0xb3800000,
        0x3f7fffff, 0x3f800000, 0xbf800001, 0x40000000, 0x7f7fffff, 0x7f800000, 0xff800001, 0xffffffff
    };
    for (unsigned i = 0; i < 16; ++i) {
        for (unsigned j = 0; j < 16; ++j) {
            const Reg128 s = words(edge[i], edge[j], edge[i] ^ 0x80000000u, edge[j]);
            const Reg128 t = words(edge[j], edge[i], edge[j], edge[i] ^ 0x80000000u);
            const Reg128 a = words(edge[i ^ 15], edge[j ^ 15], 0x3f800000, 0xbf800000);
            for (unsigned mask : {15u, (i ^ j)}) {
                // Both paths carry their own underflow and overflow lanes to the MAC flags.
                vu::RangeFlags refRange, fastRange;
                const Reg128 ref = vu::reference<op>(s, a, s, t, mask, &refRange);
                const Reg128 fast = vu::vector<op>(s, a, s, t, mask, &fastRange);
                Vu0Regs x{}, y{};
                x.status = y.status = 0x5b7;
                vu::macro_flags(x, ref, mask, refRange);
                vu::vector_flags(y, fast, mask, fastRange);
                const auto id = name + "/edge/" + std::to_string(i * 256 + j * 16 + mask);
                lanes(id, fast, ref);
                check(id + " MAC", y.mac, x.mac);
                check(id + " STATUS", y.status, x.status);
            }
        }
    }
}

void extrema() {
    // MIN/MAX compare raw signed magnitudes. +0 sorts after -0 and
    // denormal bit patterns survive, unlike inputs to arithmetic.
    Vu0Regs r{};
    r.vf[1] = words(0, 0x80000000, 0x412, 0x80000003);
    r.vf[2] = words(0x80000000, 0, 0x411, 0x80000001);
    r.mac = 0x1234;
    r.status = 0x567;
    vu::max(r, 15, 3, 1, 2);
    vu::mini(r, 15, 4, 1, 2);
    lanes("VMAX", r.vf[3], words(0, 0, 0x412, 0x80000001));
    lanes("VMINI", r.vf[4], words(0x80000000, 0x80000000, 0x411, 0x80000003));
    r.i = exact(3);
    r.vf[1] = words(exact(-1), exact(2), exact(1), exact(-2));
    r.vf[2] = words(exact(2), exact(-1), exact(-3), exact(1));
    for (int src = 0; src < 5; ++src) {
        const Word b = src == 4 ? r.i : r.vf[2].w[src];
        vu::maxbc(r, 15, 3, 1, b);
        vu::minibc(r, 15, 4, 1, b);
        for (int k = 0; k < 4; ++k) {
            const Word a = r.vf[1].w[k];
            const bool gt = std::bit_cast<float>(a) > std::bit_cast<float>(b);
            check(std::string("VMAX") + "xyzwi"[src], r.vf[3].w[k], gt ? a : b);
            check(std::string("VMINI") + "xyzwi"[src], r.vf[4].w[k], gt ? b : a);
        }
    }
    check("VMAX/VMINI MAC", r.mac, 0x1234);
    check("VMAX/VMINI STATUS", r.status, 0x567);
}

void special() {
    Vu0Regs r{};
    r.vf[0] = words(0, 0, 0, exact(1));
    r.vf[1] = words(0x80000001, 0x00800000, 0x7f800000, 0xff800000);
    r.vf[2] = words(exact(1), 0x3f000000, exact(2), exact(2));
    r.status = 0x530;
    vu::mul(r, 15, 3, 1, 2);
    lanes("VMUL limits", r.vf[3], words(0x80000000, 0, 0x7fffffff, 0xffffffff));
    // y: the smallest normal times 0.5 is a nonzero magnitude below the minimum: zero with U as well as Z
    // (tests/ee/vufloat.md). x: a denormal input is flushed to zero first, Z alone.
    check("VMUL limits MAC", r.mac, 0x349c);
    check("VMUL limits STATUS", r.status, 0x7ff);
    vu::sub(r, 4, 0, 2, 2);
    lanes("VF0 constant", r.vf[0], words(0, 0, 0, exact(1)));
    check("VF0 write still updates MAC", r.mac, 4);
    check("VF0 write retains sticky flags", r.status, 0x7f1);

    // OPMULA computes (Ay*Bz, Az*Bx, Ax*By). Reversing operands for
    // OPMSUB completes A cross B. W is untouched at both destinations.
    r.acc.w[3] = 0x12345678;
    r.vf[1] = words(exact(2), exact(3), exact(5), 0xaabbccdd);
    r.vf[2] = words(exact(7), exact(11), exact(13), 0);
    vu::opmula(r, 1, 2);
    lanes("VOPMULA", r.acc, words(exact(39), exact(35), exact(22), 0x12345678));
    vu::opmsub(r, 1, 2, 1);
    lanes("VOPMSUB", r.vf[1], words(exact(-16), exact(9), exact(1), 0xaabbccdd));
    check("VOPMSUB MAC", r.mac, 0x80);

    // CLIP pushes six bits. Equality to |w| is inside the clipping volume.
    r.clip = 0xfabcde;
    r.vf[1] = words(exact(4), exact(-3), exact(2), 0);
    r.vf[2].w[3] = exact(-2);
    vu::clip(r, 1, 2);
    check("VCLIP", r.clip, ((0xfabcdeu << 6) & 0xffffffu) | 9);

    r.status = 0xfff;
    vu::div(r, exact(1), exact(3));
    check("VDIV truncation", r.q, 0x3eaaaaaa);
    check("VDIV clear I/D", r.status, 0xfcf);
    vu::div(r, exact(-1), 1);
    check("VDIV negative saturation", r.q, 0xffffffff);
    check("VDIV zero denominator", r.status, 0xfef);
    vu::sqrt(r, exact(-9));
    check("VSQRT magnitude", r.q, exact(3));
    vu::rsqrt(r, exact(-6), exact(4));
    check("VRSQRT", r.q, exact(-3));
    check("VRSQRT clear I/D", r.status, 0xfcf);
    vu::rsqrt(r, exact(1), 0);
    check("VRSQRT saturation", r.q, 0x7fffffff);
    check("VRSQRT zero denominator", r.status, 0xfef);
}

void transfers() {
    Vu0Regs r{};
    r.vf[1] = words(0x80000000, 0xff800000, 0x80000001, 0xffffffff);
    vu::abs(r, 15, 2, 1);
    lanes("VABS", r.vf[2], words(0, 0x7f800000, 1, 0x7fffffff));
    vu::move(r, 5, 2, 1);
    lanes("VMOVE", r.vf[2], words(0, 0xff800000, 1, 0xffffffff));
    vu::mr32(r, 15, 2, 2);
    lanes("VMR32 in place", r.vf[2], words(0xff800000, 1, 0xffffffff, 0));
    vu::set_vi(r, 0, 0xffff);
    check("VI0 constant", r.vi[0], 0);
    vu::set_vi(r, 1, 0x12348001);
    check("VMTIR low half", r.vi[1], 0x8001);
    vu::mfir(r, 10, 2, 1);
    lanes("VMFIR sign extension", r.vf[2], words(0xffff8001, 1, 0xffff8001, 0));
    check("VRNEXT tap 4", vu::rand_next(0x10), 0x21);
    check("VRNEXT tap 22", vu::rand_next(0x400000), 1);
    check("VRNEXT both taps", vu::rand_next(0x400010), 0x20);

    for (int frac : {0, 4, 12, 15}) {
        // +/-1.75 truncates toward zero at scale 1, and is exact at the other scales.
        r.vf[1] = words(0x3fe00000, 0xbfe00000, 0x7fffffff, 0xffffffff);
        const Word n = (7u << frac) / 4;
        vu::ftoi(r, 15, 1, 1, frac);
        lanes("VFTOI" + std::to_string(frac), r.vf[1], words(n, 0u - n, 0x7fffffff, 0x80000000));
        // The top positive integer discards seven low bits instead of rounding up.
        const Word shift = static_cast<Word>(frac) << 23;
        const Word f = frac ? 0x3fe00000 : 0x3f800000;
        vu::itof(r, 15, 1, 1, frac);
        lanes("VITOF" + std::to_string(frac), r.vf[1], words(f, f | 0x80000000u, 0x4effffff - shift, 0xcf000000 - shift));
    }
}
}

void macro_tests() {
    arithmetic<vu::Op::Add>("VADD", vu::add, vu::addbc, vu::adda, vu::addabc);
    arithmetic<vu::Op::Sub>("VSUB", vu::sub, vu::subbc, vu::suba, vu::subabc);
    arithmetic<vu::Op::Mul>("VMUL", vu::mul, vu::mulbc, vu::mula, vu::mulabc);
    arithmetic<vu::Op::Madd>("VMADD", vu::madd, vu::maddbc, vu::madda, vu::maddabc);
    arithmetic<vu::Op::Msub>("VMSUB", vu::msub, vu::msubbc, vu::msuba, vu::msubabc);
    compare_paths<vu::Op::Add>("VADD");
    compare_paths<vu::Op::Sub>("VSUB");
    compare_paths<vu::Op::Mul>("VMUL");
    compare_paths<vu::Op::Madd>("VMADD");
    compare_paths<vu::Op::Msub>("VMSUB");
    extrema();
    special();
    transfers();
}
