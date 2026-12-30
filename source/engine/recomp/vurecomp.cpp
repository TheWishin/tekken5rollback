// Modified by the Rollback project on 2026-12-30. Based on Tekken 5 Native Recomp v0.2.0 patches 0006,0007,0009,0010,0034 to ps2-web-recomp (Apache-2.0).
#include "ps2/vu0_ops.hpp"
#include "ps2/vu_ops.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <map>
#include <regex>
#include <set>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

// The micro memory of the unit translated: 16 KiB for VU1, 4 KiB for VU0 (--vu0)
std::uint32_t kMask = 16383u;
constexpr int kAcc = 32;

struct Program {
    std::uint64_t key;
    std::uint32_t entry;
    std::vector<std::uint8_t> code;
};

std::uint32_t word(const std::vector<std::uint8_t> &code, std::uint32_t at) {
    std::uint32_t v;
    std::memcpy(&v, code.data() + (at & kMask), 4);
    return v;
}

std::string label(std::uint32_t pc) { return std::format("L_{:04X}", pc); }

const char *const kLane = "xyzw";

bool lane(unsigned dest, int i) { return dest & (8u >> i); }

struct Upper {
    std::string pre, post;
    bool sets_flags = false;
    int target = -1;
    unsigned mask = 0;
    bool normalized = false;
    std::vector<int> shadow_reads;
};

std::string vf(unsigned i, int lane_index) {
    if (!i) return lane_index == 3 ? "0x3F800000u" : "0u";
    return std::format("r.vf[{}].w[{}]", i, lane_index);
}

std::string vreg(unsigned i) { return i ? std::format("vload(r.vf[{}])", i) : "v4u{0u, 0u, 0u, 0x3F800000u}"; }

std::string shadow(int reg) { return reg == kAcc ? "nacc" : std::format("n{}", reg); }
std::string raw(int reg) { return reg == kAcc ? "r.acc" : std::format("r.vf[{}]", reg); }

std::string lane_mask(unsigned d) {
    std::string mask = "v4u{";
    for (int i = 0; i < 4; ++i) mask += std::string(i ? ", " : "") + (lane(d, i) ? "0xFFFFFFFFu" : "0u");
    return mask + "}";
}

enum Kind { Nop, Add, Sub, Madd, Msub, Max, Min, Mul, Abs, Ftoi, Itof, Clip, Opmula, Opmsub };
enum Src { Vec, Bc, Q, I };

struct UpperOp {
    Kind kind = Nop;
    Src src = Vec;
    int target = -1;
    bool flags = false;
    int frac = 0;
};

UpperOp decode_upper(std::uint32_t hi) {
    const unsigned ft = (hi >> 16) & 31u, fd = (hi >> 6) & 31u;
    const unsigned funct = hi & 63u;
    Kind kind = Nop;
    Src src = Vec;
    int target = -1;
    bool flags = false;
    int frac = 0;
    static const int kFrac[4] = {0, 4, 12, 15};
    const auto set = [&](Kind k, Src s, int t, bool f) {
        kind = k;
        src = s;
        target = t;
        flags = f;
    };
    if (funct < 0x3C) {
        switch (funct) {
        case 0x00: case 0x01: case 0x02: case 0x03: set(Add, Bc, fd, true); break;
        case 0x04: case 0x05: case 0x06: case 0x07: set(Sub, Bc, fd, true); break;
        case 0x08: case 0x09: case 0x0A: case 0x0B: set(Madd, Bc, fd, true); break;
        case 0x0C: case 0x0D: case 0x0E: case 0x0F: set(Msub, Bc, fd, true); break;
        case 0x10: case 0x11: case 0x12: case 0x13: set(Max, Bc, fd, false); break;
        case 0x14: case 0x15: case 0x16: case 0x17: set(Min, Bc, fd, false); break;
        case 0x18: case 0x19: case 0x1A: case 0x1B: set(Mul, Bc, fd, true); break;
        case 0x1C: set(Mul, Q, fd, true); break;
        case 0x1D: set(Max, I, fd, false); break;
        case 0x1E: set(Mul, I, fd, true); break;
        case 0x1F: set(Min, I, fd, false); break;
        case 0x20: set(Add, Q, fd, true); break;
        case 0x21: set(Madd, Q, fd, true); break;
        case 0x22: set(Add, I, fd, true); break;
        case 0x23: set(Madd, I, fd, true); break;
        case 0x24: set(Sub, Q, fd, true); break;
        case 0x25: set(Msub, Q, fd, true); break;
        case 0x26: set(Sub, I, fd, true); break;
        case 0x27: set(Msub, I, fd, true); break;
        case 0x28: set(Add, Vec, fd, true); break;
        case 0x29: set(Madd, Vec, fd, true); break;
        case 0x2A: set(Mul, Vec, fd, true); break;
        case 0x2B: set(Max, Vec, fd, false); break;
        case 0x2C: set(Sub, Vec, fd, true); break;
        case 0x2D: set(Msub, Vec, fd, true); break;
        case 0x2E: set(Opmsub, Vec, fd, true); break;
        case 0x2F: set(Min, Vec, fd, false); break;
        default: break;
        }
    } else {
        const unsigned index = ((hi >> 6) & 31u) * 4u + (funct & 3u);
        switch (index) {
        case 0x00: case 0x01: case 0x02: case 0x03: set(Add, Bc, kAcc, true); break;
        case 0x04: case 0x05: case 0x06: case 0x07: set(Sub, Bc, kAcc, true); break;
        case 0x08: case 0x09: case 0x0A: case 0x0B: set(Madd, Bc, kAcc, true); break;
        case 0x0C: case 0x0D: case 0x0E: case 0x0F: set(Msub, Bc, kAcc, true); break;
        case 0x10: case 0x11: case 0x12: case 0x13: set(Itof, Vec, static_cast<int>(ft), false); frac = kFrac[index & 3u]; break;
        case 0x14: case 0x15: case 0x16: case 0x17: set(Ftoi, Vec, static_cast<int>(ft), false); frac = kFrac[index & 3u]; break;
        case 0x18: case 0x19: case 0x1A: case 0x1B: set(Mul, Bc, kAcc, true); break;
        case 0x1C: set(Mul, Q, kAcc, true); break;
        case 0x1D: set(Abs, Vec, static_cast<int>(ft), false); break;
        case 0x1E: set(Mul, I, kAcc, true); break;
        case 0x1F: set(Clip, Vec, -1, false); break;
        case 0x20: set(Add, Q, kAcc, true); break;
        case 0x21: set(Madd, Q, kAcc, true); break;
        case 0x22: set(Add, I, kAcc, true); break;
        case 0x23: set(Madd, I, kAcc, true); break;
        case 0x24: set(Sub, Q, kAcc, true); break;
        case 0x25: set(Msub, Q, kAcc, true); break;
        case 0x26: set(Sub, I, kAcc, true); break;
        case 0x27: set(Msub, I, kAcc, true); break;
        case 0x28: set(Add, Vec, kAcc, true); break;
        case 0x29: set(Madd, Vec, kAcc, true); break;
        case 0x2A: set(Mul, Vec, kAcc, true); break;
        case 0x2C: set(Sub, Vec, kAcc, true); break;
        case 0x2D: set(Msub, Vec, kAcc, true); break;
        case 0x2E: set(Opmula, Vec, kAcc, true); break;
        default: break;
        }
    }
    return UpperOp{kind, src, target, flags, frac};
}

