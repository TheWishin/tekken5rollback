#include "cases.hpp"
#include "ps2/mmi.hpp"

namespace ee {
namespace {
using enum Op;
Reg128 words(u32 a,u32 b,u32 c,u32 d) {
    Reg128 r{};
    r.w[0]=a; r.w[1]=b; r.w[2]=c; r.w[3]=d;
    return r;
}
Reg128 halves(std::array<int,8> h) {
    Reg128 r{};
    for (int i=0; i<8; ++i) r.h[i]=static_cast<std::uint16_t>(h[i]);
    return r;
}
u32 mmi_word(u32 sa,u32 fn,u32 rd,u32 rs=1,u32 rt=2) {
    return (28u<<26) | R(rs,rt,rd,sa,fn);
}

void products(Cases& cases) {
    const auto a=words(-1,0xaaaa,0x80000000,0x2222);
    const auto b=words(-1,0xbbbb,3,0x3333);
    const auto lo=words(3,55,-1,66), hi=words(2,77,-1,88);
    const auto h=halves({-32768,-32768,2,-3,4,-5,-6,7});
    const auto k=halves({-32768,-32768,-8,9,10,-11,12,13});
    const auto hl=words(0x7fffffff,0x80000000,15,16), hh=words(-1,-2,3,4);

    // Least significant word first. Paired accumulators start at 0x200000003 and -1.
    // Half products are 2^30, 2^30, -16, -27, 40, 55, -72 and 91.
    struct Product {
        Op op;
        u32 sa,fn;
        Reg128 s,t,lo,hi,result,new_lo,new_hi;
    };
    const Product table[] = {
        {Pmultw,12,9,a,b,lo,hi, words(1,0,0x80000000,-2),
            words(1,0,0x80000000,-1), words(0,0,-2,-1)},
        {Pmultuw,12,41,a,b,lo,hi, words(1,-2,0x80000000,1),
            words(1,0,0x80000000,-1), words(-2,-1,1,0)},
        {Pmaddw,0,9,a,b,lo,hi, words(4,2,0x7fffffff,-2),
            words(4,0,0x7fffffff,0), words(2,0,-2,-1)},
        {Pmsubw,4,9,a,b,lo,hi, words(2,2,0x7fffffff,1),
            words(2,0,0x7fffffff,0), words(2,0,1,0)},
        {Pmadduw,0,41,a,b,lo,hi, words(4,0,0x7fffffff,1),
            words(4,0,0x7fffffff,0), words(0,0,1,0)},
        {Pmulth,28,9,h,k,hl,hh, words(0x40000000,-16,40,-72),
            words(0x40000000,0x40000000,40,55), words(-16,-27,-72,91)},
        {Pmaddh,16,9,h,k,hl,hh, words(0xbfffffff,-17,55,-69),
            words(0xbfffffff,0xc0000000,55,71), words(-17,-29,-69,95)},
        {Pmsubh,20,9,h,k,hl,hh, words(0x3fffffff,15,-25,75),
            words(0x3fffffff,0x40000000,-25,-39), words(15,25,75,-87)},
        {Phmadh,17,9,h,k,{},{}, words(0x80000000,-43,95,19),
            words(0x80000000,0,95,0), words(-43,0,19,0)},
        {Phmsbh,21,9,h,k,{},{}, words(0,-11,15,163),
            words(0,0,15,0), words(-11,0,163,0)},
    };
    for (const auto& p : table) {
        for (unsigned rd : {3,1,2,0}) {
            auto& test=cases.add(p.op,"rd="+std::to_string(rd),mmi_word(p.sa,p.fn,rd));
            auto& c=test.in.c;
            c.r[1]=p.s; c.r[2]=p.t;
            c.lo=p.lo; c.hi=p.hi;
            test.expect();
            test.out.c.lo=p.new_lo;
            test.out.c.hi=p.new_hi;
            test.ignoreOddHL=p.op==Phmadh || p.op==Phmsbh;
            if (rd) test.out.c.r[rd]=p.result;
            test.helper=[rd,op=p.op](State& state) {
                auto& c=state.c;
                Reg128 discard{};
                auto& d=rd ? c.r[rd] : discard;
                const auto& s=c.r[1];
                const auto& t=c.r[2];
                switch (op) {
                case Pmultw:  mmi::pmultw(c,d,s,t); break;
                case Pmultuw: mmi::pmultuw(c,d,s,t); break;
                case Pmaddw:  mmi::pmaddw(c,d,s,t,false); break;
                case Pmsubw:  mmi::pmaddw(c,d,s,t,true); break;
                case Pmadduw: mmi::pmadduw(c,d,s,t); break;
                case Pmulth:  mmi::pmulth(c,d,s,t,0); break;
                case Pmaddh:  mmi::pmulth(c,d,s,t,1); break;
                case Pmsubh:  mmi::pmulth(c,d,s,t,2); break;
                case Phmadh:  mmi::phmadh(c,d,s,t,false); break;
                case Phmsbh:  mmi::phmadh(c,d,s,t,true); break;
                default: break;
                }
            };
        }
    }
}

void divisions(Cases& cases) {
    struct Division {
        Op op;
        const char* label;
        Reg128 s,t,quotient,remainder;
    };
    const auto a=words(-17,16,17,-16), b=words(5,6,-5,7);
    const auto min=words(0x80000000,0,1,-1);
    const Division table[] = {
        {Pdivw,"signs",a,b,words(-3,-1,-3,-1),words(-2,-1,2,0)},
        {Pdivw,"overflow",min,words(-1,9,2,7),words(0x80000000,-1,0,0),words(0,0,1,0)},
        {Pdivw,"zero divisor",a,{},words(1,0,-1,-1),words(-17,-1,17,0)},
        {Pdivuw,"high bits",words(-1,16,0x80000001,9),words(1,8,0xffffffff,10),
            words(-1,-1,0,0),words(0,0,0x80000001,-1)},
        {Pdivuw,"zero divisor",a,{},words(-1,-1,-1,-1),words(-17,-1,17,0)},
        {Pdivbw,"broadcast",a,words(0x1234fffb,2,3,4),words(3,-3,-3,3),words(-2,1,2,-1)},
        {Pdivbw,"overflow",min,words(65535,7,0,4),words(0x80000000,0,-1,1),{}},
        {Pdivbw,"zero divisor",a,{},words(1,-1,-1,1),a},
    };
    for (const auto& v : table) {
        auto& test=cases.add(v.op,v.label,mmi_word(v.op==Pdivbw ? 29 : 13,v.op==Pdivuw ? 41 : 9,0));
        test.in.c.r[1]=v.s;
        test.in.c.r[2]=v.t;
        test.in.c.hi=test.in.c.lo=words(77,88,99,111);
        test.expect();
        test.out.c.lo=v.quotient;
        test.out.c.hi=v.remainder;
        test.helper=[op=v.op](State& state) {
            auto& c=state.c;
            if (op==Pdivw) mmi::pdivw(c,c.r[1],c.r[2]);
            else if (op==Pdivuw) mmi::pdivuw(c,c.r[1],c.r[2]);
            else mmi::pdivbw(c,c.r[1],c.r[2]);
        };
    }
}

void transfers(Cases& cases) {
    const auto lo=words(0x80000000,0x7fff,0x7fffffff,0xffff8000);
    const auto hi=words(0,0x10001,-1,0xffff7fff);
    const auto src=words(51,52,53,54);
    struct Read {
        Op op;
        u32 sa;
        const char* label;
        Reg128 result;
    };
    const Read reads[] = {
        {Pmflo,9,"lo",lo},
        {Pmfhi,8,"hi",hi},
        {Pmfhl,0,"lw",words(0x80000000,0,0x7fffffff,-1)},
        {Pmfhl,1,"uw",words(0x7fff,0x10001,0xffff8000,0xffff7fff)},
        {Pmfhl,2,"slw",words(0x7fffffff,0,0x80000000,-1)},
        {Pmfhl,3,"lh",halves({0,32767,0,1,-1,-32768,-1,32767})},
        {Pmfhl,4,"sh",halves({-32768,32767,0,32767,32767,-32768,-1,-32768})},
    };
    for (const auto& v : reads) {
        for (unsigned rd : {3,0}) {
            auto& test=cases.add(v.op,std::string(v.label)+(rd ? "" : " discard"),
                                 mmi_word(v.sa,v.op==Pmfhl ? 48 : 9,rd,0,0));
            test.in.c.lo=lo;
            test.in.c.hi=hi;
            test.in.c.r[3]=src;
            test.expect();
            if (rd) test.out.c.r[rd]=v.result;
            if (v.op==Pmfhl && rd)
                test.helper=[mode=v.sa](State& s) { mmi::pmfhl(s.c,s.c.r[3],mode); };
        }
    }
    for (Op op : {Pmthi,Pmtlo,Pmthl}) {
        for (unsigned rs : {1,0}) {
            const unsigned sa=op==Pmthi ? 8 : op==Pmtlo ? 9 : 0;
            auto& test=cases.add(op,rs ? "write" : "write zero",mmi_word(sa,op==Pmthl ? 49 : 41,0,rs,0));
            test.in.c.lo=lo;
            test.in.c.hi=hi;
            test.in.c.r[1]=src;
            test.expect();
            if (op==Pmthi) test.out.c.hi=test.in.c.r[rs];
            if (op==Pmtlo) test.out.c.lo=test.in.c.r[rs];
            if (op==Pmthl) {
                test.out.c.lo=words(rs ? 51 : 0,0x7fff,rs ? 53 : 0,0xffff8000);
                test.out.c.hi=words(rs ? 52 : 0,0x10001,rs ? 54 : 0,0xffff7fff);
                test.helper=[rs](State& s) { mmi::pmthl(s.c,s.c.r[rs]); };
            }
        }
    }
}
} // namespace

void pmul(Cases& cases) {
    products(cases);
    divisions(cases);
    transfers(cases);
}
} // namespace ee
