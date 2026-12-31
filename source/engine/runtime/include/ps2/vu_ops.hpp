#pragma once

#include "cpu.hpp"
#include "fpu.hpp"
#include "vu.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#define PS2_VU_INLINE inline __attribute__((always_inline))

namespace ps2::vu {

void kick(int unit, std::uint32_t address);
std::uint32_t top(int unit);
std::uint32_t itop(int unit);
void interpret(int unit, std::uint32_t pc);

using ProgramFn = void (*)(Vu0Regs &r, std::uint8_t *mem);

struct Program {
    std::uint64_t key;
    ProgramFn function;
};

void register_programs(const Program *programs, std::uint32_t count);

// Compiled (AOT) VU1 programs, for a host's statistics: calls that ran a registered program, and the
// differential checks against the interpreter that PS2_VU_CHECK=<every n calls> runs (1 = all of them).
struct CheckCounts {
    // chained: compiled continuations after a dynamic jump; escapes: continuations no compiled program covers
    std::uint64_t checked = 0, mismatches = 0, escapes = 0, kicks = 0, chained = 0;
};
std::uint64_t compiled_calls();
CheckCounts check_counts();
// Whether any code in the unit's micro memory reads the MAC/STATUS flags (FSxxx/FMxxx): the interpreter then
// computes them for every instruction, and generated programs do the same.
bool flags_used(int unit);

}
#include "vu_code.hpp"
namespace ps2::vu {

}

