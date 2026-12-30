# IOP, kernel and SPU2 service checks

Synthetic tests of the engine's IOP services, EE kernel calls and SPU2 (folders `tests/iop`, `tests/kernel`,
`tests/spu2`). No game, disc, renderer or translated code is involved. One CMake project builds all three folders:

```
cmake -S tests/iop -B <build folder> -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang++
cmake --build <build folder> -j 6 -- -k 0
ctest --test-dir <build folder> --output-on-failure
```

## State on the merged engine (branch beta, 2026-12-30)

All 15 programs build. 7 pass: `iop_cards`, `iop_sif`, `kernel_dmac`, `kernel_gif`, `kernel_timing`, `spu2_effects`,
`spu2_voices`. 8 fail. They state how the PS2 behaves in places where the engine does not yet; nothing in the engine
was changed for them:

| Test | What it expects and the engine does not do |
|---|---|
| `iop_cdvd` | a new medium clears the previous layer base; the RTC carries the date over the Japanese New Year (CDVDMAN and CDVDFSV) |
| `iop_hardware` | a cancelled completion cannot finish a transfer that replaced it |
| `iop_modules` | DMA channel 0 start (`read32(0x1f801088) & 1` stays set) |
| `iop_pads` | pad answer after DMA: byte 1 is 0xF3, expected 0x41 |
| `kernel_iop_kernel` | allocations that overflow, wrap when rounded or end past the memory are refused and leave the accounting intact |
| `kernel_syscalls` | ReleaseWait and Resume results, a cancelled alarm, the VSync flag after a reset |
| `spu2_envelopes` | an exponential release reaches silence |
| `spu2_stream` | AutoDMA wraps a split chunk at the IOP RAM mirror |

On the tree the tests were written against (before the state and SIF timing work was merged) 3 of 15 passed, so the
failures are findings about the engine, not about the merge. Before changing the emulation for one of them, compare
the per-frame fingerprints of both games (`--audit`) with the reference runs: a change here can move every frame.
