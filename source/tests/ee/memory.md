# EE load and store vectors

The architectural references are the EE Core Instruction Set Manual entries
named below and the little-endian byte diagrams for the MIPS III left/right
instructions. These are hand-derived expectations from the instruction rules.
No manual was available for a fresh offline check. The partial LWR rule in
particular is an EE-specific assumption worth checking against hardware.

All 25 operations use the primary opcode in `engine/recomp/r5900.cpp`
(`kPrimary`), then the named cases in `Generator::simple` in
`engine/recomp/codegen.cpp` or `simple` in `engine/runtime/src/interp.cpp`.
The former computes the effective address with `address` and the latter with
`addr`. Both use the low 32 bits of the base plus the signed 16-bit displacement,
wrapping modulo 2^32. Read the old base even if the destination aliases it.
The table identifies their shared helpers in `engine/runtime/include/ps2/memory.hpp`.
`set32` is in `generated.hpp`. The fast path accesses RAM or scratchpad,
and other mappings go through `slow_ld*` and `slow_st*` in
`engine/runtime/src/memory.cpp`.

| Instructions | Helpers in instruction order | Architectural result |
| --- | --- | --- |
| LB, LH, LW | ld8, ld16, ld32 + set32 | Sign-extend the selected 8, 16 or 32 bits to 64. |
| LBU, LHU, LWU | ld8, ld16, ld32 | Zero-extend to 64. |
| LD, LQ | ld64, ld128 | Replace low 64 or all 128 bits. LQ clears address bits 3..0. |
| SB, SH, SW, SD, SQ | st8, st16, st32, st64, st128 | Store the low 1, 2, 4, 8 or 16 bytes. SQ clears address bits 3..0. |
| LWC1, SWC1 | ld32, st32 | Copy raw bits to or from an FPR, including FPR 0. No rounding, flushing or saturation. |
| LQC2, SQC2 | ld128, st128 | Transfer the whole aligned quadword to or from a VF. VF0 reads (0,0,0,1) and ignores writes. |
| LWL, LWR | lwl, lwr using ld32 | Merge into the low word. Sign-extend if the transfer includes bit 31. Partial LWR preserves bits 63..32. |
| LDL, LDR | ldl, ldr using ld64 | Merge into the low doubleword. |
| SWL, SWR | swl, swr using ld32 and st32 | Inverse word merge into memory. |
| SDL, SDR | sdl, sdr using ld64 and st64 | Inverse doubleword merge into memory. |

For a merge of width W bytes and byte offset k within that aligned unit,
number bytes from zero at the least significant end. Left pairs memory
bytes 0..k with register bytes W-1-k..W-1. Right pairs memory bytes k..W-1
with register bytes 0..W-1-k. All untouched bytes retain their original
values except for the sign extension above. For example, LWL at offset 1
puts memory bytes 80 91 in register bytes 2 and 3, producing
`ffffffff91801201`. The tables cover every k in both directions.

Scalar GPR operations preserve bits 127..64. GPR 0 reads as zero and
discards writes. These tests check RAM contents and registers. They cannot
distinguish discarded reads from skipped reads to side-effecting I/O.
Both execution paths currently skip merge loads to GPR 0. Address-error
exceptions for misaligned ordinary scalar accesses and device-specific
behavior are outside the RAM vectors.
