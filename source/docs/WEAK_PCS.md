# The PS2 games on weak PCs, next to Tekken 4 Online

Measured on stand-ins: 8, 4 or 2 logical processors of one half of a Ryzen 9 7950X, with an RTX 3090 or the small
AMD graphics unit inside that processor. A real old processor is slower per core. Vulkan, renderer patches 0001 + 0002.

Offline cells: frames per second / slowest 1 % in ms / main thread ms / graphics card ms (- = not read).
System load before each offline run: 0.06 to 0.32.

| Offline fight | Tekken 5 | Tekken Tag | Tekken 4 Online |
| --- | --- | --- | --- |
| RTX, native, 8 | 59.9 / 17.2 / 3.4 / 4.1 | 59.9 / 17.2 / 9.1 / 4.6 | not in its documents |
| RTX, native, 4 | 59.9 / 17.2 / 3.5 / - | 59.9 / 19.1 / 11.5 / - | 60.0 / 18.5 (2 cores, 4 threads) |
| RTX, native, 2 | 59.9 / 17.2 / 3.7 / - | 54.4 / 39.5 / 11.8 / - | not in its documents |
| RTX, 1080p, 8 | 59.9 / 17.2 / 3.5 / 5.9 | 54.3 / 39.5 / 11.2 / 5.3 | not in its documents |
| RTX, 1080p, 4 | 59.9 / 17.2 / 3.5 / - | 52.2 / 39.2 / 11.2 / - | not in its documents |
| RTX, 1080p, 2 | 59.7 / 19.5 / 3.5 / - | 50.8 / 42.8 / 12.5 / - | not in its documents |
| AMD unit, native, 8 | 59.9 / 17.2 / 3.0 / 7.9 | 59.9 / 17.2 / 9.3 / 15.1 | not in its documents |
| AMD unit, native, 4 | 59.9 / 17.2 / 3.1 / - | 57.9 / 35.2 / 10.7 / - | not in its documents |
| AMD unit, native, 2 | 59.9 / 17.2 / 3.8 / - | 46.1 / 43.3 / 12.3 / - | not in its documents |
| AMD unit, 1080p, 8 | 20.4 / 72.2 / 3.1 / 47.5 | 11.6 / 93.7 / 9.9 / 84.8 | not in its documents |
| AMD unit, 1080p, 4 | 20.6 / 71.7 / - / - | 11.9 / 92 / - / - | not in its documents |
| AMD unit, 1080p, 2 | 20.5 / 71.7 / 2.9 / - | 11.7 / 94.2 / 11.6 / - | not in its documents |

Online, rollback, round trip 100 ms, 3 % loss: **both programs on the same logical processors and the same card**, so one
player per PC has more room than this. Cells: frames per second / a repeated frame in ms (both programs).

| Online | Tekken 5 | Tekken Tag | Tekken 4 Online |
| --- | --- | --- | --- |
| RTX, native, 8 | 59.9 / 3.4 and 4.2 | 33.8 / 6.7 and 4.5 | not in its documents |
| RTX, native, 4 | 59.8 / 3.0 and 6.2 | 44.3 / 4.6 and 6.1 | 60.0 / 6.0 and 7.7 (60 ms), 60.0 / 6.1 and 11.4 (150 ms) |
| RTX, native, 2 | 52.4 / 3.6 and 6.0 | 33.4 / 15.8 and 5.0 | not in its documents |
| RTX, three times native, 8 | 59.8 / 3.1 and 4.0 | 43 / 6.1 and 4.4 | not in its documents |
| AMD unit, native, 8 | 51.6 / 3.1 and 3.9 | 26.6 / 4.9 and 6.0 | not in its documents |

- The Tekken 4 numbers come from its own documents (2 cores with 4 threads, RTX 3090); it was not run next to the others.
  With its processor slowed to 57 % it reached 52.1 offline and 49.9 to 54.7 online. It needs OpenGL 4.3.
- The game state was the same on both sides in every online run (181 checks, 0 different). At three times native,
  one of the compared Tekken 5 pictures differs in 19 pixels by at most 8 of 255 between the two programs; the build
  before the renderer change does the same.

Savings against the release before (Tekken Tag, RTX, 8 logical processors, graphics card ms): Vulkan native 9.0 to 4.6,
1080p 15.4 to 5.3, Direct3D 11 native 44.5 to 3.6. State and pictures of 1500 frames are equal in both games.

Oldest cards by their feature level (from the code, not tried on such cards): Direct3D 11 from level 11_0 (GeForce GTX 400,
Radeon HD 5000), Direct3D 12 from level 12_0 (GeForce GTX 900, Radeon GCN 2, Intel Skylake), Vulkan 1.2.
