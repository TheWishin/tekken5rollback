# Connecting IronGS Core to a game runtime

The interface keeps the names of CoreGS, from which it comes (`coregs::`, `COREGS_*`): below, CoreGS and IronGS Core are the same
library. `coregs/version.h` says which version a host was built against, `coregs::version()` which one it runs with.

This is the practical guide for a port author. It assumes the game's EE/VU/IOP code already runs
natively and that you can observe the GS traffic the game produces: GIF packets, privileged GS
register writes, VSyncs, and the host↔local transfers the game starts.

CoreGS is not an emulator. It never runs guest code, never reads a disc image and never asks for a
save. It only needs the GS traffic and a window (or not even that, for headless runs).

```
guest runtime ── GIF bytes + register writes ──▶ CoreGS ── picture ──▶ window
      ▲                                             │
      └────────── LOCAL→HOST readback words ◀───────┘
```

## 1. Lifecycle

```cpp
coregs::Renderer gs;
coregs::Options options;
std::string error;

if (!gs.init(options, error)) { /* report error */ }
if (!gs.attach_window(native_window, client_width, client_height, error)) { /* report error */ }

// ... frames ...

gs.wait_idle();
gs.detach_window();
```

`init()` picks the graphics API and the card, creates the device and prepares the renderer. It never
presents. A failure leaves the object unusable and `error` names what is missing (section 8).

`attach_window()` takes a native window handle (`HWND` on Windows, passed as `void *`) and the
client area in pixels. The window belongs to the host: CoreGS creates the surface (Vulkan) and the swapchain
and never pumps messages. Call `resize_window(width, height)` when the client area changes; the
swapchain is rebuilt before the next present.

`detach_window()` destroys the surface and the swapchain. Call it after `wait_idle()` if the host is
about to destroy the window, so no presentation is in flight.

## 2. The guest frame

Feed the GS traffic in guest order. The GS thread is the only thread that may call the feed
functions (`gif_transfer`, `write_privileged`, `flush`, `read_transfer_fifo`, `reset_*`,
`clear_vram`).

```cpp
for (;;) {
  // The traffic the guest produced since the last call, in order:
  gs.write_privileged(address, value);          // PMODE, DISPFB, DISPLAY, SMODE, CSR, IMR, ...
  gs.gif_transfer(1, packet, bytes);            // GIF path 1
  gs.gif_transfer(2, packet, bytes);            // path 2
  gs.gif_transfer(3, packet, bytes);            // path 3
  if (gs.gif_busy(1)) { /* the guest would wait for the GS FIFO */ }

  // LOCAL→HOST transfer the game started with a TRXDIR write:
  std::uint32_t words[8];                        // 32 bytes, two GIF qwords
  const std::size_t got = gs.read_transfer_fifo(words, sizeof words);
  // The buffer is zero-filled beyond `got`; `got` counts real bytes (a multiple of 16).

  gs.flush();                                   // VBlank: commit the frame
  gs.set_display_field(odd_field);              // CSR.FIELD of this VBlank
  gs.next_frame();
  gs.present(odd_field ? coregs::PresentPhase::field_odd : coregs::PresentPhase::field_even);
}
```

### GIF packets

`gif_transfer(path, bytes, byte_count)` accepts the raw GIF stream exactly as the guest DMA writes
it. `bytes` must be 16-byte aligned in size and at least 16 bytes; a transfer may split at any
128-bit qword boundary. Paths 1, 2 and 3 are independent and carry packed, reglist and image
packets. Path 0 and a non-multiple-of-16 size are refused (the call returns false).

The renderer honours the GIF events a packet can request: `SIGNAL` and `FINISH` are reported through
the stream-event handler if one is installed, so a host that models the GS interrupt can flush its
own batching there. Most hosts can ignore them.

### Privileged registers

