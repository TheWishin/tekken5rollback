# IronDX12GS: the Direct3D 12 device

IronDX12GS draws the same PlayStation 2 GS as IronVKGS. There is one implementation of the GS: the front end, the batches, the
targets, the palette and the read-backs are `core2_renderer.cpp`, and the rules that turn GS state into pixel state are
`core2_draw_rules.hpp`. Both devices implement `GsDevice` (`gs_device.hpp`) below them, and both build their shaders from the
same GLSL. Nothing is translated at run time: there is no Vulkan, WebGPU or D3D11On12 layer.

## Choosing it

| Switch | Meaning |
|---|---|
| `COREGS_HW_API` | `vulkan` (default) or `d3d12`. Anything else, or a device that cannot be created, is an error: never the other API in silence |
| `COREGS_HW_DXC` | Path of `dxcompiler.dll`. Without it, the one beside the program; without either, the generic shaders draw everything (right, but slower) and a message says so |
| `COREGS_HW_INTERLOCK=0` | Order the pixels without rasterizer ordered views |
| `COREGS_HW_ADAPTER` | Part of the adapter's name (`Microsoft Basic Render Driver` is WARP) |
| `COREGS_HW_D3D12_DEBUG` | `1`: the debug layer, an error if it is not installed. `gpu`: GPU-based validation too |
| `COREGS_HW_D3D12_SDK` | Folder with `D3D12Core.dll` and `d3d12SDKLayers.dll` of the Agility SDK 1.618, for validated runs where the debug layer of Windows is older than its Direct3D 12 core (the core then refuses it). "Graphics Tools" must be installed too |

Needs feature level 12_0 and enhanced barriers.

## Where Direct3D 12 is not Vulkan

- **Barriers.** Images live in `DIRECT_QUEUE_COMMON`, good for unordered access, reads and copies, so hardly any barrier names
  an image. Hazards are tracked by rectangle and GS page; a command waits only when it depends on one recorded since the last
  barrier. Between draws the barrier covers pixel shading only. Only output merger passes change the layout.
- **Descriptors.** One shader-visible heap; each image has one descriptor for its whole life. A batch writes none.
- **Order inside a pixel.** Rasterizer ordered views do what fragment shader interlock does in Vulkan. Without them a batch is
  split into groups that share no pixel, with a barrier between groups. Both give the same words.
  On NVIDIA an ordered view costs about twice the Vulkan interlock per pixel, so a batch over at least 10% of its target whose
  triangles share no pixel is drawn without them, between two barriers (40% on integrated GPUs).
- **Variants.** Vulkan specialises SPIR-V with constants. DXIL has none, so DXC compiles the HLSL of each state a game uses, on
  worker threads, and keeps it in `COREGS_HW_SHADER_CACHE/dx12`. The generic shader draws in the meantime, with the same result.
- **Submissions.** One fence with a rising value; a submission's number is its value. Staging, vertices, uniforms and read-backs
  are rings. The CPU waits only for a share of a ring that is still in use, or for a read-back the game needs now.
- **Memory.** Images are placed in 64 MiB heaps and recycled; the very large ones are committed on their own.

## IronPresent over DXGI

The rules are `ironpresent.hpp`'s, shared with Vulkan. The GS thread leaves the finished picture and goes on. One thread with its
own direct queue waits for DXGI's frame latency object and presents.

| Asked for | Flip-discard swapchain |
|---|---|
| `fifo` | Sync interval 1, 3 buffers, frame latency 2 |
| `mailbox` | Sync interval 0, no tearing flag: the newest whole picture at each refresh |
| `immediate` | Sync interval 0 with `ALLOW_TEARING`; where the system does not allow it, whole pictures and a message |

Tearing is therefore only ever what was asked for.

## Checking it

- `wb_hw_core2_dx12_equals_vulkan_*`: synthetic GS streams, every way of ordering, pictures and GS memory word for word.
- `bench/g4/certify.py`: Tekken 4 and Tekken 5 on both APIs; `bench/g4/ways.py`: without ordered views, output merger, x3, WARP
  and the negative controls; `bench/g4/perf.py`: cost, alternated.