Upper upper(std::uint32_t hi, bool flags_live, bool guard = false, bool lazy = false) {
    Upper u;
    // guard: flags no instruction of this program reads; computed only when VU1 memory reads flags (fon)
    const bool wrap = guard && !flags_live;
    flags_live = flags_live || guard;
    const auto fon = [wrap](const std::string &s) { return wrap ? "if (fon) { " + s + "} " : s; };
    // lazy: no instruction of this program can read this MAC/STATUS (only the state left at an exit, a kick or the
    // next flag access): accumulate it (LazyFlags) instead of computing it and recording it in the flag pipeline.
    const auto vset = [lazy](const std::string &x, unsigned d) {
        return lazy ? std::format("lz.add({}, {}u); ", x, d) : std::format("vflags(r, {}, {}u); fl.set_mac(r.mac, r.status); ", x, d);
    };
    const unsigned dest = (hi >> 21) & 15u, ft = (hi >> 16) & 31u, fs = (hi >> 11) & 31u, bc = hi & 3u;
    const UpperOp op = decode_upper(hi);
    const Kind kind = op.kind;
    const Src src = op.src;
    const int target = op.target, frac = op.frac;
    const bool flags = op.flags;
    if (kind == Nop) return u;
    if (kind == Clip) {
        u.pre = std::format("const std::uint32_t uclip = clip_value(r, r.vf[{}], r.vf[{}].w[3]); ", fs, ft);
        u.post = "r.clip = uclip; fl.set_clip(uclip, fl.now()); ";
        return u;
    }
    unsigned d = dest;
    if (kind == Opmula || kind == Opmsub) d = 0xE;
    if (d == 0 || (target == 0 && !(flags && flags_live))) return u;
    const auto b = [&](int i) -> std::string {
        switch (src) {
        case Vec: return vf(ft, i);
        case Bc: return vf(ft, static_cast<int>(bc));
        case Q: return "r.q";
        default: return "r.i";
        }
    };
    const std::string dst = target == kAcc ? "r.acc" : std::format("r.vf[{}]", target);
    const bool vector = kind == Add || kind == Sub || kind == Mul || kind == Madd || kind == Msub || kind == Max || kind == Min || kind == Abs || kind == Ftoi || kind == Itof;
    const bool arithmetic = kind == Add || kind == Sub || kind == Mul || kind == Madd || kind == Msub;
    if (target != 0) {
        u.target = target;
        u.mask = d;
        u.normalized = vector && arithmetic;
    }
    if (arithmetic) {
        const auto operand = [&](unsigned reg) -> std::string {
            if (!reg) return vreg(0);
            u.shadow_reads.push_back(static_cast<int>(reg));
            return shadow(static_cast<int>(reg));
        };
        std::string nb;
        switch (src) {
        case Vec: nb = operand(ft); break;
        case Bc:
            if (ft) u.shadow_reads.push_back(static_cast<int>(ft));
            nb = ft ? std::format("vsplat(n{}[{}])", ft, bc) : std::format("vsplat({})", vf(0, static_cast<int>(bc)));
            break;
        case Q: nb = "vfix(vsplat(r.q))"; break;
        default: nb = "vfix(vsplat(r.i))"; break;
        }
        const std::string ns = operand(fs);
        if (kind == Madd || kind == Msub) u.shadow_reads.push_back(kAcc);
        switch (kind) {
        case Add: u.pre += std::format("const v4u uv = vaddn({}, {}); ", ns, nb); break;
        case Sub: u.pre += std::format("const v4u uv = vsubn({}, {}); ", ns, nb); break;
        case Mul: u.pre += std::format("const v4u uv = vmuln({}, {}); ", ns, nb); break;
        case Madd: u.pre += std::format("const v4u uv = vmaddn(nacc, {}, {}); ", ns, nb); break;
        default: u.pre += std::format("const v4u uv = vmsubn(nacc, {}, {}); ", ns, nb); break;
        }
    }
    if (vector) {
        std::string vb;
        switch (src) {
        case Vec: vb = vreg(ft); break;
        case Bc: vb = std::format("vsplat({})", vf(ft, static_cast<int>(bc))); break;
        case Q: vb = "vsplat(r.q)"; break;
        default: vb = "vsplat(r.i)"; break;
        }
        const std::string vs = vreg(fs);
        std::string e;
        switch (kind) {
        case Max: e = std::format("vmax({}, {})", vs, vb); break;
        case Min: e = std::format("vmin({}, {})", vs, vb); break;
        case Abs: e = std::format("vabs({})", vs); break;
        case Ftoi: e = std::format("vftoi({}, {})", vs, frac); break;
        case Itof: e = std::format("vitof({}, {})", vs, frac); break;
        default: break;
        }
        if (!e.empty()) u.pre += std::format("const v4u uv = {}; ", e);
        if (target == 0) {
            u.post = fon(vset("uv", d));
            u.sets_flags = true;
            return u;
        }
        if (d == 0xF) u.post += std::format("vstore({}, uv); ", dst);
        else u.post += std::format("vstore({0}, vsel(vload({0}), uv, {1})); ", dst, lane_mask(d));
        u.sets_flags = flags;
        // vflags tests the result still in uv: the same bits as flags() on the stored dest lanes
        if (flags && flags_live) u.post += fon(vset("uv", d));
        return u;
    }
    for (int i = 0; i < 4; ++i) {
        if (!lane(d, i)) continue;
        std::string e;
        switch (kind) {
        case Add: e = std::format("add({}, {})", vf(fs, i), b(i)); break;
        case Sub: e = std::format("sub({}, {})", vf(fs, i), b(i)); break;
        case Mul: e = std::format("mul({}, {})", vf(fs, i), b(i)); break;
        case Madd: e = std::format("madd(r.acc.w[{}], {}, {})", i, vf(fs, i), b(i)); break;
        case Msub: e = std::format("msub(r.acc.w[{}], {}, {})", i, vf(fs, i), b(i)); break;
        case Max: e = std::format("max({}, {})", vf(fs, i), b(i)); break;
        case Min: e = std::format("min({}, {})", vf(fs, i), b(i)); break;
        case Abs: e = std::format("({} & 0x7FFFFFFFu)", vf(fs, i)); break;
        case Ftoi: e = std::format("fp::to_fixed({}, {})", vf(fs, i), frac); break;
        case Itof: e = std::format("fp::from_fixed(r.vf[{}].sw[{}], {})", fs, i, frac); break;
        case Opmula: {
            static const int a[3] = {1, 2, 0}, c[3] = {2, 0, 1};
            e = std::format("mul({}, {})", vf(fs, a[i]), vf(ft, c[i]));
            break;
        }
        case Opmsub: {
            static const int a[3] = {1, 2, 0}, c[3] = {2, 0, 1};
            e = std::format("msub(r.acc.w[{}], {}, {})", i, vf(fs, a[i]), vf(ft, c[i]));
            break;
        }
        default: break;
        }
        u.pre += std::format("const std::uint32_t u{} = {}; ", kLane[i], e);
    }
    if (target == 0) {
        std::string post = "{ Reg128 uf{}; ";
        for (int i = 0; i < 4; ++i)
            if (lane(d, i)) post += std::format("uf.w[{}] = u{}; ", i, kLane[i]);
        post += lazy ? vset("vload(uf)", d) + "} " : std::format("flags(r, uf, {}u); fl.set_mac(r.mac, r.status); }} ", d);
        u.post = fon(post);
        u.sets_flags = true;
        return u;
    }
    {  // F7.4 (0010): one 16-byte blend, not 4-byte stores the shadow's vector load reads back at once
        std::string v = "v4u{";
        for (int i = 0; i < 4; ++i) v += std::string(i ? ", " : "") + (lane(d, i) ? std::format("u{}", kLane[i]) : std::string("0u"));
        u.post += std::format("vstore({0}, vsel(vload({0}), {1}}}, {2})); ", dst, v, lane_mask(d));
    }
    u.sets_flags = flags;
    if (flags && flags_live) u.post += fon(lazy ? vset(std::format("vload({})", dst), d) : std::format("flags(r, {}, {}u); fl.set_mac(r.mac, r.status); ", dst, d));
    return u;
}

std::string lanes_copy(unsigned dest, const std::string &to, const std::string &from_qword) {
    if (dest == 0xF) return std::format("std::memcpy(&{}, {}, 16); ", to, from_qword);
    // F7.4 (0010): one 16-byte load and a blend, never 4-byte stores into the register that a vector load reads back
    // at once (a store that cannot be forwarded to the wider load stalls)
    return std::format("{{ v4u t; std::memcpy(&t, {}, 16); vstore({}, vsel(vload({}), t, {})); }} ", from_qword, to, to, lane_mask(dest));
}

std::string lanes_store(unsigned dest, const std::string &qword_expr, const std::string &from) {
    if (dest == 0xF) return std::format("std::memcpy({}, &{}, 16); ", qword_expr, from);
    // F7.4 (0010): read-modify-write of the whole qword (the qword is 16-byte aligned inside VU memory)
    return std::format("{{ v4u t; std::memcpy(&t, {0}, 16); t = vsel(t, vload({1}), {2}); std::memcpy({0}, &t, 16); }} ", qword_expr, from, lane_mask(dest));
}

struct Lower {
    std::string code;
    // Runs after the upper instruction of the pair has committed its flags (FSSET)
    std::string after_upper;
    int writes = -1;
    bool reads_flags = false, reads_status = false;
    bool branch = false, jump = false;
    std::uint32_t target = 0;
    bool supported = true;
};

