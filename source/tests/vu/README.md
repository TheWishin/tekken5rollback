# VU instruction and determinism tests

This standalone CMake project uses Clang C++20, Python 3 and the engine from this checkout.
It never takes an ELF, game library, recording or disc from the user. All input programs
are synthesized in the build directory. Use a separate build directory for each ISA.

From a developer shell with Clang on PATH, set VU0_ROOT to a checkout with
the VU0 translator if it is still on a separate branch. Omit that option once merged.
CMake copies the translator and its VU0 operations header to the build tree.
Without those files the VU0 directed cases still run in the interpreter, with a
visible interpreter-only count. A full differential run requires the two files.

```
cmake -S tests/vu -B <sse> -G Ninja -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Release -DVU_ISA=sse41 -DVU0_ROOT=<vu0>
cmake --build <sse> --target vutests -j8
cmake -S tests/vu -B <avx> -G Ninja -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Release -DVU_ISA=avx2 -DVU0_ROOT=<vu0>
cmake --build <avx> --target vutests -j8
python -B tests/vu/compare.py <sse>/vutests.exe <avx>/vutests.exe
```

Use the shared build and test slot wrapper on the development PC. Run the pair on
a machine with AVX2. For a single build use CTest or run vutests without arguments.
Set VU_RANDOM=OFF at configure time for just the directed microprograms and the
macro and kernel suites. Use the same options and source revisions on both sides.

## What is compared

* images.cpp writes lower/upper word pairs in the translator recording formats.
  The VU1 key covers reachable pairs. The VU0 key covers its full 4 KiB image.
  Cases with the same code and different inputs reuse the compiled function.
  translate.py combines the emitted translation units into fixed CMake outputs.
* runner.cpp feeds identical register files and local memory to the interpreter
  and the compiled functions. It checks every VF and ACC lane, VI register,
  I, Q, P, R, MAC, STATUS, CLIP, CMSAR0, TPC, data memory and dry GIF trace.
  XGKICK checks address, length and the engine's packet hash without submitting
  graphics work. A missing function or an unexpected escape fails the test.
  The separate VU0 translator rejects JR and JALR, so those two VU0 vectors
  use the interpreter and independently expected state.
* upper.cpp, float.cpp and flags.cpp cover the regular and extended upper tables,
  all broadcast components, accumulator forms, I/Q, masks, VF0, crossed operands,
  conversions, CLIP history and delayed MAC, STATUS and CLIP reads.
  control.cpp covers links, taken and untaken paths, VI visibility, the end slot
  and micro memory wrap. D, T and M are tested under the engine's synchronous
  execution model with interrupts disabled.
* lower.cpp and memory.cpp cover VI arithmetic, R feedback, immediate loads,
  masked loads and stores, integer transfers, address updates, VIF and GIF.
  efu.cpp covers the Q producers, WAITQ, stalls, drain, all 13 EFU operations,
  WAITP and MFP. P is synchronous here. Host math library results are regression
  values for this engine. No PS2 approximation coefficients were measured.
* wide_test.cpp (a program of its own) runs chains of additions, products, MADDs and MSUBs on random
  patterns through the register form of the translated VU0 programs (ps2/vu0_ops.hpp, F) and through the
  EE's macro operations, against vu::wide and the scalar vu::reference, flags included.
  It also compares the short form those programs run on first (N, numbers in Range) with F, and FTOI, ITOF,
  MAX, MINI, ABS, CLIP and MAC/STATUS with the lane by lane code.
* random.cpp generates 2,048 distinct programs, each with four executed pairs.
  Case n starts xorshift32 at 0x76543210 XOR n. A unique immediate identifies
  each program. VF destinations are disjoint within a pair. Half the images
  include an unreachable flag reader to exercise both VU1 flag settings.
* ee.py constructs synthetic ELF routines for eerecomp. ee.cpp compares the
  emitted code with the EE fallback interpreter, including control transfers,
  memory and VCALLMS/R. macro.cpp checks the underlying helpers against integer
  examples and compares the scalar and vector arithmetic implementations.
* kernels.cpp runs the scalar, SSE4.1 and AVX2 VU kernels via the program
  registry against the integer model under eight MXCSR settings. The registry
  selects functions by program content and ISA. It has no separate decoder.
* compare.py requires both executables to succeed and checks the traces byte
  for byte, including every microprogram's architectural state without padding.
  The short digest printed by each executable is for diagnosis only.

## Numeric scope

The exact interpreter, macro helpers and SIMD reference use finite exponent 255,
signed zero for exponent 0, one alignment guard bit and truncated arithmetic.
See docs/ESPECIFICACION_NUMERICA.md. The default VU1 interpreter and translator
use host binary32 with normalization and a maximum magnitude of 0x7f7fffff,
as described in engine/README.md. The suite compares those two paths and
separately records the exact VU1 interpreter. It reports how often their final
VF or ACC words differ. Directed examples state both expected answers.

The engine infers MAC from packed words. The standalone numeric kernels can
also see whether a product underflowed or overflowed. For example, minimum
normal times one half sets Z in the micro helpers and U plus Z in the kernels.
Maximum PS2 magnitude times one sets O in the exact runtime even though the
kernel sees no overflow. These are recorded limitations. No hardware oracle
or multi-processor experiment is implied by a passing same-machine ISA run.

## State on the merged engine (branch beta, 2026-12-30)

Both builds give the same digest (SSE4.1 and AVX2). 41 of 1,372,663 checks fail, the same 41 as on the branch the
tests were written on; they describe VU behaviour the engine does not have yet:

| Group | Got and expected |
|---|---|
| `EE VILWR empty mask` | a5a5, expected 5 |
| `VU1 upper/ADDx alias mask 0` (translated) | FMAND, MAC and vi2 0x41 and status 0xc3, expected 0 and 0xc0 |
| `VU1 FMOR at branch target sees older MAC` (translated) | 0, expected 8 |
| `VU1 control/VU1/end-wrap` (translated) | no wrap of the program counter at the end of the memory |
| `VU1 ESADD overflow`, `ESUM negative overflow` (interpreter, exact and translated) | P is 7f800000 / ff800000, expected the signed maximum 7f7fffff / ff7fffff |
| `VU1 ERCPR negative underflow` (interpreter, exact and translated) | P is 80400000, expected 80000000 |

`macro VMUL limits` follows the EE tests' rule since the merge: the smallest normal times 0.5 gives zero with the
underflow flag (tests/ee/vufloat.md).
