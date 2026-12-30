# R5900 branches and jumps

The oracle uses EE Core Instruction Set Manual mnemonic semantics and
MIPS III delayed branches, recalled offline. A manual was unavailable
for a fresh check. The inputs and predictions in branches.cpp are
independent of the generated C++ and interpreter.

## Where each operation runs

Paths are relative to `engine/`. All rows use `recomp/r5900.cpp`
(`decode`, `flow`, `has_delay_slot`), `recomp/analysis.cpp`
(`Explorer::walk` and `tentative`), `recomp/codegen.cpp`
(`Generator::write_unit`, `control` and `delay`), and
`runtime/src/interp.cpp` (`interpret`, with `simple` for the slot).
Conditional rows use both files' `condition` switches. Direct targets
use `Insn::branch_target_of` and the target methods in `recomp/r5900.hpp`.

| Instructions | Decode table | Condition or target | Generated path |
| --- | --- | --- | --- |
| BEQ, BEQL | kPrimary | equal | jump |
| BNE, BNEL | kPrimary | unequal | jump |
| BLEZ, BLEZL | kPrimary | signed rs <= 0 | jump |
| BGTZ, BGTZL | kPrimary | signed rs > 0 | jump |
| BLTZ, BLTZL | kRegimm | signed rs < 0 | jump |
| BGEZ, BGEZL | kRegimm | signed rs >= 0 | jump |
| BLTZAL, BLTZALL | kRegimm | signed rs < 0 | link r31, call_to |
| BGEZAL, BGEZALL | kRegimm | signed rs >= 0 | link r31, call_to |
| BC0F, BC0FL, BC0T, BC0TL | decode_cop0 | DMA condition clear (F) or set (T) | cpcond0, jump |
| BC1F, BC1FL, BC1T, BC1TL | decode_cop1 | FCR31 bit 23 clear (F) or set (T) | jump |
| BC2F, BC2FL, BC2T, BC2TL | decode_cop2 | VU0 idle (F) or executing (T) | vu0_busy, jump |
| J | kPrimary | pseudo-direct | jump |
| JAL | kPrimary | pseudo-direct | link r31, call_to |
| JR | kSpecial | low word of rs | local entry or dispatch, return for r31 |
| JALR | kSpecial | low word of rs | link rd, call |

Generated `jump` and `call_to` can transfer directly within the image.
External transfers use `runtime/src/dispatch.cpp` (`dispatch` and `call`).
The interpreter uses a local PC, `taken` and `translated` for ordinary
branches, and the same external call/dispatch interfaces for calls and JR.
The condition helpers in `runtime/src/cop.cpp` hardwire DMA satisfied
and VU0 idle. Only those states can be tested here. DMA with pending
selected channels and an asynchronous active VU0 need a device model.

## Expected state

- GPR comparisons use bits 63..0. Equality ignores the upper doubleword.
  Signed tests use bit 63. Reading r0 yields zero. The condition and
  indirect target are sampled before the slot can change their source.
- A taken relative branch goes to PC + 4 + 4 times the signed 16-bit
  displacement. J and JAL combine the upper four bits of PC + 4 with the
  26-bit instruction index shifted left twice. Other jumps read rs.
  A false condition continues at PC + 8. Addresses wrap at 32 bits.
- Ordinary forms execute PC + 4 exactly once. Likely forms (the final
  L in BEQL, BLTZALL, BC1TL, etc.) annul that slot on a false condition.
  The AL suffix alone means link.
- The link is the sign-extended 32-bit PC + 8, visible to the slot
  even for a conditional link. A false condition still writes the link.
  Preserve the upper doubleword and discard a JALR link to r0.
  Avoid JALR with rs equal to rd and REGIMM link tests with rs equal
  to r31 since restart after a slot exception would be ambiguous.
  A second branch in a slot and unaligned targets are outside these tests.
- BNEL r0,r0 and BLTZALL r0 both skip their syscall slot. Even though
  executing such a slot is unsupported by the runtime, annulling it must
  reach PC + 8 without reporting a stop. BLTZALL still writes the link.