Lower lower(std::uint32_t w, std::uint32_t pc) {
    Lower l;
    const unsigned dest = (w >> 21) & 15u, it = (w >> 16) & 15u, is = (w >> 11) & 15u, id = (w >> 6) & 15u;
    const unsigned ft = (w >> 16) & 31u, fs = (w >> 11) & 31u;
    const std::int32_t imm11 = static_cast<std::int32_t>(w << 21) >> 21;
    std::string &c = l.code;
    if ((w >> 25) == 0x40u) {
        const unsigned funct = w & 63u;
        if (funct < 0x3C) {
            switch (funct) {
            case 0x30: c = std::format("set_vi(r, {}, r.vi[{}] + r.vi[{}]); ", id, is, it); break;
            case 0x31: c = std::format("set_vi(r, {}, r.vi[{}] - r.vi[{}]); ", id, is, it); break;
            case 0x32: c = std::format("set_vi(r, {}, r.vi[{}] + {}u); ", it, is, static_cast<std::uint32_t>(static_cast<std::int32_t>(((w >> 6) & 31u) << 27) >> 27)); break;
            case 0x34: c = std::format("set_vi(r, {}, r.vi[{}] & r.vi[{}]); ", id, is, it); break;
            case 0x35: c = std::format("set_vi(r, {}, r.vi[{}] | r.vi[{}]); ", id, is, it); break;
            default: l.supported = false; break;
            }
            return l;
        }
        const unsigned index = ((w >> 6) & 31u) * 4u + (funct & 3u);
        const unsigned fsf = (w >> 21) & 3u, ftf = (w >> 23) & 3u;
        switch (index) {
        case 0x30:
            if (ft) l.writes = static_cast<int>(ft);
            if (ft) c = std::format("vstore(r.vf[{0}], vsel(vload(r.vf[{0}]), vload(r.vf[{1}]), {2})); ", ft, fs, lane_mask(dest));
            break;
        case 0x31:
            if (ft) l.writes = static_cast<int>(ft);
            if (ft) {
                c = std::format("{{ const v4u m = vload(r.vf[{}]); ", fs);
                c += std::format("vstore(r.vf[{0}], vsel(vload(r.vf[{0}]), __builtin_shufflevector(m, m, 1, 2, 3, 0), {1})); }} ", ft, lane_mask(dest));
            }
            break;
        case 0x34:
            if (ft) l.writes = static_cast<int>(ft);
            c = std::format("{{ const std::uint8_t *q = qword(mem, r.vi[{}]); ", is);
            if (ft) c += lanes_copy(dest, std::format("r.vf[{}]", ft), "q");
            c += std::format("set_vi(r, {}, r.vi[{}] + 1u); }} ", is, is);
            break;
        case 0x35:
            c = std::format("{{ std::uint8_t *q = qword(mem, r.vi[{}]); ", it) + lanes_store(dest, "q", std::format("r.vf[{}]", fs)) +
                std::format("set_vi(r, {}, r.vi[{}] + 1u); }} ", it, it);
            break;
        case 0x36:
            if (ft) l.writes = static_cast<int>(ft);
            c = std::format("{{ set_vi(r, {}, r.vi[{}] - 1u); const std::uint8_t *q = qword(mem, r.vi[{}]); ", is, is, is);
            if (ft) c += lanes_copy(dest, std::format("r.vf[{}]", ft), "q");
            c += "} ";
            break;
        case 0x37:
            c = std::format("{{ set_vi(r, {}, r.vi[{}] - 1u); std::uint8_t *q = qword(mem, r.vi[{}]); ", it, it, it) +
                lanes_store(dest, "q", std::format("r.vf[{}]", fs)) + "} ";
            break;
        case 0x38: c = std::format("{{ const std::uint32_t qb = fl.begin_q(r); vu::div(r, r.vf[{}].w[{}], r.vf[{}].w[{}]); fl.end_q(r, qb, 7u); }} ", fs, fsf, ft, ftf); break;
        case 0x39: c = std::format("{{ const std::uint32_t qb = fl.begin_q(r); vu::sqrt(r, r.vf[{}].w[{}]); fl.end_q(r, qb, 7u); }} ", ft, ftf); break;
        case 0x3A: c = std::format("{{ const std::uint32_t qb = fl.begin_q(r); vu::rsqrt(r, r.vf[{}].w[{}], r.vf[{}].w[{}]); fl.end_q(r, qb, 13u); }} ", fs, fsf, ft, ftf); break;
        case 0x3B: c = "fl.flush_q(r); "; break;
        case 0x3C: c = std::format("set_vi(r, {}, r.vf[{}].w[{}]); ", it, fs, fsf); break;
        case 0x3D:
            if (ft) l.writes = static_cast<int>(ft);
            if (ft) {
                c = std::format("{{ const std::uint32_t v = static_cast<std::uint32_t>(static_cast<std::int32_t>(static_cast<std::int16_t>(r.vi[{}]))); ", is);
                c += std::format("vstore(r.vf[{0}], vsel(vload(r.vf[{0}]), vsplat(v), {1})); }} ", ft, lane_mask(dest));
            }
            break;
        case 0x3E:
            for (int i = 0; i < 4; ++i)
                if (lane(dest, i)) {
                    c = std::format("{{ std::uint16_t v; std::memcpy(&v, qword(mem, r.vi[{}]) + {}, 2); set_vi(r, {}, v); }} ", is, i * 4, it);
                    break;
                }
            break;
        case 0x3F:
            c = std::format("{{ std::uint8_t *q = qword(mem, r.vi[{}]); const std::uint32_t v = r.vi[{}]; ", is, it);
            for (int i = 0; i < 4; ++i) if (lane(dest, i)) c += std::format("std::memcpy(q + {}, &v, 4); ", i * 4);
            c += "} ";
            break;
        case 0x40:
            if (ft) l.writes = static_cast<int>(ft);
            c = "r.r = vu::rand_next(r.r); ";
            if (ft) c += std::format("vstore(r.vf[{0}], vsel(vload(r.vf[{0}]), vsplat(r.r | fp::kOne), {1})); ", ft, lane_mask(dest));
            break;
        case 0x41:
            if (ft) l.writes = static_cast<int>(ft);
            if (ft) c += std::format("vstore(r.vf[{0}], vsel(vload(r.vf[{0}]), vsplat((r.r & 0x7FFFFFu) | fp::kOne), {1})); ", ft, lane_mask(dest));
            break;
        case 0x42: c = std::format("r.r = r.vf[{}].w[{}] & 0x7FFFFFu; ", fs, fsf); break;
        case 0x43: c = std::format("r.r = (r.r ^ r.vf[{}].w[{}]) & 0x7FFFFFu; ", fs, fsf); break;
        case 0x64:
            if (ft) l.writes = static_cast<int>(ft);
            if (ft) c += std::format("vstore(r.vf[{0}], vsel(vload(r.vf[{0}]), vsplat(r.p), {1})); ", ft, lane_mask(dest)); break;
        case 0x68: c = std::format("set_vi(r, {}, vu::top(1)); ", it); break;
        case 0x69: c = std::format("set_vi(r, {}, vu::itop(1)); ", it); break;
        case 0x6C: c = std::format("vu::kick(1, r.vi[{}]); ", is); break;
        case 0x70: case 0x71: case 0x72: case 0x73: case 0x74: case 0x75: case 0x76: case 0x78: case 0x79: case 0x7A: case 0x7C: case 0x7D: case 0x7E:
            c = std::format("efu(r, {}u, {}u, {}u); ", index, fs, fsf);
            break;
        case 0x7B: break;
        default: l.supported = false; break;
        }
        return l;
    }
    const std::uint32_t imm15 = ((w >> 10) & 0x7800u) | (w & 0x7FFu);
    const std::uint32_t imm12 = ((w >> 10) & 0x800u) | (w & 0x7FFu);
    const std::uint32_t target = (pc + 8u + static_cast<std::uint32_t>(imm11) * 8u) & kMask;
    switch (w >> 25) {
    case 0x00:
        if (ft) l.writes = static_cast<int>(ft);
        c = std::format("{{ const std::uint8_t *q = qword(mem, r.vi[{}] + {}u); ", is, static_cast<std::uint32_t>(imm11));
        if (ft) c += lanes_copy(dest, std::format("r.vf[{}]", ft), "q");
        c += "} ";
        break;
    case 0x01:
        c = std::format("{{ std::uint8_t *q = qword(mem, r.vi[{}] + {}u); ", it, static_cast<std::uint32_t>(imm11)) + lanes_store(dest, "q", std::format("r.vf[{}]", fs)) + "} ";
        break;
    case 0x04:
        for (int i = 0; i < 4; ++i)
            if (lane(dest, i)) {
                c = std::format("{{ std::uint16_t v; std::memcpy(&v, qword(mem, r.vi[{}] + {}u) + {}, 2); set_vi(r, {}, v); }} ", is, static_cast<std::uint32_t>(imm11), i * 4, it);
                break;
            }
        break;
    case 0x05:
        c = std::format("{{ std::uint8_t *q = qword(mem, r.vi[{}] + {}u); const std::uint32_t v = r.vi[{}]; ", is, static_cast<std::uint32_t>(imm11), it);
        for (int i = 0; i < 4; ++i) if (lane(dest, i)) c += std::format("std::memcpy(q + {}, &v, 4); ", i * 4);
        c += "} ";
        break;
    case 0x08: c = std::format("set_vi(r, {}, r.vi[{}] + {}u); ", it, is, imm15); break;
    case 0x09: c = std::format("set_vi(r, {}, r.vi[{}] - {}u); ", it, is, imm15); break;
    case 0x10: c = std::format("set_vi(r, 1, (fl.clip() & 0xFFFFFFu) == {}u ? 1u : 0u); ", w & 0xFFFFFFu); break;
    case 0x11: c = std::format("r.clip = {}u; fl.set_clip(r.clip, fl.now() - 4u); ", w & 0xFFFFFFu); break;
    case 0x12: c = std::format("set_vi(r, 1, (fl.clip() & {}u) ? 1u : 0u); ", w & 0xFFFFFFu); break;
    case 0x13: c = std::format("set_vi(r, 1, ((fl.clip() | {}u) & 0xFFFFFFu) == 0xFFFFFFu ? 1u : 0u); ", w & 0xFFFFFFu); break;
    case 0x14: c = std::format("set_vi(r, {}, (fl.status() & 0xFFFu) == {}u ? 1u : 0u); ", it, imm12); l.reads_flags = l.reads_status = true; break;
    case 0x15: l.after_upper = std::format("r.status = (r.status & 0x3Fu) | {}u; fl.force_mac(r.mac, r.status); ", imm12 & 0xFC0u); l.reads_flags = l.reads_status = true; break;
    case 0x16: c = std::format("set_vi(r, {}, fl.status() & {}u); ", it, imm12); l.reads_flags = l.reads_status = true; break;
    case 0x17: c = std::format("set_vi(r, {}, (fl.status() & 0xFFFu) | {}u); ", it, imm12); l.reads_flags = l.reads_status = true; break;
    case 0x18: c = std::format("set_vi(r, {}, (fl.mac() & 0xFFFFu) == r.vi[{}] ? 1u : 0u); ", it, is); l.reads_flags = true; break;
    case 0x1A: c = std::format("set_vi(r, {}, fl.mac() & r.vi[{}]); ", it, is); l.reads_flags = true; break;
    case 0x1B: c = std::format("set_vi(r, {}, (fl.mac() & 0xFFFFu) | r.vi[{}]); ", it, is); l.reads_flags = true; break;
    case 0x1C: c = std::format("set_vi(r, {}, fl.clip() & 0xFFFu); ", it); break;
    case 0x20: c = "pend = true; "; l.branch = true; l.target = target; break;
    case 0x21: c = std::format("set_vi(r, {}, {}u); pend = true; ", it, (pc + 16u) / 8u); l.branch = true; l.target = target; break;
    case 0x24: c = std::format("jpc = (static_cast<std::uint32_t>(r.vi[{}]) * 8u) & {}u; pendj = true; ", is, kMask); l.jump = true; break;
    case 0x25: c = std::format("jpc = (static_cast<std::uint32_t>(r.vi[{}]) * 8u) & {}u; set_vi(r, {}, {}u); pendj = true; ", is, kMask, it, (pc + 16u) / 8u); l.jump = true; break;
    case 0x28: c = std::format("pend = r.vi[{}] == r.vi[{}]; ", is, it); l.branch = true; l.target = target; break;
    case 0x29: c = std::format("pend = r.vi[{}] != r.vi[{}]; ", is, it); l.branch = true; l.target = target; break;
    case 0x2C: c = std::format("pend = static_cast<std::int16_t>(r.vi[{}]) < 0; ", is); l.branch = true; l.target = target; break;
    case 0x2D: c = std::format("pend = static_cast<std::int16_t>(r.vi[{}]) > 0; ", is); l.branch = true; l.target = target; break;
    case 0x2E: c = std::format("pend = static_cast<std::int16_t>(r.vi[{}]) <= 0; ", is); l.branch = true; l.target = target; break;
    case 0x2F: c = std::format("pend = static_cast<std::int16_t>(r.vi[{}]) >= 0; ", is); l.branch = true; l.target = target; break;
    default: l.supported = false; break;
    }
    return l;
}

bool upper_sets_flags(std::uint32_t hi) { return upper(hi, true).sets_flags; }

void replace_all(std::string &s, const std::string &from, const std::string &to) {
    for (std::size_t at = s.find(from); at != std::string::npos; at = s.find(from, at + to.size())) s.replace(at, from.size(), to);
}

std::size_t occurrences(const std::string &s, const std::string &what) {
    std::size_t n = 0;
    for (std::size_t at = s.find(what); at != std::string::npos; at = s.find(what, at + what.size())) ++n;
    return n;
}

// The program works on local copies of the registers it uses and writes back the ones it changed where it leaves: at
// its end or into another program. Kept in r, every access would be a memory access, since nothing tells the compiler
// that VU memory does not overlap them. An XGKICK only reads VU memory. `out` is the caller's register file.
std::string local_registers(std::string o) {
    std::string declare, sync;
    replace_all(o, "set_vi(r, 0, ", "drop_vi(");
    replace_all(o, "r.vi[0]", "0u");
    for (int n = 1; n < 16; ++n) {
        const std::string set = std::format("set_vi(r, {}, ", n), get = std::format("r.vi[{}]", n);
        const bool written = o.find(set) != std::string::npos;
        if (!written && o.find(get) == std::string::npos) continue;
        replace_all(o, set, std::format("set_vi(i{}, ", n));
        replace_all(o, get, std::format("i{}", n));
        declare += std::format("    std::uint16_t i{} = out.vi[{}];\n", n, n);
        if (written) sync += std::format("out.vi[{}] = i{}; ", n, n);
    }
    for (int n = 0; n <= kAcc; ++n) {
        const std::string from = raw(n), local = n == kAcc ? "facc" : std::format("f{}", n), home = "out" + from.substr(1);
        // efu() is the one helper that takes a vector register by number.
        if (n < kAcc)
            for (int index = 0x70; index < 0x80; ++index) {
                const std::string call = std::format("efu(r, {}u, {}u, ", index, n);
                replace_all(o, call, std::format("{} = {}; ", from, local) + call);
            }
        const std::string keep = std::format("{} = {}; ", from, local);
        if (o.find(from) == std::string::npos) continue;
        // Only a register that nothing but vload() touches is known to be unchanged.
        const bool written = occurrences(o, from) != occurrences(o, "vload(" + from + ")");
        replace_all(o, keep, std::format("@{}@", n));
        replace_all(o, from, local);
        replace_all(o, std::format("@{}@", n), keep);
        declare += std::format("    Reg128 {} = {};\n", local, home);
        if (written) sync += std::format("{} = {}; ", home, local);
    }
    for (const char *name : {"q", "p", "i", "r", "mac", "status", "clip"}) {
        declare += std::format("    r.{} = out.{};\n", name, name);
        sync += std::format("out.{} = r.{}; ", name, name);
    }
    // The register file has to be read before anything copies it.
    const std::size_t pipe = o.find("    FlagPipe fl;\n");
    o.insert(pipe, "    Vu0Regs r;\n" + declare);
    replace_all(o, "(Vu0Regs &r, std::uint8_t *mem)", "(Vu0Regs &out, std::uint8_t *mem)");
    replace_all(o, "vu::interpret(", sync + "vu::interpret(");
    replace_all(o, "r.tpc = ", sync + "out.tpc = ");
    replace_all(o, "@SYNC@", sync);
    return o;
}

