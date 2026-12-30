# IronDX11GS: the Direct3D 11 device

The third `GsDevice`, beside IronVKGS and IronDX12GS, and the one for hardware without Vulkan 1.3 or Direct3D 12: everything
above it (front end, batches, targets, palettes, read-backs, drawing rules) is shared. Its shaders are the same GLSL, translated
to shader model 5.0 when the library is built. It uses no translation layer and none of the code of other Direct3D 11 GS renderers.

| Switch | Meaning |
|---|---|
| `COREGS_HW_API=d3d11` | Use it. A device that cannot be created is an error, never another API in silence |
| `COREGS_HW_ADAPTER` | Part of the adapter's name |
| `COREGS_HW_INTERLOCK=0` | Do not use ordered views where the adapter has them |
| `COREGS_HW_D3D11_LEVEL=11_0` | Ask for a feature level 11_0 device only, without ordered views: what old hardware gets |
| `COREGS_HW_D3D11_DEBUG=1` | The debug layer ("Graphics Tools") |

Needs feature level 11_0, shader model 5.0 and Windows 10. Nothing is redistributed: the run-time compiler is the
`d3dcompiler_47.dll` of Windows. Without it the generic shaders draw everything.

## Where Direct3D 11 is not the others

- **Order inside a pixel.** The unordered writes of a draw call are finished before those of the next. A batch is split into
  groups of primitives that share no pixel, each its own draw: that alone gives the GS's order, so rasterizer ordered views are
  an option and not a requirement. Both ways give the same words.
- **No barriers.** The runtime and the driver find the dependencies. Draws are still held back, so that uploads and kernels they
  do not depend on go first and the graphics and compute bindings change places less often.
- **Textures.** One image cannot be in two unordered slots, nor read and written by one draw. Textures are read as
  `R8G8B8A8_UINT` shader resources (`hw_read_image.glsl`); a batch that samples its own target samples a copy of it.
- **Lines.** Direct3D 11 has no one pixel wide rectangular line: `core2_line_quad.hlsl` (a geometry shader) makes it.
- **Presentation.** IronPresent over DXGI is shared with IronDX12GS (`hw_dxgi_present.hpp`). An immediate context belongs to one
  thread, so the presentation thread has a device of its own and the pictures are shared between both with keyed mutexes.

## Checking it

`wb_hw_core2_dx11_equals_vulkan_*` (synthetic streams, pictures and GS memory word for word), and with `API=d11` or the `d11`
argument `bench/g4/certify.py`, `ways.py` (`level`: as old hardware) and `perf.py`.
