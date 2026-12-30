#include "cases.hpp"

namespace ee {
namespace {
using enum Op;
constexpr u64 keep = 0xdeadbeef01234567ULL;
constexpr u64 min32 = 0xffffffff80000000ULL, max32 = 0x7fffffff;
constexpr u64 min64 = 0x8000000000000000ULL, max64 = min64 - 1;

// Every source and the old destination have distinct nonzero high halves.
// The expected low doubleword is a literal, including any sign extension.
void scalar(Cases& t, Op op, const char* label, u32 word, u32 dest, u64 a, u64 b, u64 result, bool word_write) {
    auto& x = t.add(op, label, word);
    x.in.c.r[1] = {{a, 0x1111111111111111ULL}};
    x.in.c.r[2] = {{b, 0x2222222222222222ULL}};
    x.in.c.r[3] = {{keep, 0x3333333333333333ULL}};
    x.expect();
    if (dest) {
        x.out.c.r[dest].d[0] = result;
        // Test the word writeback helper in isolation with the raw result.
        if (word_write) x.helper = [dest, raw = u32(result)](State& s) { set32(s.c.r[dest], raw); };
    }
}
} // namespace

void integer(Cases& t) {
    // SPECIAL encodings. For variable shifts rs supplies the count.
    struct Binary {
        Op op;
        u32 fn;
        u64 rs, rt, result;
        bool word = false;
    };
    constexpr u64 a = 0xff00ff00cccc3333ULL, b = 0xf0f00f0faaaa5555ULL;
    constexpr Binary binary[] = {
        {Add,   0x20, max32 - 1, 1, max32, true},
        {Add,   0x20, min32 + 1, ~0ULL, min32, true},
        {Addu,  0x21, max32, 1, min32, true},
        {Addu,  0x21, ~0ULL, 1, 0, true},
        {Sub,   0x22, min32 + 1, 1, min32, true},
        {Subu,  0x23, min32, 1, max32, true},
        {Subu,  0x23, 0, 1, ~0ULL, true},
        {Dadd,  0x2c, min64 + 1, ~0ULL, min64},
        {Daddu, 0x2d, ~0ULL, 1, 0},
        {Daddu, 0x2d, 0xffffffff, 1, 0x100000000ULL},
        {Dsub,  0x2e, max64 - 1, ~0ULL, max64},
        {Dsubu, 0x2f, min64, 1, max64},
        {And,   0x24, a, b, 0xf0000f0088881111ULL},
        {Or,    0x25, a, b, 0xfff0ff0feeee7777ULL},
        {Xor,   0x26, a, b, 0x0ff0f00f66666666ULL},
        {Nor,   0x27, a, b, 0x000f00f011118888ULL},
        {Slt,   0x2a, min64, 0, 1},
        {Sltu,  0x2b, min64, 0, 0},
        {Slt,   0x2a, 0x100000000ULL, 1, 0},
        {Sltu,  0x2b, 1, 0x100000000ULL, 1},
        {Sllv,  0x04, 63, 3, min32, true},
        {Srlv,  0x06, 63, min32, 1, true},
        {Srav,  0x07, 63, min32, ~0ULL, true},
        {Srlv,  0x06, 32, min32, min32, true},
        {Dsllv, 0x14, 127, 3, min64},
        {Dsrlv, 0x16, 127, min64, 1},
        {Dsrav, 0x17, 127, min64, ~0ULL},
        {Dsllv, 0x14, 64, a, a},
        {Movz,  0x0a, a, 0, a},
        {Movn,  0x0b, a, 0x100000000ULL, a},
    };
    for (const auto& v : binary) {
        for (u32 d : {3u, 1u, 2u, 0u}) {
            const char* label = d == 3 ? "rd" : d == 1 ? "rd=rs" : d == 2 ? "rd=rt" : "rd=zero";
            scalar(t, v.op, label, R(1, 2, d, 0, v.fn), d, v.rs, v.rt, v.result, v.word);
        }
    }
    scalar(t, Movz, "false", R(1, 2, 3, 0, 0x0a), 3, a, 0x100000000ULL, keep, false);
    scalar(t, Movn, "false", R(1, 2, 3, 0, 0x0b), 3, a, 0, keep, false);
    scalar(t, Slt, "equal", R(1, 1, 1, 0, 0x2a), 1, min64, b, 0, false);
    scalar(t, Sltu, "equal", R(1, 1, 1, 0, 0x2b), 1, min64, b, 0, false);
    scalar(t, Nor, "zero sources", R(0, 0, 3, 0, 0x27), 3, a, b, ~0ULL, false);

    struct Shift {
        Op op;
        u32 fn, sa;
        u64 rt, result;
        bool word = false;
    };
    constexpr Shift shifts[] = {
        {Sll,    0x00, 31, 3, min32, true},
        {Srl,    0x02, 31, min32, 1, true},
        {Sra,    0x03, 31, min32, ~0ULL, true},
        {Sll,    0x00,  0, 0x1234567880000000ULL, min32, true},
        {Dsll,   0x38, 31, 3, 0x180000000ULL},
        {Dsrl,   0x3a, 31, min64, 0x100000000ULL},
        {Dsra,   0x3b, 31, min64, 0xffffffff00000000ULL},
        {Dsll32, 0x3c,  0, 3, 0x300000000ULL},
        {Dsll32, 0x3c, 31, 3, min64},
        {Dsrl32, 0x3e, 31, min64, 1},
        {Dsra32, 0x3f, 31, min64, ~0ULL},
    };
    for (const auto& v : shifts) {
        for (u32 d : {3u, 2u, 0u}) {
            scalar(t, v.op, d == 3 ? "rd" : d ? "rd=rt" : "rd=zero",
                   R(0, 2, d, v.sa, v.fn), d, a, v.rt, v.result, v.word);
        }
    }
    scalar(t, Sll, "nop", 0, 0, a, b, 0, false);

    struct Immediate {
        Op op;
        u32 primary;
        int imm;
        u64 rs, result;
        bool word = false;
    };
    constexpr u64 mask_input = 0xa55acaff00012345ULL;
    constexpr Immediate immediate[] = {
        {Addi,   0x08, -32768, min32 + 32768, min32, true},
        {Addiu,  0x09, -1, min32, max32, true},
        {Addiu,  0x09, 1, max32, min32, true},
        {Daddi,  0x18, -32768, min64 + 32768, min64},
        {Daddiu, 0x19, -1, 0, ~0ULL},
        {Daddiu, 0x19, 1, max64, min64},
        {Slti,   0x0a, -1, 0, 0},
        {Sltiu,  0x0b, -1, min64, 1},
        {Slti,   0x0a, -32768, min64, 1},
        {Sltiu,  0x0b, -1, ~0ULL, 0},
        {Andi,   0x0c, 0xa55a, mask_input, 0x2140},
        {Ori,    0x0d, 0xa55a, mask_input, 0xa55acaff0001a75fULL},
        {Xori,   0x0e, 0xa55a, mask_input, 0xa55acaff0001861fULL},
        {Lui,    0x0f, 0x8000, 0, min32},
        {Lui,    0x0f, 0x7fff, 0, 0x7fff0000},
    };
    for (const auto& v : immediate) {
        for (u32 d : {3u, 1u, 0u}) {
            if (v.op == Lui && d == 1) continue;
            scalar(t, v.op, d == 3 ? "rt" : d ? "rt=rs" : "rt=zero",
                   I(v.primary, v.op == Lui ? 0 : 1, d, v.imm), d, v.rs, b, v.result, v.word);
        }
    }
    scalar(t, Addiu, "zero source", I(0x09, 0, 3, -1), 3, a, b, ~0ULL, true);
}
} // namespace ee
