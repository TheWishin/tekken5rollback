#include "cases.hpp"
#include "ps2/mmi.hpp"

#include <stdexcept>
#include <string_view>
#include <type_traits>

namespace ee {
namespace {

// Read a lane diagram from low to high. 0..9,A..F select rt and a..p
// select rs. Source bytes carry their indices and distinct high bits.
Reg128 lanes(unsigned width, std::string_view map) {
    Reg128 result{};
    if (map.size() * width != 16) throw std::logic_error("bad MMI lane count");
    unsigned out = 0;
    for (char ch : map) {
        unsigned lane = ch >= 'a' ? ch - 'a' : ch >= 'A' ? ch - 'A' + 10 : ch - '0';
        if (lane * width >= 16) throw std::logic_error("bad MMI lane selector");
        for (unsigned i = 0; i < width; ++i)
            result.b[out++] = (ch >= 'a' ? 0xc0 : 0x80) + lane * width + i;
    }
    return result;
}

Reg128 pixels(u32 r, u32 g, u32 b, u32 a) {
    Reg128 result{};
    result.w[0] = r;
    result.w[1] = g;
    result.w[2] = b;
    result.w[3] = a;
    return result;
}

} // namespace

void shuffle(Cases& t) {
    using enum Op;
    constexpr u32 m0 = 0x08, m1 = 0x28, m2 = 0x09, m3 = 0x29;
    const auto target = lanes(1, "0123456789ABCDEF");
    auto add = [&](Op op, u32 fn, u32 sub, Reg128 result, auto helper,
                   Reg128 rt, u32 sa = 0) {
        constexpr bool unary = std::is_invocable_v<decltype(helper), Reg128&, const Reg128&>;
        struct Registers { u32 rd, rt; const char* label; };
        constexpr Registers layouts[] = {
            {3, 2, "separate"}, {2, 2, "rd=rt"}, {1, 2, "rd=rs"},
            {0, 2, "discard"}, {3, 0, "rt=zero"}
        };
        for (auto [rd, src, name] : layouts) {
            if (unary && rd == 1) continue;
            const u32 rs = unary ? 0 : 1;
            std::string label = name;
            if (op == Qfsrv) label += " SA=" + std::to_string(sa);
            auto& x = t.add(op, label, 0x70000000u | R(rs, src, rd, sub, fn));
            x.in.c.sa = sa;
            x.in.c.r[1] = lanes(1, "abcdefghijklmnop");
            x.in.c.r[2] = rt;
            x.in.c.r[3] = pixels(~0u, ~0u, ~0u, ~0u);
            x.expect();
            if (rd) {
                auto& expected = x.out.c.r[rd];
                expected = result;
                if (!src) {
                    // With no T input only bytes marked as coming from S survive.
                    if (unary) expected = {};
                    else for (auto& b : expected.b) if (b < 0xc0) b = 0;
                }
            }
            x.helper = [=](State& state) {
                auto& c = state.c;
                Reg128 scratch{};
                auto& d = rd ? c.r[rd] : scratch;
                if constexpr (unary) helper(d, c.r[src]);
                else if constexpr (std::is_same_v<decltype(helper), decltype(&mmi::qfsrv)>)
                    helper(d, c.r[1], c.r[src], c.sa);
                else helper(d, c.r[1], c.r[src]);
            };
        }
    };

    add(Pextlb, m0, 26, lanes(1, "0a1b2c3d4e5f6g7h"), mmi::pextlb, target);
    add(Pextlh, m0, 22, lanes(2, "0a1b2c3d"), mmi::pextlh, target);
    add(Pextlw, m0, 18, lanes(4, "0a1b"), mmi::pextlw, target);
    add(Pextub, m1, 26, lanes(1, "8i9jAkBlCmDnEoFp"), mmi::pextub, target);
    add(Pextuh, m1, 22, lanes(2, "4e5f6g7h"), mmi::pextuh, target);
    add(Pextuw, m1, 18, lanes(4, "2c3d"), mmi::pextuw, target);
    add(Ppacb,  m0, 27, lanes(1, "02468ACEacegikmo"), mmi::ppacb, target);
    add(Ppach,  m0, 23, lanes(2, "0246aceg"), mmi::ppach, target);
    add(Ppacw,  m0, 19, lanes(4, "02ac"), mmi::ppacw, target);
    add(Pinth,  m2, 10, lanes(2, "0e1f2g3h"), mmi::pinth, target);
    add(Pinteh, m3, 10, lanes(2, "0a2c4e6g"), mmi::pinteh, target);
    add(Pcpyld, m2, 14, lanes(8, "0a"), mmi::pcpyld, target);
    add(Pcpyud, m3, 14, lanes(8, "b1"), mmi::pcpyud, target);
    add(Pcpyh,  m3, 27, lanes(2, "00004444"), mmi::pcpyh, target);
    add(Pexch,  m3, 26, lanes(2, "02134657"), mmi::pexch, target);
    add(Pexcw,  m3, 30, lanes(4, "0213"), mmi::pexcw, target);
    add(Pexeh,  m2, 26, lanes(2, "21036547"), mmi::pexeh, target);
    add(Pexew,  m2, 30, lanes(4, "2103"), mmi::pexew, target);
    add(Prevh,  m2, 27, lanes(2, "32107654"), mmi::prevh, target);
    add(Prot3w, m2, 31, lanes(4, "1203"), mmi::prot3w, target);

    // Set the discarded bits as well as the individual colour channels.
    add(Pext5, m0, 30, pixels(0xf8, 0xf800, 0xf80000, 0x80000000), mmi::pext5,
        pixels(0xffff001f, 0xffff03e0, 0xffff7c00, 0xffff8000));
    add(Ppac5, m0, 31, pixels(0x1f, 0x3e0, 0x7c00, 0x8000), mmi::ppac5,
        pixels(0x7f0707ff, 0x7f07ff07, 0x7fff0707, 0xff070707));

    // Each 16-byte window starts in T and can continue into S.
    constexpr std::string_view pair = "0123456789ABCDEFabcdefghijklmnop";
    for (u32 offset = 0; offset < 16; ++offset)
        add(Qfsrv, m1, 27, lanes(1, pair.substr(offset, 16)), mmi::qfsrv, target, offset);
}

} // namespace ee
