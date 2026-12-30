# Scalar integer instructions

The reference for each row is the corresponding mnemonic in the *EE Core
Instruction Set Manual* (integer instructions). The cases use the MIPS
word and doubleword data rules, with the EE's 128-bit register layout.
The constants in `integer.cpp` are hand-calculated bit patterns. No manual
file was available locally for a fresh check of exception details.

## Paths

In `engine/recomp/r5900.cpp`, `decode` uses `kSpecial` for the register
forms and fixed shifts, and `kPrimary` for the immediate forms including LUI.
For **every mnemonic below**, its case in `Generator::simple` in
`engine/recomp/codegen.cpp` emits the operation and the same case in
`simple` in `engine/runtime/src/interp.cpp` executes the fallback.
Both use `w`, `d`, or `sd` to read a word, doubleword, or signed doubleword.
The last column identifies the write path in both files. W uses `set_w`
and `ps2::set32` in `engine/runtime/include/ps2/generated.hpp`. D uses
`set_d` and an assignment. There is no separate arithmetic helper.

| Instructions | Operation and edge cases | Write |
|---|---|---|
| ADD, ADDU, SUB, SUBU | Low words added or subtracted. U forms drop carry or borrow. The result always extends bit 31 through bit 63. | W |
| ADDI, ADDIU | Add the signed 16-bit immediate to the low word. ADDIU also sign-extends its immediate. | W |
| DADD, DADDU, DSUB, DSUBU | Add or subtract doublewords. U forms wrap at 64 bits. | D |
| DADDI, DADDIU | Add a sign-extended 16-bit immediate to the doubleword. U wraps at 64 bits. | D |
| SLL, SRL, SRA | Shift low word left, right with zero fill, or right with sign fill by 0 to 31. Even shift by zero sign-extends the result. All-zero SLL is NOP. | W |
| SLLV, SRLV, SRAV | As above, count from rs bits 4..0, value from rt. | W |
| DSLL, DSRL, DSRA | Shift the doubleword by 0 to 31. Only DSRA propagates bit 63. | D |
| DSLL32, DSRL32, DSRA32 | Same three operations with 32 added to the encoded count. | D |
| DSLLV, DSRLV, DSRAV | Doubleword shifts with count from rs bits 5..0. | D |
| AND, OR, XOR, NOR | Bitwise operations across 64 bits. NOR complements the entire doubleword OR. | D |
| ANDI, ORI, XORI | Zero-extend the 16-bit mask before applying the operation. | D |
| LUI | Place the immediate in bits 31..16, clear bits 15..0 and sign-extend bit 31. | Direct signed assignment |
| SLT, SLTU | Signed or unsigned doubleword comparison, 1 for strictly less and 0 otherwise. | D |
| SLTI, SLTIU | Sign-extend the immediate before comparison, even for unsigned SLTIU. | D |
| MOVZ, MOVN | Copy rs if rt's low doubleword is zero or nonzero respectively, otherwise preserve rd. | Direct in generator, D in interpreter |

All writes preserve bits 127..64. Reads of register zero yield zero and
writes have no effect. Inputs are sampled before destination writeback,
including when the count, predicate, source or both operands alias rd.
The translator also recognizes SLTI and SLTIU in `Generator::timer_spin`
for certain load/compare/branch loops. These isolated cases do not test
loop acceleration or dynamic immediate relocation (`field`, `imm`, `uimm`).

The signed ADD, ADDI, SUB, DADD, DADDI and DSUB instructions have a
signed-overflow exception case in MIPS. Both paths currently share the
wrapping U arithmetic. The tests stop at the signed boundaries and test
wrap explicitly on the U forms. They do not assert exception delivery,
EPC, or write suppression on signed overflow. This needs a separate
check against EE hardware or the exception specification.
