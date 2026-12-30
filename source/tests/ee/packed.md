# R5900 packed arithmetic, comparisons, logic and shifts

The reference is the *EE Core Instruction Set Manual*, multimedia instruction
entries named below and the MMI opcode tables. The tables in `packed.cpp`
use the remembered architectural rules summarized here. No copy of the manual
was available for a page-by-page check in the offline workspace. The expected
lanes are hand calculated. None are obtained from an emulator or the helpers.

## Paths

For each mnemonic the decoder in `engine/recomp/r5900.cpp` selects
`decode_mmi` for primary opcode 0x1c. The table column identifies the
selection within it. The enum in `r5900.hpp` capitalizes just the first
letter. `Generator::simple` in `engine/recomp/codegen.cpp` and the fallback
`simple` in `engine/runtime/src/interp.cpp` dispatch by that enum.
Both use the function with the lowercase mnemonic in namespace `ps2::mmi`
in `engine/runtime/include/ps2/mmi.hpp`. The last column gives its definition.

| Operations | Decode table | Emitter / interpreter | Helper |
| --- | --- | --- | --- |
| PADDW PADDH PADDB PSUBW PSUBH PSUBB | kMmi0 | mmi3 / MMI3 | PS2_LANES |
| PADDSW PADDSH PADDSB PSUBSW PSUBSH PSUBSB | kMmi0 | mmi3 / MMI3 | PS2_LANES with sat_add or sat_sub |
| PADDUW PADDUH PADDUB PSUBUW PSUBUH PSUBUB | kMmi1 | mmi3 / MMI3 | PS2_LANES with sat_add or sat_sub |
| PADSBH | kMmi1 | mmi3 / MMI3 | PS2_LANES |
| PCGTW PCGTH PCGTB PMAXW PMAXH | kMmi0 | mmi3 / MMI3 | PS2_LANES |
| PCEQW PCEQH PCEQB PMINW PMINH | kMmi1 | mmi3 / MMI3 | PS2_LANES |
| PABSW PABSH | kMmi1 | mmi2 / MMI2 | PS2_UNARY |
| PAND PXOR | kMmi2 | mmi3 / MMI3 | PS2_LANES |
| POR PNOR | kMmi3 | mmi3 / MMI3 | PS2_LANES |
| PSLLH PSRLH PSRAH PSLLW PSRLW PSRAW | kMmi | direct / direct | individual functions |
| PSLLVW PSRLVW | kMmi2 | mmi3 / MMI3 | individual functions |
| PSRAVW | kMmi3 | mmi3 / MMI3 | individual function |

## Expected results

Lane zero occupies the least significant bits. B, H and W select 16 bytes,
8 halfwords and 4 words respectively. Each instruction reads all inputs before
writing the 128-bit destination, including when it aliases a source. GPR zero
reads as zero and discards writes. No HI, LO or SA change is implied.

* PADD and PSUB wrap each lane independently, with no overflow trap. For
  subtraction the order is RS minus RT. S before the width clamps to the
  signed range, U to the unsigned range. PADSBH wraps like PSUBH for lanes
  0 through 3 and PADDH for lanes 4 through 7.
* PCGT compares signed RS greater than RT. PCEQ tests equality. True fills
  the lane with ones, false with zeroes. PMIN and PMAX select by signed
  order. PABS takes the magnitude of RT, saturating the most negative
  input to the largest positive value.
* PAND, POR, PXOR and PNOR operate bitwise on both registers. NOR inverts
  the inclusive OR across the full register.
* Immediate shifts use the low four (H) or five (W) count bits. Left
  shifts discard bits above the lane, logical right shifts insert zeroes
  and arithmetic right shifts insert sign bits. Variable word shifts take
  data only from RT words 0 and 2, with corresponding RS words supplying
  independent five-bit counts. Each 32-bit result is sign extended into
  its own doubleword, even for a logical shift by zero.