namespace ps2::vuops {
PS2_ISA_BEGIN

PS2_VU_INLINE float fin(std::uint32_t x) {
    const std::uint32_t e = x & 0x7F800000u;
    if (!e) x &= 0x80000000u;
    else if (e == 0x7F800000u) x = (x & 0x80000000u) | 0x7F7FFFFFu;
    float f;
    std::memcpy(&f, &x, 4);
    return f;
}

PS2_VU_INLINE std::uint32_t fout(float f) {
    std::uint32_t x;
    std::memcpy(&x, &f, 4);
    const std::uint32_t e = x & 0x7F800000u;
    if (!e) return x & 0x80000000u;
    if (e == 0x7F800000u) return (x & 0x80000000u) | 0x7F7FFFFFu;
    return x;
}

PS2_VU_INLINE float norm(float f) { return fin(fout(f)); }
PS2_VU_INLINE std::uint32_t add(std::uint32_t a, std::uint32_t b) { return fout(fin(a) + fin(b)); }
PS2_VU_INLINE std::uint32_t sub(std::uint32_t a, std::uint32_t b) { return fout(fin(a) - fin(b)); }
PS2_VU_INLINE std::uint32_t mul(std::uint32_t a, std::uint32_t b) { return fout(fin(a) * fin(b)); }
PS2_VU_INLINE std::uint32_t madd(std::uint32_t acc, std::uint32_t a, std::uint32_t b) { return fout(fin(acc) + norm(fin(a) * fin(b))); }
PS2_VU_INLINE std::uint32_t msub(std::uint32_t acc, std::uint32_t a, std::uint32_t b) { return fout(fin(acc) - norm(fin(a) * fin(b))); }
PS2_VU_INLINE std::uint32_t max(std::uint32_t a, std::uint32_t b) { return fp::max(a, b); }
PS2_VU_INLINE std::uint32_t min(std::uint32_t a, std::uint32_t b) { return fp::min(a, b); }

typedef std::uint32_t v4u __attribute__((vector_size(16)));
typedef std::int32_t v4i __attribute__((vector_size(16)));
typedef float v4f __attribute__((vector_size(16)));

PS2_VU_INLINE v4u vload(const Reg128 &r) {
    v4u v;
    std::memcpy(&v, &r, 16);
    return v;
}
PS2_VU_INLINE void vstore(Reg128 &r, v4u v) { std::memcpy(&r, &v, 16); }
PS2_VU_INLINE v4u vsplat(std::uint32_t x) { return v4u{x, x, x, x}; }
PS2_VU_INLINE v4u vsel(v4u old, v4u now, v4u mask) { return (now & mask) | (old & ~mask); }
// F7.4 (0011): the clamp of |x| to the largest finite value is a float comparison. For non-negative patterns it orders
// like the integer minimum, and an infinity or a NaN fails `a < top`, so it gives top as the integer minimum did. A
// single MINPS on x86 (SSE2 has no PMINSD); tests/vu_vfix_test.cpp checks all 2^32 inputs against the integer form.
PS2_VU_INLINE v4u vfix(v4u x) {
    const v4f a = (v4f)(x & 0x7FFFFFFFu), top = (v4f)(v4i){0x7F7FFFFF, 0x7F7FFFFF, 0x7F7FFFFF, 0x7F7FFFFF};
    const v4f clamped = a < top ? a : top;
    const v4i normal = clamped >= (v4f)(v4i){0x00800000, 0x00800000, 0x00800000, 0x00800000};
    return (x & 0x80000000u) | ((v4u)clamped & (v4u)normal);
}
PS2_VU_INLINE v4f vin(v4u x) { return (v4f)vfix(x); }
PS2_VU_INLINE v4u vout(v4f f) { return vfix((v4u)f); }
PS2_VU_INLINE v4f vnorm(v4f f) { return (v4f)vfix((v4u)f); }
// The n variants take operands that already went through vfix.
PS2_VU_INLINE v4u vaddn(v4u a, v4u b) { return vout((v4f)a + (v4f)b); }
PS2_VU_INLINE v4u vsubn(v4u a, v4u b) { return vout((v4f)a - (v4f)b); }
PS2_VU_INLINE v4u vmuln(v4u a, v4u b) { return vout((v4f)a * (v4f)b); }
PS2_VU_INLINE v4u vmaddn(v4u acc, v4u a, v4u b) { return vout((v4f)acc + vnorm((v4f)a * (v4f)b)); }
PS2_VU_INLINE v4u vmsubn(v4u acc, v4u a, v4u b) { return vout((v4f)acc - vnorm((v4f)a * (v4f)b)); }
PS2_VU_INLINE v4u vadd(v4u a, v4u b) { return vaddn(vfix(a), vfix(b)); }
PS2_VU_INLINE v4u vsub(v4u a, v4u b) { return vsubn(vfix(a), vfix(b)); }
PS2_VU_INLINE v4u vmul(v4u a, v4u b) { return vmuln(vfix(a), vfix(b)); }
PS2_VU_INLINE v4u vmadd(v4u acc, v4u a, v4u b) { return vmaddn(vfix(acc), vfix(a), vfix(b)); }
PS2_VU_INLINE v4u vmsub(v4u acc, v4u a, v4u b) { return vmsubn(vfix(acc), vfix(a), vfix(b)); }
// fp::order on four lanes: the sign bit stays, the magnitude of a negative is inverted.
PS2_VU_INLINE v4i vorder(v4u x) { return (v4i)(x ^ ((v4u)((v4i)x >> 31) & 0x7FFFFFFFu)); }
PS2_VU_INLINE v4u vmax(v4u a, v4u b) {
    const v4u ge = (v4u)(vorder(a) >= vorder(b));
    return (a & ge) | (b & ~ge);
}
PS2_VU_INLINE v4u vmin(v4u a, v4u b) {
    const v4u le = (v4u)(vorder(a) <= vorder(b));
    return (a & le) | (b & ~le);
}
PS2_VU_INLINE v4u vabs(v4u a) { return a & 0x7FFFFFFFu; }
PS2_VU_INLINE v4u vftoi(v4u x, int fraction) {
    const v4f f = (v4f)vfix(x) * static_cast<float>(1u << fraction);
    const v4i big = f >= 2147483648.0f;
    const v4i small = f < -2147483648.0f;
    const v4i out = big | small;
    const v4i t = __builtin_convertvector((v4f)((v4i)f & ~out), v4i);
    return (v4u)((t & ~out) | (big & 0x7FFFFFFF) | (small & (v4i)vsplat(0x80000000u)));
}
PS2_VU_INLINE v4u vitof(v4u x, int fraction) {
    const v4i v = (v4i)x;
    v4f f = __builtin_convertvector(v, v4f);
    if (__builtin_reduce_or((v4i)(x + 0x01000000u > 0x02000000u))) {
        const v4i big = f >= 2147483648.0f;
        const v4i back = __builtin_convertvector((v4f)((v4i)f & ~big), v4i);
        const v4i over = big | ((v >= 0) & (back > v)) | ((v < 0) & (back < v));
        f = (v4f)((v4i)f + over);
    }
    return (v4u)(f * (1.0f / static_cast<float>(1u << fraction)));
}

PS2_VU_INLINE void flags(Vu0Regs &r, const Reg128 &v, unsigned dest) {
    std::uint32_t mac = 0;
    for (int i = 0; i < 4; ++i) {
        if (!(dest & (8u >> i))) continue;
        const std::uint32_t bit = 3u - static_cast<std::uint32_t>(i);
        const std::uint32_t x = v.w[i];
        if (!(x & 0x7F800000u)) mac |= 1u << bit;
        if (x & 0x80000000u) mac |= 1u << (bit + 4);
        if ((x & 0x7FFFFFFFu) == 0x7FFFFFFFu) mac |= 1u << (bit + 12);
    }
    r.mac = mac;
    std::uint32_t status = r.status & 0xFF0u;
    if (mac & 0x000Fu) status |= 0x1u;
    if (mac & 0x00F0u) status |= 0x2u;
    if (mac & 0x0F00u) status |= 0x4u;
    if (mac & 0xF000u) status |= 0x8u;
    status |= (status & 0xFu) << 6;
    r.status = (status & ~0x30u) | (r.status & 0x30u);
}

// flags() on a result still in a vector register (generated code): the same MAC and STATUS bits, with
// the four lanes tested at once. x holds the result in the dest lanes; the other lanes are ignored.
PS2_VU_INLINE void vflags(Vu0Regs &r, v4u x, unsigned dest) {
    const v4u bit = v4u{8u, 4u, 2u, 1u} & vsplat(dest);
    const v4u zero = (v4u)((x & 0x7F800000u) == 0u) & bit;
    const v4u sign = (v4u)((x & 0x80000000u) != 0u) & bit;
    const v4u over = (v4u)((x & 0x7FFFFFFFu) == 0x7FFFFFFFu) & bit;
    const std::uint32_t z = __builtin_reduce_or(zero), s = __builtin_reduce_or(sign), o = __builtin_reduce_or(over);
    r.mac = z | (s << 4) | (o << 12);
    std::uint32_t status = (r.status & 0xFF0u) | (z ? 0x1u : 0u) | (s ? 0x2u : 0u) | (o ? 0x8u : 0u);
    status |= (status & 0xFu) << 6;
    r.status = (status & ~0x30u) | (r.status & 0x30u);
}

// MAC/STATUS of upper instructions no instruction of the program can read (vurecomp's read liveness): only the state
// they leave matters, at an exit, a kick or the next instruction that reads or sets flags (flush). A run of such
// instructions leaves MAC = the last one's and STATUS = (STATUS before & 0xFF0) | the last one's bits | the OR of all
// their bits << 6 (the sticky bits), which is what vflags gives applied one by one; so add() only ORs each
// result's per-lane tests into three vectors, and flush() applies the last result with vflags and the sticky OR.
// It records nothing in the flag pipeline: by the liveness no read can select those entries.
struct LazyFlags {
    v4u z{}, s{}, o{}, last{};
    std::uint32_t dest = 0;
    bool pending = false;

