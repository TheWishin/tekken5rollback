# COP1 arithmetic

The arithmetic oracle is the format and operations tables in
[`docs/ESPECIFICACION_NUMERICA.md`](../../docs/ESPECIFICACION_NUMERICA.md).
The operation names and operand roles follow the EE Core Instruction Set
Manual, floating-point instructions. No hardware capture or copy of that
manual was available here. The local specification explicitly excludes
the divide and square-root family. For those instructions the table uses
the elementary operation on exact powers of two and small integers, and
separately exercises exceptional inputs. The last bit follows the console:
the rows named "console" are results of a real PS2 published in the
ps2autotests project (tests/cpu/ee_fpu; all 96 divide and root results
there match `ps2/ee_divider.hpp`, the cut-off quotient missed nine). The
"log" rows are the divisions that decide a texture's size in Tekken Tag
Tournament.

## Implementation index and expected destinations

Paths below start at `engine/`. For all rows, `recomp/r5900.cpp` decodes
COP1 format S via `kCop1S`. The two instruction paths are the matching
switch cases in `recomp/codegen.cpp` and `runtime/src/interp.cpp`.
Helpers are in `runtime/include/ps2/fpu.hpp`, with the two `fpu_*`
writeback wrappers in `runtime/include/ps2/generated.hpp`. The table gives
the case name for both paths, the six-bit function in hex, the operation
and the helper chain. S, T, D are FPRs fs, ft, fd. A is FACC.

| Case | Function | Result | Helper |
|---|---|---|---|
| AddS | 00 | D = S + T | fp::add |
| SubS | 01 | D = S - T | fp::sub via fp::add |
| MulS | 02 | D = S * T | fp::mul |
| DivS | 03 | D = S / T | fpu_div via fp::ee_div |
| SqrtS | 04 | D = sqrt(abs(T)) | fpu_sqrt via fp::ee_sqrt |
| RsqrtS | 16 | D = S / sqrt(abs(T)) | fpu_rsqrt via fp::ee_rsqrt |
| AddaS | 18 | A = S + T | fp::add |
| SubaS | 19 | A = S - T | fp::sub via fp::add |
| MulaS | 1a | A = S * T | fp::mul |
| MaddS | 1c | D = A + (S * T) | fp::mul then fp::add |
| MsubS | 1d | D = A - (S * T) | fp::mul then fp::sub |
| MaddaS | 1e | A = A + (S * T) | fp::mul then fp::add |
| MsubaS | 1f | A = A - (S * T) | fp::mul then fp::sub |

## Reading the vector table

All results in [fpu.cpp](fpu.cpp) are literal EE bit patterns. Each normal
operand is a signed 24-bit significand times 2^(exponent - 150). Exponent
255 is ordinary, so 7f800000 is 2^128 and 7fc00000 is 1.5 times that.
Exponent zero means signed zero even for a nonzero fraction. Clip overflow
to signed maximum and underflow to signed zero. Products and final results
truncate magnitude. For addition retain one alignment guard bit. For
example 1 - 33800001 loses the low bit before subtraction and gives
3f7fffff. Exact cancellation gives +0, while -0 plus -0 stays negative.
The quotient sign is the XOR of the signs. A zero divisor returns signed
maximum. Square root takes its operand from ft even though the encoding has
an fs field. FPR zero is writable. Inputs and old A are read before any
write, including when D aliases S or T. A D write must preserve A and an
A write must preserve the FPRs.

The low-bit product check uses (1 + 2^-23)^2. Truncation discards 2^-46,
so canceling the rounded product against 1 + 2^-22 gives zero. A fused
operation would leave a residue. The project specification marks exact
48-bit multiplication as provisional on real hardware.

## Open flag questions

The local numerical spec describes arithmetic flags but does not specify
the complete COP1 FCR31 cause and sticky-bit policy. The EE wrappers set
both bits of 0x30000 on a zero divisor, and do not distinguish 0/0 from
nonzero/0. Negative radicands and ordinary overflow and underflow have no
FCR31 update in the arithmetic cases. This requires a separate status
register reference or console traces before treating the flags as verified.
Rows tagged exceptional exclude bits 3 through 6 and 14 through 17 from
the expected-state check. They still check the condition bit and result.
