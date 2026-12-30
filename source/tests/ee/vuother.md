# COP2 transfers, integer operations and VU0 macro instructions

The opcode and operand conventions are those of the EE Core Instruction Set
Manual (COP2) and the VU User's Manual (macro instructions and VU registers).
These are architectural expectations from prior knowledge. No copy of the
manuals or hardware trace was available to check them here. The local
[numeric specification](../../docs/ESPECIFICACION_NUMERICA.md) supplies
the exponent rules and explicitly excludes division and square root.
[vuother.cpp](vuother.cpp) uses raw words, bit masks, integer arithmetic
and exact powers or small integer quotients for its expected values.

## Implementation index

Paths below start at `engine/`. All rows have corresponding named cases
in both `recomp/codegen.cpp` and `runtime/src/interp.cpp`. Decode is in
`recomp/r5900.cpp`, in `decode_cop2` for transfers, `kVector` for VI
arithmetic and calls, and `kVectorX` for the remaining instructions.
Unqualified VI and VF helpers below are in `runtime/include/ps2/vu.hpp`.
G denotes `runtime/include/ps2/generated.hpp`, C denotes `runtime/src/cop.cpp`
and F denotes `runtime/include/ps2/fpu.hpp`. Plain assignments and no-ops
have no separate arithmetic helper. For the rows with a micro equivalent,
the last column indexes both `runtime/src/vu_micro.cpp` (lower instruction
interpreter) and `recomp/vurecomp.cpp` (generated lower instruction).
The tests exercise the EE macro paths. VU microprograms have separate
timing and instruction pairing.

| EE case | Operation | Helper or inline path | Micro lower (hex) |
|---|---|---|---|
| Qmfc2 | VF to GPR, all 128 bits | assignment, C vu0_wait if interlocked | - |
| Qmtc2 | GPR to VF, all 128 bits | assignment, C vu0_wait if interlocked | - |
| Cfc2 | control to GPR low 64 | VI read or C cfc2, G set32 | - |
| Ctc2 | GPR low word to control | set_vi or C ctc2 | - |
| Viadd | VI sum modulo 65536 | inline +, set_vi | funct 30 |
| Visub | VI difference modulo 65536 | inline -, set_vi | funct 31 |
| Viaddi | add signed five-bit immediate to VI | Insn::imm5, set_vi | funct 32 |
| Viand | bitwise intersection | inline AND, set_vi | funct 34 |
| Vior | bitwise union | inline OR, set_vi | funct 35 |
| Vcallms | launch at encoded microinstruction | vcallms in runtime/src/vu_micro.cpp | - |
| Vcallmsr | launch at CMSAR0 | same | - |
| Vnop | no state change | empty | - |
| Vmove | copy selected VF components | move, apply | 30 |
| Vmr32 | rotate old xyzw to yzwx | mr32, apply | 31 |
| Vlqi | load then increment address | G lqc2_vu, apply, set_vi | 34 |
| Vsqi | store then increment address | G sqc2_vu, lane, set_vi | 35 |
| Vlqd | decrement address then load | set_vi, G lqc2_vu, apply | 36 |
| Vsqd | decrement address then store | set_vi, G sqc2_vu, lane | 37 |
| Vdiv | Q = S / T | div, F div | 38 |
| Vsqrt | Q = sqrt(abs(T)) | sqrt, F sqrt | 39 |
| Vrsqrt | Q = S / sqrt(abs(T)) | rsqrt, F rsqrt | 3a |
| Vwaitq | wait for a completed quotient | empty in synchronous macro mode | 3b |
| Vmtir | low 16 bits of a VF component to VI | set_vi | 3c |
| Vmfir | signed VI broadcast as 32-bit words | mfir, apply | 3d |
| Vilwr | load low half of one selected word | G vu0_addr, C vu0_data, memcpy, set_vi | 3e |
| Viswr | write zero-extended VI to selected words | G vu0_addr, C vu0_data, lane, memcpy | 3f |
| Vrnext | advance R and broadcast | rand_next, apply | 40 |
| Vrget | broadcast current R | apply | 41 |
| Vrinit | copy component fraction to R | inline mask | 42 |
| Vrxor | XOR component fraction into R | inline XOR and mask | 43 |

## Reading the cases

* Integer GPR zero and VI0 read as zero. VF0 holds (0,0,0,1.0).
  Writes to these registers are discarded. A VI read through CFC2 is
  zero-extended to a word, then the word is sign-extended to 64 bits.
  CFC2 leaves the upper 64 bits alone. CTC2 truncates VI to 16 bits,
  changes only sticky status bits 6..11, and limits CLIP to 24 bits.
  The I and Q transfers test raw 32-bit values including the sign bit.
* VIADD and VISUB wrap without trapping. The signed immediate extremes
  are -16 and +15. Sources are read before destination writes, including
  an in-place VMR32 whose last component comes from the original x.
  Component masks are x=8, y=4, z=2, w=1. Moves preserve all payload
  bits, including exponent zero and 255.
* The address unit is one quadword. Both address 5 followed by increment
  and address 6 preceded by decrement access byte 80. Unselected lanes
  retain their old register or memory values. A load to VF0 still advances
  the base. A store through VI0 still stores. All memory cases use ordinary
  VU0 local data RAM, excluding remote register mappings.
* Source components y and w have different selectors for VDIV and
  VRSQRT. Exponent 255 with fraction zero represents 2^128, so dividing
  by two gives 2^127 and its square root gives 2^64. A negative denormal
  numerator acts as negative zero. The quotient cases use nonzero divisors
  and positive radicands to avoid uncertain exception flags.
* R holds 23 fraction bits. VRGET and VRNEXT supply the exponent of 1.0
  to the destination lanes. VRNEXT shifts the 23-bit state left and
  injects old bit 4 XOR old bit 22. Three seeds exercise each tap and
  cancellation. VRINIT and VRXOR ignore exponent and sign.
* VCALLMS and VCALLMSR pass a byte offset equal to eight times the
  microinstruction index. The fixture records that call without starting
  a microprogram. Idle interlocks and VWAITQ do not test timing.

## Outstanding questions

The status handling in vu.hpp needs a hardware check for a zero divisor
(including 0/0), a negative radicand and the sticky invalid and divide
bits. VDIV and VRSQRT currently fold every zero divisor into bit 5 and
VSQRT leaves status unchanged. The tests make no claim about divider
precision for inexact results, CFC2 on the R register, reserved control
fields, CTC2 reset and VU1 start effects, or the timing of an interlock
while VU0 is busy.