    PS2_VU_INLINE void add(v4u x, unsigned d) {
        const v4u bit = v4u{8u, 4u, 2u, 1u} & vsplat(d);
        z |= (v4u)((x & 0x7F800000u) == 0u) & bit;
        s |= (v4u)((x & 0x80000000u) != 0u) & bit;
        o |= (v4u)((x & 0x7FFFFFFFu) == 0x7FFFFFFFu) & bit;
        last = x;
        dest = d;
        pending = true;
    }
    PS2_VU_INLINE void flush(Vu0Regs &r) {
        if (!pending) return;
        pending = false;
        vflags(r, last, dest);
        const std::uint32_t sticky = (__builtin_reduce_or(z) ? 0x1u : 0u) | (__builtin_reduce_or(s) ? 0x2u : 0u) | (__builtin_reduce_or(o) ? 0x8u : 0u);
        r.status |= sticky << 6;
        z = s = o = v4u{};
    }
};

PS2_VU_INLINE std::uint32_t clip_value(const Vu0Regs &r, const Reg128 &s, std::uint32_t w) {
    const std::int32_t lim = fp::key(w & fp::kAbs);
    std::uint32_t f = 0;
    for (int i = 0; i < 3; ++i) {
        const std::int32_t x = fp::key(s.w[i]);
        if (x > lim) f |= 1u << (i * 2);
        if (x < -lim) f |= 2u << (i * 2);
    }
    return ((r.clip << 6) | f) & 0xFFFFFFu;
}

PS2_VU_INLINE void clip(Vu0Regs &r, const Reg128 &s, std::uint32_t w) {
    const std::int32_t lim = fp::key(w & fp::kAbs);
    std::uint32_t f = 0;
    for (int i = 0; i < 3; ++i) {
        const std::int32_t x = fp::key(s.w[i]);
        if (x > lim) f |= 1u << (i * 2);
        if (x < -lim) f |= 2u << (i * 2);
    }
    r.clip = ((r.clip << 6) | f) & 0xFFFFFFu;
}

struct FlagPipe {
    std::uint32_t t = 16;
    // Cycles spent waiting on results (stall()), which the clip flags count
    // and the slot counter t does not.
    std::uint32_t stalls = 0;
    std::uint32_t mac_ts[8] = {}, mac_v[8] = {}, status_v[8] = {}, clip_ts[8] = {}, clip_v[8] = {};
    unsigned mh = 0, ch = 0;
    std::uint32_t q_value = 0, q_ready = 0;
    bool q_pending = false;