// The integer register a lower instruction's code writes, or -1.
int vi_written(const std::string &code) {
    const std::size_t at = code.find("set_vi(r, ");
    if (at == std::string::npos) return -1;
    return std::atoi(code.c_str() + at + 10);
}

std::string generate(const Program &p, std::string &name) {
    const std::vector<std::uint32_t> pcs = ps2::vu::reachable(p.code.data(), kMask, p.entry);
    std::set<std::uint32_t> in(pcs.begin(), pcs.end());
    std::map<std::uint32_t, Lower> lowers;
    bool any_status = false, any_flags = false, any_q = false, any_clip = false, any_lazy = false;
    for (std::uint32_t pc : pcs) {
        const std::uint32_t lo = word(p.code, pc), hi = word(p.code, pc + 4);
        Lower l;
        if (!(hi & 0x80000000u)) l = lower(lo, pc);
        if (ps2::vu::branch_in_delay_slot(p.code.data(), kMask, pc)) l.supported = false;
        for (const std::uint32_t latency : {7u, 13u})
            replace_all(l.code, std::format("fl.end_q(r, qb, {}u)", latency), std::format("fl.end_q(r, qb, {}u)", ps2::vu::q_delay(p.code.data(), kMask, pc, latency)));
        any_status = any_status || l.reads_status;
        any_flags = any_flags || l.reads_flags;
        any_q = any_q || l.code.find("fl.end_q(") != std::string::npos;
        any_clip = any_clip || ps2::vu::reads_clip(lo, hi);
        lowers[pc] = l;
    }
    std::map<std::uint32_t, bool> live_in;
    const auto successors = [&](std::uint32_t pc) {
        std::vector<std::int64_t> s{static_cast<std::int64_t>((pc + 8u) & kMask)};
        const std::uint32_t prev = (pc - 8u) & kMask;
        if (in.count(prev)) {
            const Lower &pl = lowers[prev];
            const std::uint32_t phi = word(p.code, prev + 4);
            if (pl.branch) s.push_back(pl.target);
            if (pl.jump || (phi & 0x40000000u)) s.push_back(-1);
        }
        return s;
    };
    for (std::uint32_t pc : pcs) live_in[pc] = false;
    for (bool changed = true; changed;) {
        changed = false;
        for (auto it = pcs.rbegin(); it != pcs.rend(); ++it) {
            const std::uint32_t pc = *it;
            bool out = false;
            for (std::int64_t s : successors(pc)) out = out || s < 0 || !in.count(static_cast<std::uint32_t>(s)) || live_in[static_cast<std::uint32_t>(s)];
            const std::uint32_t hi = word(p.code, pc + 4);
            bool reader_near = false;
            for (std::uint32_t k = 1; k <= 3; ++k) {
                const std::uint32_t q = (pc + 8u * k) & kMask;
                if (in.count(q) && (lowers[q].reads_flags || lowers[q].branch || lowers[q].jump)) reader_near = true;
            }
            const bool kills = upper_sets_flags(hi) && !reader_near;
            const bool v = lowers[pc].reads_flags || (!kills && out);
            if (v != live_in[pc]) {
                live_in[pc] = v;
                changed = true;
            }
        }
    }
    // F7.4: the same analysis with exits not counted as readers: an instruction whose MAC/STATUS no instruction of the
    // program can read (read_live false after it) only matters through the state at an exit, a kick or the next flag
    // access, so it can be accumulated lazily (LazyFlags) instead of entering the flag pipeline.
    std::map<std::uint32_t, bool> read_in;
    for (std::uint32_t pc : pcs) read_in[pc] = false;
    for (bool changed = true; changed;) {
        changed = false;
        for (auto it = pcs.rbegin(); it != pcs.rend(); ++it) {
            const std::uint32_t pc = *it;
            bool out = false;
            for (std::int64_t s : successors(pc)) out = out || (s >= 0 && in.count(static_cast<std::uint32_t>(s)) && read_in[static_cast<std::uint32_t>(s)]);
            const std::uint32_t hi = word(p.code, pc + 4);
            bool reader_near = false;
            for (std::uint32_t k = 1; k <= 3; ++k) {
                const std::uint32_t q = (pc + 8u * k) & kMask;
                if (in.count(q) && (lowers[q].reads_flags || lowers[q].branch || lowers[q].jump)) reader_near = true;
            }
            const bool kills = upper_sets_flags(hi) && !reader_near;
            const bool v = lowers[pc].reads_flags || (!kills && out);
            if (v != read_in[pc]) {
                read_in[pc] = v;
                changed = true;
            }
        }
    }
    std::map<std::uint32_t, int> def;
    std::map<std::uint32_t, std::vector<std::uint32_t>> preds;
    std::set<std::uint32_t> targets;
    for (std::uint32_t pc : pcs) {
        const std::uint32_t lo = word(p.code, pc), hi = word(p.code, pc + 4);
        def[pc] = (hi & 0x80000000u) || ps2::vu::branch_delay_exempt(lo) ? -1 : vi_written(lowers[pc].code);
        if (lowers[pc].branch) targets.insert(lowers[pc].target & kMask);
        for (std::int64_t s : successors(pc))
            if (s >= 0 && in.count(static_cast<std::uint32_t>(s))) preds[static_cast<std::uint32_t>(s)].push_back(pc);
    }
    std::map<std::uint32_t, int> delay;
    std::set<std::uint32_t> keep_bk, set_bi;
    for (std::uint32_t pc : pcs) {
        if (!lowers[pc].branch) continue;
        const std::uint32_t lo = word(p.code, pc), op = lo >> 25, it = (lo >> 16) & 15u, is = (lo >> 11) & 15u;
        std::uint32_t reads = 0;
        if (op == 0x28 || op == 0x29) reads = (1u << is) | (1u << it);
        else if (op >= 0x2C && op <= 0x2F) reads = 1u << is;
        reads &= ~1u;
        bool hit = false;
        for (std::uint32_t q : preds[pc]) hit = hit || (def[q] > 0 && ((reads >> def[q]) & 1u));
        if (!hit) continue;
        const bool dynamic = pc == (p.entry & kMask) || targets.count(pc) || !in.count((pc - 8u) & kMask);
        delay[pc] = dynamic ? 2 : 1;
        for (std::uint32_t q : preds[pc]) {
            if (def[q] > 0) keep_bk.insert(q);
            if (dynamic) set_bi.insert(q);
        }
    }
    std::set<int> shadowed;
    for (std::uint32_t pc : pcs)
        for (int reg : upper(word(p.code, pc + 4), true).shadow_reads) shadowed.insert(reg);
    name = std::format("vu1_{:016X}", p.key);
    std::string o = std::format("void {}(Vu0Regs &r, std::uint8_t *mem) {{\n    FlagPipe fl;\n    fl.start(r);\n    const bool fon = vu::flags_used(1);\n    (void)fon;\n    bool pend = false, pendj = false, ending = false;\n    std::uint32_t jpc = 0;\n    (void)pend;\n    (void)pendj;\n    (void)ending;\n    (void)jpc;\n",
                                name);
    if (!delay.empty()) o += "    std::uint16_t bk = 0, next_bk = 0;\n    unsigned bi = 0;\n    (void)bk;\n    (void)next_bk;\n    (void)bi;\n";
    for (int reg : shadowed) o += std::format("    v4u {} = vfix(vload({}));\n", shadow(reg), raw(reg));
    o += std::format("    goto {};\n", label(p.entry & kMask));
    for (std::uint32_t pc : pcs) {
        const std::uint32_t lo = word(p.code, pc), hi = word(p.code, pc + 4);
        bool out_live = false;
        for (std::int64_t s : successors(pc)) out_live = out_live || s < 0 || !in.count(static_cast<std::uint32_t>(s)) || live_in[static_cast<std::uint32_t>(s)];
        bool read_out = false;
        for (std::int64_t s : successors(pc)) read_out = read_out || (s >= 0 && in.count(static_cast<std::uint32_t>(s)) && read_in[static_cast<std::uint32_t>(s)]);
        // a lower instruction that reads flags in the same instruction is no exit from the lazy state either
        const bool lazy = !any_status && !read_out && !lowers[pc].reads_flags;
        const Upper u = upper(hi, any_status ? true : (any_flags && out_live), true, lazy);
        const Lower &l = lowers[pc];
        std::string body;
        if (u.post.find("lz.add(") != std::string::npos) any_lazy = true;
        // the exact MAC/STATUS before anything that reads, records or sets them (flush() is a no-op when nothing is pending)
        if ((l.reads_flags || u.post.find("vflags(r") != std::string::npos || u.post.find("flags(r") != std::string::npos || !l.supported))
            body += "lz.flush(r); ";
        if (keep_bk.count(pc)) body += std::format("next_bk = r.vi[{}]; ", def[pc]);
        body += u.pre;
        std::string lcode = l.code;
        if (const auto d = delay.find(pc); d != delay.end()) {
            for (int reg = 1; reg < 16; ++reg) {
                if (d->second == 2) replace_all(lcode, std::format("r.vi[{}]", reg), std::format("(bi == {} ? bk : r.vi[{}])", reg, reg));
                else if (reg == def[(pc - 8u) & kMask]) replace_all(lcode, std::format("r.vi[{}]", reg), "bk");
            }
        }
        if (hi & 0x80000000u) body += std::format("r.i = {}u; ", lo);
        else if (!l.supported) body += std::format("vu::interpret(1, {}u); return; ", pc);
        else body += lcode;
        if (keep_bk.count(pc)) body += "bk = next_bk; ";
        if (set_bi.count(pc)) body += std::format("bi = {}u; ", std::max(def[pc], 0));
        body += u.post;
        if (!(hi & 0x80000000u) && l.supported) body += l.after_upper;
        o += std::format("{}: {{ ++fl.t; ", label(pc));
        // waits count toward the clip flags only
        if (any_clip)
            if (const std::uint32_t wait = ps2::vu::stall(p.code.data(), kMask, pc)) o += std::format("fl.stalls += {}u; ", wait);
        if (any_q && ps2::vu::reads_q(hi)) {
            const ps2::vu::QRead kind = ps2::vu::q_read_kind(p.code.data(), kMask, pc);
            if (kind == ps2::vu::kQNew) o += "fl.flush_q(r); ";
            else if (kind == ps2::vu::kQDynamic) o += "fl.sync_q(r); ";
        }
        o += body;
        const int lower_write = (hi & 0x80000000u) || !l.supported ? -1 : l.writes;
        if (lower_write >= 0 && shadowed.count(lower_write)) o += std::format("{} = vfix(vload({})); ", shadow(lower_write), raw(lower_write));
        if (u.target >= 0 && u.target != lower_write && shadowed.count(u.target)) {
            if (!u.normalized) o += std::format("{} = vfix(vload({})); ", shadow(u.target), raw(u.target));
            else if (u.mask == 0xF) o += std::format("{} = uv; ", shadow(u.target));
            else o += std::format("{0} = vsel({0}, uv, {1}); ", shadow(u.target), lane_mask(u.mask));
        }
        if (hi & 0x40000000u) o += "ending = true; ";
        o += "}\n";
        const std::uint32_t prev = (pc - 8u) & kMask;
        if (in.count(prev)) {
            const Lower &pl = lowers[prev];
            const std::uint32_t phi = word(p.code, prev + 4);
            if (phi & 0x40000000u) {
                const std::string after = std::format("{}u", (pc + 8u) & kMask);
                const std::string tpc = pl.branch ? std::format("pend ? {}u : {}", pl.target & kMask, after) : pl.jump ? "pendj ? jpc : " + after : after;
                o += std::format("    if (ending) {{ r.tpc = {}; return; }}\n", tpc);
            }
            if (pl.branch) o += std::format("    if (pend) {{ pend = false; goto {}; }}\n", label(pl.target));
            if (pl.jump) o += "    if (pendj) { pendj = false; goto dispatch; }\n";
        }
        const std::uint32_t next = (pc + 8u) & kMask;
        if (!in.count(next)) o += std::format("    vu::interpret(1, {}u);\n    return;\n", next);
    }
    o += "dispatch:\n    vu::interpret(1, jpc);\n    return;\n}\n\n";
    if (any_q) {
        replace_all(o, "vu::interpret(", "fl.flush_q(r); vu::interpret(");
        replace_all(o, "r.tpc = ", "fl.flush_q(r); r.tpc = ");
    }
    if (!any_lazy) replace_all(o, "lz.flush(r); ", "");
    if (any_lazy) {
        replace_all(o, "vu::interpret(", "lz.flush(r); vu::interpret(");
        replace_all(o, "r.tpc = ", "lz.flush(r); r.tpc = ");
        replace_all(o, "vu::kick(", "lz.flush(r); vu::kick(");
        replace_all(o, "    FlagPipe fl;\n", "    FlagPipe fl;\n    LazyFlags lz;\n");
    }
    return local_registers(o);
}

