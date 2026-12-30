#include "cases.hpp"

namespace ee {
namespace {
using Binary = void (*)(Reg128&, const Reg128&, const Reg128&);

// Write a four-lane pattern in low-to-high order. Rotate the next group
// so that copying the low half to the high half fails for bytes and halves.
Reg128 lanes(unsigned bits, u32 a, u32 b, u32 c, u32 d) {
    const u32 values[] = {a,b,c,d};
    Reg128 r{};
    for (unsigned i = 0; i < 128 / bits; ++i) {
        const u32 v = values[(i + i / 4) % 4];
        r.w[i * bits / 32] |= v << (i * bits % 32);
    }
    return r;
}

void binary(Cases& t, Op op, u32 fn, u32 sub, Binary run,
            Reg128 a, Reg128 b, Reg128 first, Reg128 c, Reg128 second) {
    const auto test = [&](const char* label, u32 rd, Reg128 rhs, Reg128 answer, bool zero = false) {
        const u32 rs = zero ? 0 : 1, rt = zero ? 0 : 2;
        auto& x = t.add(op, label, 0x70000000u | R(rs,rt,rd,sub,fn));
        x.in.c.r[1] = a;
        x.in.c.r[2] = rhs;
        x.expect();
        if (rd) x.out.c.r[rd] = answer;
        x.helper = [=](State& s) {
            Reg128 discard{};
            run(rd ? s.c.r[rd] : discard, s.c.r[rs], s.c.r[rt]);
        };
    };
    test("independent lanes", 3, b, first);
    test("rd=rs", 1, c, second);
    test("rd=rt", 2, b, first);
    test("rd=zero", 0, b, {});
    const bool ones = op == Op::Pceqw || op == Op::Pceqh || op == Op::Pceqb || op == Op::Pnor;
    test("rs=rt=zero", 3, b, ones ? Reg128{{~0ull,~0ull}} : Reg128{}, true);
}

template<class Run>
void unary(Cases& t, Op op, u32 fn, u32 sub, Run run, Reg128 src, Reg128 answer) {
    for (u32 rd : {3u, 2u, 0u}) {
        auto& x = t.add(op, "field " + std::to_string(sub) + " rd=" + std::to_string(rd),
                        0x70000000u | R(0,2,rd,sub,fn));
        x.in.c.r[2] = src;
        x.expect();
        if (rd) x.out.c.r[rd] = answer;
        x.helper = [=](State& s) {
            Reg128 discard{};
            run(rd ? s.c.r[rd] : discard, s.c.r[2]);
        };
    }
}

void arithmetic(Cases& t, unsigned bits) {
    using namespace mmi;
    using enum Op;
    const u32 n = 1u << (bits - 1), p = n - 1, m = n | p;
    const auto v = [=](u32 x, u32 y, u32 z, u32 w) { return lanes(bits,x,y,z,w); };
    const auto a = v(p,n,m,0), b = v(1,m,1,0), c = v(m,1,m,1);
    // Expected columns correspond to (a,b) and (a,c). n, p, m represent
    // signed minimum, signed maximum and all ones at the selected width.
    const auto row = [&](Op op, u32 fn, u32 sub, Binary run, Reg128 first, Reg128 second) {
        binary(t,op,fn,sub,run,a,b,first,c,second);
    };
    const u32 width = bits == 32 ? 0 : bits == 16 ? 4 : 8;
    const auto pick = [=](auto w, auto h, auto byte) { return bits == 32 ? w : bits == 16 ? h : byte; };
    row(pick(Paddw,Paddh,Paddb), 0x08,width, pick(paddw,paddh,paddb),
        v(n,p,0,0), v(p-1,n+1,m-1,1));
    row(pick(Psubw,Psubh,Psubb), 0x08,width+1, pick(psubw,psubh,psubb),
        v(p-1,n+1,m-1,0), v(n,p,0,m));
    row(pick(Paddsw,Paddsh,Paddsb), 0x08,width+16, pick(paddsw,paddsh,paddsb),
        v(p,n,0,0), v(p-1,n+1,m-1,1));
    row(pick(Psubsw,Psubsh,Psubsb), 0x08,width+17, pick(psubsw,psubsh,psubsb),
        v(p-1,n+1,m-1,0), v(p,n,0,m));
    row(pick(Padduw,Padduh,Paddub), 0x28,width+16, pick(padduw,padduh,paddub),
        v(n,m,m,0), v(m,n+1,m,1));
    row(pick(Psubuw,Psubuh,Psubub), 0x28,width+17, pick(psubuw,psubuh,psubub),
        v(p-1,0,m-1,0), v(0,p,0,0));
    row(pick(Pcgtw,Pcgth,Pcgtb), 0x08,width+2, pick(pcgtw,pcgth,pcgtb),
        v(m,0,0,0), v(m,0,0,0));
    row(pick(Pceqw,Pceqh,Pceqb), 0x28,width+2, pick(pceqw,pceqh,pceqb),
        v(0,0,0,m), v(0,0,m,0));
    if (bits == 8) return;
    const bool word = bits == 32;
    row(word ? Pmaxw : Pmaxh, 0x08,width+3, word ? pmaxw : pmaxh,
        v(p,m,1,0), v(p,1,m,1));
    row(word ? Pminw : Pminh, 0x28,width+3, word ? pminw : pminh,
        v(1,n,m,0), v(m,n,m,0));
    unary(t,word ? Pabsw : Pabsh, 0x28,width+1, word ? pabsw : pabsh, a,v(p,p,1,0));

    // At maximum count each lane depends on a single input bit.
    const auto src = v(n,1,p-1,m);
    const auto shift = [&](Op op, u32 fn, auto run, Reg128 maximum) {
        for (u32 count : {0u, bits-1})
            unary(t,op,fn,count,[=](Reg128& d, const Reg128& r) { run(d,r,count); },
                  src, count ? maximum : src);
    };
    shift(word ? Psllw : Psllh, word ? 0x3c : 0x34, word ? psllw : psllh, v(0,n,0,n));
    shift(word ? Psrlw : Psrlh, word ? 0x3e : 0x36, word ? psrlw : psrlh, v(1,0,0,1));
    shift(word ? Psraw : Psrah, word ? 0x3f : 0x37, word ? psraw : psrah, v(m,0,0,m));
}
} // namespace

void packed(Cases& t) {
    using namespace mmi;
    using enum Op;
    for (unsigned bits : {8u,16u,32u}) arithmetic(t,bits);
    const auto w = [](u32 a, u32 b, u32 c, u32 d) { return lanes(32,a,b,c,d); };
    const auto x = w(0xffffffff,0,0xaaaaaaaa,0x33333333);
    const auto y = w(0x12345678,0x87654321,0x55555555,0x0f0f0f0f);
    const auto both = w(0x12345678,0,0,0x03030303);
    const auto either = w(~0u,0x87654321,~0u,0x3f3f3f3f);
    const auto inverse = w(0,~0u,0x55555555,0xcccccccc);
    binary(t,Pand,0x09,18,pand,x,y,both,x,x);
    binary(t,Por, 0x29,18,por, x,y,either,x,x);
    binary(t,Pxor,0x09,19,pxor,x,y,w(0xedcba987,0x87654321,~0u,0x3c3c3c3c),x,{});
    binary(t,Pnor,0x29,19,pnor,x,y,w(0,0x789abcde,0,0xc0c0c0c0),x,inverse);

    const auto pair = w(0xffff0000,0x00028000,0xffff0000,0x00028000);
    const auto ones = w(0x10001,0x10001,0x10001,0x10001);
    binary(t,Padsbh,0x28,4,padsbh,pair,ones,w(0xfffeffff,0x00017fff,0x00000001,0x00038001),
           pair,w(0,0,0xfffe0000,0x00040000));

    const auto count = w(32,9,63,8), data = w(0x81234567,42,0x80000003,17);
    const auto other = w(2,1,0x7ffffffe,2);
    binary(t,Psllvw,0x09,2,psllvw,count,data,w(0x81234567,~0u,0x80000000,~0u),other,w(2,0,0,0));
    binary(t,Psrlvw,0x09,3,psrlvw,count,data,w(0x81234567,~0u,1,0),other,w(2,0,0,0));
    binary(t,Psravw,0x29,3,psravw,count,data,w(0x81234567,~0u,~0u,~0u),other,w(2,0,0,0));
}
} // namespace ee
