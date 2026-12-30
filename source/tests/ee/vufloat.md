# COP2 macro floating point

These are single EE instructions. No VU microprogram is started. The
architectural reference is the *Vector Unit User's Manual*, upper instruction
descriptions, MAC, STATUS and clipping flags, with the V prefix and COP2
encoding from the *EE Core Instruction Set Manual*. The manuals were unavailable
for a fresh offline check. In particular, treat conversion rounding, signed zero
and flag timing as assumptions pending hardware measurements. The local
[numeric specification](../../docs/ESPECIFICACION_NUMERICA.md) supplies the
explicit project contract for arithmetic and the one-guard-bit example. Its
arithmetic rules are used for VU0 macro operations here. It excludes conversions,
MAX/MINI, CLIP and flag latency and identifies the exact product and MADD flags
as unconfirmed on hardware.

## Paths

All paths below are relative to `engine`. The decoder in
`recomp/r5900.cpp` uses `decode_cop2`, `kVector` and `kVectorX`.
The switch cases with the same names appear in `recomp/codegen.cpp`
(VF and ACC emission via `vec`, `vecbc`, `vacc`, `vaccbc`, or the
explicit special instruction) and `runtime/src/interp.cpp`. Both call the
following functions in `runtime/include/ps2/vu.hpp`. The test invokes the
same public helpers directly as well. Each stem on one line expands to all
the listed forms. The table in `vufloat.cpp` gives the exact per-op binding.

| Opcodes | Helper | Result per enabled lane |
| --- | --- | --- |
| VADD, VSUB, VMUL | add, sub, mul | S + T, S - T, S * T |
| VMADD, VMSUB | madd, msub | ACC + product, ACC - product |
| VADDA, VSUBA, VMULA, VMADDA, VMSUBA | adda, suba, mula, madda, msuba | same expressions to ACC |
| Each of the preceding ten with bc, I or Q suffix | append bc to that helper | broadcast FT component, I or Q in place of T |
| VMAX, VMINI | max, mini | greater or lesser operand |
| VMAXbc, VMAXi, VMINIbc, VMINIi | maxbc, minibc | compare against FT component or I |
| VOPMULA | opmula | ACC.xyz receives Sy*Tz, Sz*Tx, Sx*Ty |
| VOPMSUB | opmsub | subtract these products from ACC.xyz into FD.xyz |
| VABS | abs | clear bit 31, including on raw zero-like inputs |
| VCLIPw | clip | append six plane violations to CLIP |
| VITOF0, VITOF4, VITOF12, VITOF15 | itof | signed 32-bit value divided by 2^fraction |
| VFTOI0, VFTOI4, VFTOI12, VFTOI15 | ftoi | multiply by 2^fraction, truncate toward zero, clamp to signed 32 bits |

Arithmetic uses `to_vf` or `to_acc`, then `compute`. Broadcast paths use
`splat` and outer product uses `rotated`. The default backend is `vector`
with `wide::add/mul` and `vector_flags`. The reference path uses
`reference`, `fp::add/sub/mul` and `macro_flags`. MAX/MINI use
`apply` and `fp::max/min`, conversions use `apply` and
`fp::from_fixed/to_fixed`, VABS uses `apply`, and VCLIP uses `fp::key`.
All fp functions are in `runtime/include/ps2/fpu.hpp`. VU micro mode is
a separate instruction stream.

## Vectors and checks

The main table uses S = (2, -3, 4, -5), T = (-2, 3, 1, 5),
ACC = (4, -9, 7, 25), I = -4 and Q = 2. All operations on this row
are exact small integers, including products. The oracle evaluates those
integer expressions, then encodes the exact result. Full writes, XZ overlap
with a source, and YW writes discarded by VF00 exercise masking and pre-write
operand sampling. The four broadcast choices are tested individually. VF00
stays (0, 0, 0, 1). Register writes can be suppressed while flag effects
remain. Arithmetic updates MAC bits in XYZW order, most significant lane
first in each nibble Z/S/U/O from low to high. STATUS collects the four
conditions and ORs their sticky copies into bits 6 through 9, retaining
division flags. Selection and conversion leave arithmetic flags intact.

The following hexadecimal cases distinguish operations with similar outputs.

| Input | Expected | Reason |
| --- | --- | --- |
| 3f800000 - 33800001 | 3f7fffff | one alignment guard bit |
| 80000001 - 0 | 80000000 | exponent zero is signed zero |
| 7f800000 * 0.5 | 7f000000 | exponent 255 remains finite |
| 7fffffff * 2 and ffffffff * 2 | 7fffffff and ffffffff, O | saturation on both signs |
| 7fffffff * 1 | 7fffffff, O clear | exact upper bound |
| 80800000 * 0.5 | 80000000, U + Z + S | nonzero magnitude below minimum |
| 00000001 * 1 | 00000000, Z alone | input flush differs from result underflow |
| 3f800001 squared plus bf800002 | 0 | product loses the 2^-46 term before addition |

Additional rows check the outer product with S = (1,2,3), T = (5,6,7)
giving (14,15,6), and overlapping subtraction from (14,13,7) giving
(0,-2,1). CLIP uses strict comparisons against plus and minus the absolute
value of T.w. Each component contributes a positive then a negative bit,
starting with X at bit 0. History shifts six bits and wraps to 24 bits.
The conversion rows scale both signed endpoints and fractional inputs in
place for all four scales. No host floating-point result is used to decide
out-of-range cases.