// ---- VU0 (--vu0): GPL-3.0-or-later additions, see the git history ----
// VU0 programs are started by the EE and what they leave is game state, so the translation has to give the reference
// interpreter's bits (vu::run_reference): the PS2 number format (vuops0::x*), MAC/STATUS after every instruction that
// sets them, the Q, flag and branch pipelines as the interpreter runs them. What cannot be translated that way is
// refused and stays interpreted.

// How a pair can be entered: after any pair, in the delay slot of a conditional or an unconditional branch, or as the
// last pair after one with the end bit.
enum Mode : unsigned { kNormal = 1, kCondSlot = 2, kJumpSlot = 4, kEndSlot = 8 };

struct Flow {
    std::map<std::uint32_t, unsigned> modes;
    std::string refused;
};

Flow flow0(const std::vector<std::uint8_t> &code, std::uint32_t entry) {
    Flow f;
    std::vector<std::pair<std::uint32_t, unsigned>> work{{entry & kMask, kNormal}};
    while (!work.empty() && f.refused.empty()) {
        const auto [pc, mode] = work.back();
        work.pop_back();
        if (f.modes[pc] & mode) continue;
        f.modes[pc] |= mode;
        const std::uint32_t lo = word(code, pc), hi = word(code, pc + 4);
        const bool branch = !(hi & 0x80000000u) && ps2::vu::is_branch(lo), end = hi & 0x40000000u;
        if (branch && ps2::vu::is_jump_register(lo)) f.refused = std::format("register jump at {:04X}", pc);
        // A second branch would overwrite the pending target that determines TPC.
        if (mode == kEndSlot && branch) f.refused = std::format("branch after end at {:04X}", pc);
        if (mode == kCondSlot || mode == kJumpSlot) {
            if (branch) f.refused = std::format("branch in a delay slot at {:04X}", pc);
            if (end) f.refused = std::format("end bit in a delay slot at {:04X}", pc);
            const std::uint32_t prev = (pc - 8u) & kMask;
            work.push_back({ps2::vu::branch_target(word(code, prev), prev, kMask), kNormal});
        }
        if (mode == kJumpSlot || mode == kEndSlot) continue;
        work.push_back({(pc + 8u) & kMask, end ? kEndSlot : !branch ? kNormal : ps2::vu::is_unconditional(lo) ? kJumpSlot : kCondSlot});
    }
    return f;
}

Upper upper0(std::uint32_t hi, bool lazy) {
    Upper u;
    const unsigned dest = (hi >> 21) & 15u, ft = (hi >> 16) & 31u, fs = (hi >> 11) & 31u, bc = hi & 3u;
    const UpperOp op = decode_upper(hi);
    if (op.kind == Nop) return u;
    if (op.kind == Clip) {
        u.pre = std::format("const std::uint32_t uclip = clip0(r, {}, {}); ", vreg(fs), vf(ft, 3));
        u.post = "r.clip = uclip; fl.set_clip(uclip, fl.now()); ";
        return u;
    }
    const unsigned d = op.kind == Opmula || op.kind == Opmsub ? 0xEu : dest;
    const bool store = op.target != 0 && d != 0;
    if (!op.flags && !store) return u;
    const std::string s = vreg(fs), t = vreg(ft);
    std::string b;
    switch (op.src) {
    case Vec: b = t; break;
    case Bc: b = std::format("vsplat({})", vf(ft, static_cast<int>(bc))); break;
    case Q: b = "vsplat(r.q)"; break;
    default: b = "vsplat(r.i)"; break;
    }
    const std::string yzx = std::format("xyzx({})", s), zxy = std::format("xzxy({})", t);
    std::string e;
    switch (op.kind) {
    case Add: e = std::format("xadd({}, {})", s, b); break;
    case Sub: e = std::format("xsub({}, {})", s, b); break;
    case Mul: e = std::format("xmul({}, {})", s, b); break;
    case Madd: e = std::format("xmadd(vload(r.acc), {}, {})", s, b); break;
    case Msub: e = std::format("xmsub(vload(r.acc), {}, {})", s, b); break;
    case Max: e = std::format("vmax({}, {})", s, b); break;
    case Min: e = std::format("vmin({}, {})", s, b); break;
    case Abs: e = std::format("vabs({})", s); break;
    case Ftoi: e = std::format("xftoi({}, {})", s, op.frac); break;
    case Itof: e = std::format("xitof({}, {})", s, op.frac); break;
    case Opmula: e = std::format("xmul({}, {})", yzx, zxy); break;
    default: e = std::format("xmsub(vload(r.acc), {}, {})", yzx, zxy); break;
    }
    u.pre = std::format("const v4u uv = {}; ", e);
    const std::string dst = raw(op.target);
    if (store) u.post = d == 0xF ? std::format("vstore({}, uv); ", dst) : std::format("vstore({0}, vsel(vload({0}), uv, {1})); ", dst, lane_mask(d));
    // The interpreter sets MAC and STATUS from the result even when it is not stored (vf0, no lane)
    if (op.flags) u.post += lazy ? std::format("lz.add(uv, {}u); ", d) : std::format("vflags(r, uv, {}u); fl.set_mac(r.mac, r.status); ", d);
    u.sets_flags = op.flags;
    return u;
}

// The vector registers as vuops0::F (the PS2's bits and binary64 side by side) instead of Reg128.
std::string both_forms(std::string o) {
    replace_all(o, "    Reg128 f0 = out.vf[0];", std::format("    const F f0({});", vreg(0)));
    replace_all(o, "    Reg128 f", "    F f");
    replace_all(o, "    LazyFlags lz;", "    LazyFlags0 lz;");
    replace_all(o, vreg(0), std::format("F({})", vreg(0)));
    replace_all(o, "const v4u uv = ", "const F uv = ");
    replace_all(o, "vsel(", "xsel(");
    o = std::regex_replace(o, std::regex(R"(vsplat\((f\d+)\.w\[(\d)\]\))"), "xbc<$2>($1)");
    o = std::regex_replace(o, std::regex(R"(std::memcpy\(&(f\d+), (\w+), 16\);)"), "$1 = xload($2);");
    replace_all(o, "vsplat(", "xsplat(");
    return o;
}

// both_forms with vuops0::N: the program for numbers in the range where nothing has to be clamped or flushed.
std::string near_forms(std::string o) {
    replace_all(o, "    F f", "    N f");
    replace_all(o, "const F ", "const N ");
    replace_all(o, "F(v4u{", "N(v4u{");
    replace_all(o, " = xload(", " = nload(");
    replace_all(o, "xsplat(", "nsplat(");
    return o;
}

// What the numbers in a register can be, for near_forms(): every known lane is zero or a multiple of 2^lo of at most
// 2^hi, so a result stays a normal number of binary32 and of the PS2 as long as lo >= -126 and hi <= 127. A lane whose
// bounds are not known or not good enough is checked where it is used (Range::need: a normal number in
// [2^-36, 2^44) or zero, so a multiple of 2^-59) and known from there on.
struct Bounds {
    bool known = false;
    int lo = 0, hi = 0;
    bool operator==(const Bounds &) const = default;
    bool good() const { return known && lo >= -126 && hi <= 127; }
};
constexpr int kRegI = 33, kRegQ = 34;
constexpr Bounds kChecked{true, -59, 44};
using BoundsState = std::array<std::array<Bounds, 4>, 35>;

struct RangeProof {
    std::map<std::uint32_t, std::map<int, unsigned>> checks;  // pc -> register -> lanes, 8 is x

