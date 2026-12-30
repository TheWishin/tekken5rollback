# R5900 instruction checks

Build from the repository root with a Clang C++20 toolchain and Ninja.
Use an x64 host supporting AVX2. On Windows, run inside an x64 developer
shell with clang++ on PATH. On the shared build machine run the configure
and build commands through the build slot, and CTest through the test slot.

```
cmake -S tests/ee -B out/ee -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang++
cmake --build out/ee --target eetests -j 6
ctest --test-dir out/ee --output-on-failure -V
```

No game, renderer, BIOS or prebuilt game library is involved. The executable
source is the same for both builds. Each links a separate copy of the
runtime helpers, interpreter and vector tables. Floating-point contraction
and fast math are disabled. The SSE4.1 executable disables AVX.

## How it works

1. Each source file constructs named cases, using literal instruction fields
   and input and expected state. The adjacent Markdown file records the
   operation rules, paths, examples and uncertainties.
2. `ee_generate` verifies the decoder against each named operation. It fails
   the build if any non-Invalid entry of `R5900_OPS` is missing. It assembles
   the words into a synthetic image with invalid padding between fragments,
   seeds the production analyser and checks the recovered extents. The
   production C++ generator emits a unit in the build directory.
3. The two runners enter that compiled unit through its generated entry
   table. They also run the fallback interpreter on the same inputs.
   Non-control operations call its file-local `simple` directly. Branches
   and ERET enter the fetch loop. Dispatch and call return the next PC to
   the fixture. A third run invokes the operation helper when provided.
   For inline operations that have only a writeback helper, its test
   isolates the writeback using the expected raw word.
4. Each path starts from fresh registers and memory. The runner checks
   GPRs, both HI/LO pairs, SA, CP0, FPRs, FACC, FCR31, VU0 state, a guarded
   64-byte RAM window, all 4 KiB of VU0 data and recorded events. It checks
   the PC for control transfers. Diagnostics give the opcode, word, case,
   path, field, byte offset and first differing word.
5. CTest compares the binary traces byte for byte, including the raw flags,
   PC, budget and unspecified lanes, excluding C++ object padding.
   Even values excluded from the architectural expectations must agree
   between builds. The trace files are build outputs.

## Where to look

| Vector file and notes | Scope |
|---|---|
| [integer](integer.md) | scalar ALU and shifts |
| [muldiv](muldiv.md) | both scalar pipelines, SA, PLZCW |
| [branches](branches.md) | jumps, branches, link and annul |
| [memory](memory.md) | EE memory, including COP1 and COP2 |
| [system](system.md) | COP0, traps, cache and system events |
| [packed](packed.md) | packed ALU, saturation, comparisons and shifts |
| [shuffle](shuffle.md) | lane permutations, packing and QFSRV |
| [pmul](pmul.md) | packed products, division and HI/LO |
| [fpu](fpu.md) | arithmetic and accumulator |
| [cop1](cop1.md) | transfers, bit operations, conversions and predicates |
| [vufloat](vufloat.md) | macro arithmetic, selection, conversion and clipping |
| [vuother](vuother.md) | transfers, VI, local memory, Q, random and calls |

## Regression evidence

* The first run of the two compiled units agreed byte for byte but each
  build failed 14 expected-state checks. BNEL and BLTZALL with a false
  condition and a syscall slot stopped in the interpreter. The compiled
  unit correctly annulled the slot. The fallback now fetches and checks
  the slot only when it executes.
* The remaining failures came from four rows on all three paths.
  VMUL of the smallest negative normal by 0.5 flushed to negative zero
  but lost U. VMUL of either exact maximum by 1 set O. VADD and VMSUB
  each place underflow, true overflow and exact maximum in distinct lanes.
  The [numeric rules](../../docs/ESPECIFICACION_NUMERICA.md) distinguish
  these cases before packing. Carrying that information to MAC also
  corrects STATUS. For VMSUB only the final subtraction contributes flags.
* The packed-product vectors additionally expose C++ signed overflow
  without requiring a miscompile. PMADDH and PMSUBH can cross the signed
  endpoints. PHMADH can sum two products of 2^30. The operations now
  accumulate modulo 2^32. See [packed products](pmul.md) for the operands.

## Limits

The local [numeric specification](../../docs/ESPECIFICACION_NUMERICA.md)
defines the project arithmetic model. The other instruction rules were
reconstructed offline from architectural knowledge. There was no manual
copy or console trace for an independent hardware check. In particular,
review signed overflow exceptions, divide exceptions, partial LWR, SA
units, FCR31 cause and sticky bits, VU divider flags and conversion
rounding before treating these as a hardware conformance suite.

The four TLB operations currently stop. Tests verify this boundary only.
Traps, breakpoints, syscall and VCALLMS/R are observed at the runtime call.
The fixture does not emulate an OS, device timing, cache coherence or
microprogram execution. CP0 register and interrupt operations use the
production definitions extracted from kernel.cpp at configure time.
The test clock returns zero. BC0 and BC2 see the conditions provided by
cop.cpp. The suite leaves the odd HI/LO words unspecified for PHMADH and
PHMSBH and masks exceptional FCR31 bits only on marked arithmetic rows.
A passing comparison establishes agreement for these inputs and builds
on the CPU used for the run. It cannot establish determinism on every CPU.
