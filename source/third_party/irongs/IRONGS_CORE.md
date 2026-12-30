# IronGS Core

IronGS Core is the independent project in which IronGS grows into a reusable PS2 GS renderer core with several
backends and its own reconstruction stage (IronScaler). It is meant for the native recompilations of Tekken Tag,
Tekken 4, Tekken 5 and later games. The plan, the architecture and the phases are set out in
`INFORME_OPERACION_NUCLEO_DE_HIERRO_G1_CLAUDE.md` (G1) and `INFORME_OPERACION_IRONSCALER_S0_CLAUDE.md` (S0). The G0
design report stays with the Tekken 5 project.

## Origin and reference

- **History.** This repository is a local clone of IronGS. It keeps the whole history, including the CoreGS base.
- **Starting point.** It starts from **IronGS 0.2.0**, commit `4d8f68a8c85178499cd1c766a70abaf154797314`, which carries
  the tag `irongs-0.2.0-ref`.
- **Frozen reference.** That tag is the frozen reference. It is never moved and never changed. Every result of IronGS
  Core is measured against it with the differential bench.
- **No remote.** The repository has no remote. Nothing here is published unless Isaac decides it.

## Rules carried over

- **Licence.** IronGS Core keeps the licence and notices of IronGS:
  - Apache-2.0 for its own code;
  - the MIT notice of the GT4Recomp/CoreGS lineage and the CoreGS NOTICE, both unchanged in `NOTICE`.
- **Clean room.** The clean-room rule of `IRONGS.md` still applies:
  - no source of PCSX2, GSdx, paraLLEl-GS or other emulator renderers is read;
  - no GPL code is included;
  - PCSX2 may serve only as an external oracle, for pictures and never for code.
- **No game content in Git.** Discs, extracted files, captures, frame dumps and saved states live under `private/`,
  which Git ignores.
- **No result-changing optimisation.** An optimisation that changes a result is not merged until the differential
  bench shows it is equal, or until its difference is understood and approved.

## The differential bench (`bench/diff`)

The bench answers one question: did IronGS Core change anything? It works like this:

1. It builds the unchanged game hosts (Tekken 5 `t5run`, Tekken 4 `t4native`) twice. One build uses the frozen
   reference and the other uses this working tree. Both use the same compiler and pins.
2. It runs scripted scenes headless on both builds.
3. It compares the results bit for bit:
   - the game's own state;
   - the pictures composed from GS memory at 1x;
   - the GPU pictures at the internal scale.

Two control runs check the bench itself:

- **Determinism control:** the reference run twice must give identical results.
- **Sensitivity control:** a run with a known rendering switch changed must give different results.

```
python bench/diff/irongs_diff.py build t5 ref|core
python bench/diff/irongs_diff.py suite [--hosts t5,t4] [--scales 1,2,3]
```

Local paths go in `private/bench.json`; see `bench/diff/bench_example.json` for the format.

## After v0.1.0-rc.1

The order is fixed, and no step starts by itself: each one needs Isaac's order.

1. **G6** (this candidate): consolidation.
2. **G7**: integration and certification of the candidate.
3. **IronGS Core v0.1.0**.
4. **Integration in Tekken 5 Native Recomp.**
5. **IronCheats**, a requirement of Tekken 5 v0.1.0. It belongs to the runtime and the game's integration, never to this
   renderer:
   - damage multiplier for each player, infinite life for each player, infinite time;
   - unlocking of characters and stages, customisation money, temporary or permanent, and the originals restored;
   - everything off by default, and the original behaviour while it is off;
   - set in the port's own configuration, checked, with a copy of the save before any permanent change;
   - reusable by other games, without assuming that they share addresses.
6. **Complete private version**: launcher with disc choice and check, the three backends with automatic and manual choice,
   fractional scale, output resolution of its own, progressive and PAL at 50 and 60 Hz, graphics and sound settings, IronCheats,
   safe saves, updates and migration, optional telemetry, instructions. It runs on a ROG Ally X without development tools, in a
   ZIP sealed with SHA-256.
7. **Isaac tests it on the device and accepts it.**
8. **Publication of Tekken 5 v0.1.0**, only with Isaac's express authorisation. The package published is the one accepted.

**Nothing is published automatically**: no public release, upload, merge of a release branch or remote tag. A technical GO is not
an authorisation to publish.

Left for v0.2.0 unless something proves them blocking: fewer draws on Direct3D 11, a window front end on Linux, tiled GPUs
(ARM64, Android), variable refresh checked on a real display, IronScaler.