    // The operand lanes an instruction calculates with: register and lane for a result lane.
    struct Operand {
        int reg;
        int lane;
    };
    static std::vector<Operand> operands(std::uint32_t hi, const UpperOp &op, int i) {
        const int ft = (hi >> 16) & 31, fs = (hi >> 11) & 31, bc = hi & 3;
        static constexpr int kYzx[4] = {1, 2, 0, 3}, kZxy[4] = {2, 0, 1, 3};
        if (op.kind == Opmula) return {{fs, kYzx[i]}, {ft, kZxy[i]}};
        if (op.kind == Opmsub) return {{fs, kYzx[i]}, {ft, kZxy[i]}, {kAcc, i}};
        if (op.kind == Abs || op.kind == Ftoi || op.kind == Itof) return {{fs, i}};
        std::vector<Operand> o{{fs, i}};
        o.push_back(op.src == Vec ? Operand{ft, i} : op.src == Bc ? Operand{ft, bc} : Operand{op.src == Q ? kRegQ : kRegI, 0});
        if (op.kind == Madd || op.kind == Msub) o.push_back({kAcc, i});
        return o;
    }
    static unsigned dest_lanes(std::uint32_t hi, const UpperOp &op) { return op.kind == Opmula || op.kind == Opmsub ? 0xEu : (hi >> 21) & 15u; }
    static bool runs(std::uint32_t hi, const UpperOp &op) {
        return op.kind != Nop && op.kind != Clip && (op.flags || (op.target != 0 && dest_lanes(hi, op) != 0));
    }
    static bool calculates(const UpperOp &op) { return op.kind != Itof && op.kind != Max && op.kind != Min && op.kind != Abs; }

    static Bounds result(const UpperOp &op, const std::vector<Bounds> &b) {
        const auto widest = [](Bounds x, Bounds y, int more) { return Bounds{x.known && y.known, std::min(x.lo, y.lo), std::max(x.hi, y.hi) + more}; };
        const auto product = [&] { return Bounds{b[0].known && b[1].known, b[0].lo + b[1].lo, b[0].hi + b[1].hi}; };
        switch (op.kind) {
        case Add: case Sub: return widest(b[0], b[1], 1);
        case Mul: case Opmula: return product();
        case Madd: case Msub: case Opmsub: {
            const Bounds p = product();
            return p.good() ? widest(b[2], p, 1) : Bounds{};
        }
        case Max: case Min: return widest(b[0], b[1], 0);
        case Abs: return b[0];
        case Itof: return Bounds{true, -op.frac, 31};
        default: return Bounds{};
        }
    }

    // One pair: `s` before it becomes `s` after it. Adds the checks the pair needs.
    void step(BoundsState &s, std::uint32_t pc, std::uint32_t lo, std::uint32_t hi, const Lower &l, const std::array<unsigned, 33> &later) {
        const UpperOp op = decode_upper(hi);
        std::array<Bounds, 4> out{};
        const bool on = runs(hi, op);
        const unsigned d = dest_lanes(hi, op);
        s[kRegQ][0] = Bounds{};
        const auto apply = [&](int reg, unsigned lanes) {
            for (int i = 0; i < 4; ++i)
                if (lane(lanes, i)) {
                    Bounds &b = s[reg][i];
                    b = b.known ? Bounds{true, std::max(b.lo, kChecked.lo), std::min(b.hi, kChecked.hi)} : kChecked;
                }
        };
        if (const auto c = checks.find(pc); c != checks.end())
            for (const auto &[reg, lanes] : c->second) apply(reg, lanes);
        for (int i = 0; on && i < 4; ++i) {
            if (!lane(d, i)) continue;
            const std::vector<Operand> in = operands(hi, op, i);
            for (;;) {
                std::vector<Bounds> b;
                for (const Operand &o : in) b.push_back(s[o.reg][o.lane]);
                out[i] = result(op, b);
                bool enough = out[i].good();
                if (op.kind == Ftoi) enough = b[0].good();
                if (enough || !calculates(op)) break;
                // The lane that is not known, else the one with the least good bounds
                int worst = -1, loss = 0;
                for (std::size_t n = 0; n < in.size(); ++n) {
                    const int bad = !b[n].known ? 10000 : std::max(0, kChecked.lo - b[n].lo) + std::max(0, b[n].hi - kChecked.hi);
                    if (bad > loss) loss = bad, worst = static_cast<int>(n);
                }
                if (worst < 0) {
                    std::fprintf(stderr, "no bounds at %04X\n", pc);
                    std::exit(1);
                }
                const Operand &o = in[worst];
                unsigned lanes = o.reg > kAcc ? 8u : 8u >> o.lane;
                for (int k = 0; o.reg <= kAcc && k < 4; ++k)
                    if (lane(later[o.reg], k) && !s[o.reg][k].known) lanes |= 8u >> k;
                checks[pc][o.reg] |= lanes;
                apply(o.reg, lanes);
            }
        }
        if (hi & 0x80000000u) {
            const std::uint32_t mag = lo & 0x7FFFFFFFu;
            const int e = static_cast<int>(mag >> 23) - 127;
            s[kRegI][0] = mag == 0 ? Bounds{true, 200, -200} : Bounds{e > -127 && e < 128, e - 23, e + 1};
        } else if (l.writes > 0) {
            const unsigned kind = (lo >> 25) == 0x40u ? lo & 0x7FFu : 0u;
            const std::array<Bounds, 4> from = s[(lo >> 11) & 31u];
            for (int i = 0; i < 4; ++i)
                if (lane((lo >> 21) & 15u, i)) s[l.writes][i] = kind == 0x33Cu ? from[i] : Bounds{};
        }
        for (int i = 0; on && op.target > 0 && i < 4; ++i)
            if (lane(d, i)) s[op.target][i] = out[i];
    }

    // The checks as text, before the upper instruction reads its registers.
    std::string text(std::uint32_t pc) const {
        std::string t;
        if (const auto c = checks.find(pc); c != checks.end())
            for (const auto &[reg, lanes] : c->second)
                if (lanes == 1u) t += std::format("ck.need_w({}); ", raw(reg));
                else t += std::format("ck.need({}, {}u); ", reg == kRegQ ? "vsplat(r.q)" : reg == kRegI ? "vsplat(r.i)" : "vload(" + raw(reg) + ")", lanes);
        return t;
    }
};