    PS2_VU_INLINE std::uint32_t begin_q(Vu0Regs &r) {
        flush_q(r);
        return r.q;
    }
    PS2_VU_INLINE void end_q(Vu0Regs &r, std::uint32_t before, std::uint32_t latency) {
        q_value = r.q;
        r.q = before;
        q_ready = t + latency;
        q_pending = true;
    }
    PS2_VU_INLINE void sync_q(Vu0Regs &r) {
        if (q_pending && t >= q_ready) flush_q(r);
    }
    PS2_VU_INLINE void flush_q(Vu0Regs &r) {
        if (!q_pending) return;
        r.q = q_value;
        q_pending = false;
    }

    void start(const Vu0Regs &r) {
        for (int i = 0; i < 8; ++i) {
            mac_ts[i] = clip_ts[i] = 0;
            mac_v[i] = r.mac;
            status_v[i] = r.status;
            clip_v[i] = r.clip;
        }
    }
    PS2_VU_INLINE void set_mac(std::uint32_t mac, std::uint32_t status) {
        const unsigned i = mh++ & 7u;
        mac_ts[i] = t;
        mac_v[i] = mac;
        status_v[i] = status;
    }
    PS2_VU_INLINE void set_clip(std::uint32_t clip, std::uint32_t at) {
        const unsigned i = ch++ & 7u;
        clip_ts[i] = at;
        clip_v[i] = clip;
    }
    PS2_VU_INLINE void force_mac(std::uint32_t mac, std::uint32_t status) {
        set_mac(mac, status);
        mac_ts[(mh - 1) & 7u] = t - 4u;
    }
    PS2_VU_INLINE unsigned mac_slot() const {
        for (unsigned k = 1; k <= 8; ++k) {
            const unsigned i = (mh - k) & 7u;
            if (mac_ts[i] + 4u <= t) return i;
        }
        return (mh - 8) & 7u;
    }
    PS2_VU_INLINE std::uint32_t mac() const { return mac_v[mac_slot()]; }
    PS2_VU_INLINE std::uint32_t status() const { return status_v[mac_slot()]; }
    PS2_VU_INLINE std::uint32_t now() const { return t + stalls; }
    // Clip flags reach FCAND/FCOR/FCEQ/FCGET four cycles after CLIP, stalls
    // included (clip_ts holds now()). God of War II reads them with an FCGET
    // three instructions after a pair of CLIPs, with an MTIR between that
    // waits one or two cycles for its operand; Metal Gear Solid 2 and 3 read
    // them four to six instructions after three CLIPs in a row, with no wait.
    // The value is the one written last in time, not in program order: FCSET takes effect at
    // once (its entry is dated four cycles back), so a CLIP issued just before it still lands
    // after it. Guitar Hero II's clipper does FCSET 0 between a pair of CLIPs and the FCGET
    // one instruction later that reads them.
    PS2_VU_INLINE std::uint32_t clip() const {
        std::uint32_t value = clip_v[(ch - 8) & 7u], latest = 0;
        bool found = false;
        for (unsigned k = 1; k <= 8; ++k) {
            const unsigned i = (ch - k) & 7u;
            const std::uint32_t at = clip_ts[i] + 4u;
            if (at <= now() && (!found || at > latest)) {
                found = true;
                latest = at;
                value = clip_v[i];
            }
        }
        return value;
    }
};

PS2_VU_INLINE std::uint8_t *qword(std::uint8_t *mem, std::uint32_t index) { return mem + (index & 1023u) * 16u; }
PS2_VU_INLINE void set_vi(Vu0Regs &r, unsigned i, std::uint32_t v) {
    if (i) r.vi[i] = static_cast<std::uint16_t>(v);
}
PS2_VU_INLINE void set_vi(std::uint16_t &dst, std::uint32_t v) { dst = static_cast<std::uint16_t>(v); }
PS2_VU_INLINE void drop_vi(std::uint32_t) {}

PS2_VU_INLINE std::uint32_t f2u(float f) {
    std::uint32_t v;
    std::memcpy(&v, &f, 4);
    return v;
}

PS2_VU_INLINE float u2f(std::uint32_t v) {
    if (!(v & 0x7F800000u)) v &= 0x80000000u;
    if ((v & 0x7F800000u) == 0x7F800000u) v = (v & 0x80000000u) | 0x7F7FFFFFu;
    float f;
    std::memcpy(&f, &v, 4);
    return f;
}

inline void efu(Vu0Regs &r, unsigned index, unsigned fs, unsigned fsf) {
    switch (index) {
    case 0x70: case 0x71: case 0x72: case 0x73: {
        const float x = u2f(r.vf[fs].w[0]), y = u2f(r.vf[fs].w[1]), z = u2f(r.vf[fs].w[2]);
        const float sum = x * x + y * y + z * z;
        float p = sum;
        if (index == 0x71) p = sum != 0.0f ? 1.0f / sum : 3.4e38f;
        if (index == 0x72) p = std::sqrt(sum);
        if (index == 0x73) p = sum != 0.0f ? 1.0f / std::sqrt(sum) : 3.4e38f;
        r.p = f2u(p);
        break;
    }
    case 0x74: r.p = f2u(std::atan2(u2f(r.vf[fs].w[1]), u2f(r.vf[fs].w[0]))); break;
    case 0x75: r.p = f2u(std::atan2(u2f(r.vf[fs].w[2]), u2f(r.vf[fs].w[0]))); break;
    case 0x76: r.p = f2u(u2f(r.vf[fs].w[0]) + u2f(r.vf[fs].w[1]) + u2f(r.vf[fs].w[2]) + u2f(r.vf[fs].w[3])); break;
    case 0x78: r.p = f2u(std::sqrt(std::fabs(u2f(r.vf[fs].w[fsf])))); break;
    case 0x79: { const float v = std::sqrt(std::fabs(u2f(r.vf[fs].w[fsf]))); r.p = f2u(v != 0.0f ? 1.0f / v : 3.4e38f); break; }
    case 0x7A: { const float v = u2f(r.vf[fs].w[fsf]); r.p = f2u(v != 0.0f ? 1.0f / v : 3.4e38f); break; }
    case 0x7C: r.p = f2u(std::sin(u2f(r.vf[fs].w[fsf]))); break;
    case 0x7D: r.p = f2u(std::atan(u2f(r.vf[fs].w[fsf]))); break;
    case 0x7E: r.p = f2u(std::exp(-u2f(r.vf[fs].w[fsf]))); break;
    default: break;
    }
}

PS2_ISA_END
}
