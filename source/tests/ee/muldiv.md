# Scalar multiply, divide, register transfers and PLZCW

Reference model for the hand calculations in `muldiv.cpp` is the
*EE Core Instruction Set Manual*, entries named below. The manual was
unavailable for a fresh offline check. Exceptional division results and
the externally visible SA representation are separately qualified below.

## Implementation map

The decoder in `engine/recomp/r5900.cpp` uses `kSpecial` for pair 0
except MADD and MADDU, and for MFSA and MTSA. It uses `kRegimm` for
MTSAB and MTSAH and `kMmi` for all remaining entries. Each row maps to
the named cases of `Generator::simple` in `engine/recomp/codegen.cpp`
and `simple` in `engine/runtime/src/interp.cpp`. Helper names are in
`ps2::mmi` in `engine/runtime/include/ps2/mmi.hpp`. The last column
covers all extra calls beyond register access and writeback.

| Instructions | Generator | Interpreter | Helpers |
|---|---|---|---|
| MULT, MULT1 | 484-491 | 91, 95 | mult, set_hilo, sext32 |
| MULTU, MULTU1 | 484-491 | 92, 96 | multu, set_hilo, sext32 |
| MADD, MADD1 | 484-491 | 93, 97 | madd, hilo, set_hilo, sext32 |
| MADDU, MADDU1 | 484-491 | 94, 98 | maddu, hilo, set_hilo, sext32 |
| DIV, DIV1 | 492, 494 | 99, 101 | div |
| DIVU, DIVU1 | 493, 495 | 100, 102 | divu, sext32 |
| MFHI, MFLO, MFHI1, MFLO1 | 473-476 | 80-83 | none |
| MTHI, MTLO, MTHI1, MTLO1 | 477-480 | 84-87 | none |
| MFSA, MTSA, MTSAB, MTSAH | 502-505 | 109-112 | none |
| PLZCW | 575 | 169 | plzcw, leading_sign_bits |

## Rules used for the tables

An instruction ending in 1 selects HI1 and LO1. The other pair is
preserved. GPR writes affect the low 64 bits only. A zero destination
discards the GPR result, including when the accumulator still changes.
Register zero reads as zero. Sources are read before writing an aliased
destination.

* MULT uses a signed word product and MULTU uses an unsigned one.
  MADD and MADDU add the corresponding product to the low word of HI
  concatenated with the low word of LO, modulo 2^64. Each result word
  is separately sign extended to 64 bits even for unsigned operations.
  HI receives the high word and both LO and rd receive the low word.
  For example, (2^32 - 1)^2 splits into -2 and +1 after extension.
* DIV divides signed words towards zero. The remainder has the sign of
  the dividend when nonzero. DIVU uses unsigned division. HI receives
  the sign-extended remainder and LO the sign-extended quotient in both
  cases. The extra regression vectors assume division by zero leaves
  the dividend in HI and produces -1 in LO, except +1 for a signed
  negative dividend. Signed INT_MIN / -1 is modeled as INT_MIN with
  zero remainder. Treat these as hardware conventions pending a hardware
  or manual check, especially where MIPS leaves a result unspecified.
* MFHI and MFLO read the full selected doubleword. MTHI and MTLO write
  the full source doubleword. No word sign extension applies.
* SA is modeled as the byte offset for QFSRV. MTSA selects the low
  nibble and MFSA reads the offset. MTSAB XORs the two low nibbles of
  rs and the immediate. MTSAH XORs the low three bits and doubles the
  result. The tests of MFSA and MTSA assume the same byte units visible
  through those instructions. This representation needs hardware
  confirmation independently of the QFSRV byte selection.
* PLZCW counts consecutive bits matching bit 31 below the sign bit
  independently in words 0 and 1. Both zero and -1 give 31. INT_MIN
  and INT_MAX give zero. Upper words remain unchanged.
