# EE COP1 transfers, bit operations, comparisons and conversions

`cop1.cpp` gives literal raw-word input and output tables. The helpers run
only on the actual side. Each conversion and sign operation writes both F0
and its own source in separate cases. The two selection operations also
overwrite their second source. F0 is writable. GPR zero always reads zero
and discards writes.

## Basis and limits

The instruction names below identify the corresponding entries in the
*EE Core Instruction Set Manual*. The offline project has no copy of that
manual available here. The format and arithmetic model follow
[`docs/ESPECIFICACION_NUMERICA.md`](../../docs/ESPECIFICACION_NUMERICA.md).
In that model exponent zero means signed zero, exponent 255 is finite and
results truncate to 24 significant bits. These rules predict the comparison
columns of `pairs`. The project document explicitly excludes conversions and
MAX/MINI. The conversion saturation and selection rules below are separate
EE assumptions to check against hardware. The raw signed-zero tie and
exponent-zero fraction cases are particularly sensitive to that distinction.
No physical console measurements are claimed.

## Implementation map and checks

All paths start in `engine/recomp/r5900.cpp` (COP1 decode and the single
format function table). The two columns give switch cases in
`engine/recomp/codegen.cpp` and `engine/runtime/src/interp.cpp`. Helper names
refer to `engine/runtime/include/ps2/generated.hpp`, `fp::` to its sibling
`fpu.hpp`, and control transfers to `engine/runtime/src/cop.cpp`.

| Op | Emitted | Interpreted | Behaviour and direct helper path |
|---|---|---|---|
| MFC1 | Mfc1 | Mfc1 | Sign-extend the raw 32-bit FPR to GPR bits 63..0 with set_w / set32. Keep the high 64 bits. |
| MTC1 | Mtc1 | Mtc1 | Copy the GPR low word into the FPR. Inline, no conversion. |
| CFC1 | Cfc1 | Cfc1 | Read the control word through cfc1, then set_w / set32 as for MFC1. |
| CTC1 | Ctc1 | Ctc1 | Send the low word to ctc1. Vectors set and clear the FCR31 condition and exception flags. |
| ABS.S | AbsS | AbsS | Clear bit 31 inline, keeping every fraction bit. |
| MOV.S | MovS | MovS | Copy all 32 bits inline, including negative zero. |
| NEG.S | NegS | NegS | Invert bit 31 inline, including on zero. |
| CVT.W.S | CvtWS | CvtWS | fp::cvt_w_s to to_fixed. Discard fractional bits toward zero, clamp to signed word limits. |
| CVT.S.W | CvtSW | CvtSW | fp::cvt_s_w to from_fixed, from_double and pack. Interpret the source as signed and truncate the magnitude. |
| MAX.S | MaxS | MaxS | fp::max via order. Select the higher raw magnitude for two positives, the lower for two negatives. Positive wins across signs, including zero. |
| MIN.S | MinS | MinS | fp::min via order. Reverse the selection for MAX.S. Preserve the selected payload. |
| C.F.S | CF | CF | Always clear FCR31 bit 23 with fpu_compare. |
| C.EQ.S | CEq | CEq | fp::key via flush, then equality and fpu_compare. Both signed zeros compare equal. |
| C.LT.S | CLt | CLt | Same helpers, strict numeric order. Even the largest positive encoding compares equal to itself. |
| C.LE.S | CLe | CLe | Same helpers, inclusive numeric order. |

Each predicate starts with bit 23 opposite its expected result and sticky
flag bits set. The flags must survive. For CVT.S.W the spacing at 2^24 is
two, so 2^24 + 3 loses one unit, as does its negative in magnitude. Just
below 2^31 the spacing is 128, so 0x7fffffff converts to the representation
of 2^31 - 128. The reverse conversion checks that endpoint and both signs
of overflow.

FCR31 cases use 0x01000001 with variable bits 0x0083c078. The revision
returned by CFC1 for FCR0 and readback of writes to fixed or reserved bits
remain unverified. The runtime currently preserves the entire written
FCR31 word. These tests do not establish that every such bit is writable.