// The function for one entry into one micro memory image, named @NAME@; empty and `refused` set when the program
// has something the translation does not cover.
std::string generate0(const std::vector<std::uint8_t> &code, std::uint32_t entry, std::string &refused) {
    const Flow flow = flow0(code, entry);
    if (!flow.refused.empty()) {
        refused = flow.refused;
        return {};
    }
    std::vector<std::uint32_t> pcs;
    std::set<std::uint32_t> in;
    for (const auto &[pc, mode] : flow.modes) {
        pcs.push_back(pc);
        in.insert(pc);
    }
    std::map<std::uint32_t, Lower> lowers;
    bool any_status = false, any_q = false, any_clip = false, any_lazy = false;
    for (std::uint32_t pc : pcs) {
        const std::uint32_t lo = word(code, pc), hi = word(code, pc + 4);
        Lower l;
        if (!(hi & 0x80000000u)) l = lower(lo, pc);
        // XGKICK, the EFU and VIF's TOP belong to VU1
        if (!l.supported || l.jump || l.code.find("vu::kick(") != std::string::npos || l.code.find("efu(") != std::string::npos) {
            refused = std::format("instruction at {:04X}", pc);
            return {};
        }
        for (const std::uint32_t latency : {7u, 13u})
            replace_all(l.code, std::format("fl.end_q(r, qb, {}u)", latency), std::format("fl.end_q(r, qb, {}u)", ps2::vu::q_delay(code.data(), kMask, pc, latency)));
        replace_all(l.code, "vu::top(1)", "vu::top(0)");
        replace_all(l.code, "vu::itop(1)", "vu::itop(0)");
        replace_all(l.code, "qword(mem, ", "qword0(mem, ");
        any_status = any_status || l.reads_status;
        any_q = any_q || l.code.find("fl.end_q(") != std::string::npos;
        any_clip = any_clip || ps2::vu::reads_clip(lo, hi);
        lowers[pc] = l;
    }
    // Where execution goes after the pair at pc, in the order it runs; -1 is the end of the program.
    const auto successors = [&](std::uint32_t pc) {
        std::vector<std::int64_t> s;
        const unsigned mode = flow.modes.at(pc);
        if (mode & (kCondSlot | kJumpSlot)) s.push_back(lowers[(pc - 8u) & kMask].target);
        if (mode & kEndSlot) s.push_back(-1);
        if (mode & (kNormal | kCondSlot)) s.push_back((pc + 8u) & kMask);
        return s;
    };
    // A flag read 1 to 3 pairs after a pair that sets MAC/STATUS still sees an older value (four cycles of delay).
    const auto read_within = [&](auto &&self, std::uint32_t pc, int pairs) -> bool {
        for (std::int64_t s : successors(pc)) {
            if (s < 0) continue;
            if (lowers[static_cast<std::uint32_t>(s)].reads_flags) return true;
            if (pairs > 1 && self(self, static_cast<std::uint32_t>(s), pairs - 1)) return true;
        }
        return false;
    };
    // read_in: the MAC/STATUS as they are before the pair can still be read by an instruction of the program. A pair
    // whose own result cannot be read (read_out false) only matters through the state left at the end: LazyFlags.
    std::map<std::uint32_t, bool> read_in, kills;
    for (std::uint32_t pc : pcs) {
        read_in[pc] = false;
        kills[pc] = decode_upper(word(code, pc + 4)).flags && !read_within(read_within, pc, 3);
    }
    const auto read_out = [&](std::uint32_t pc) {
        bool out = false;
        for (std::int64_t s : successors(pc)) out = out || (s >= 0 && read_in[static_cast<std::uint32_t>(s)]);
        return out;
    };
    for (bool changed = true; changed;) {
        changed = false;
        for (auto it = pcs.rbegin(); it != pcs.rend(); ++it) {
            const bool v = lowers[*it].reads_flags || (!kills[*it] && read_out(*it));
            if (v != read_in[*it]) {
                read_in[*it] = v;
                changed = true;
            }
        }
    }
    // A branch reads the integer registers as they were before the pair that ran right before it (BranchView).
    std::map<std::uint32_t, int> def;
    std::map<std::uint32_t, std::vector<std::uint32_t>> preds;
    bool may_loop = false;
    std::set<std::uint32_t> looped;  // where a jump back arrives: the million pairs are counted there
    for (std::uint32_t pc : pcs) {
        const std::uint32_t lo = word(code, pc), hi = word(code, pc + 4);
        def[pc] = (hi & 0x80000000u) || ps2::vu::branch_delay_exempt(lo) ? -1 : vi_written(lowers[pc].code);
        for (std::int64_t s : successors(pc)) {
            if (s < 0) continue;
            may_loop |= s <= pc;
            if (s <= pc) looped.insert(static_cast<std::uint32_t>(s));
            preds[static_cast<std::uint32_t>(s)].push_back(pc);
        }
    }
    std::map<std::uint32_t, int> delay;
    std::set<std::uint32_t> keep_bk, set_bi;
    for (std::uint32_t pc : pcs) {
        if (!lowers[pc].branch) continue;
        const std::uint32_t lo = word(code, pc), op = lo >> 25, it = (lo >> 16) & 15u, is = (lo >> 11) & 15u;
        std::uint32_t reads = 0;
        if (op == 0x28 || op == 0x29) reads = (1u << is) | (1u << it);
        else if (op >= 0x2C && op <= 0x2F) reads = 1u << is;
        reads &= ~1u;
        bool hit = false;
        for (std::uint32_t q : preds[pc]) hit = hit || (def[q] > 0 && ((reads >> def[q]) & 1u));
        if (!hit) continue;
        const std::uint32_t prev = (pc - 8u) & kMask;
        const bool dynamic = pc == (entry & kMask) || preds[pc].size() != 1 || preds[pc][0] != prev;
        delay[pc] = dynamic ? 2 : 1;
        for (std::uint32_t q : preds[pc]) {
            if (def[q] > 0) keep_bk.insert(q);
            if (dynamic) set_bi.insert(q);
        }
    }
    // A flag reader that can only see the result of one certain pair takes it from a variable of that pair. The rest
    // goes through FlagPipe; when no reader is left, nothing is recorded.
    std::map<std::uint32_t, std::uint32_t> mac_from, clip_from;  // reader -> the pair that set what it sees
    bool mac_pipe = any_status, clip_pipe = false;
    const auto source = [&](std::uint32_t reader, bool clip) -> std::int64_t {
        std::set<std::pair<std::uint32_t, int>> seen;
        std::vector<std::pair<std::uint32_t, int>> work{{reader, 0}};
        std::set<std::uint32_t> found, close;
        while (!work.empty()) {
            const auto [pc, age] = work.back();
            work.pop_back();
            if (pc == (entry & kMask)) return -1;
            for (std::uint32_t q : preds[pc]) {
                const int a = std::min(age + 1, 4);
                const UpperOp op = decode_upper(word(code, q + 4));
                if (clip ? op.kind == Clip : op.flags) {
                    // Waits can make a clip result visible earlier than four pairs later
                    if (a < 4 && clip) return -1;
                    (a < 4 ? close : found).insert(q);
                    if (a == 4) continue;
                }
                if (seen.insert({q, a}).second) work.push_back({q, a});
            }
        }
        if (found.size() != 1 || close.count(*found.begin())) return -1;
        return *found.begin();
    };
    for (std::uint32_t pc : pcs) {
        const std::string &c = lowers[pc].code;
        for (const bool clip : {false, true}) {
            if (c.find(clip ? "fl.clip()" : "fl.mac()") == std::string::npos) continue;
            const std::int64_t from = source(pc, clip);
            if (from < 0) (clip ? clip_pipe : mac_pipe) = true;
            else (clip ? clip_from : mac_from)[pc] = static_cast<std::uint32_t>(from);
        }
        clip_pipe = clip_pipe || c.find("fl.set_clip(") != std::string::npos;
    }
    if (mac_pipe) mac_from.clear();
    if (clip_pipe) clip_from.clear();
    std::set<std::uint32_t> mac_kept, clip_kept;
    for (const auto &[reader, from] : mac_from) mac_kept.insert(from);
    for (const auto &[reader, from] : clip_from) clip_kept.insert(from);

    // near_forms() starts over with the exact program when a check fails, so it must not have written anything.
    RangeProof proof;
    bool pure = true, calculates = false;
    for (std::uint32_t pc : pcs) {
        pure = pure && std::regex_search(lowers[pc].code, std::regex(R"((^|[^t]) std::uint8_t \*q)")) == false;
        const UpperOp op = decode_upper(word(code, pc + 4));
        calculates = calculates || (RangeProof::runs(word(code, pc + 4), op) && RangeProof::calculates(op));
    }
    if (pure && calculates) {
        std::map<std::uint32_t, std::array<unsigned, 33>> later;  // lanes that are calculated with from here on
        for (bool changed = true; changed;) {
            changed = false;
            for (auto it = pcs.rbegin(); it != pcs.rend(); ++it) {
                const std::uint32_t lo = word(code, *it), hi = word(code, *it + 4);
                const UpperOp op = decode_upper(hi);
                std::array<unsigned, 33> v{};
                for (std::int64_t s : successors(*it))
                    for (int n = 0; s >= 0 && n < 33; ++n) v[n] |= later[static_cast<std::uint32_t>(s)][n];
                const bool on = RangeProof::runs(hi, op);
                if (on && op.target > 0) v[op.target] &= ~RangeProof::dest_lanes(hi, op);
                if (lowers[*it].writes > 0) v[lowers[*it].writes] &= ~((lo >> 21) & 15u);
                for (int i = 0; on && RangeProof::calculates(op) && i < 4; ++i)
                    if (lane(RangeProof::dest_lanes(hi, op), i))
                        for (const RangeProof::Operand &x : RangeProof::operands(hi, op, i))
                            if (x.reg <= kAcc) v[x.reg] |= 8u >> x.lane;
                if (v != later[*it]) {
                    later[*it] = v;
                    changed = true;
                }
            }
        }
        std::map<std::uint32_t, BoundsState> before;
        BoundsState first{};
        first[0] = {Bounds{true, 200, -200}, Bounds{true, 200, -200}, Bounds{true, 200, -200}, Bounds{true, 0, 0}};
        before[entry & kMask] = first;
        for (bool changed = true; changed;) {
            changed = false;
            for (std::uint32_t pc : pcs) {
                const auto at = before.find(pc);
                if (at == before.end()) continue;
                BoundsState s = at->second;
                const auto had = proof.checks;
                proof.step(s, pc, word(code, pc), word(code, pc + 4), lowers[pc], later[pc]);
                changed = changed || had != proof.checks;
                for (std::int64_t to : successors(pc)) {
                    if (to < 0) continue;
                    const auto [next, fresh] = before.emplace(static_cast<std::uint32_t>(to), s);
                    changed = changed || fresh;
                    for (std::size_t n = 0; !fresh && n < s.size(); ++n)
                        for (int i = 0; i < 4; ++i) {
                            const Bounds a = next->second[n][i], b = s[n][i];
                            const Bounds j = a.known && b.known ? Bounds{true, std::min(a.lo, b.lo), std::max(a.hi, b.hi)} : Bounds{};
                            if (j == a) continue;
                            next->second[n][i] = j;
                            changed = true;
                        }
                }
            }
        }
    }
    std::string o = "void @NAME@(Vu0Regs &r, std::uint8_t *mem) {\n    FlagPipe fl;\n@START@    bool pend = false, ending = false;\n    (void)pend;\n    (void)ending;\n";
    if (!delay.empty()) o += "    std::uint16_t bk = 0, next_bk = 0;\n    unsigned bi = 0;\n    (void)bk;\n    (void)next_bk;\n    (void)bi;\n";
    if (may_loop) o += "    const auto limit = fl.t + 1'000'000u;\n";
    replace_all(o, "@START@", mac_pipe || clip_pipe ? "    fl.start(r);\n" : "");
    for (std::uint32_t pc : mac_kept) o += std::format("    std::uint32_t fm_{:04X} = 0;\n", pc);
    for (std::uint32_t pc : clip_kept) o += std::format("    std::uint32_t fc_{:04X} = 0;\n", pc);
    o += std::format("    goto {};\n", label(entry & kMask));
    for (std::size_t n = 0; n < pcs.size(); ++n) {
        const std::uint32_t pc = pcs[n], lo = word(code, pc), hi = word(code, pc + 4);
        const Lower &l = lowers[pc];
        const bool lazy = !any_status && !read_out(pc) && !l.reads_flags;
        Upper u = upper0(hi, lazy);
        if (!mac_pipe) {
            if (mac_kept.count(pc) && u.post.find("fl.set_mac(") == std::string::npos) {
                refused = std::format("flags at {:04X}", pc);
                return {};
            }
            replace_all(u.post, "fl.set_mac(r.mac, r.status); ", mac_kept.count(pc) ? std::format("fm_{:04X} = r.mac; ", pc) : "");
        }
        if (!clip_pipe) replace_all(u.post, "fl.set_clip(uclip, fl.now()); ", clip_kept.count(pc) ? std::format("fc_{:04X} = uclip; ", pc) : "");
        std::string body;
        if (u.post.find("lz.add(") != std::string::npos) any_lazy = true;
        // The exact MAC/STATUS before anything that reads, records or sets them (a no-op when nothing is pending)
        if ((l.reads_flags && mac_pipe) || u.post.find("vflags(r") != std::string::npos) body += "lz.flush(r); ";
        if (keep_bk.count(pc)) body += std::format("next_bk = r.vi[{}]; ", def[pc]);
        body += std::format("@CK{}@", pc) + u.pre;
        std::string lcode = l.code;
        if (const auto f = mac_from.find(pc); f != mac_from.end()) replace_all(lcode, "fl.mac()", std::format("fm_{:04X}", f->second));
        if (const auto f = clip_from.find(pc); f != clip_from.end()) replace_all(lcode, "fl.clip()", std::format("fc_{:04X}", f->second));
        if (const auto d = delay.find(pc); d != delay.end()) {
            for (int reg = 1; reg < 16; ++reg) {
                if (d->second == 2) replace_all(lcode, std::format("r.vi[{}]", reg), std::format("(bi == {} ? bk : r.vi[{}])", reg, reg));
                else if (reg == def[(pc - 8u) & kMask]) replace_all(lcode, std::format("r.vi[{}]", reg), "bk");
            }
        }
        if (hi & 0x80000000u) body += std::format("r.i = {}u; ", lo);
        else body += lcode;
        if (keep_bk.count(pc)) body += "bk = next_bk; ";
        if (set_bi.count(pc)) body += std::format("bi = {}u; ", std::max(def[pc], 0));
        body += u.post;
        if (!(hi & 0x80000000u)) body += l.after_upper;
        o += std::format("{}: {{ ", label(pc));
        if (looped.count(pc)) o += "if (fl.t >= limit) goto exhausted; ";
        o += "++fl.t; ";
        // Waits count toward the clip flags only
        if (any_clip)
            if (const std::uint32_t wait = ps2::vu::stall(code.data(), kMask, pc)) o += std::format("fl.stalls += {}u; ", wait);
        if (any_q && ps2::vu::reads_q(hi)) {
            const ps2::vu::QRead kind = ps2::vu::q_read_kind(code.data(), kMask, pc);
            if (kind == ps2::vu::kQNew) o += "fl.flush_q(r); ";
            else if (kind == ps2::vu::kQDynamic) o += "fl.sync_q(r); ";
        }
        o += body;
        if ((hi & 0x40000000u) && !(flow.modes.at(pc) & kEndSlot)) o += "ending = true; ";
        o += "}\n";
        const unsigned mode = flow.modes.at(pc);
        const std::uint32_t prev = (pc - 8u) & kMask, next = (pc + 8u) & kMask;
        if (mode & kEndSlot) {
            const Lower &pl = lowers[prev];
            o += std::format("    if (ending) {{ r.tpc = {}; return; }}\n", pl.branch ? std::format("pend ? {}u : {}u", pl.target & kMask, next) : std::format("{}u", next));
            if (hi & 0x40000000u) o += "    ending = true;\n";
        }
        if (mode & (kCondSlot | kJumpSlot)) o += std::format("    if (pend) {{ pend = false; goto {}; }}\n", label(lowers[prev].target));
        if (!(mode & (kNormal | kCondSlot))) o += std::format("    vu0::broken({}u);\n", next);
        else if (n + 1 == pcs.size() || pcs[n + 1] != next) o += std::format("    goto {};\n", label(next));
    }
    // Like run_reference, stop at about a million pairs without retiring pending Q or changing TPC.
    if (may_loop) o += "exhausted:\n    lz.flush(r); @SYNC@return;\n";
    o += "}\n\n";
    if (any_q) replace_all(o, "r.tpc = ", "fl.flush_q(r); r.tpc = ");
    if (!any_lazy) replace_all(o, "lz.flush(r); ", "");
    if (any_lazy) {
        replace_all(o, "r.tpc = ", "lz.flush(r); r.tpc = ");
        replace_all(o, "    FlagPipe fl;\n", "    FlagPipe fl;\n    LazyFlags lz;\n");
    }
    replace_all(o, "vflags(r, uv, ", "flags0(r, uv, ");
    std::string exact = o, fast = o;
    for (std::uint32_t pc : pcs) {
        replace_all(exact, std::format("@CK{}@", pc), "");
        replace_all(fast, std::format("@CK{}@", pc), proof.text(pc));
    }
    exact = both_forms(local_registers(exact));
    if (proof.checks.empty()) return exact;
    replace_all(exact, "void @NAME@(", "[[gnu::cold, gnu::noinline]] static void @NAME@x(");
    // Every way out: a failed check leaves for the exact program before anything is written back.
    replace_all(fast, "    if (ending) { ", "    if (ending) { if (ck.any()) goto bail; ");
    replace_all(fast, "if (fl.t >= limit) ", "if (fl.t >= limit || ck.any()) ");
    replace_all(fast, "exhausted:\n", "exhausted:\n    if (ck.any()) goto bail;\n");
    replace_all(fast, "    FlagPipe fl;\n", "    FlagPipe fl;\n    Range ck;\n");
    fast = near_forms(both_forms(local_registers(fast)));
    fast.resize(fast.rfind("}"));
    fast += "    return;\nbail:\n    @NAME@x(out, mem);\n}\n\n";
    return exact + fast;
}

