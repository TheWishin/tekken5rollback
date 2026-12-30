#include "cases.hpp"

#include <cstring>
#include <initializer_list>

namespace ee {
namespace {
using enum Op;

constexpr u32 window = 16;
constexpr u64 mem_lo = 0xf7e6d5c4b3a29180ull, mem_hi = 0x7766554433221100ull;
constexpr u64 reg_lo = 0x7867564534231201ull, reg_hi = 0xfedcba9876543210ull;
constexpr u64 addr_reg = 0x7867564500000000ull | (ram_addr + window + 32);

// Call the public helpers directly. Use the known effective address here so
// an error in translated address calculation cannot affect this second path.
void helper(Cpu &c, Op op, u32 rt, u32 a) {
    Reg128 discard{};
    auto &dst = rt ? c.r[rt] : discard;
    const auto &src = c.r[rt];
    switch (op) {
    case Lb: dst.sd[0] = static_cast<std::int8_t>(ld8(a)); break;
    case Lbu: dst.d[0] = ld8(a); break;
    case Lh: dst.sd[0] = static_cast<std::int16_t>(ld16(a)); break;
    case Lhu: dst.d[0] = ld16(a); break;
    case Lw: set32(dst, ld32(a)); break;
    case Lwu: dst.d[0] = ld32(a); break;
    case Ld: dst.d[0] = ld64(a); break;
    case Lq: ld128(a & ~15u, dst); break;
    case Sb: st8(a, src.b[0]); break;
    case Sh: st16(a, src.h[0]); break;
    case Sw: st32(a, src.w[0]); break;
    case Sd: st64(a, src.d[0]); break;
    case Sq: st128(a & ~15u, src); break;
    case Lwc1: c.f[rt] = ld32(a); break;
    case Swc1: st32(a, c.f[rt]); break;
    case Lqc2: ld128(a, rt ? c.vu0.vf[rt] : discard); break;
    case Sqc2: st128(a, c.vu0.vf[rt]); break;
    case Lwl: lwl(dst, a); break;
    case Lwr: lwr(dst, a); break;
    case Ldl: ldl(dst, a); break;
    case Ldr: ldr(dst, a); break;
    case Swl: swl(src, a); break;
    case Swr: swr(src, a); break;
    case Sdl: sdl(src, a); break;
    case Sdr: sdr(src, a); break;
    default: break;
    }
}

void data(State &s, u64 lo, u64 hi) {
    std::memcpy(s.ram.data() + window, &lo, 8);
    std::memcpy(s.ram.data() + window + 8, &hi, 8);
}

// Result is the entire destination register or the 16-byte RAM window.
// rt=2 aliases the base GPR. Leave guard bytes on both sides of the window.
void row(Cases &t, Op op, u32 code, int k, u64 lo, u64 hi, u32 rt = 3) {
    auto &x = t.add(op, "offset " + std::to_string(k) + " rt " + std::to_string(rt),
                    I(code, 2, rt, k - 32));
    x.in.ram.fill(0x5a);
    data(x.in, mem_lo, mem_hi);
    auto &c = x.in.c;
    c.r[2] = Reg128{{addr_reg, reg_hi}};
    c.r[3] = Reg128{{reg_lo, reg_hi}};
    c.f[rt] = 0xff800001u;
    if (rt) c.vu0.vf[rt] = Reg128{{reg_hi, reg_lo}};
    x.expect();
    switch (op) {
    case Sb: case Sh: case Sw: case Sd: case Sq: case Swc1: case Sqc2:
    case Swl: case Swr: case Sdl: case Sdr:
        data(x.out, lo, hi);
        break;
    case Lwc1: x.out.c.f[rt] = static_cast<u32>(lo); break;
    case Lqc2: x.out.c.vu0.vf[rt] = Reg128{{lo, hi}}; break;
    default: x.out.c.r[rt] = Reg128{{lo, hi}}; break;
    }
    x.helper = [=](State &s) { helper(s.c, op, rt, ram_addr + window + k); };
}
} // namespace

void memory(Cases &t) {
    // Negative subwords, extension to 64, and a positive word.
    row(t, Lb,  0x20, 0, 0xffffffffffffff80ull, reg_hi);
    row(t, Lbu, 0x24, 0, 0x80, reg_hi);
    row(t, Lh,  0x21, 0, 0xffffffffffff9180ull, reg_hi);
    row(t, Lhu, 0x25, 0, 0x9180, reg_hi);
    row(t, Lw,  0x23, 0, 0xffffffffb3a29180ull, reg_hi);
    row(t, Lwu, 0x27, 0, 0xb3a29180, reg_hi);
    row(t, Lw,  0x23, 8, 0x33221100, reg_hi);
    row(t, Ld,  0x37, 0, mem_lo, reg_hi);
    row(t, Sb,  0x28, 0, 0xf7e6d5c4b3a29101ull, mem_hi);
    row(t, Sh,  0x29, 0, 0xf7e6d5c4b3a21201ull, mem_hi);
    row(t, Sw,  0x2b, 0, 0xf7e6d5c434231201ull, mem_hi);
    row(t, Sd,  0x3f, 0, reg_lo, mem_hi);
    for (int k : {0, 1, 15}) {
        row(t, Lq, 0x1e, k, mem_lo, mem_hi);
        row(t, Sq, 0x1f, k, reg_lo, reg_hi);
    }
    for (u32 rt : {0u, 3u}) {
        row(t, Lwc1, 0x31, 0, 0xb3a29180, 0, rt);
        row(t, Swc1, 0x39, 0, 0xf7e6d5c4ff800001ull, mem_hi, rt);
    }
    row(t, Lqc2, 0x36, 0, mem_lo, mem_hi);
    row(t, Sqc2, 0x3e, 0, reg_hi, reg_lo);
    row(t, Lqc2, 0x36, 0, 0, 0x3f80000000000000ull, 0);
    row(t, Sqc2, 0x3e, 0, 0, 0x3f80000000000000ull, 0);

    // Each entry is the low 64 bits after a merge, in byte-offset order.
    auto merges = [&](Op op, u32 code, u64 hi, std::initializer_list<u64> values) {
        int k = 0;
        for (u64 v : values) row(t, op, code, k++, v, hi);
    };
    merges(Lwl, 0x22, reg_hi, {
        0xffffffff80231201ull, 0xffffffff91801201ull, 0xffffffffa2918001ull, 0xffffffffb3a29180ull});
    merges(Lwr, 0x26, reg_hi, {
        0xffffffffb3a29180ull, 0x7867564534b3a291ull, 0x786756453423b3a2ull, 0x78675645342312b3ull});
    merges(Swl, 0x2a, mem_hi, {
        0xf7e6d5c4b3a29134ull, 0xf7e6d5c4b3a23423ull, 0xf7e6d5c4b3342312ull, 0xf7e6d5c434231201ull});
    merges(Swr, 0x2e, mem_hi, {
        0xf7e6d5c434231201ull, 0xf7e6d5c423120180ull, 0xf7e6d5c412019180ull, 0xf7e6d5c401a29180ull});
    merges(Ldl, 0x1a, reg_hi, {
        0x8067564534231201ull, 0x9180564534231201ull, 0xa291804534231201ull, 0xb3a2918034231201ull,
        0xc4b3a29180231201ull, 0xd5c4b3a291801201ull, 0xe6d5c4b3a2918001ull, mem_lo});
    merges(Ldr, 0x1b, reg_hi, {
        mem_lo, 0x78f7e6d5c4b3a291ull, 0x7867f7e6d5c4b3a2ull, 0x786756f7e6d5c4b3ull,
        0x78675645f7e6d5c4ull, 0x7867564534f7e6d5ull, 0x786756453423f7e6ull, 0x78675645342312f7ull});
    merges(Sdl, 0x2c, mem_hi, {
        0xf7e6d5c4b3a29178ull, 0xf7e6d5c4b3a27867ull, 0xf7e6d5c4b3786756ull, 0xf7e6d5c478675645ull,
        0xf7e6d57867564534ull, 0xf7e6786756453423ull, 0xf778675645342312ull, reg_lo});
    merges(Sdr, 0x2d, mem_hi, {
        reg_lo, 0x6756453423120180ull, 0x5645342312019180ull, 0x4534231201a29180ull,
        0x34231201b3a29180ull, 0x231201c4b3a29180ull, 0x1201d5c4b3a29180ull, 0x01e6d5c4b3a29180ull});

    row(t, Lw,  0x23, 0, 0, 0, 0);
    row(t, Lq,  0x1e, 1, 0, 0, 0);
    row(t, Ldl, 0x1a, 5, 0, 0, 0);
    row(t, Sq,  0x1f, 0, 0, 0, 0);
    row(t, Sdr, 0x2d, 5, 0x000000c4b3a29180ull, mem_hi, 0);
    row(t, Lq,  0x1e, 0, mem_lo, mem_hi, 2);
    row(t, Lwr, 0x26, 1, (addr_reg & 0xffffffffff000000ull) | 0xb3a291, reg_hi, 2);
    row(t, Sd,  0x3f, 0, addr_reg, mem_hi, 2);
}
} // namespace ee
