# Packed products, division and HI/LO transfers

The reference is the EE Core Instruction Set Manual, Multimedia Instructions,
under the mnemonics below. These are hand calculations from the operation
definitions. No manual copy or hardware trace was available for a fresh
cross-check. Exceptional division and unspecified lanes are called out below.
All lists in `pmul.cpp` put the least significant lane first.

## Implementation map

The decoder in `engine/recomp/r5900.cpp` uses `decode_mmi` and the MMI2/MMI3
tables. The columns below identify the cases in `engine/recomp/codegen.cpp`
and `engine/runtime/src/interp.cpp`. Both reach the indicated function in
`engine/runtime/include/ps2/mmi.hpp` or copy the register directly.

| Instruction | Codegen | Interpreter | Helper or operation |
|---|---|---|---|
| PMULTW, PMULTUW | 634-635 | 196-197 | pmultw, pmultuw then set_hilo |
| PMADDW, PMSUBW | 630-632 | 194 | pmaddw with subtract false, true |
| PMADDUW | 633 | 195 | pmadduw |
| PMULTH, PMADDH, PMSUBH | 636-638 | 198 | pmulth modes 0, 1, 2 |
| PHMADH, PHMSBH | 639-641 | 199 | phmadh with subtract false, true |
| PDIVW, PDIVUW | 642-643 | 200-201 | pdivw to div, pdivuw to divu |
| PDIVBW | 644 | 202 | pdivbw |
| PMFHI, PMFLO | 645-646 | 203-204 | direct read |
| PMTHI, PMTLO | 647-648 | 205-206 | direct write |
| PMFHL | 576 | 170 | pmfhl, sat32 for SLW, sat16 for SH |
| PMTHL | 577 | 171 | pmthl |

## Derivation

* PMULTW multiplies signed words 0 and 2 independently. PMULTUW uses the
  unsigned values. For example, a pair of all-ones words gives 1 signed
  and 0xfffffffe00000001 unsigned. PMADDW and PMADDUW add these products
  to the corresponding HI and LO even words joined as one 64-bit number
  (`hilo` and `set_hilo`). PMSUBW subtracts the signed product. Each result
  wraps to 64 bits. Each 32-bit part is separately sign extended in HI
  and LO, including unsigned operations. The destination gets both full
  64-bit results. Odd input words deliberately contain unrelated values.
* PMULTH uses eight signed halfword products. LO takes products 0,1,4,5
  and HI takes 2,3,6,7. PMADDH adds each product to that slot, PMSUBH
  subtracts it. Each slot wraps to 32 bits. The destination takes the
  even results in product order. The first two products are both 2^30,
  so adding to INT32_MAX gives 0xbfffffff and subtracting from INT32_MIN
  gives 0x40000000. Signed C++ overflow in either computation is undefined.
* PHMADH sums adjacent products and PHMSBH subtracts the even product
  from the odd. The four results go to the destination and respectively
  LO0, HI0, LO2, HI2. The other accumulator words are excluded from
  architectural expectations. The first PHMADH sum wraps to 0x80000000.
  All ten product operations also run with each input aliased to the
  destination and with register zero discarding the destination only.
* PDIVW and PDIVUW divide even words, signed and unsigned respectively.
  LO gets the quotient and HI the remainder, both sign extended by word.
  PDIVBW divides all four signed words by the signed low halfword of rt.
  Signed division truncates toward zero, so -17 divided by -5 gives 3
  and remainder -2. Exceptional inputs test the EE compatibility convention
  separately from ordinary arithmetic. Zero divisors leave the dividend
  in the remainder and produce all ones except for negative signed
  dividends, which give 1. INT32_MIN divided by -1 gives INT32_MIN and
  remainder zero. Treat these cases as needing hardware confirmation.
* PMFHI and PMFLO copy all 128 bits to the destination. PMTHI and PMTLO
  copy the full source in the opposite direction. Zero reads supply zeros
  and zero destinations ignore writes. PMFHL.LW selects LO0, HI0, LO2,
  HI2 and .UW selects LO1, HI1, LO3, HI3. PMTHL.LW reverses .LW and
  preserves odd words. PMFHL.SLW clamps the two joined signed 64-bit
  values to signed word range then sign extends. The inputs exceed both
  limits by one. PMFHL.LH takes the low halves of all eight words in
  product order. PMFHL.SH clamps those words to signed halfwords instead.