int main0(const fs::path &in_dir, const fs::path &out_dir) {
    kMask = 4095u;
    struct Row {
        std::uint64_t image;
        std::uint32_t entry;
        std::string name;
    };
    std::vector<Row> rows;
    std::map<std::string, std::string> names;  // function text -> name: two images often share a program
    std::vector<std::pair<std::string, std::string>> functions;
    std::size_t images = 0, refused_count = 0;
    std::vector<fs::path> files;
    for (const auto &e : fs::directory_iterator(in_dir))
        if (e.path().extension() == ".bin") files.push_back(e.path());
    std::sort(files.begin(), files.end());
    for (const fs::path &path : files) {
        unsigned long long hash = 0;
        if (path.stem().string().size() != 16 || std::sscanf(path.stem().string().c_str(), "%llx", &hash) != 1) continue;
        std::vector<std::uint8_t> code(4096);
        std::ifstream f(path, std::ios::binary);
        f.read(reinterpret_cast<char *>(code.data()), 4096);
        if (f.gcount() != 4096 || ps2::vu0::image_hash(code.data()) != hash) {
            std::fprintf(stderr, "%s: not the image its name says, skipped\n", path.filename().string().c_str());
            continue;
        }
        ++images;
        std::set<std::uint32_t> entries;
        std::ifstream list(fs::path(path).replace_extension(".txt"));
        for (std::string line; std::getline(list, line);)
            if (!line.empty()) entries.insert(static_cast<std::uint32_t>(std::strtoul(line.c_str(), nullptr, 16)) & kMask & ~7u);
        for (std::uint32_t entry : entries) {
            std::string refused;
            const std::string text = generate0(code, entry, refused);
            if (text.empty()) {
                ++refused_count;
                std::printf("%016llX entry %04X stays interpreted: %s\n", hash, entry, refused.c_str());
                continue;
            }
            auto it = names.find(text);
            if (it == names.end()) {
                it = names.emplace(text, std::format("vu0_{:016X}_{:04X}", hash, entry)).first;
                functions.emplace_back(it->second, text);
            }
            rows.push_back(Row{hash, entry, it->second});
        }
    }
    fs::create_directories(out_dir);
    for (const auto &e : fs::directory_iterator(out_dir)) {
        const std::string stem = e.path().stem().string();
        if (e.is_regular_file() && e.path().extension() == ".cpp" && stem.starts_with("vu0_") &&
            stem.size() >= 7 && stem.find_first_not_of("0123456789", 4) == std::string::npos) fs::remove(e.path());
    }
    const std::size_t per_file = 16;
    for (std::size_t first = 0; first < functions.size(); first += per_file) {
        std::string text = "#include \"ps2/vu0_ops.hpp\"\n\nnamespace gen {\n\nusing namespace ps2;\nusing namespace ps2::vuops;\nusing namespace ps2::vuops0;\n\n";
        for (std::size_t i = first; i < std::min(functions.size(), first + per_file); ++i) {
            std::string body = functions[i].second;
            replace_all(body, "@NAME@", functions[i].first);
            text += body;
        }
        text += "}\n";
        std::ofstream(out_dir / std::format("vu0_{:03}.cpp", first / per_file), std::ios::binary) << text;
    }
    std::string table = "#include \"ps2/vu0_ops.hpp\"\n\nnamespace gen {\n";
    for (const auto &[name, text] : functions) table += std::format("void {}(ps2::Vu0Regs &r, std::uint8_t *mem);\n", name);
    table += "\nconst ps2::vu0::Program kVu0Programs[] = {\n";
    for (const Row &r : rows) table += std::format("    {{0x{:016X}ull, 0x{:04X}u, 0u, {}}},\n", r.image, r.entry, r.name);
    if (rows.empty()) table += "    {0, 0, 0, nullptr},\n";
    table += std::format("}};\n\n}}\n\nvoid register_generated_vu0() {{ ps2::vu0::register_programs(gen::kVu0Programs, {}u); }}\n", rows.size());
    std::ofstream(out_dir / "vu0_table.cpp", std::ios::binary) << table;
    std::printf("%zu VU0 programs of %zu images in %zu functions, %zu stay interpreted\n", rows.size(), images, functions.size(), refused_count);
    return 0;
}

}

int main(int argc, char **argv) {
    if (argc == 4 && std::string(argv[1]) == "--vu0") return main0(argv[2], argv[3]);
    if (argc < 3) {
        std::fprintf(stderr, "usage: vurecomp <recorded programs dir> <out dir>\n       vurecomp --vu0 <recorded images dir> <out dir>\n");
        return 1;
    }
    const fs::path in_dir = argv[1], out_dir = argv[2];
    std::vector<Program> programs;
    for (const auto &e : fs::directory_iterator(in_dir)) {
        if (e.path().extension() != ".bin") continue;
        unsigned long long key = 0;
        unsigned entry = 0;
        if (std::sscanf(e.path().stem().string().c_str(), "%llx_%x", &key, &entry) != 2) continue;
        std::ifstream f(e.path(), std::ios::binary);
        Program p{key, entry, std::vector<std::uint8_t>(kMask + 1)};
        f.read(reinterpret_cast<char *>(p.code.data()), static_cast<std::streamsize>(p.code.size()));
        const auto pcs = ps2::vu::reachable(p.code.data(), kMask, entry);
        if (ps2::vu::program_key(p.code.data(), pcs, entry) != key) {
            std::fprintf(stderr, "%s: key mismatch, skipped\n", e.path().filename().c_str());
            continue;
        }
        if (ps2::vu::branch_in_delay_slot(p.code.data(), kMask, entry)) continue;
        programs.push_back(std::move(p));
    }
    std::set<std::uint64_t> keys;
    for (const Program &p : programs) keys.insert(p.key);
    const std::size_t recorded = programs.size();
    for (std::size_t i = 0; i < recorded; ++i) {
        std::set<std::uint32_t> targets;
        for (std::uint32_t pc : ps2::vu::reachable(programs[i].code.data(), kMask, programs[i].entry)) {
            const std::uint32_t lo = word(programs[i].code, pc), hi = word(programs[i].code, pc + 4);
            if (hi & 0x80000000u) continue;
            const std::uint32_t op = lo >> 25;
            if (op == 0x21 || op == 0x25) targets.insert((pc + 16u) & kMask);
            if (op == 0x08 && ((lo >> 11) & 15u) == 0) targets.insert(((((lo >> 10) & 0x7800u) | (lo & 0x7FFu)) * 8u) & kMask);
        }
        for (std::uint32_t target : targets) {
            const std::uint64_t key = ps2::vu::program_key(programs[i].code.data(), ps2::vu::reachable(programs[i].code.data(), kMask, target), target);
            if (ps2::vu::branch_in_delay_slot(programs[i].code.data(), kMask, target)) continue;
            if (keys.insert(key).second) programs.push_back(Program{key, target, programs[i].code});
        }
    }
    std::sort(programs.begin(), programs.end(), [](const Program &a, const Program &b) { return a.key < b.key; });
    fs::create_directories(out_dir);
    for (const auto &e : fs::directory_iterator(out_dir))
        if (e.path().filename().string().rfind("vu1_", 0) == 0) fs::remove(e.path());
    const std::size_t per_file = 16;
    std::vector<std::string> names;
    for (std::size_t first = 0; first < programs.size(); first += per_file) {
        std::string text = "#include \"ps2/vu_ops.hpp\"\n\nnamespace gen {\n\nusing namespace ps2;\nusing namespace ps2::vuops;\n\n";
        for (std::size_t i = first; i < std::min(programs.size(), first + per_file); ++i) {
            std::string name;
            text += generate(programs[i], name);
            names.push_back(name);
        }
        text += "}\n";
        std::ofstream(out_dir / std::format("vu1_{:03}.cpp", first / per_file)) << text;
    }
    std::string table = "#include \"ps2/vu_ops.hpp\"\n\nnamespace gen {\n";
    for (const auto &n : names) table += std::format("void {}(ps2::Vu0Regs &r, std::uint8_t *mem);\n", n);
    table += "\nconst ps2::vu::Program kVuPrograms[] = {\n";
    for (std::size_t i = 0; i < programs.size(); ++i) table += std::format("    {{0x{:016X}ull, {}}},\n", programs[i].key, names[i]);
    if (programs.empty()) table += "    {0, nullptr},\n";
    table += std::format("}};\n\n}}\n\nvoid register_generated_vu() {{ ps2::vu::register_programs(gen::kVuPrograms, {}u); }}\n", programs.size());
    std::ofstream(out_dir / "vu1_table.cpp") << table;
    std::printf("%zu VU1 programs, %zu of them jump targets\n", programs.size(), programs.size() - recorded);
    return 0;
}