`write_privileged(address, value)` accepts the GS register block at `0x12000000`–`0x12001FFF`, 8
bytes aligned. The display registers (`PMODE`, `SMODE1/2`, `DISPFB1/2`, `DISPLAY1/2`, `SYNCV`,
`CSR`, `IMR`, `BGCOLOR`) drive composition and presentation; the others are recorded for the
renderer's own state. Out-of-range or misaligned writes return false and count a fault in the stats.

Read a register back with `read_privileged(address)`.

### VSync and field

Call `flush()` once per guest VBlank, then `set_display_field()` with `CSR.FIELD` of that VBlank
(`true` for the odd field) before presenting or dumping. The field decides the interlace offset and
which field the deinterlacer treats as the newest one. Interlaced titles (480i menus, for example)
draw two fields per frame; a progressive title passes `PresentPhase::progressive`.

`set_age_targets(false)` marks a VBlank as intentionally empty (for example a title that presents
without drawing); the renderer then does not count that VBlank as target age.

### Uploads

Host→local uploads are ordinary GIF image packets (`TRXDIR = 0`) and need no separate call. The
renderer writes them into GS memory, keeps page identities for the texture cache and, when the
upload overlaps a drawn target, patches that target on the GPU instead of dropping it.

### Downloads and the readback contract

A game's `LOCAL→HOST` transfer (`TRXDIR = 1`) is answered synchronously:

1. The renderer flushes the pending batch, so every earlier draw is recorded.
2. It reads the source rectangle back from any render target that holds newer pixels than GS memory
   (a GPU reduction followed by a copy), or from GS memory directly when nothing was drawn there.
3. `read_transfer_fifo(destination, byte_count)` copies the bytes out (a multiple of 16) and
   zero-fills the rest of the buffer. It returns the number of real bytes; once the transfer is
   drained it returns 0.

The readback is exact and may block the GS thread until the GPU finishes the work that feeds it.
That is the price of fidelity for a game that inspects its own rendering (light flare visibility,
palette lookups, menu effects). Two options change it:

- `COREGS_CORE2_DELAYED_DOWNLOADS=1` answers a repeated download of the same rectangle with the
  previous result, one frame late, and never blocks. Only enable it when the game tolerates a
  one-frame-old answer; it is off by default and is never implied by a profile.
- The GT4 profile's `hide_light_flare_table` rule answers one specific table read with zeros. It is
  a picture change (the effect disappears) and is off unless a host asks for it.

The FIFO never overruns silently: a read past the end of the transfer counts `fifo_overruns` in
`render_counters()`.

### Reset

- `reset_context()` resets the GS state the way the guest's GS reset does: registers, CLUT, every
  GIF path, the pending read and the display state. GS memory is kept.
- `clear_vram()` zeroes GS memory and drops the targets and caches.
- `reset_gif_paths()` discards partially received GIF packets on all three paths.

## 3. Presentation

`present(phase)` is the simple path: it ends the frame and offers one presentation opportunity.
`end_frame(phase)` and `present_slot()` are the two halves for hosts whose display clock differs
from the guest's:

- `end_frame()` composes the frame and hands its stamp to the internal scheduler (returns false
  when nothing can be shown: no window, no swapchain).
- `present_slot()` is one host present opportunity: it shows the new frame, re-presents the held
  one, or does nothing. A 120/144 Hz host calls it more often than `end_frame()`; the scheduler
  keeps the guest's 60 Hz spacing and leaves frames out instead of queuing them.

`present_slot()` must run on the thread that owns the render queue. With `present()` both calls
happen on the calling thread, which is the usual GS thread.

The presented picture goes into the largest centred 16:9 rectangle of the window, or into the
largest rectangle of a requested display ratio:

```cpp
gs.set_display_aspect(true, 21u * 1000000u / 9u);  // a 21:9 picture in any window
gs.set_display_aspect(false, 0);                   // back to the fixed 16:9 rectangle
```

