# EE packed shuffles

The architectural reference is the *EE Core Instruction Set Manual*,
multimedia entries under the individual mnemonics. The following is an
offline reconstruction of the lane diagrams. No local manual copy or
console trace was available to cross-check it. T denotes rt and S denotes
rs. Lanes are numbered from the least significant end. Every row reads
the original sources, even when rd overlaps them, and replaces all of rd.
There is no sign extension, rounding, overflow or saturation. Register
zero supplies zeros and discards writes.

| Instruction | Result from low to high | Decoder group |
|---|---|---|
| PEXTLB | Alternate T0 S0 through T7 S7 in bytes | MMI0 |
| PEXTLH | Alternate T0 S0 through T3 S3 in halfwords | MMI0 |
| PEXTLW | T0 S0 T1 S1 in words | MMI0 |
| PEXTUB | Alternate T8 S8 through T15 S15 in bytes | MMI1 |
| PEXTUH | Alternate T4 S4 through T7 S7 in halfwords | MMI1 |
| PEXTUW | T2 S2 T3 S3 in words | MMI1 |
| PPACB | Even bytes of T, then even bytes of S | MMI0 |
| PPACH | Even halfwords of T, then even halfwords of S | MMI0 |
| PPACW | T0 T2 S0 S2 in words | MMI0 |
| PINTH | T0 S4 T1 S5 T2 S6 T3 S7 in halfwords | MMI2 |
| PINTEH | T0 S0 T2 S2 T4 S4 T6 S6 in halfwords | MMI3 |
| PCPYLD | T0 S0 in doublewords | MMI2 |
| PCPYUD | S1 T1 in doublewords, with the source order reversed | MMI3 |
| PCPYH | T0 four times, then T4 four times in halfwords | MMI3 |
| PEXCH | Halfwords of T in order 0 2 1 3 4 6 5 7 | MMI3 |
| PEXCW | Words of T in order 0 2 1 3 | MMI3 |
| PEXEH | Halfwords of T in order 2 1 0 3 6 5 4 7 | MMI2 |
| PEXEW | Words of T in order 2 1 0 3 | MMI2 |
| PREVH | Halfwords of T in order 3 2 1 0 7 6 5 4 | MMI2 |
| PROT3W | Words of T in order 1 2 0 3 | MMI2 |
| PEXT5 | Expand the low 5/5/5/1 bits of each T word into the high bits of four successive bytes, zero-fill gaps | MMI0 |
| PPAC5 | Collect the same high bits from four bytes per T word into a 16-bit pixel and clear the upper halfword | MMI0 |
| QFSRV | Concatenate S above T, shift right by the SA byte offset times eight and take the low 128 bits | MMI1 |

## Paths

* `engine/recomp/r5900.cpp` decodes the MMI opcode through the
  corresponding `kMmi0` to `kMmi3` table above.
* In `engine/recomp/codegen.cpp`, each same-named case emits
  `mmi::<lowercase mnemonic>` using `mmi3` for the two-source rows
  and `mmi2` for T-only rows. QFSRV emits a separate call with SA.
* In `engine/runtime/src/interp.cpp`, the same cases use `MMI3`,
  `MMI2` or the explicit QFSRV arm. Both paths discard writes to r0
  before calling the helper.
* In `engine/runtime/include/ps2/mmi.hpp`, the individual helpers
  use `PS2_LANES`, `PS2_UNARY` or the separate `qfsrv` function
  respectively. The direct tests supply a scratch destination when rd
  is zero. QFSRV uses the engine's byte representation of SA. Converting
  an input register or immediate to SA belongs to the MTSA, MTSAB and
  MTSAH tests.