`COREGS_PRESENT_MODE` selects `fifo` (vsync, the default), `mailbox` (the newest picture at each refresh)
or `immediate` (no waiting, may tear). `mailbox` never tears: a surface without it, such as AMD's on
Windows, gets `fifo_latest_ready` or else `fifo`. The log says which one is used, and so do
`Stats::present_method` and `Stats::present_tear_free`. No mode slows the game down: a picture the display
has no room for is not shown, and is counted. The rules are in `src/ironpresent.hpp`.

`scanout(request)` builds the same picture into host pixels for a screenshot, a video encoder or a
headless test. `PresentPhase` selects the field.

For headless runs, skip `attach_window()`: `present()` counts presents and `scanout()` still works.

## 4. Options

`coregs::Options` is the stable configuration surface. A host sets the fields directly, or calls
`coregs::parse_options(lookup)` to read the same fields from `COREGS_HW_*` environment variables
(useful for a launcher's settings file). `describe_options()` and `options_json()` report the
effective values.

| Option | Meaning |
| --- | --- |
| `scale` | Internal resolution, 1–12x (clamped to `maxImageDimension2D / 1280`). |
| `half_pixel` | Vertex half-pixel mode: `native`, `normal`, `off`. |
| `blend` | Blend accuracy: `basic`, `medium`, `high` (default), `full`. |
| `accurate_atest` | Exact alpha test at low blend levels. |
| `mipmap` | `off`, `basic`, `full`. |
| `filter` | Texture filtering: `ps2` (default), `nearest`, `forced`, `forced_no_sprite`. |
| `dither` | `native`, `fine`, `off`. |
| `sync_mode` | `cache` (resident targets, default) or `writeback` (reference path). |
| `readback` | `exact` (default), `full`, `none`. |
| `deinterlace` | `automatic`, `off`, `weave`, `bob`, `blend`, `adaptive` (+ `bottom_field_first`). |
| `antiblur` | GS anti-blur for interlaced content. |
| `postfx` | Bit set: shadeboost, FXAA, CAS, scanlines. |
| `present_filter` | `bilinear`, `nearest`, `sharp`. |
| `crop` | Native pixels cropped from left, top, right, bottom. |
| `textures_root` | Texture-replacement pack folder (empty: off). |
| `dump_textures`, `dump_format`, `dump_source` | Texture and frame dumps for debugging. |
| `gpu_timing` | GPU timestamps in the counters (adds a little GPU work). |

Invalid values are refused with `coregs::OptionError`; nothing silently changes meaning.

## 5. Threading rules

- **GS thread:** `gif_transfer`, `write_privileged`, `flush`, `read_transfer_fifo`, `scanout`,
  `reset_context`, `clear_vram`, `reset_gif_paths`, `set_display_field`, `set_age_targets`,
  `next_frame`, `end_frame`, `present`, `map_vram`.
- **Any thread:** `set_display_aspect`, `set_frames_left_out`, `stats`, `render_counters`,
  `options`, `device_report`, `has_window`.
- **Queue-owning thread:** `present_slot` (the GS thread with `present()`).
- **Not concurrent with the GS thread:** `set_profile`, `set_stream_event_handler`,
  `prepare_shaders`, `attach_window`, `detach_window`, `resize_window`, `wait_idle` (the last two
  may be called when the renderer is idle).

The renderer never starts the presentation thread for a host that uses `present()`; the internal
presenter is used when the host asks for the paced path, and it is joined by `wait_idle()` and
`detach_window()`.

## 6. The example host

`examples/host/main.cpp` is the smallest complete host. Read it as the reference:

1. It creates a `coregs::Renderer` and sets `Options`.
2. It creates a Win32 window and calls `attach_window()`.
3. It writes the display registers once (`PMODE`, `SMODE1`, `DISPFB1`, `DISPLAY1`).
4. Per frame it builds a synthetic GIF stream (A+D register writes: frame buffer, depth buffer,
   scissor, test, a full-screen sprite and a triangle), calls `gif_transfer()`, `flush()`,
   `next_frame()` and `present()`.
5. It calls `wait_idle()` and `detach_window()` on exit.

Run it with `--headless` to exercise the same path without a window, `--scale N` to render above 1x,
and `--profile gt4` to put the GT4 profile's rules on top. The packet builder in that file is also
the smallest documented example of the GS packet format CoreGS expects.

## 7. Common pitfalls

- **Nothing is drawn:** a GIF packet whose `NLOOP` does not match the number of data qwords is
  dropped by the front end. Each packed item is one 128-bit qword.
- **The picture is black:** check `SMODE1` and `DISPLAY1`/`DISPFB1`; a display register that
  describes no known video mode leaves the output black, and `Stats::black_presents` counts it.
- **A readback hangs:** a LOCAL→HOST read waits for the GPU work that produces its rectangle. A game
  that starts a read while the GPU is starved will stall; keep the frame's submissions flowing.
- **Tearing or skipped frames:** only `immediate` can tear, and it is never used unless it is asked for; the `[ironpresent]` log line names the mode in
  use. For a faithful 60 Hz picture use `fifo`, or call `present_slot()` from a faster host clock.
- **A game looks wrong but the picture is stable:** open `docs/FEATURES.md`, check the format or
  effect you are seeing, and report it with the game's name and a capture (see CONTRIBUTING.md).

## 8. Graphics API and card (IronCaps)

Three backends draw the same picture from the same front end: Vulkan (IronVKGS), Direct3D 12 (IronDX12GS) and Direct3D 11
(IronDX11GS). `COREGS_HW_API` chooses:

- unset or `auto`: the first that has a compatible card, in the order `vulkan`, `d3d12`, `d3d11`. Capabilities decide, never the
  card's maker. A card that draws with the CPU comes last. What was left behind, and why, is in the `[ironcaps]` log line.
- `vulkan`, `d3d12` or `d3d11`: that one, or `init()` fails with the reason. It is never replaced by another.

`DeviceReport::api` names the one in use. A launcher fills its menu with `coregs/caps.h`: `probe_all()` lists the cards of each
API and what they lack, `choose()` applies the rules above and gives the text to show the player. `irongs_caps` prints the same as
JSON. `COREGS_HW_ADAPTER=<part of a name>` prefers a card; when there is none with that name the fastest is used, and the `[ironcaps]` line of the log says so
on all three APIs (G7; before, only Vulkan did).

| | Vulkan | Direct3D 12 | Direct3D 11 |
| --- | --- | --- | --- |
| Needs | 1.3, and the features in `src/hw_vulkan_requirements.hpp` | feature level 12_0, shader model 6.0, enhanced barriers (`ID3D12Device10`, Windows 11) | feature level 11_0, shader model 5.0 |
| Order inside a pixel | interlock, or barriers between groups | ordered views, or barriers between groups | one draw per group; ordered views when there are |
| Run-time shader compiler | in the driver | `dxcompiler.dll` (`COREGS_HW_DXC`): the host ships it | `d3dcompiler_47.dll`, part of Windows |
| Systems | Windows; Linux without a window front end | Windows | Windows 10 and later |

## 9. Shader cache (IronShaderCache)

`COREGS_HW_SHADER_CACHE=<folder>` keeps compiled shaders between sessions; without it everything is compiled again each time. The
generic shader draws from the first picture, so nothing waits: specialised ones are compiled by other threads and used once ready,
and those of earlier sessions are prepared at the start. `Renderer::prepare_shaders()` compiles them all before the game, with
progress, for a host that prefers a loading screen.

- **What names an entry.** Direct3D: a hash of the shader's source and its constants, one file each, with a hash of its content.
  The files do not depend on the card. Vulkan: the driver's own pipeline cache, which carries the card and the driver, with the
  size and a hash beside it, and the list of states under a hash of the shader set.
- **What invalidates it.** Another shader, constant, card or driver: what does not match is not used, and is compiled again.
- **Damage.** A file cut short or changed is found by its hash and compiled again. Writes go to another name first, then replace.
- The folder may be deleted at any time, and shared by the three APIs.

## 10. Memory

Upload rings are shared by all the submissions in flight and sized from the heap they live in: 200 MiB at most, less on small
devices. The texture cache takes a quarter of the memory the system grants, between 128 MiB and 768 MiB (192 MiB where the CPU and
the GPU share it). `COREGS_CORE2_RINGS=<MiB>` plans the rings for another budget; `ring_waits` in the profile says whether they
were too small.

## 11. Presentation and the guest's clock

The game never waits for the display: a picture without room is dropped and counted, in `Stats` and in the log by cause. The
Direct3D presenter adds one picture of latency for a while when the GPU ends pictures so irregularly that they replace each other
(`COREGS_HW_PRESENT_CUSHION=0` turns that off). Since 0.1.0-rc.2 the cushion counts the pictures lost at the GS thread's door
too, so it gives up where it does not help, and while it is up one more picture may be on its way (`=g6` keeps the rc.1 rule,
for A/B). When the way to the display itself (copy and wait for room) is longer than a refresh, no queue rule can show more
pictures: the log line of the presenter then says so, with the arrivals within half a refresh, the waits for the display over a
refresh and the longest copy.

Variable refresh: the capability (`Adapter::tearing`) is reported. The presenter still shows pictures on the display's refresh in
the default mode. A window with variable refresh needs `immediate`, which may tear outside the range of the display, so a host must
offer it as such. It has not been checked on a real display with variable refresh.

## 12. Profile (IronProfile)

`COREGS_HW_PROFILE_FILE=<path>` writes one JSON line per 60 VBlanks with the same names on the three APIs: times of the GS thread
and the GPU, draws, dispatches, barriers, submissions, uploads that waited, shaders compiled, pictures shown and not shown, memory,
and the longest VBlank with a likely cause. What cannot be compared between APIs is in the header of `src/ironprofile.hpp`
(barriers and time per pass do not exist on Direct3D 11 and are `null`). Cost, measured on an RTX 4080 SUPER at free speed: off, nothing measurable; on, the same GPU time and up to 0.4 ms more per VBlank of the GS thread (its clocks and the GPU timestamps of each pass). Audio, clocks and power belong to the host.

## 13. Building

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
```

A host adds the repository with `add_subdirectory()` and links `coregs`. Useful options: `COREGS_BUILD_TESTS`,
`COREGS_BUILD_TOOLS`, `COREGS_BUILD_EXAMPLES` (`OFF` in a host), `COREGS_GLSLANG` and `COREGS_GLSLANG_PIN` (the shader compiler and
whether its exact version is required), `IRONGS_VULKAN_HEADERS_DIR`. The commit in `coregs::version()` is read when CMake configures.

Build-time tools, none of them shipped: glslangValidator and, for Direct3D, spirv-cross and dxc, all from the Vulkan SDK.
Linux x86-64 builds the Vulkan core, its tests and `irongs_caps`. There is no window front end there yet: `coregs::Renderer` is
Windows only, and a Linux host must present by itself.

## 14. Requirements and known limits

| | Least | Recommended |
| --- | --- | --- |
| System | Windows 10 (Direct3D 11) | Windows 11 64-bit |
| Card | feature level 11_0 | Vulkan 1.3 with fragment shader interlock |
| Scale | x1 | x1.25 to x1.5 on handhelds, x2 and more on desktop cards |

- Direct3D 11 does one draw per group of primitives that share no pixel, and its driver orders them: it costs more GPU time than
  the others in scenes with much overlap.
- Minimised or covered windows keep the game running; the pictures are counted as `hidden`.
- Vulkan on tiled GPUs (Android, ARM64) is neither tuned nor tested.
- IronScaler is an experiment, off by default, and no part of this version's interface.
