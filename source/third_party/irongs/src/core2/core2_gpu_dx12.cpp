// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 IronGS Core contributors
//
// IronDX12GS (G4). docs/IRONDX12GS.md says why it is built this way; in short, where Direct3D 12 differs from Vulkan:
//  - enhanced barriers: one global barrier orders everything, a narrower one orders pixel shading; images stay in one
//    layout (DIRECT_QUEUE_COMMON: unordered access, shader reads and copies) and leave it only for output merger passes;
//  - descriptors: one shader-visible heap, one descriptor per image for its whole life, so a batch writes no descriptors;
//  - root arguments live as long as the command list, not a render pass: compute work between batches disturbs nothing but
//    the pipeline;
//  - Rasterizer Ordered Views order the fragments of a pixel (fragment shader interlock in Vulkan); without them, batches
//    are split into groups that share no pixel, with a barrier between groups;
//  - one fence with a rising value; a submission's number is its value;
//  - DXIL has no specialization constants: variants are compiled from the HLSL with DXC and kept on disk.
// Changed on 2026-12-30 for Tekken 5 Rollback and Tekken Tag Rollback: internal resolutions of 0.5 and 0.75 for the 3D picture.
#include "core2_gpu_dx12.hpp"
#include "core2_draw_rules.hpp"
#include "core2_ring.hpp"
#include "core2_variants.hpp"

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d12.h>
#include <wrl/client.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <string_view>

#include "../config/irongs_config.hpp"

#pragma clang diagnostic ignored "-Wmissing-field-initializers"

using Microsoft::WRL::ComPtr;

namespace coregs::shaders::dx12 {
#define IRONGS_BLOB(name) extern const unsigned char name[]; extern const std::size_t name##_size;
IRONGS_BLOB(hw_vertex_core2_dxil)
IRONGS_BLOB(hw_vertex_point_quad_dxil)
IRONGS_BLOB(hw_pixel_uber_core2_hlsl)
IRONGS_BLOB(hw_pixel_uber_core2_interlock_hlsl)
IRONGS_BLOB(hw_pixel_uber_core2_rop_hlsl)
IRONGS_BLOB(hw_pixel_uber_core2_rop_blend_hlsl)
IRONGS_BLOB(hw_pixel_uber_core2_q0_dxil)
IRONGS_BLOB(hw_pixel_uber_core2_q2_dxil)
IRONGS_BLOB(hw_pixel_uber_core2_q3_dxil)
IRONGS_BLOB(hw_pixel_uber_core2_q5_dxil)
IRONGS_BLOB(hw_pixel_uber_core2_q6_dxil)
IRONGS_BLOB(hw_pixel_uber_core2_q7_dxil)
IRONGS_BLOB(hw_pixel_uber_core2_interlock_q0_dxil)
IRONGS_BLOB(hw_pixel_uber_core2_interlock_q2_dxil)
IRONGS_BLOB(hw_pixel_uber_core2_interlock_q3_dxil)
IRONGS_BLOB(hw_pixel_uber_core2_interlock_q5_dxil)
IRONGS_BLOB(hw_pixel_uber_core2_interlock_q6_dxil)
IRONGS_BLOB(hw_pixel_uber_core2_interlock_q7_dxil)
IRONGS_BLOB(hw_glm_decode_dxil)
IRONGS_BLOB(core2_patch_glm_dxil)
IRONGS_BLOB(core2_clut_target_dxil)
IRONGS_BLOB(core2_materialize_dxil)
IRONGS_BLOB(core2_patch_dxil)
IRONGS_BLOB(core2_reduce_dxil)
IRONGS_BLOB(core2_tone_dxil)
IRONGS_BLOB(core2_compose_dxil)
IRONGS_BLOB(core2_fill_dxil)
IRONGS_BLOB(core2_present_scale_dxil)
IRONGS_BLOB(hw_deinterlace_scaled_dxil)
IRONGS_BLOB(hw_postfx_fxaa_dxil)
#undef IRONGS_BLOB
}  // namespace coregs::shaders::dx12

namespace coregs::core2 {
namespace {

using ::irongs::config::Flag;
using ::irongs::config::Path;
using ::irongs::config::Raw;
using ::irongs::config::Switch;
namespace sh = coregs::shaders::dx12;

constexpr std::uint64_t kMiB = std::uint64_t{1} << 20;
constexpr std::uint32_t kPixelStateBytes = 256;
constexpr std::uint32_t kAtlasSide = 4096;
constexpr std::uint32_t kMaxSide = D3D12_REQ_TEXTURE2D_U_OR_V_DIMENSION;
constexpr std::uint64_t kGlmBytes = 4 * kMiB;
constexpr std::uint64_t kRecycledImageBytes = 128 * kMiB, kRecycledImageBytesIntegrated = 32 * kMiB;
constexpr std::uint32_t kImageDescriptors = 65536, kTransientPerSlot = 64, kMaxSlots = 24;
constexpr DXGI_FORMAT kImageFormat = DXGI_FORMAT_R8G8B8A8_TYPELESS;  // words as R32_UINT, bytes as UNORM targets and copies

bool check(HRESULT hr, const char *what, std::string &error) {
  if (SUCCEEDED(hr)) return true;
  error = std::string(what) + " failed (" + coregs::dx12::hresult_text(hr) + ")";
  return false;
}

struct Blob {
  const void *data = nullptr;
  std::size_t size = 0;
  D3D12_SHADER_BYTECODE Code() const { return {data, size}; }
};
#define IRONGS_DXIL(name) Blob{sh::name##_dxil, sh::name##_dxil_size}
#define IRONGS_HLSL(name) Blob{sh::name##_hlsl, sh::name##_hlsl_size}

struct Buffer {
  ID3D12Resource *buffer = nullptr;
  D3D12_GPU_VIRTUAL_ADDRESS address = 0;
  std::uint8_t *mapped = nullptr;
  std::uint64_t size = 0;
  RecordingRing ring;  // staging, vertices and uniforms
};

struct Image {
  ID3D12Resource *image = nullptr;
  std::uint32_t descriptor = 0;
  std::uint32_t nativeWidth = 0, nativeHeight = 0, width = 0, height = 0;
  RasterScale scale;
  std::uint64_t bytes = 0, offset = 0;
  std::int32_t block = -1;  // the heap it is placed in (-1: committed)
  bool alive = false;
  std::uint32_t serial = 0;
};

struct Scissor {  // the shape core2_draw_rules.hpp expects of a rectangle
  struct { std::int32_t x = 0, y = 0; } offset;
  struct { std::uint32_t width = 0, height = 0; } extent;
};

const D3D12_HEAP_PROPERTIES kDefaultHeap{D3D12_HEAP_TYPE_DEFAULT};

}  // namespace

struct GpuDx12::Impl {
  ID3D12Device10 *device = nullptr;
  ID3D12CommandQueue *queue = nullptr;
  coregs::dx12::Caps caps;
  coregs::DeviceProfile deviceProfile;
  RasterScale scale;
  float shift = 1.0f;
  bool ready = false, integrated = false;
  bool ordered = false;  // rasterizer ordered views in use
  Core2GpuStats stats;
  coregs::GameProfile profile;
  std::vector<std::uint32_t> knownVariants;

  // ---- Submissions ------------------------------------------------------------------------------------------------------
  struct Slot {
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList7> list;
    bool inFlight = false;
    std::uint64_t serial = 0;  // the fence value of the submission it carries
    std::uint32_t passTimestamps = 0, transient = 0;
    std::vector<Image> doomed;
    std::uint64_t endTick = 0, idleFromTick = 0;
    std::uint64_t ringMarks[3] = {};
  };
  Slot slots[kMaxSlots];
  std::uint32_t slotCount = 16, slot = 0, lastSubmitted = 0;
  ID3D12GraphicsCommandList7 *cmd = nullptr;
  ComPtr<ID3D12Fence> fence;
  HANDLE fenceEvent = nullptr;
  std::uint64_t submitCount = 0;
  bool recording = false;
  std::uint32_t submitEvery = 64, submitAfterWait = 0, batchesSinceSubmit = 0;
  bool afterWait = false, drainOpen = false;
  std::chrono::steady_clock::time_point drainEndCpu{};
  std::uint64_t drainEndTick = 0;

  static constexpr std::uint32_t kPassPairs = 64, kTimestampsPerSlot = 2 + 2 * kPassPairs;
  const bool passTimestampsOn = Raw(Switch::COREGS_CORE2_PASS_TIMESTAMPS)
                                    ? std::strcmp(Raw(Switch::COREGS_CORE2_PASS_TIMESTAMPS), "0") != 0
                                    : ::irongs::config::Reporting();
  ComPtr<ID3D12QueryHeap> timestamps;
  Buffer timestampResults;
  double timestampNs = 0;

  // ---- Memory -----------------------------------------------------------------------------------------------------------
  Buffer staging, vertices, uniforms, readback, later, storeLater, glm, glmTables, clut, inverseCt32;
  Buffer *const rings[3] = {&staging, &vertices, &uniforms};
  std::uint64_t readbackBytes = 64 * kMiB;
  static constexpr std::uint32_t kLaterSlots = 64, kLaterWords = 1024;
  struct LaterReduce { std::uint64_t serial = 0; std::uint32_t count = 0; } laterReduces[kLaterSlots];
  LaterReduce storeResult;  // T4 F3: StoreLater
  std::uint32_t laterNext = 0;

  ComPtr<ID3D12DescriptorHeap> viewHeap, viewHeapCpu, targetHeap;  // unordered access (GPU), the same (CPU), render targets
  std::uint32_t viewStep = 0, targetStep = 0;
  D3D12_CPU_DESCRIPTOR_HANDLE viewCpu{}, viewCpuOnly{}, targetCpu{};
  D3D12_GPU_DESCRIPTOR_HANDLE viewGpu{};
  std::vector<std::uint32_t> freeDescriptors;
  std::uint32_t nextDescriptor = 0;

  std::vector<Image> images, recycled, doomed;
  std::vector<ImageId> freeIds;
  std::uint64_t recycledBytes = 0;
  std::uint32_t nextSerial = 1;
  const bool recycleImages = Flag(Switch::COREGS_CORE2_IMAGE_POOL);
  bool imageBlocksOn = true;
  static constexpr std::uint64_t kBlockBytes = 64 * kMiB, kOwnBytes = 16 * kMiB;
  struct MemoryBlock { ComPtr<ID3D12Heap> heap; std::map<std::uint64_t, std::uint64_t> free; };
  std::vector<MemoryBlock> blocks;

  Image atlas, display, fxaa, deinterlaceHistory[gpu::kGpuDeinterlaceHistory], deinterlaceWoven, deinterlaceOutput, presentA, presentB, presentOut;
  std::uint32_t atlasShelfX = 0, atlasShelfY = 0, atlasShelfHeight = 0;
  struct SelfCopy { Image image; std::uint64_t lastUse = 0; };
  std::vector<SelfCopy> selfCopies;
  std::uint64_t selfCopyUses = 0;

  const std::uint8_t *windowMemory = nullptr;
  std::uint32_t windowFirstPage = 0, windowPages = 0;

  // ---- Pipelines --------------------------------------------------------------------------------------------------------
  ComPtr<ID3D12RootSignature> drawRoot, kernelRoot, decodeRoot, deinterlaceRoot, postRoot;
  // Root parameters.
  enum : UINT { kDrawPush = 0, kDrawState = 1, kDrawImages = 2 };  // five tables: u1 frame, u2 depth, u3 texels, u4 texture, u5 depth
  enum : UINT { kKernelPush = 0, kKernelRead = 1, kKernelWrite = 2, kKernelImages = 3 };  // t0, u0, three tables u1..u3
  enum : UINT { kDecodePush = 0, kDecodeGlm = 1, kDecodeTables = 2, kDecodePalette = 3, kDecodeClut = 4, kDecodeGlmWrite = 5, kDecodeClutWrite = 6, kDecodeImage = 7 };
  using Pipeline = ID3D12PipelineState *;
  ComPtr<ID3D12PipelineState> points, lines, triangles, orderedPoints, orderedLines, orderedTriangles;
  ComPtr<ID3D12PipelineState> patchKernel, reduceKernel, toneKernel, composeKernel, fillKernel, decodeKernel, patchGlmKernel,
      clutTargetKernel, materializeKernel, deinterlaceKernel, fxaaKernel, presentKernel;
  bool ropOn = false;
  const bool ropFills = Flag(Switch::COREGS_CORE2_ROP_FILLS), ropBlend = Flag(Switch::COREGS_CORE2_ROP_BLEND);
  const bool computeFills = Flag(Switch::COREGS_CORE2_COMPUTE_FILLS);
  const char *clearWholeText = Raw(Switch::COREGS_CORE2_CLEAR_WHOLE);
  const int clearWholeSetting = clearWholeText ? std::atoi(clearWholeText) : -1;
  const bool clearWhole = clearWholeSetting != 0;
  bool clearTopZero = clearWholeSetting == 2;
  bool plainDisjoint = false;
  // The share of the target from which such a batch leaves the ordered views. IronVKGS leaves this off on discrete GPUs, where
  // interlock costs little; NVIDIA's ordered views cost twice the interlock per pixel (G4: 10% saves 12-14% of the GPU time at x2,
  // 2% no more). Integrated GPUs keep the 40% measured there.
  std::uint32_t plainPercent = 10;
  const bool earlyZ = Flag(Switch::COREGS_CORE2_EARLY_Z);
  const bool earlyOut = earlyZ && Flag(Switch::COREGS_CORE2_EARLY_OUT);
  const bool groupDisjoint = Flag(Switch::COREGS_CORE2_GROUP_DISJOINT);
  const bool sampledWar = Flag(Switch::COREGS_CORE2_SAMPLED_WAR);
  const bool glmPages = Flag(Switch::COREGS_CORE2_GLM_PAGES);

  // ---- Recording state --------------------------------------------------------------------------------------------------
  // What is already set in this command list. Graphics and compute root arguments are separate and outlive each other's work.
  struct Bound {
    Pipeline pipeline = nullptr;
    bool drawRoot = false, stateSet = false, pushSet = false, sizeSet = false, scissorSet = false, targetsSet = false, rop = false;
    ID3D12RootSignature *computeRoot = nullptr;
    std::uint32_t images[5] = {UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX};
    std::uint64_t state = 0;
    std::uint32_t push[8] = {}, width = 0, height = 0;
    Scissor scissor;
    D3D12_PRIMITIVE_TOPOLOGY topology = D3D_PRIMITIVE_TOPOLOGY_UNDEFINED;
  } bound;

  struct DeferredCommand {
    Scissor scissor;
    Pipeline pipeline = nullptr;
    std::uint32_t first = 0, count = 0;
    bool barrierFirst = false;
    gpu::GpuTopology topology = gpu::GpuTopology::Triangles;
  };
  struct DeferredDraw {
    std::uint32_t images[5] = {};
    std::uint64_t state = 0;
    std::uint32_t baseVertex = 0, width = 0, height = 0;
    std::uint32_t push[8] = {};
    bool textureFromTarget = false, plain = false, rop = false;
    std::uint64_t peeksDepth = 0, lowersDepth = 0, frameSerial = 0, sampledSerial = 0, depthWriteSerial = 0;
    ID3D12Resource *ropFrame = nullptr, *ropDepth = nullptr;  // null: no lane written
    std::uint32_t ropFrameView = 0, ropDepthView = 0;
    std::uint32_t firstCommand = 0, commandCount = 0;
    std::string profileLabel;
  };
  std::vector<DeferredDraw> deferred;
  std::vector<DeferredCommand> deferredCommands;
  std::vector<PrimitiveShape> disjointGroup;
  std::uint32_t disjointFrame = 0, disjointDepth = 0;
  std::vector<FillRect> fillRects;
  AccessSet drawReads, drawWrites, pendingReads, pendingWrites;
  GlmPages pendingGlmReads, pendingGlmWrites;
  enum : unsigned { kGlmBuffer = 1u, kClutBuffer = 2u };
  unsigned pendingBufferReads = 0, pendingBufferWrites = 0;
  bool drewSinceBarrier = false;
  std::vector<std::uint64_t> mayLowerDepth, sampledSinceBarrier;
  const char *barrierLabel = "other", *barrierKind = "";
  struct BarrierReason { const char *label, *kind; std::uint64_t count; };
  std::vector<BarrierReason> barrierReasons;

  static constexpr std::uint32_t kProfileQueries = 16384;
  ComPtr<ID3D12QueryHeap> profileHeap;
  Buffer profileResults;
  bool profiling = false, profileOpen = false;
  std::uint32_t profileNext = 0;
  std::vector<std::string> profileLabels;

  // ---- Variants ---------------------------------------------------------------------------------------------------------
  using Variants = VariantStore<Pipeline>;
  Variants variants{{"dx12", "dx12", "dxil", "IGDXIL01", "IG12VAR1"}};

  // ---- Objects ----------------------------------------------------------------------------------------------------------
  bool make_buffer(Buffer &out, std::uint64_t size, const D3D12_HEAP_PROPERTIES &heap, bool writable, bool map, std::string &error) {
    D3D12_RESOURCE_DESC1 desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width = size;
    desc.Height = desc.DepthOrArraySize = desc.MipLevels = 1;
    desc.SampleDesc.Count = 1;
    desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if (writable) desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    if (!check(device->CreateCommittedResource3(&heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_BARRIER_LAYOUT_UNDEFINED, nullptr, nullptr, 0,
                                                nullptr, IID_PPV_ARGS(&out.buffer)), "CreateCommittedResource3 (buffer)", error)) return false;
    out.address = out.buffer->GetGPUVirtualAddress();
    out.size = size;
    if (!map) return true;
    const D3D12_RANGE none{0, 0};
    void *mapped = nullptr;
    if (!check(out.buffer->Map(0, heap.Type == D3D12_HEAP_TYPE_UPLOAD ? &none : nullptr, &mapped), "Map", error)) return false;
    out.mapped = static_cast<std::uint8_t *>(mapped);
    return true;
  }

  // Reserves `bytes` of a ring for this recording, aligned. A recording that has written its share is submitted; when the
  // submissions in flight hold the rest, the oldest is waited for (core2_ring.hpp).
  std::uint64_t ring_share(const Buffer &buffer) const { return buffer.ring.share(); }

  bool ring(Buffer &buffer, std::uint64_t bytes, std::uint64_t alignment, std::uint64_t &offset, std::string &error) {
    for (;;) {
      if (!begin_recording(error)) return false;
      std::uint64_t at = 0;
      switch (buffer.ring.place(bytes, alignment, at)) {
      case RecordingRing::Verdict::placed: offset = at; return true;
      case RecordingRing::Verdict::too_large:
        error = "CORE2 ring request larger than a recording's share of the ring";
        return false;
      case RecordingRing::Verdict::share_used:
        if (!submit(false, error)) return false;
        break;
      case RecordingRing::Verdict::full: {
        std::uint32_t oldest = slotCount;
        for (std::uint32_t i = 1; i <= slotCount && oldest == slotCount; ++i) {
          const std::uint32_t at_slot = (lastSubmitted + i) % slotCount;
          if (slots[at_slot].inFlight) oldest = at_slot;
        }
        if (oldest == slotCount) {
          error = "CORE2 ring full with nothing in flight";
          return false;
        }
        stats.ringWaits++;
        if (!wait_slot(oldest, error)) return false;
        break;
      }
      }
    }
  }

  D3D12_CPU_DESCRIPTOR_HANDLE view_cpu(std::uint32_t index) const { return {viewCpu.ptr + std::size_t{index} * viewStep}; }
  D3D12_CPU_DESCRIPTOR_HANDLE view_cpu_only(std::uint32_t index) const { return {viewCpuOnly.ptr + std::size_t{index} * viewStep}; }
  D3D12_GPU_DESCRIPTOR_HANDLE view_gpu(std::uint32_t index) const { return {viewGpu.ptr + std::uint64_t{index} * viewStep}; }
  D3D12_CPU_DESCRIPTOR_HANDLE target_cpu(std::uint32_t index) const { return {targetCpu.ptr + std::size_t{index} * targetStep}; }

  void write_view(ID3D12Resource *resource, D3D12_CPU_DESCRIPTOR_HANDLE at) const {
    D3D12_UNORDERED_ACCESS_VIEW_DESC view{};
    view.Format = DXGI_FORMAT_R32_UINT;
    view.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D;
    device->CreateUnorderedAccessView(resource, nullptr, &view, at);
  }

  // First fit in the 64 MiB heaps; a new one when none has room (as IronVKGS's blocks).
  bool take_block(std::uint64_t size, std::uint64_t alignment, std::int32_t &block, std::uint64_t &offset, std::string &error) {
    for (int attempt = 0; attempt < 2; ++attempt) {
      for (std::size_t b = 0; b < blocks.size(); ++b) {
        auto &free = blocks[b].free;
        for (auto range = free.begin(); range != free.end(); ++range) {
          const std::uint64_t start = range->first, end = start + range->second, at = (start + alignment - 1) / alignment * alignment;
          if (at + size > end) continue;
          free.erase(range);
          if (at > start) free[start] = at - start;
          if (at + size < end) free[at + size] = end - (at + size);
          block = static_cast<std::int32_t>(b);
          offset = at;
          return true;
        }
      }
      D3D12_HEAP_DESC desc{};
      desc.SizeInBytes = kBlockBytes;
      desc.Properties = kDefaultHeap;
      desc.Flags = D3D12_HEAP_FLAG_CREATE_NOT_ZEROED |
                   (caps.mixedHeaps ? D3D12_HEAP_FLAG_ALLOW_ALL_BUFFERS_AND_TEXTURES
                    : ropOn         ? D3D12_HEAP_FLAG_ALLOW_ONLY_RT_DS_TEXTURES
                                    : D3D12_HEAP_FLAG_ALLOW_ONLY_NON_RT_DS_TEXTURES);
      MemoryBlock fresh;
      if (!check(device->CreateHeap(&desc, IID_PPV_ARGS(&fresh.heap)), "CreateHeap", error)) return false;
      fresh.free[0] = kBlockBytes;
      blocks.push_back(std::move(fresh));
      stats.imageBlocks++;
    }
    error = "CORE2 image does not fit an image memory block";
    return false;
  }
  void give_block(std::int32_t index, std::uint64_t offset, std::uint64_t size) {
    auto &free = blocks[static_cast<std::size_t>(index)].free;
    auto next = free.lower_bound(offset);
    if (next != free.end() && offset + size == next->first) {
      size += next->second;
      next = free.erase(next);
    }
    if (next != free.begin()) {
      auto previous = std::prev(next);
      if (previous->first + previous->second == offset) {
        previous->second += size;
        return;
      }
    }
    free[offset] = size;
  }

  bool make_image(Image &out, std::uint32_t nativeWidth, std::uint32_t nativeHeight, RasterScale imageScale, std::string &error) {
    out = Image{};
    out.nativeWidth = std::max(nativeWidth, 1u);
    out.nativeHeight = std::max(nativeHeight, 1u);
    out.scale = imageScale;
    out.width = imageScale.Size(out.nativeWidth);
    out.height = imageScale.Size(out.nativeHeight);
    if (out.width > kMaxSide || out.height > kMaxSide) {
      error = "CORE2 image larger than the device limit";
      return false;
    }
    out.serial = nextSerial++;
    for (std::size_t i = recycled.size(); i-- > 0;) {
      if (recycled[i].width != out.width || recycled[i].height != out.height) continue;
      out.image = recycled[i].image;
      out.descriptor = recycled[i].descriptor;
      out.bytes = recycled[i].bytes;
      out.block = recycled[i].block;
      out.offset = recycled[i].offset;
      out.alive = true;
      recycledBytes -= recycled[i].bytes;
      recycled.erase(recycled.begin() + static_cast<std::ptrdiff_t>(i));
      stats.recycledImages++;
      return clear_new_image(out, error);
    }
    D3D12_RESOURCE_DESC1 desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width = out.width;
    desc.Height = out.height;
    desc.DepthOrArraySize = desc.MipLevels = 1;
    desc.Format = kImageFormat;
    desc.SampleDesc.Count = 1;
    desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    if (ropOn) desc.Flags |= D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    D3D12_RESOURCE_ALLOCATION_INFO1 info1{};
    const D3D12_RESOURCE_ALLOCATION_INFO info = device->GetResourceAllocationInfo2(0, 1, &desc, &info1);
    if (info.SizeInBytes == UINT64_MAX) {
      error = "GetResourceAllocationInfo2 refused a CORE2 image";
      return false;
    }
    if (freeDescriptors.empty() && nextDescriptor >= kImageDescriptors) {
      error = "CORE2 has more images than descriptors";
      return false;
    }
    if (imageBlocksOn && info.SizeInBytes <= kOwnBytes) {
      if (!take_block(info.SizeInBytes, info.Alignment, out.block, out.offset, error)) return false;
      if (!check(device->CreatePlacedResource2(blocks[static_cast<std::size_t>(out.block)].heap.Get(), out.offset, &desc,
                                               D3D12_BARRIER_LAYOUT_UNDEFINED, nullptr, 0, nullptr, IID_PPV_ARGS(&out.image)),
                 "CreatePlacedResource2", error)) {
        give_block(out.block, out.offset, info.SizeInBytes);
        return false;
      }
    } else if (!check(device->CreateCommittedResource3(&kDefaultHeap, D3D12_HEAP_FLAG_CREATE_NOT_ZEROED, &desc, D3D12_BARRIER_LAYOUT_UNDEFINED,
                                                       nullptr, nullptr, 0, nullptr, IID_PPV_ARGS(&out.image)),
                      "CreateCommittedResource3 (image)", error)) {
      return false;
    }
    out.bytes = info.SizeInBytes;
    if (!freeDescriptors.empty()) {
      out.descriptor = freeDescriptors.back();
      freeDescriptors.pop_back();
    } else {
      out.descriptor = nextDescriptor++;
    }
    write_view(out.image, view_cpu(out.descriptor));
    write_view(out.image, view_cpu_only(out.descriptor));
    if (ropOn) {
      D3D12_RENDER_TARGET_VIEW_DESC view{};
      view.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
      view.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
      device->CreateRenderTargetView(out.image, &view, target_cpu(out.descriptor));
    }
    out.alive = true;
    stats.imageBytes += out.bytes;
    stats.imagesCreated++;
    return clear_new_image(out, error);
  }

  void clear_words(const Image &image, std::uint32_t word) {
    const UINT values[4] = {word, 0, 0, 0};
    cmd->ClearUnorderedAccessViewUint(view_gpu(image.descriptor), view_cpu_only(image.descriptor), image.image, values, 0, nullptr);
  }

  // The old content (of a recycled image, or of earlier users of the memory) is discarded, then the image is zero.
  bool clear_new_image(Image &out, std::string &error) {
    if (!begin_recording(error)) return false;
    D3D12_TEXTURE_BARRIER barrier{};
    // Everything before: a placed image may share its memory with one the commands above still use in this recording's past.
    barrier.SyncBefore = D3D12_BARRIER_SYNC_NONE;
    barrier.SyncAfter = D3D12_BARRIER_SYNC_CLEAR_UNORDERED_ACCESS_VIEW;
    barrier.AccessBefore = D3D12_BARRIER_ACCESS_NO_ACCESS;
    barrier.AccessAfter = D3D12_BARRIER_ACCESS_UNORDERED_ACCESS;
    barrier.LayoutBefore = D3D12_BARRIER_LAYOUT_UNDEFINED;
    barrier.LayoutAfter = D3D12_BARRIER_LAYOUT_DIRECT_QUEUE_COMMON;
    barrier.pResource = out.image;
    barrier.Flags = D3D12_TEXTURE_BARRIER_FLAG_DISCARD;
    texture_barriers(&barrier, 1);
    clear_words(out, 0);
    full_barrier();
    return true;
  }

  // Only images whose last submission has finished come here (wait_slot), so their memory is free at once.
  void retire(Image &image) {
    if (!image.alive) return;
    if (!recycleImages) {
      release(image);
      return;
    }
    recycled.push_back(image);
    recycledBytes += image.bytes;
    image = Image{};
    while (recycledBytes > (integrated ? kRecycledImageBytesIntegrated : kRecycledImageBytes) && !recycled.empty()) {
      recycledBytes -= recycled.front().bytes;
      release(recycled.front());
      recycled.erase(recycled.begin());
    }
  }
  void release(Image &image) {
    if (!image.alive) return;
    image.image->Release();
    if (image.block >= 0) give_block(image.block, image.offset, image.bytes);
    freeDescriptors.push_back(image.descriptor);
    stats.imageBytes -= std::min(stats.imageBytes, image.bytes);
    image = Image{};
  }
  void doom(Image &image) {
    if (!image.alive) return;
    doomed.push_back(image);
    image = Image{};
  }
  bool post_image(Image &image, std::uint32_t width, std::uint32_t height, std::string &error) {
    if (image.alive && image.width == width && image.height == height) return true;
    doom(image);
    return make_image(image, width, height, RasterScale(), error);
  }
  Image *self_copy_image(const Image &like, std::string &error) {  // spec 8.8, as IronVKGS
    for (SelfCopy &copy : selfCopies) {
      if (copy.image.width == like.width && copy.image.height == like.height) {
        copy.lastUse = ++selfCopyUses;
        return &copy.image;
      }
    }
    if (selfCopies.size() >= 4) {
      auto oldest = std::min_element(selfCopies.begin(), selfCopies.end(), [](const SelfCopy &a, const SelfCopy &b) { return a.lastUse < b.lastUse; });
      doom(oldest->image);
      selfCopies.erase(oldest);
    }
    SelfCopy copy;
    if (!make_image(copy.image, like.nativeWidth, like.nativeHeight, like.scale, error)) return nullptr;
    copy.lastUse = ++selfCopyUses;
    selfCopies.push_back(copy);
    return &selfCopies.back().image;
  }
  const Image *image_of(ImageId id) const {
    if (id < 0 || static_cast<std::size_t>(id) >= images.size() || !images[static_cast<std::size_t>(id)].alive) return nullptr;
    return &images[static_cast<std::size_t>(id)];
  }

  // ---- Barriers ---------------------------------------------------------------------------------------------------------
  void global_barrier(D3D12_BARRIER_SYNC before, D3D12_BARRIER_SYNC after, D3D12_BARRIER_ACCESS accessBefore, D3D12_BARRIER_ACCESS accessAfter) {
    const D3D12_GLOBAL_BARRIER barrier{before, after, accessBefore, accessAfter};
    D3D12_BARRIER_GROUP group{};
    group.Type = D3D12_BARRIER_TYPE_GLOBAL;
    group.NumBarriers = 1;
    group.pGlobalBarriers = &barrier;
    cmd->Barrier(1, &group);
  }
  void texture_barriers(const D3D12_TEXTURE_BARRIER *barriers, UINT32 count) {
    D3D12_BARRIER_GROUP group{};
    group.Type = D3D12_BARRIER_TYPE_TEXTURE;
    group.NumBarriers = count;
    group.pTextureBarriers = barriers;
    cmd->Barrier(1, &group);
  }

  void full_barrier() {
    global_barrier(D3D12_BARRIER_SYNC_ALL, D3D12_BARRIER_SYNC_ALL, D3D12_BARRIER_ACCESS_COMMON, D3D12_BARRIER_ACCESS_COMMON);
    stats.fullBarriers++;
    bool counted = false;
    for (BarrierReason &reason : barrierReasons) {
      if (reason.label == barrierLabel && reason.kind == barrierKind) {
        ++reason.count;
        counted = true;
        break;
      }
    }
    if (!counted) barrierReasons.push_back({barrierLabel, barrierKind, 1});
    forget_draw_hazards();
    pendingBufferReads = pendingBufferWrites = 0;
    pendingGlmReads.clear();
    pendingGlmWrites.clear();
    pendingReads.clear();
    pendingWrites.clear();
  }
  void forget_draw_hazards() {
    drewSinceBarrier = false;
    mayLowerDepth.clear();
    sampledSinceBarrier.clear();
  }
  // Later fragments see the stores of earlier ones.
  void fragment_barrier() {
    global_barrier(D3D12_BARRIER_SYNC_PIXEL_SHADING, D3D12_BARRIER_SYNC_PIXEL_SHADING, D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
                   D3D12_BARRIER_ACCESS_UNORDERED_ACCESS);
    stats.fragmentBarriers++;
    forget_draw_hazards();
  }

  // Lazy barriers, as IronVKGS (IN-419, IN-464): a command waits only when it depends on one recorded since the last barrier.
  void order(std::initializer_list<Use> reads, std::initializer_list<Use> writes, unsigned bufferReads, unsigned bufferWrites,
             const GlmPages &glmReads = GlmPages{}, const GlmPages &glmWrites = GlmPages{}) {
    const bool clutHazard = ((bufferReads | bufferWrites) & pendingBufferWrites) != 0 || (bufferWrites & pendingBufferReads) != 0;
    const bool glmRaw = glmReads.meets(pendingGlmWrites) || glmWrites.meets(pendingGlmWrites);
    const bool glmWar = glmWrites.meets(pendingGlmReads);
    bool hazard = clutHazard || glmRaw || glmWar;
    for (const Use &use : reads) hazard = hazard || pendingWrites.conflicts(use.serial, use.region);
    for (const Use &use : writes) hazard = hazard || pendingWrites.conflicts(use.serial, use.region) || pendingReads.conflicts(use.serial, use.region);
    if (hazard || pendingReads.size() + pendingWrites.size() > 512) {
      barrierKind = clutHazard ? "clut buffer" : glmRaw ? "glm pages" : glmWar ? "glm pages war" : hazard ? "image" : "overflow";
      full_barrier();
      barrierKind = "";
    } else {
      stats.barriersSkipped++;
    }
    pendingBufferReads |= bufferReads;
    pendingBufferWrites |= bufferWrites;
    pendingGlmReads.merge(glmReads);
    pendingGlmWrites.merge(glmWrites);
    for (const Use &use : reads) pendingReads.add(use.serial, use.region);
    for (const Use &use : writes) pendingWrites.add(use.serial, use.region);
  }
  void touch(const char *label, std::initializer_list<Use> reads, std::initializer_list<Use> writes, unsigned bufferReads = 0,
             unsigned bufferWrites = 0, const GlmPages *glmReads = nullptr, const GlmPages *glmWrites = nullptr) {
    if (!deferred.empty()) {
      bool dependsOnDraws = false;
      for (const Use &use : reads) dependsOnDraws = dependsOnDraws || drawWrites.conflicts(use.serial, use.region);
      for (const Use &use : writes) {
        dependsOnDraws = dependsOnDraws || drawWrites.conflicts(use.serial, use.region) || drawReads.conflicts(use.serial, use.region);
      }
      if (dependsOnDraws) flush_draws();
    }
    const GlmPages glmRead = (bufferReads & kGlmBuffer) == 0 ? GlmPages{} : glmReads ? *glmReads : GlmPages::all();
    const GlmPages glmWrite = (bufferWrites & kGlmBuffer) == 0 ? GlmPages{} : glmWrites ? *glmWrites : GlmPages::all();
    barrierLabel = label;
    order(reads, writes, bufferReads & ~kGlmBuffer, bufferWrites & ~kGlmBuffer, glmRead, glmWrite);
    barrierLabel = "other";
    prof_begin(label);
  }
  // A host read or a rare pass: everything before it first.
  void drain_for(const char *label) {
    flush_draws();
    barrierLabel = label;
    full_barrier();
    barrierLabel = "other";
  }

  void prof_begin(std::string_view label) {
    if (!profiling || profileOpen || profileNext + 2u > kProfileQueries) return;
    full_barrier();
    cmd->EndQuery(profileHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, profileNext);
    profileLabels.emplace_back(label);
    profileOpen = true;
  }
  void prof_end() {
    if (!profileOpen) return;
    full_barrier();
    cmd->EndQuery(profileHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, profileNext + 1u);
    profileNext += 2u;
    profileOpen = false;
  }

  // ---- Draws ------------------------------------------------------------------------------------------------------------
  void set_pipeline(Pipeline pipeline) {
    if (bound.pipeline == pipeline) return;
    cmd->SetPipelineState(pipeline);
    bound.pipeline = pipeline;
  }
  void set_targets(const DeferredDraw *rop) {
    if (!rop) {
      if (bound.targetsSet && !bound.rop) return;
      cmd->OMSetRenderTargets(0, nullptr, FALSE, nullptr);
    } else {
      const bool withDepth = rop->ropDepth != nullptr;
      const D3D12_CPU_DESCRIPTOR_HANDLE views[2] = {target_cpu(rop->ropFrame ? rop->ropFrameView : kImageDescriptors),
                                                    target_cpu(withDepth ? rop->ropDepthView : kImageDescriptors)};
      cmd->OMSetRenderTargets(withDepth ? 2 : 1, views, FALSE, nullptr);
    }
    bound.targetsSet = true;
    bound.rop = rop != nullptr;
  }
  // The render target layout of an output merger pass, in and out. It also orders the pass against the fragments around it.
  void rop_transition(const DeferredDraw &draw, bool in) {
    D3D12_TEXTURE_BARRIER barriers[2]{};
    UINT32 count = 0;
    for (ID3D12Resource *resource : {draw.ropFrame, draw.ropDepth}) {
      if (!resource) continue;
      D3D12_TEXTURE_BARRIER &b = barriers[count++];
      b.pResource = resource;
      b.SyncBefore = in ? D3D12_BARRIER_SYNC_PIXEL_SHADING : D3D12_BARRIER_SYNC_RENDER_TARGET;
      b.SyncAfter = in ? D3D12_BARRIER_SYNC_RENDER_TARGET : D3D12_BARRIER_SYNC_ALL;
      b.AccessBefore = in ? D3D12_BARRIER_ACCESS_UNORDERED_ACCESS : D3D12_BARRIER_ACCESS_RENDER_TARGET;
      b.AccessAfter = in ? D3D12_BARRIER_ACCESS_RENDER_TARGET : D3D12_BARRIER_ACCESS_COMMON;
      b.LayoutBefore = in ? D3D12_BARRIER_LAYOUT_DIRECT_QUEUE_COMMON : D3D12_BARRIER_LAYOUT_RENDER_TARGET;
      b.LayoutAfter = in ? D3D12_BARRIER_LAYOUT_RENDER_TARGET : D3D12_BARRIER_LAYOUT_DIRECT_QUEUE_COMMON;
    }
    if (count != 0) texture_barriers(barriers, count);
  }
  bool writes_sampled(const DeferredDraw &draw) const {  // IN-541
    if (!sampledWar || sampledSinceBarrier.empty()) return false;
    auto sampled = [&](std::uint64_t serial) {
      return serial != 0 && std::find(sampledSinceBarrier.begin(), sampledSinceBarrier.end(), serial) != sampledSinceBarrier.end();
    };
    return sampled(draw.frameSerial) || sampled(draw.depthWriteSerial);
  }
  static void add_once(std::vector<std::uint64_t> &list, std::uint64_t serial) {
    if (serial != 0 && std::find(list.begin(), list.end(), serial) == list.end()) list.push_back(serial);
  }

  void record_draw(const DeferredDraw &draw, bool first) {
    prof_begin(draw.profileLabel);
    if (first) sampledSinceBarrier.clear();
    if (!draw.rop && !first && drewSinceBarrier && writes_sampled(draw)) {
      fragment_barrier();
      stats.sampledWarBarriers++;
    }
    if (draw.plain && drewSinceBarrier) fragment_barrier();  // IN-496
    if (earlyOut) {                                          // IN-492
      if (draw.peeksDepth != 0 && !draw.rop &&
          std::find(mayLowerDepth.begin(), mayLowerDepth.end(), draw.peeksDepth) != mayLowerDepth.end()) {
        fragment_barrier();
      }
      add_once(mayLowerDepth, draw.frameSerial);
      add_once(mayLowerDepth, draw.lowersDepth);
    }
    if (!draw.rop && !first && drewSinceBarrier && ((!ordered && !groupDisjoint) || draw.textureFromTarget)) fragment_barrier();

    if (!bound.drawRoot) {
      cmd->SetGraphicsRootSignature(drawRoot.Get());
      const D3D12_VERTEX_BUFFER_VIEW view{vertices.address, static_cast<UINT>(vertices.size), sizeof(gpu::GpuVertex)};
      cmd->IASetVertexBuffers(0, 1, &view);
      bound.drawRoot = true;
    }
    for (UINT i = 0; i < 5; ++i) {
      if (bound.images[i] == draw.images[i]) continue;
      cmd->SetGraphicsRootDescriptorTable(kDrawImages + i, view_gpu(draw.images[i]));
      bound.images[i] = draw.images[i];
    }
    if (!bound.stateSet || bound.state != draw.state) {
      cmd->SetGraphicsRootConstantBufferView(kDrawState, uniforms.address + draw.state);
      bound.state = draw.state;
      bound.stateSet = true;
    }
    if (!bound.sizeSet || bound.width != draw.width || bound.height != draw.height) {
      const D3D12_VIEWPORT viewport{0.0f, 0.0f, static_cast<float>(draw.width), static_cast<float>(draw.height), 0.0f, 1.0f};
      cmd->RSSetViewports(1, &viewport);
      bound.width = draw.width;
      bound.height = draw.height;
      bound.sizeSet = true;
    }
    if (!bound.pushSet || std::memcmp(bound.push, draw.push, sizeof draw.push) != 0) {
      cmd->SetGraphicsRoot32BitConstants(kDrawPush, 8, draw.push, 0);
      std::memcpy(bound.push, draw.push, sizeof draw.push);
      bound.pushSet = true;
    }
    for (std::uint32_t i = 0; i < draw.commandCount; ++i) {
      const DeferredCommand &command = deferredCommands[draw.firstCommand + i];
      if (!draw.rop && command.barrierFirst && drewSinceBarrier) fragment_barrier();
      if (!bound.scissorSet || std::memcmp(&command.scissor, &bound.scissor, sizeof command.scissor) != 0) {
        const Scissor &s = command.scissor;
        const D3D12_RECT rect{s.offset.x, s.offset.y, s.offset.x + static_cast<LONG>(s.extent.width), s.offset.y + static_cast<LONG>(s.extent.height)};
        cmd->RSSetScissorRects(1, &rect);
        bound.scissor = command.scissor;
        bound.scissorSet = true;
      }
      const D3D12_PRIMITIVE_TOPOLOGY topology =
          command.topology == gpu::GpuTopology::Lines ? D3D_PRIMITIVE_TOPOLOGY_LINELIST : D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
      if (bound.topology != topology) {
        cmd->IASetPrimitiveTopology(topology);
        bound.topology = topology;
      }
      set_pipeline(command.pipeline);
      if (command.topology == gpu::GpuTopology::Points) {  // two triangles each: the record is read per instance
        cmd->DrawInstanced(6, command.count, 0, draw.baseVertex + command.first);
      } else {
        cmd->DrawInstanced(command.count, 1, draw.baseVertex + command.first, 0);
      }
      stats.draws++;
      drewSinceBarrier = true;
    }
    if (draw.commandCount != 0) add_once(sampledSinceBarrier, draw.sampledSerial);
    if (draw.plain) fragment_barrier();
    prof_end();
  }

  void flush_draws() {
    if (deferred.empty()) return;
    bool hazard = false;
    for (std::size_t i = 0; i < drawReads.live; ++i) {
      const AccessSet::Entry &entry = drawReads.entries[i];
      if (entry.whole) hazard = hazard || pendingWrites.conflicts(entry.serial, kWholeImage);
      for (std::uint32_t row : entry.rows) hazard = hazard || pendingWrites.conflicts(entry.serial, row);
    }
    for (std::size_t i = 0; i < drawWrites.live; ++i) {
      const AccessSet::Entry &entry = drawWrites.entries[i];
      if (entry.whole) hazard = hazard || pendingWrites.conflicts(entry.serial, kWholeImage) || pendingReads.conflicts(entry.serial, kWholeImage);
      for (std::uint32_t row : entry.rows) hazard = hazard || pendingWrites.conflicts(entry.serial, row) || pendingReads.conflicts(entry.serial, row);
    }
    if (hazard) {
      barrierLabel = "draws";
      full_barrier();
      barrierLabel = "other";
    } else {
      stats.barriersSkipped++;
    }
    const std::uint32_t pair = slots[slot].passTimestamps;
    const bool timed = timestamps && passTimestampsOn && pair < kPassPairs;
    const std::uint32_t query = slot * kTimestampsPerSlot + 2u + 2u * pair;
    if (timed) cmd->EndQuery(timestamps.Get(), D3D12_QUERY_TYPE_TIMESTAMP, query);
    const DeferredDraw *open = nullptr;
    for (const DeferredDraw &draw : deferred) {
      const bool newPass = open == nullptr || draw.rop != open->rop ||
                           (draw.rop && (draw.ropFrame != open->ropFrame || draw.ropDepth != open->ropDepth ||
                                         (draw.textureFromTarget && drewSinceBarrier) || (drewSinceBarrier && writes_sampled(draw))));
      if (newPass) {
        if (open != nullptr) {
          if (draw.rop && open->rop && drewSinceBarrier && writes_sampled(draw)) stats.sampledWarBarriers++;
          if (open->rop) rop_transition(*open, false);
          // Reads and stores of the pass before (the transitions name only the attachments).
          const D3D12_BARRIER_SYNC drawing = D3D12_BARRIER_SYNC_PIXEL_SHADING | D3D12_BARRIER_SYNC_RENDER_TARGET;
          global_barrier(drawing, drawing, D3D12_BARRIER_ACCESS_COMMON, D3D12_BARRIER_ACCESS_COMMON);
          stats.fragmentBarriers++;
          forget_draw_hazards();
        }
        if (draw.rop) rop_transition(draw, true);
        set_targets(draw.rop ? &draw : nullptr);
        stats.renderPasses++;
        open = &draw;
      }
      record_draw(draw, newPass);
    }
    if (open->rop) rop_transition(*open, false);
    if (timed) {
      cmd->EndQuery(timestamps.Get(), D3D12_QUERY_TYPE_TIMESTAMP, query + 1u);
      slots[slot].passTimestamps = pair + 1u;
    }
    pendingReads.merge(drawReads);
    pendingWrites.merge(drawWrites);
    drawReads.clear();
    drawWrites.clear();
    deferred.clear();
    deferredCommands.clear();
    stats.drawFlushes++;
  }

  // ---- Submissions ------------------------------------------------------------------------------------------------------
  bool completed(std::uint64_t serial, bool &done, std::string &error) {
    const std::uint64_t value = fence->GetCompletedValue();
    if (value == UINT64_MAX) {
      error = "the Direct3D 12 device was removed (" + coregs::dx12::hresult_text(device->GetDeviceRemovedReason()) + ")";
      return false;
    }
    done = value >= serial;
    return true;
  }

  bool wait_slot(std::uint32_t index, std::string &error) {
    Slot &s = slots[index];
    if (!s.inFlight) return true;
    const auto start = std::chrono::steady_clock::now();
    bool done = false;
    if (!completed(s.serial, done, error)) return false;
    if (!done) {
      if (!check(fence->SetEventOnCompletion(s.serial, fenceEvent), "SetEventOnCompletion", error)) return false;
      WaitForSingleObject(fenceEvent, INFINITE);
      if (!completed(s.serial, done, error)) return false;
    }
    stats.waitNs += static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start).count());
    stats.waits++;
    s.endTick = 0;
    if (timestamps) {
      const auto *ticks = reinterpret_cast<const std::uint64_t *>(timestampResults.mapped) + index * kTimestampsPerSlot;
      if (ticks[1] >= ticks[0]) {
        stats.gpuNs += static_cast<std::uint64_t>(static_cast<double>(ticks[1] - ticks[0]) * timestampNs);
        stats.timedSubmissions++;
        s.endTick = ticks[1];
        if (s.idleFromTick != 0 && ticks[0] >= s.idleFromTick) {
          stats.drainIdleNs += static_cast<std::uint64_t>(static_cast<double>(ticks[0] - s.idleFromTick) * timestampNs);
          stats.drainIdles++;
        }
      }
      s.idleFromTick = 0;
      for (std::uint32_t i = 0; i < s.passTimestamps; ++i) {
        const std::uint64_t a = ticks[2 + 2 * i], b = ticks[3 + 2 * i];
        if (b >= a) stats.drawPassNs += static_cast<std::uint64_t>(static_cast<double>(b - a) * timestampNs);
      }
      s.passTimestamps = 0;
    }
    for (Image &image : s.doomed) retire(image);
    s.doomed.clear();
    s.inFlight = false;
    for (std::uint32_t i = 0; i < 3; ++i) rings[i]->ring.finished(s.ringMarks[i]);
    return true;
  }
  bool wait_all_drained(std::string &error) {
    for (std::uint32_t i = 0; i < slotCount; ++i) {
      if (!wait_slot(i, error)) return false;
    }
    stats.drains++;
    drainOpen = true;
    drainEndCpu = std::chrono::steady_clock::now();
    drainEndTick = slots[lastSubmitted].endTick;
    afterWait = submitAfterWait != 0;
    return true;
  }

  bool begin_recording(std::string &error) {
    if (recording) return true;
    slot = (lastSubmitted + 1u) % slotCount;
    if (!wait_slot(slot, error)) return false;
    Slot &s = slots[slot];
    cmd = s.list.Get();
    if (!check(s.allocator->Reset(), "command allocator Reset", error) || !check(cmd->Reset(s.allocator.Get(), nullptr), "command list Reset", error)) {
      return false;
    }
    ID3D12DescriptorHeap *heaps[1] = {viewHeap.Get()};
    cmd->SetDescriptorHeaps(1, heaps);
    bound = Bound{};
    s.passTimestamps = 0;
    s.transient = 0;
    if (timestamps) cmd->EndQuery(timestamps.Get(), D3D12_QUERY_TYPE_TIMESTAMP, slot * kTimestampsPerSlot);
    for (std::uint32_t i = 0; i < 3; ++i) s.ringMarks[i] = rings[i]->ring.begin(slot);
    recording = true;
    // After everything submitted before on this queue, the presentation's copies of the finished picture included.
    barrierLabel = "begin recording";
    full_barrier();
    barrierLabel = "other";
    return true;
  }

  bool submit(bool wait, std::string &error) {
    if (!recording) return wait ? wait_all_drained(error) : true;
    flush_draws();
    Slot &s = slots[slot];
    if (timestamps) {
      const std::uint32_t first = slot * kTimestampsPerSlot;
      cmd->EndQuery(timestamps.Get(), D3D12_QUERY_TYPE_TIMESTAMP, first + 1u);
      cmd->ResolveQueryData(timestamps.Get(), D3D12_QUERY_TYPE_TIMESTAMP, first, 2u + 2u * s.passTimestamps, timestampResults.buffer, first * 8u);
    }
    recording = false;
    if (!check(cmd->Close(), "command list Close", error)) return false;
    if (drainOpen) {
      stats.drainGapCpuNs += static_cast<std::uint64_t>(
          std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - drainEndCpu).count());
      stats.drainGaps++;
      s.idleFromTick = drainEndTick;
      drainOpen = false;
    }
    ID3D12CommandList *lists[1] = {cmd};
    queue->ExecuteCommandLists(1, lists);
    if (!check(queue->Signal(fence.Get(), ++submitCount), "queue Signal", error)) return false;
    stats.submissions++;
    batchesSinceSubmit = 0;
    afterWait = false;
    s.inFlight = true;
    s.serial = submitCount;
    s.doomed.insert(s.doomed.end(), doomed.begin(), doomed.end());
    doomed.clear();
    lastSubmitted = slot;
    return wait ? wait_all_drained(error) : true;
  }

  // ---- Compute and copies -----------------------------------------------------------------------------------------------
  void use_compute(ID3D12RootSignature *root, Pipeline pipeline) {
    if (bound.computeRoot != root) {
      cmd->SetComputeRootSignature(root);
      bound.computeRoot = root;
    }
    set_pipeline(pipeline);
  }
  void groups(std::uint32_t width, std::uint32_t height) { cmd->Dispatch((width + 7u) / 8u, (height + 7u) / 8u, 1); }

  // patch, tone, fill (t0), reduce (u0) and compose: images at u1..u3.
  void kernel(Pipeline pipeline, const std::uint32_t *push, std::uint32_t words, D3D12_GPU_VIRTUAL_ADDRESS read, D3D12_GPU_VIRTUAL_ADDRESS write,
              const Image &a, const Image &b, const Image &c) {
    use_compute(kernelRoot.Get(), pipeline);
    cmd->SetComputeRoot32BitConstants(kKernelPush, words, push, 0);
    cmd->SetComputeRootShaderResourceView(kKernelRead, read);
    cmd->SetComputeRootUnorderedAccessView(kKernelWrite, write);
    const Image *list[3] = {&a, &b, &c};
    for (UINT i = 0; i < 3; ++i) cmd->SetComputeRootDescriptorTable(kKernelImages + i, view_gpu(list[i]->descriptor));
  }
  void decode_kernel(Pipeline pipeline, const std::uint32_t *push, std::uint32_t words, D3D12_GPU_VIRTUAL_ADDRESS glmAt,
                     D3D12_GPU_VIRTUAL_ADDRESS tables, D3D12_GPU_VIRTUAL_ADDRESS palette, const Image &image) {
    use_compute(decodeRoot.Get(), pipeline);
    cmd->SetComputeRoot32BitConstants(kDecodePush, words, push, 0);
    cmd->SetComputeRootShaderResourceView(kDecodeGlm, glmAt);
    cmd->SetComputeRootShaderResourceView(kDecodeTables, tables);
    cmd->SetComputeRootShaderResourceView(kDecodePalette, palette);
    cmd->SetComputeRootShaderResourceView(kDecodeClut, clut.address);
    cmd->SetComputeRootUnorderedAccessView(kDecodeGlmWrite, glm.address);
    cmd->SetComputeRootUnorderedAccessView(kDecodeClutWrite, clut.address);
    cmd->SetComputeRootDescriptorTable(kDecodeImage, view_gpu(image.descriptor));
  }
  static D3D12_TEXTURE_COPY_LOCATION whole(ID3D12Resource *image) {
    D3D12_TEXTURE_COPY_LOCATION at{};
    at.pResource = image;
    at.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    return at;
  }
  static D3D12_TEXTURE_COPY_LOCATION rows(ID3D12Resource *buffer, std::uint64_t offset, std::uint32_t width, std::uint32_t height, std::uint32_t pitch) {
    D3D12_TEXTURE_COPY_LOCATION at{};
    at.pResource = buffer;
    at.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    at.PlacedFootprint.Offset = offset;
    at.PlacedFootprint.Footprint = {DXGI_FORMAT_R8G8B8A8_UNORM, width, height, 1, pitch};
    return at;
  }
  static std::uint32_t pitch_of(std::uint32_t width) {
    return (width * 4u + D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1u) / D3D12_TEXTURE_DATA_PITCH_ALIGNMENT * D3D12_TEXTURE_DATA_PITCH_ALIGNMENT;
  }
  void copy_rect(const Image &from, const Image &to, std::uint32_t x0, std::uint32_t y0, std::uint32_t x1, std::uint32_t y1) {
    const D3D12_TEXTURE_COPY_LOCATION source = whole(from.image), destination = whole(to.image);
    const D3D12_BOX box{x0, y0, 0, x1, y1, 1};
    cmd->CopyTextureRegion(&destination, x0, y0, 0, &source, &box);
  }
  // Texels into an image, in pieces of at most half a recording's share of the ring.
  bool upload(const char *label, const Image &image, std::uint32_t x, std::uint32_t y, std::uint32_t width, std::uint32_t height,
              const std::uint32_t *texels, std::string &error) {
    if (width == 0 || height == 0) return true;
    const std::uint32_t pitch = pitch_of(width);
    const std::uint32_t perPiece = std::max(1u, static_cast<std::uint32_t>(ring_share(staging) / 2u / pitch));
    for (std::uint32_t top = 0; top < height; top += perPiece) {
      const std::uint32_t count = std::min(perPiece, height - top);
      std::uint64_t offset = 0;
      if (!ring(staging, std::uint64_t{pitch} * count, D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT, offset, error)) return false;
      for (std::uint32_t row = 0; row < count; ++row) {
        std::memcpy(staging.mapped + offset + std::size_t{row} * pitch, texels + std::size_t{top + row} * width, std::size_t{width} * 4u);
      }
      touch(label, {}, {Use(&image)});
      const D3D12_TEXTURE_COPY_LOCATION source = rows(staging.buffer, offset, width, count, pitch), destination = whole(image.image);
      cmd->CopyTextureRegion(&destination, x, y + top, 0, &source, nullptr);
      prof_end();
    }
    return true;
  }
  // The top-left width x height words of an image, in bands that fit the readback buffer (submits and waits).
  bool read_words(const Image &image, std::uint32_t width, std::uint32_t height, std::uint32_t *words, std::string &error) {
    const std::uint32_t pitch = pitch_of(width);
    if (width == 0 || height == 0 || pitch > readbackBytes) {
      error = "CORE2 image read outside the readback buffer";
      return false;
    }
    const std::uint32_t band = static_cast<std::uint32_t>(std::min<std::uint64_t>(height, readbackBytes / pitch));
    for (std::uint32_t top = 0; top < height; top += band) {
      const std::uint32_t count = std::min(band, height - top);
      if (!begin_recording(error)) return false;
      drain_for("host read");
      const D3D12_TEXTURE_COPY_LOCATION source = whole(image.image), destination = rows(readback.buffer, 0, width, count, pitch);
      const D3D12_BOX box{0, top, 0, width, top + count, 1};
      cmd->CopyTextureRegion(&destination, 0, 0, 0, &source, &box);
      if (!submit(true, error)) return false;
      for (std::uint32_t row = 0; row < count; ++row) {
        std::memcpy(words + std::size_t{top + row} * width, readback.mapped + std::size_t{row} * pitch, std::size_t{width} * 4u);
      }
    }
    return true;
  }
  // IN-422: the decode window's pages into the staging ring; {GLM, 0, 0} without a window.
  bool bind_window(D3D12_GPU_VIRTUAL_ADDRESS &at, std::uint32_t &baseWord, std::uint32_t &words, std::string &error) {
    at = glm.address;
    baseWord = words = 0;
    if (!windowMemory) return true;
    const std::uint64_t bytes = std::uint64_t{windowPages} * 8192u;
    std::uint64_t offset = 0;
    if (!ring(staging, bytes, 256, offset, error)) return false;
    const std::uint32_t first = windowFirstPage % 512u, head = std::min(windowPages, 512u - first);
    std::memcpy(staging.mapped + offset, windowMemory + std::size_t{first} * 8192u, std::size_t{head} * 8192u);
    if (head < windowPages) std::memcpy(staging.mapped + offset + std::size_t{head} * 8192u, windowMemory, std::size_t{windowPages - head} * 8192u);
    at = staging.address + offset;
    baseWord = first * 2048u;
    words = windowPages * 2048u;
    windowMemory = nullptr;
    stats.windowDecodes++;
    stats.windowBytes += bytes;
    return true;
  }
  void reduce(const Image &image, std::int32_t x0, std::int32_t y0, std::uint32_t width, std::uint32_t height, D3D12_GPU_VIRTUAL_ADDRESS to) {
    const std::uint32_t push[6] = {0u, static_cast<std::uint32_t>(x0), static_cast<std::uint32_t>(y0), width, height, FloatBits(image.scale.Value())};
    kernel(reduceKernel.Get(), push, 6, staging.address, to, image, image, image);
    groups(width, height);
  }

  // ---- Root signatures and pipelines --------------------------------------------------------------------------------------
  struct RootBuilder {
    std::vector<D3D12_ROOT_PARAMETER1> parameters;
    std::deque<D3D12_DESCRIPTOR_RANGE1> ranges;
    D3D12_SHADER_VISIBILITY visibility = D3D12_SHADER_VISIBILITY_ALL;
    void constants(UINT shaderRegister, UINT words, D3D12_SHADER_VISIBILITY seen = D3D12_SHADER_VISIBILITY_ALL) {
      D3D12_ROOT_PARAMETER1 p{};
      p.ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
      p.Constants = {shaderRegister, 0, words};
      p.ShaderVisibility = seen;
      parameters.push_back(p);
    }
    void buffer(D3D12_ROOT_PARAMETER_TYPE type, UINT shaderRegister) {
      D3D12_ROOT_PARAMETER1 p{};
      p.ParameterType = type;
      p.Descriptor = {shaderRegister, 0, type == D3D12_ROOT_PARAMETER_TYPE_CBV ? D3D12_ROOT_DESCRIPTOR_FLAG_NONE : D3D12_ROOT_DESCRIPTOR_FLAG_DATA_VOLATILE};
      p.ShaderVisibility = visibility;
      parameters.push_back(p);
    }
    void images(UINT firstRegister, UINT count = 1) {
      ranges.push_back({D3D12_DESCRIPTOR_RANGE_TYPE_UAV, count, firstRegister, 0, D3D12_DESCRIPTOR_RANGE_FLAG_NONE, 0});
      D3D12_ROOT_PARAMETER1 p{};
      p.ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
      p.DescriptorTable = {1, &ranges.back()};
      p.ShaderVisibility = visibility;
      parameters.push_back(p);
    }
  };
  bool make_root(const RootBuilder &from, D3D12_ROOT_SIGNATURE_FLAGS flags, ComPtr<ID3D12RootSignature> &out, std::string &error) {
    static const auto serialize = reinterpret_cast<PFN_D3D12_SERIALIZE_VERSIONED_ROOT_SIGNATURE>(
        reinterpret_cast<void *>(GetProcAddress(GetModuleHandleW(L"d3d12.dll"), "D3D12SerializeVersionedRootSignature")));
    if (!serialize) {
      error = "D3D12SerializeVersionedRootSignature is missing";
      return false;
    }
    D3D12_VERSIONED_ROOT_SIGNATURE_DESC desc{};
    desc.Version = D3D_ROOT_SIGNATURE_VERSION_1_1;
    desc.Desc_1_1.NumParameters = static_cast<UINT>(from.parameters.size());
    desc.Desc_1_1.pParameters = from.parameters.data();
    desc.Desc_1_1.Flags = flags;
    ComPtr<ID3DBlob> blob, messages;
    if (FAILED(serialize(&desc, &blob, &messages))) {
      error = "root signature: " + (messages ? std::string(static_cast<const char *>(messages->GetBufferPointer())) : std::string("not accepted"));
      return false;
    }
    return check(device->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&out)), "CreateRootSignature", error);
  }
  bool make_roots(std::string &error) {
    const D3D12_ROOT_SIGNATURE_FLAGS graphicsFlags =
        D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT | D3D12_ROOT_SIGNATURE_FLAG_DENY_HULL_SHADER_ROOT_ACCESS |
        D3D12_ROOT_SIGNATURE_FLAG_DENY_DOMAIN_SHADER_ROOT_ACCESS | D3D12_ROOT_SIGNATURE_FLAG_DENY_GEOMETRY_SHADER_ROOT_ACCESS;
    RootBuilder draw;
    draw.visibility = D3D12_SHADER_VISIBILITY_PIXEL;
    draw.constants(1, 8);
    draw.buffer(D3D12_ROOT_PARAMETER_TYPE_CBV, 0);
    for (UINT i = 1; i <= 5; ++i) draw.images(i);
    RootBuilder kernels;
    kernels.constants(1, 28);
    kernels.buffer(D3D12_ROOT_PARAMETER_TYPE_SRV, 0);
    kernels.buffer(D3D12_ROOT_PARAMETER_TYPE_UAV, 0);
    for (UINT i = 1; i <= 3; ++i) kernels.images(i);
    RootBuilder decode;
    decode.constants(1, 22);
    for (UINT i : {0u, 1u, 2u, 5u}) decode.buffer(D3D12_ROOT_PARAMETER_TYPE_SRV, i);
    decode.buffer(D3D12_ROOT_PARAMETER_TYPE_UAV, 0);
    decode.buffer(D3D12_ROOT_PARAMETER_TYPE_UAV, 5);
    decode.images(3);
    RootBuilder deinterlace;
    deinterlace.constants(1, 14);
    deinterlace.images(0, gpu::kGpuDeinterlaceHistory);
    for (UINT i = 4; i <= 6; ++i) deinterlace.images(i);
    RootBuilder post;  // FXAA and the presentation's resampling: source u0, output u1
    post.constants(1, 6);
    post.images(0);
    post.images(1);
    const D3D12_ROOT_SIGNATURE_FLAGS none = D3D12_ROOT_SIGNATURE_FLAG_NONE;
    return make_root(draw, graphicsFlags, drawRoot, error) && make_root(kernels, none, kernelRoot, error) &&
           make_root(decode, none, decodeRoot, error) && make_root(deinterlace, none, deinterlaceRoot, error) &&
           make_root(post, none, postRoot, error);
  }

  // A pipeline state stream, one subobject at a time.
  struct Stream {
    alignas(void *) std::uint8_t bytes[2048];
    std::size_t size = 0;
    template <typename T>
    void put(D3D12_PIPELINE_STATE_SUBOBJECT_TYPE type, const T &value) {
      struct alignas(void *) Item { D3D12_PIPELINE_STATE_SUBOBJECT_TYPE type; T value; };
      static_assert(sizeof(Item) <= 512);
      Item *item = new (bytes + size) Item;
      item->type = type;
      item->value = value;
      size += sizeof(Item);
    }
  };

  // `rop`: the word of an output merger pipeline (IN-481), 0 for one that writes unordered access images.
  Pipeline make_graphics(gpu::GpuTopology topology, Blob pixel, std::uint32_t rop, std::string &error) {
    const bool pointQuad = topology == gpu::GpuTopology::Points;
    const D3D12_INPUT_CLASSIFICATION rate = pointQuad ? D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA : D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA;
    const UINT step = pointQuad ? 1u : 0u;
    const D3D12_INPUT_ELEMENT_DESC elements[8] = {
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, rate, step},     // S, T
        {"TEXCOORD", 1, DXGI_FORMAT_R8G8B8A8_UINT, 0, 8, rate, step},    // R, G, B, A
        {"TEXCOORD", 2, DXGI_FORMAT_R32_FLOAT, 0, 12, rate, step},       // Q
        {"TEXCOORD", 3, DXGI_FORMAT_R16G16_UINT, 0, 16, rate, step},     // X, Y
        {"TEXCOORD", 4, DXGI_FORMAT_R32_UINT, 0, 20, rate, step},        // Z
        {"TEXCOORD", 5, DXGI_FORMAT_R16G16_UINT, 0, 24, rate, step},     // U, V
        {"TEXCOORD", 6, DXGI_FORMAT_R8_UNORM, 0, 28, rate, step},        // F
        {"TEXCOORD", 7, DXGI_FORMAT_R16_UINT, 0, 30, rate, step}};       // TASK-168: palette row + 1
    static_assert(sizeof(gpu::GpuVertex) == 32);
    Stream stream;
    stream.put(D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_ROOT_SIGNATURE, drawRoot.Get());
    stream.put(D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_VS, (pointQuad ? IRONGS_DXIL(hw_vertex_point_quad) : IRONGS_DXIL(hw_vertex_core2)).Code());
    stream.put(D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_PS, pixel.Code());
    stream.put(D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_INPUT_LAYOUT, D3D12_INPUT_LAYOUT_DESC{elements, 8});
    stream.put(D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_PRIMITIVE_TOPOLOGY,
               topology == gpu::GpuTopology::Lines ? D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE : D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE);
    if (topology == gpu::GpuTopology::Lines && caps.rasterizer2 && caps.narrowLines) {
      D3D12_RASTERIZER_DESC2 raster{};
      raster.FillMode = D3D12_FILL_MODE_SOLID;
      raster.CullMode = D3D12_CULL_MODE_NONE;
      raster.FrontCounterClockwise = TRUE;
      raster.DepthClipEnable = TRUE;
      raster.LineRasterizationMode = D3D12_LINE_RASTERIZATION_MODE_QUADRILATERAL_NARROW;
      stream.put(D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_RASTERIZER2, raster);
    } else {
      D3D12_RASTERIZER_DESC raster{};
      raster.FillMode = D3D12_FILL_MODE_SOLID;
      raster.CullMode = D3D12_CULL_MODE_NONE;
      raster.FrontCounterClockwise = TRUE;
      raster.DepthClipEnable = TRUE;
      stream.put(D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_RASTERIZER, raster);
    }
    stream.put(D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_DEPTH_STENCIL, D3D12_DEPTH_STENCIL_DESC{});  // off: the shader tests Z
    D3D12_BLEND_DESC blend{};
    blend.IndependentBlendEnable = TRUE;
    D3D12_RT_FORMAT_ARRAY formats{};
    if (rop != 0) {
      blend.RenderTarget[0].RenderTargetWriteMask = static_cast<UINT8>(rop_frame_mask(rop));
      blend.RenderTarget[1].RenderTargetWriteMask = static_cast<UINT8>(rop_depth_mask(rop));
      formats.NumRenderTargets = rop_depth_mask(rop) != 0 ? 2 : 1;
      formats.RTFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
      if (formats.NumRenderTargets == 2) formats.RTFormats[1] = DXGI_FORMAT_R8G8B8A8_UNORM;
      if (const RopBlend *mode = rop_blend_mode(rop)) {
        const auto factor = [](BlendFactor f) {
          return f == BlendFactor::Zero ? D3D12_BLEND_ZERO : f == BlendFactor::One ? D3D12_BLEND_ONE
                 : f == BlendFactor::SecondAlpha ? D3D12_BLEND_SRC1_ALPHA : D3D12_BLEND_INV_SRC1_ALPHA;
        };
        D3D12_RENDER_TARGET_BLEND_DESC &target = blend.RenderTarget[0];
        target.BlendEnable = TRUE;
        target.SrcBlend = factor(mode->source);
        target.DestBlend = factor(mode->destination);
        target.BlendOp = mode->op == BlendOp::Add ? D3D12_BLEND_OP_ADD : mode->op == BlendOp::Subtract ? D3D12_BLEND_OP_SUBTRACT : D3D12_BLEND_OP_REV_SUBTRACT;
        target.SrcBlendAlpha = D3D12_BLEND_ONE;  // the GS does not blend alpha
        target.DestBlendAlpha = D3D12_BLEND_ZERO;
        target.BlendOpAlpha = D3D12_BLEND_OP_ADD;
      }
    }
    stream.put(D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_BLEND, blend);
    stream.put(D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_SAMPLE_MASK, UINT{0xFFFFFFFFu});
    stream.put(D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_SAMPLE_DESC, DXGI_SAMPLE_DESC{1, 0});
    stream.put(D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_RENDER_TARGET_FORMATS, formats);
    const D3D12_PIPELINE_STATE_STREAM_DESC desc{stream.size, stream.bytes};
    Pipeline pipeline = nullptr;
    check(device->CreatePipelineState(&desc, IID_PPV_ARGS(&pipeline)), "CreatePipelineState (graphics)", error);
    return pipeline;
  }
  bool make_compute(Blob code, ID3D12RootSignature *root, ComPtr<ID3D12PipelineState> &out, std::string &error) {
    D3D12_COMPUTE_PIPELINE_STATE_DESC desc{};
    desc.pRootSignature = root;
    desc.CS = code.Code();
    return check(device->CreateComputePipelineState(&desc, IID_PPV_ARGS(&out)), "CreateComputePipelineState", error);
  }

  // ---- Variants -----------------------------------------------------------------------------------------------------------
  // The DXIL of `hlsl` with these constants. Any thread.
  bool variant_dxil(Blob hlsl, const std::vector<std::string> &defines, std::vector<std::uint8_t> &dxil, std::string &error) {
    std::uint64_t key = Variants::hash_bytes(Variants::kHashStart, hlsl.data, hlsl.size);
    key = Variants::hash_bytes(key, IRONGS_DXC_FLAGS, sizeof IRONGS_DXC_FLAGS);
    for (const std::string &define : defines) key = Variants::hash_bytes(key, define.c_str(), define.size() + 1);
    return variants.code(key, dxil, [&](std::vector<std::uint8_t> &out) {
      return coregs::dx12::ShaderCompiler::Instance().Compile(hlsl.data, hlsl.size, "ps_6_0", defines, out, error);
    });
  }
  static std::string constant(std::uint32_t id, std::uint32_t value) {
    return "SPIRV_CROSS_CONSTANT_ID_" + std::to_string(id) + "=" + std::to_string(value) + "u";
  }
  void add_scale_constants(std::vector<std::string> &defines, bool sheen) const {  // as IronVKGS's make_graphics
    defines.push_back(constant(103, sheen ? 3u : earlyOut ? 2u : earlyZ ? 1u : 0u));
    defines.push_back(constant(104, scale.IsWhole() ? 0u : scale.Q()));
  }

  Pipeline make_specialised(const SpecKey &key, std::string &error) {
    std::vector<std::string> defines;
    for (std::uint32_t i = 0; i < kSpecFieldCount + 2; ++i) {
      defines.push_back(constant(i == kSpecFieldCount ? 100u : i == kSpecFieldCount + 1 ? 101u : 1u + kSpecFields[i], key[i]));
    }
    const std::uint32_t word = key[kSpecFieldCount + 2];
    const bool sheen = word == kPlainEffectWord, plain = word == kPlainWord || sheen;
    const std::uint32_t rop = plain ? 0u : word;
    add_scale_constants(defines, sheen);
    const Blob text = plain       ? IRONGS_HLSL(hw_pixel_uber_core2)
                      : rop != 0  ? (rop_blend_mode(rop) ? IRONGS_HLSL(hw_pixel_uber_core2_rop_blend) : IRONGS_HLSL(hw_pixel_uber_core2_rop))
                      : ordered   ? IRONGS_HLSL(hw_pixel_uber_core2_interlock)
                                  : IRONGS_HLSL(hw_pixel_uber_core2);
    std::vector<std::uint8_t> dxil;
    if (!variant_dxil(text, defines, dxil, error)) return nullptr;
    return make_graphics(gpu::GpuTopology::Triangles, Blob{dxil.data(), dxil.size()}, rop, error);
  }

  // The uber shader at this session's scale: built in for every public scale with the default early tests.
  bool uber_dxil(bool withOrder, std::vector<std::uint8_t> &storage, Blob &out, std::string &error) {
    const std::uint32_t q = scale.IsWhole() ? 0u : scale.Q();
    if (earlyOut && q != 1 && q != 4 && q <= 7) {
      if (withOrder) {
        out = q == 0 ? IRONGS_DXIL(hw_pixel_uber_core2_interlock_q0) : q == 2 ? IRONGS_DXIL(hw_pixel_uber_core2_interlock_q2) : q == 3 ? IRONGS_DXIL(hw_pixel_uber_core2_interlock_q3)
              : q == 5 ? IRONGS_DXIL(hw_pixel_uber_core2_interlock_q5)
              : q == 6 ? IRONGS_DXIL(hw_pixel_uber_core2_interlock_q6) : IRONGS_DXIL(hw_pixel_uber_core2_interlock_q7);
      } else {
        out = q == 0 ? IRONGS_DXIL(hw_pixel_uber_core2_q0) : q == 2 ? IRONGS_DXIL(hw_pixel_uber_core2_q2) : q == 3 ? IRONGS_DXIL(hw_pixel_uber_core2_q3)
              : q == 5 ? IRONGS_DXIL(hw_pixel_uber_core2_q5)
              : q == 6 ? IRONGS_DXIL(hw_pixel_uber_core2_q6) : IRONGS_DXIL(hw_pixel_uber_core2_q7);
      }
      return true;
    }
    std::vector<std::string> defines;
    add_scale_constants(defines, false);
    if (!variant_dxil(withOrder ? IRONGS_HLSL(hw_pixel_uber_core2_interlock) : IRONGS_HLSL(hw_pixel_uber_core2), defines, storage, error)) {
      error = "this scale or early test needs its uber shader compiled: " + error;
      return false;
    }
    out = Blob{storage.data(), storage.size()};
    return true;
  }

  void open_variants() {
    for (const Blob blob : {IRONGS_DXIL(hw_vertex_core2), IRONGS_HLSL(hw_pixel_uber_core2), IRONGS_HLSL(hw_pixel_uber_core2_interlock),
                            IRONGS_HLSL(hw_pixel_uber_core2_rop), IRONGS_HLSL(hw_pixel_uber_core2_rop_blend)}) {
      variants.set_hash = Variants::hash_bytes(variants.set_hash == 0 ? Variants::kHashStart : variants.set_hash, blob.data, blob.size);
    }
    variants.make = [this](const SpecKey &key, std::string &error) { return make_specialised(key, error); };
    variants.allowed = [this](const SpecKey &key) {
      const std::uint32_t word = key[kSpecFieldCount + 2];
      if (word == kPlainWord || word == kPlainEffectWord) return plainDisjoint;
      return word == 0 || (ropOn && (!rop_blend_mode(word) || ropBlend));
    };
    variants.open_folder();
  }
  Pipeline triangle_pipeline(const std::uint32_t *fields, std::uint32_t pushWord) {
    const Pipeline uber = ordered ? orderedTriangles.Get() : triangles.Get();
    if (variants.mode == Variants::Mode::off) return uber;
    if (const Pipeline pipeline = variants.find(spec_key(fields, pushWord), stats)) return pipeline;
    stats.uberBatches++;
    return uber;
  }
  Pipeline word_pipeline(const std::uint32_t *fields, std::uint32_t pushWord, std::uint32_t word) {  // IN-481, IN-496
    if (word == 0 || variants.mode == Variants::Mode::off) return nullptr;
    SpecKey key = spec_key(fields, pushWord);
    key[kSpecFieldCount + 2] = word;
    return variants.find(key, stats);
  }

  // ---- Host-visible memory -------------------------------------------------------------------------------------------------
  bool plan_rings(coregs::RingPlan &plan, std::string &error) const {
    coregs::RingRequest request;
    // On a discrete GPU the rings live in system memory, on one that shares the CPU's memory in its only segment.
    request.heap_size = request.heap_budget = caps.uma ? caps.localBudget : caps.systemBudget;
    request.shares = RecordingRing::kSharedParts;  // G6: one ring for every submission in flight, as IronVKGS
    request.readback = 32 * kMiB;
    request.other = std::uint64_t{kLaterSlots} * kLaterWords * 4u;
    if (const char *text = Raw(Switch::COREGS_CORE2_RINGS)) {
      if (std::strcmp(text, "fixed") == 0) {
        request.fixed = true;
        request.shares = std::max<std::uint32_t>(slotCount, 8u);
        request.readback = 64 * kMiB;
      }
      else request.forced_budget = std::strtoull(text, nullptr, 10) * kMiB;
    }
    plan = coregs::plan_core2_rings(request);
    if (plan.shares < 2) {
      error = "not enough memory for the CORE2 rings";
      return false;
    }
    std::fprintf(stderr, "[dx12] rings: %u shares, staging %llu MiB, vertex %llu MiB, uniform %llu MiB, readback %llu MiB (%s)\n", plan.shares,
                 static_cast<unsigned long long>(plan.staging / kMiB), static_cast<unsigned long long>(plan.vertex / kMiB),
                 static_cast<unsigned long long>(plan.uniform / kMiB), static_cast<unsigned long long>(plan.readback / kMiB), plan.basis);
    return true;
  }

  // Every image back to the device: only when nothing is in flight.
  void release_all() {
    for (Slot &s : slots) {
      for (Image &image : s.doomed) release(image);
      s.doomed.clear();
    }
    for (std::vector<Image> *list : {&images, &recycled, &doomed}) {
      for (Image &image : *list) release(image);
      list->clear();
    }
    for (SelfCopy &copy : selfCopies) release(copy.image);
    selfCopies.clear();
    for (Image &image : deinterlaceHistory) release(image);
    for (Image *image : {&atlas, &display, &fxaa, &deinterlaceWoven, &deinterlaceOutput, &presentA, &presentB, &presentOut}) release(*image);
    for (Buffer *buffer : {&staging, &vertices, &uniforms, &readback, &later, &storeLater, &glm, &glmTables, &clut, &inverseCt32, &timestampResults, &profileResults}) {
      if (buffer->buffer) buffer->buffer->Release();
      *buffer = Buffer{};
    }
  }
};

// ---- The GsDevice interface ------------------------------------------------------------------------------------------------

GpuDx12::GpuDx12() : impl_(std::make_unique<Impl>()) {}

GpuDx12::~GpuDx12() {
  Impl &s = *impl_;
  s.variants.stop();
  if (s.recording) s.cmd->Close();
  if (s.fence && s.queue) {  // the presentation may have work of its own in this queue, on these images
    s.queue->Signal(s.fence.Get(), ++s.submitCount);
    if (s.fence->GetCompletedValue() < s.submitCount && SUCCEEDED(s.fence->SetEventOnCompletion(s.submitCount, s.fenceEvent))) {
      WaitForSingleObject(s.fenceEvent, INFINITE);
    }
  }
  s.release_all();
  s.variants.release();
  if (s.fenceEvent) CloseHandle(s.fenceEvent);
  if (s.ready) {
    std::fprintf(stderr, "[dx12] shaders: %llu variants compiled, %llu taken from the disk\n", static_cast<unsigned long long>(s.variants.compiled.load()),
                 static_cast<unsigned long long>(s.variants.from_disk.load()));
  }
}

bool GpuDx12::Ready() const { return impl_->ready; }
bool GpuDx12::Integrated() const { return impl_->integrated; }
std::uint64_t GpuDx12::LocalBudget() const { return impl_->caps.localBudget; }
bool GpuDx12::EffectPassSkipped() const { return impl_->profile.skip_effect_pass; }
RasterScale GpuDx12::Scale() const { return impl_->scale; }
std::uint32_t GpuDx12::MaxNativeSide() const { return std::min<std::uint32_t>(2048u, impl_->scale.MaxNative(kMaxSide)); }
const Core2GpuStats &GpuDx12::Stats() const { return impl_->stats; }
std::uint32_t GpuDx12::SubmitEvery() const { return impl_->submitEvery; }
std::uint32_t GpuDx12::SubmitAfterWait() const { return impl_->submitAfterWait; }
// The compile guard (TASK-170) answers a Vulkan driver that died inside a compile; the DXIL compiler here is the host's own.
ShaderGuardState GpuDx12::ShaderGuard() const { return {}; }

std::string GpuDx12::BarrierReport() const {
  std::string report;
  for (const Impl::BarrierReason &reason : impl_->barrierReasons) {
    report += std::string(" ") + reason.label + (*reason.kind ? std::string("/") + reason.kind : std::string()) + "=" + std::to_string(reason.count);
  }
  return report;
}

void GpuDx12::SetProfile(const coregs::GameProfile &profile) {
  impl_->profile = profile;
  impl_->knownVariants.clear();
  if (profile.known_shader_variants != nullptr && profile.known_shader_variant_words != 0) {
    impl_->knownVariants.assign(profile.known_shader_variants, profile.known_shader_variants + profile.known_shader_variant_words);
  }
}

bool GpuDx12::PrepareShaders(const ShaderProgress &progress, std::string &error) {
  Impl &s = *impl_;
  return s.variants.prepare(s.knownVariants,
                            {s.scale.Q(), s.ordered ? 1u : 0u, s.earlyOut ? 1u : 0u, s.deviceProfile.vendor_id, s.deviceProfile.device_id, s.caps.driverVersion},
                            progress, error);
}

bool GpuDx12::Init(const coregs::dx12::Handles &handles, RasterScale scale, float shift, std::string &error) {
  Impl &s = *impl_;
  if (s.ready) return true;
  s.device = static_cast<ID3D12Device10 *>(handles.device);
  s.queue = static_cast<ID3D12CommandQueue *>(handles.queue);
  s.caps = handles.caps;
  s.deviceProfile = handles.profile;
  s.scale = scale;
  s.shift = shift;
  if (!s.device || !s.queue) {
    error = "IronDX12GS needs a device and a direct queue";
    return false;
  }
  s.integrated = handles.profile.integrated_defaults;
  s.imageBlocksOn = Flag(Switch::COREGS_CORE2_IMAGE_BLOCKS);
  if (s.clearWholeSetting < 0) s.clearTopZero = s.integrated || scale.Above1x();  // IN-494
  const auto number = [](Switch name, std::uint32_t otherwise) {
    const char *text = Raw(name);
    return text ? static_cast<std::uint32_t>(std::strtoul(text, nullptr, 10)) : otherwise;
  };
  const auto onOff = [](Switch name, bool otherwise) {
    const char *text = Raw(name);
    return text ? std::strcmp(text, "0") != 0 : otherwise;
  };
  s.plainDisjoint = onOff(Switch::COREGS_CORE2_PLAIN_DISJOINT, true);  // IN-496
  if (s.integrated) s.plainPercent = 40;
  s.slotCount = std::clamp<std::uint32_t>(number(Switch::COREGS_CORE2_SLOTS, s.integrated ? 8u : 16u), 2u, kMaxSlots);
  s.submitEvery = number(Switch::COREGS_CORE2_SUBMIT_EVERY, s.integrated ? 32u : 64u);
  s.submitAfterWait = number(Switch::COREGS_CORE2_SUBMIT_AFTER_WAIT, 0u);
  // COREGS_HW_INTERLOCK=0: without ordered views, as on an adapter that has none (A/B and tests).
  s.ordered = s.caps.rov && onOff(Switch::COREGS_HW_INTERLOCK, true);

  coregs::RingPlan rings;
  if (!s.plan_rings(rings, error)) return false;
  const bool ringsShared = !rings.fixed && rings.shares == RecordingRing::kSharedParts;
  if (!ringsShared) s.slotCount = std::min(s.slotCount, rings.shares);
  s.staging.ring.open(rings.staging, rings.shares, ringsShared);
  s.vertices.ring.open(rings.vertex, rings.shares, ringsShared);
  s.uniforms.ring.open(rings.uniform, rings.shares, ringsShared);
  s.readbackBytes = rings.readback;
  s.lastSubmitted = s.slotCount - 1u;

  if (!check(s.device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&s.fence)), "CreateFence", error)) return false;
  s.fenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
  for (std::uint32_t i = 0; i < s.slotCount; ++i) {
    Impl::Slot &slot = s.slots[i];
    if (!check(s.device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&slot.allocator)), "CreateCommandAllocator", error) ||
        !check(s.device->CreateCommandList1(0, D3D12_COMMAND_LIST_TYPE_DIRECT, D3D12_COMMAND_LIST_FLAG_NONE, IID_PPV_ARGS(&slot.list)),
               "CreateCommandList1", error)) {
      return false;
    }
  }
  UINT64 frequency = 0;
  D3D12_HEAP_PROPERTIES cached{};  // system memory through the CPU's caches, writable by the GPU
  cached.Type = D3D12_HEAP_TYPE_CUSTOM;
  cached.CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_WRITE_BACK;
  cached.MemoryPoolPreference = D3D12_MEMORY_POOL_L0;
  if (SUCCEEDED(s.queue->GetTimestampFrequency(&frequency)) && frequency != 0) {
    D3D12_QUERY_HEAP_DESC query{};
    query.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
    query.Count = kMaxSlots * Impl::kTimestampsPerSlot;
    if (!check(s.device->CreateQueryHeap(&query, IID_PPV_ARGS(&s.timestamps)), "CreateQueryHeap", error) ||
        !s.make_buffer(s.timestampResults, query.Count * 8u, cached, false, true, error)) return false;
    s.timestampNs = 1.0e9 / static_cast<double>(frequency);
  }

  // IN-476: where the GPU shares the CPU's memory the CPU writes through its caches.
  const bool cachedUpload = onOff(Switch::COREGS_CORE2_CACHED_UPLOAD, s.integrated);
  const D3D12_HEAP_PROPERTIES upload = cachedUpload ? cached : D3D12_HEAP_PROPERTIES{D3D12_HEAP_TYPE_UPLOAD};
  if (!s.make_buffer(s.staging, rings.staging, upload, false, true, error) || !s.make_buffer(s.vertices, rings.vertex, upload, false, true, error) ||
      !s.make_buffer(s.uniforms, rings.uniform, upload, false, true, error) ||
      !s.make_buffer(s.readback, s.readbackBytes, cached, true, true, error) ||
      !s.make_buffer(s.later, std::uint64_t{Impl::kLaterSlots} * Impl::kLaterWords * 4u, cached, true, true, error) ||
      !s.make_buffer(s.storeLater, std::uint64_t{kStoreWords} * 4u, cached, true, true, error)) return false;

  {
    D3D12_DESCRIPTOR_HEAP_DESC heap{};
    heap.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    heap.NumDescriptors = kImageDescriptors + kMaxSlots * kTransientPerSlot;
    heap.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if (!check(s.device->CreateDescriptorHeap(&heap, IID_PPV_ARGS(&s.viewHeap)), "CreateDescriptorHeap", error)) return false;
    heap.NumDescriptors = kImageDescriptors;
    heap.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
    if (!check(s.device->CreateDescriptorHeap(&heap, IID_PPV_ARGS(&s.viewHeapCpu)), "CreateDescriptorHeap", error)) return false;
    s.viewStep = s.device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    s.viewCpu = s.viewHeap->GetCPUDescriptorHandleForHeapStart();
    s.viewGpu = s.viewHeap->GetGPUDescriptorHandleForHeapStart();
    s.viewCpuOnly = s.viewHeapCpu->GetCPUDescriptorHandleForHeapStart();
  }

  s.open_variants();
  const coregs::dx12::ShaderCompiler &compiler = coregs::dx12::ShaderCompiler::Instance();
  if (s.variants.mode != Impl::Variants::Mode::off && !compiler.Available()) {
    std::fprintf(stderr, "[dx12] WARNING: no run-time shader compiler (%s): every batch uses the uber shader, the same pixels but slower\n",
                 compiler.Reason().c_str());
    s.variants.mode = Impl::Variants::Mode::off;
  }
  s.ropOn = onOff(Switch::COREGS_CORE2_ROP, s.integrated) && s.variants.mode != Impl::Variants::Mode::off;  // IN-481
  if (s.ropOn) {
    D3D12_DESCRIPTOR_HEAP_DESC heap{};
    heap.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    heap.NumDescriptors = kImageDescriptors + 1u;
    if (!check(s.device->CreateDescriptorHeap(&heap, IID_PPV_ARGS(&s.targetHeap)), "CreateDescriptorHeap (targets)", error)) return false;
    s.targetStep = s.device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    s.targetCpu = s.targetHeap->GetCPUDescriptorHandleForHeapStart();
    D3D12_RENDER_TARGET_VIEW_DESC none{};  // the view of an attachment no lane of which is written
    none.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    none.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
    s.device->CreateRenderTargetView(nullptr, &none, s.target_cpu(kImageDescriptors));
  }

  if (!s.make_roots(error)) return false;
  {
    std::vector<std::uint8_t> storage, orderedStorage;
    Blob uber, orderedUber;
    if (!s.uber_dxil(false, storage, uber, error)) return false;
    s.points.Attach(s.make_graphics(gpu::GpuTopology::Points, uber, 0, error));
    s.lines.Attach(s.make_graphics(gpu::GpuTopology::Lines, uber, 0, error));
    s.triangles.Attach(s.make_graphics(gpu::GpuTopology::Triangles, uber, 0, error));
    if (!s.points || !s.lines || !s.triangles) return false;
    if (s.ordered) {
      if (!s.uber_dxil(true, orderedStorage, orderedUber, error)) return false;
      s.orderedTriangles.Attach(s.make_graphics(gpu::GpuTopology::Triangles, orderedUber, 0, error));
      if (!s.orderedTriangles) return false;
    }
  }
  ID3D12RootSignature *const kernels = s.kernelRoot.Get(), *const decode = s.decodeRoot.Get();
  if (!s.make_compute(IRONGS_DXIL(core2_patch), kernels, s.patchKernel, error) || !s.make_compute(IRONGS_DXIL(core2_reduce), kernels, s.reduceKernel, error) ||
      !s.make_compute(IRONGS_DXIL(core2_tone), kernels, s.toneKernel, error) || !s.make_compute(IRONGS_DXIL(core2_compose), kernels, s.composeKernel, error) ||
      !s.make_compute(IRONGS_DXIL(core2_fill), kernels, s.fillKernel, error) || !s.make_compute(IRONGS_DXIL(hw_glm_decode), decode, s.decodeKernel, error) ||
      !s.make_compute(IRONGS_DXIL(core2_patch_glm), decode, s.patchGlmKernel, error) ||
      !s.make_compute(IRONGS_DXIL(core2_clut_target), decode, s.clutTargetKernel, error) ||
      !s.make_compute(IRONGS_DXIL(core2_materialize), decode, s.materializeKernel, error) ||
      !s.make_compute(IRONGS_DXIL(hw_deinterlace_scaled), s.deinterlaceRoot.Get(), s.deinterlaceKernel, error) ||
      !s.make_compute(IRONGS_DXIL(hw_postfx_fxaa), s.postRoot.Get(), s.fxaaKernel, error) ||
      !s.make_compute(IRONGS_DXIL(core2_present_scale), s.postRoot.Get(), s.presentKernel, error)) return false;

  // GS local memory, its address tables, the CLUT and the inverse of the CT32 page layout (IN-408), all in GPU memory.
  const memory::GpuAddressTables tables = memory::gpuAddressTables();
  std::vector<std::uint32_t> words(tables.directory);
  words.insert(words.end(), tables.entries.begin(), tables.entries.end());
  std::vector<std::uint32_t> inverse(2048, 0u);
  const std::uint32_t tableOffset = tables.directory[0], pageWidth = tables.directory[1], pageHeight = tables.directory[2];  // PSMCT32
  for (std::uint32_t y = 0; y < pageHeight; ++y) {
    for (std::uint32_t x = 0; x < pageWidth; ++x) {
      const std::uint32_t entry = tables.entries[tableOffset + y * pageWidth + x];
      inverse[((entry & 31u) * 64u + ((entry >> 5) & 255u) / 4u) & 2047u] = x | (y << 8);
    }
  }
  if (!s.make_buffer(s.glm, kGlmBytes, kDefaultHeap, true, false, error) || !s.make_buffer(s.clut, 512 * 4, kDefaultHeap, true, false, error) ||
      !s.make_buffer(s.glmTables, words.size() * 4u, kDefaultHeap, false, false, error) ||
      !s.make_buffer(s.inverseCt32, inverse.size() * 4u, kDefaultHeap, false, false, error) || !s.begin_recording(error)) return false;
  for (const auto &[buffer, source] : {std::pair<Buffer *, const std::vector<std::uint32_t> *>{&s.glmTables, &words}, {&s.inverseCt32, &inverse}}) {
    const std::uint64_t bytes = source->size() * 4u;
    std::uint64_t offset = 0;
    if (!s.ring(s.staging, bytes, 16, offset, error)) return false;
    std::memcpy(s.staging.mapped + offset, source->data(), static_cast<std::size_t>(bytes));
    s.cmd->CopyBufferRegion(buffer->buffer, 0, s.staging.buffer, offset, bytes);
  }
  s.full_barrier();

  if (!s.make_image(s.atlas, kAtlasSide, kAtlasSide, RasterScale(), error) ||
      !s.make_image(s.display, s.scale.AtLeast1x().Size(640u), s.scale.AtLeast1x().Size(448u), RasterScale(), error)) return false;
  s.variants.queue_known();
  s.ready = true;
  std::fprintf(stderr,
               "[dx12] IronDX12GS ready: scale %g, shift %.3f, order inside a pixel by %s, output merger path %s, plain disjoint %s, max native side %u; "
               "%u slots, every %u batches, after a wait %u; DXC %s\n",
               static_cast<double>(s.scale.Value()), static_cast<double>(s.shift), s.ordered ? "rasterizer ordered views" : "disjoint groups and barriers",
               s.ropOn ? "on" : "off", s.plainDisjoint ? "on" : "off", MaxNativeSide(), s.slotCount, s.submitEvery, s.submitAfterWait,
               s.variants.mode == Impl::Variants::Mode::off ? "off" : s.variants.mode == Impl::Variants::Mode::sync ? "sync" : "async");
  return true;
}

ImageId GpuDx12::CreateImage(std::uint32_t nativeWidth, std::uint32_t nativeHeight, bool scaled, std::string &error) {
  Impl &s = *impl_;
  Image image;
  if (!s.make_image(image, nativeWidth, nativeHeight, scaled ? s.scale : RasterScale(), error)) return kNoImage;
  if (!s.freeIds.empty()) {
    const ImageId id = s.freeIds.back();
    s.freeIds.pop_back();
    s.images[static_cast<std::size_t>(id)] = image;
    return id;
  }
  s.images.push_back(image);
  return static_cast<ImageId>(s.images.size() - 1);
}

bool GpuDx12::GrowImage(ImageId id, std::uint32_t nativeWidth, std::uint32_t nativeHeight, std::string &error) {
  Impl &s = *impl_;
  if (!s.image_of(id)) {
    error = "CORE2 grows an image that does not exist";
    return false;
  }
  Image &old = s.images[static_cast<std::size_t>(id)];
  if (nativeWidth <= old.nativeWidth && nativeHeight <= old.nativeHeight) return true;
  s.flush_draws();
  Image grown;
  if (!s.make_image(grown, std::max(nativeWidth, old.nativeWidth), std::max(nativeHeight, old.nativeHeight), old.scale, error)) return false;
  s.copy_rect(old, grown, 0, 0, old.width, old.height);  // make_image left a full barrier
  s.full_barrier();
  s.doom(old);
  old = grown;
  return true;
}

void GpuDx12::DestroyImage(ImageId id) {
  Impl &s = *impl_;
  if (!s.image_of(id)) return;
  s.doom(s.images[static_cast<std::size_t>(id)]);
  s.freeIds.push_back(id);
}

void GpuDx12::ImageSize(ImageId id, std::uint32_t &nativeWidth, std::uint32_t &nativeHeight) const {
  const Image *image = impl_->image_of(id);
  nativeWidth = image ? image->nativeWidth : 0;
  nativeHeight = image ? image->nativeHeight : 0;
}

bool GpuDx12::CopyImage(ImageId from, ImageId to, std::int32_t x0, std::int32_t y0, std::int32_t x1, std::int32_t y1, std::string &error) {
  Impl &s = *impl_;
  const Image *source = s.image_of(from), *destination = s.image_of(to);
  if (!source || !destination) {
    error = "CORE2 copies between images that do not exist";
    return false;
  }
  const RasterScale sc = source->scale;
  const std::int32_t right = std::min<std::int32_t>({x1 + 1, static_cast<std::int32_t>(source->nativeWidth), static_cast<std::int32_t>(destination->nativeWidth)});
  const std::int32_t bottom = std::min<std::int32_t>({y1 + 1, static_cast<std::int32_t>(source->nativeHeight), static_cast<std::int32_t>(destination->nativeHeight)});
  const std::int32_t left = std::max(x0, 0), top = std::max(y0, 0);
  if (right <= left || bottom <= top || source->scale != destination->scale) return true;
  if (!s.begin_recording(error)) return false;
  s.touch("copy image", {Use(source)}, {Use(destination)});
  s.copy_rect(*source, *destination, static_cast<std::uint32_t>(sc.First(left)), static_cast<std::uint32_t>(sc.First(top)),
              static_cast<std::uint32_t>(sc.First(right)), static_cast<std::uint32_t>(sc.First(bottom)));
  s.prof_end();
  return true;
}

bool GpuDx12::CopyShifted(ImageId from, ImageId to, std::int32_t dx, std::int32_t dy, std::string &error) {
  Impl &s = *impl_;
  const Image *source = s.image_of(from), *destination = s.image_of(to);
  if (!source || !destination || source->scale != destination->scale) {
    error = "CORE2 shifted copy between images that do not match";
    return false;
  }
  if (!s.begin_recording(error)) return false;
  s.touch("copy shifted", {Use(source)}, {Use(destination)});
  const D3D12_TEXTURE_COPY_LOCATION read = s.whole(source->image), write = s.whole(destination->image);
  for (const CopySpan &y : ShiftedSpans(dy, static_cast<std::int32_t>(source->height), static_cast<std::int32_t>(destination->height))) {
    for (const CopySpan &x : ShiftedSpans(dx, static_cast<std::int32_t>(source->width), static_cast<std::int32_t>(destination->width))) {
      const D3D12_BOX box{static_cast<UINT>(x.from), static_cast<UINT>(y.from), 0, static_cast<UINT>(x.from + x.count), static_cast<UINT>(y.from + y.count), 1};
      s.cmd->CopyTextureRegion(&write, static_cast<UINT>(x.to), static_cast<UINT>(y.to), 0, &read, &box);
    }
  }
  s.prof_end();
  return true;
}

bool GpuDx12::AllocateAtlas(std::uint32_t width, std::uint32_t height, std::uint32_t &x, std::uint32_t &y) {
  Impl &s = *impl_;
  if (width > kAtlasSide || height > kAtlasSide) return false;
  if (s.atlasShelfX + width > kAtlasSide) {
    s.atlasShelfY += s.atlasShelfHeight;
    s.atlasShelfX = s.atlasShelfHeight = 0;
  }
  if (s.atlasShelfY + height > kAtlasSide) return false;
  x = s.atlasShelfX;
  y = s.atlasShelfY;
  s.atlasShelfX += width;
  s.atlasShelfHeight = std::max(s.atlasShelfHeight, height);
  return true;
}

void GpuDx12::ResetAtlas() {
  Impl &s = *impl_;
  s.atlasShelfX = s.atlasShelfY = s.atlasShelfHeight = 0;
  s.stats.atlasResets++;
}

bool GpuDx12::UploadAtlas(std::uint32_t x, std::uint32_t y, std::uint32_t width, std::uint32_t height, const std::uint32_t *texels, std::string &error) {
  Impl &s = *impl_;
  if (!s.begin_recording(error) || !s.upload("upload atlas", s.atlas, x, y, width, height, texels, error)) return false;
  s.stats.atlasUploads++;
  return true;
}

bool GpuDx12::UploadImage(ImageId id, std::uint32_t width, std::uint32_t height, const std::uint32_t *texels, std::string &error) {
  Impl &s = *impl_;
  const Image *image = s.image_of(id);
  if (!image || width > image->width || height > image->height) {
    error = "CORE2 texture upload outside its image";
    return false;
  }
  if (!s.begin_recording(error) || !s.upload("upload image", *image, 0, 0, width, height, texels, error)) return false;
  s.stats.atlasUploads++;
  return true;
}

bool GpuDx12::Draw(const DrawBatch &batch, std::string &error) {
  Impl &s = *impl_;
  namespace g = gpu::gpufield;
  const Image *frame = s.image_of(batch.frame);
  if (!frame || !batch.vertices || !batch.draws) {
    error = "CORE2 draw without a colour target";
    return false;
  }
  if (batch.draws->empty() || batch.vertices->empty()) return true;
  const bool effectPass = is_effect_pass(s.profile, batch, frame->nativeWidth, frame->nativeHeight);
  if (effectPass && s.profile.skip_effect_pass) {
    s.stats.roadSheensSkipped++;
    return true;
  }
  const Image *depth = batch.depth == kNoImage ? frame : s.image_of(batch.depth);
  const Image *texture = batch.texture == kNoImage ? &s.atlas : s.image_of(batch.texture);
  const Image *texels = batch.memoryTexture == kNoImage ? &s.atlas : s.image_of(batch.memoryTexture);
  const bool paletted = batch.paletteRow >= 0 && batch.palettes != kNoImage;  // IN-409
  if (paletted) texture = s.image_of(batch.palettes);
  if (!depth || !texture || !texels) {
    error = "CORE2 draw names a depth or texture image that does not exist";
    return false;
  }
  if (batch.texture != kNoImage && (batch.texture == batch.frame || batch.texture == batch.depth)) s.stats.selfTextureBatches++;
  if (!s.begin_recording(error)) return false;
  const std::uint64_t vertexBytes = batch.vertices->size() * sizeof(gpu::GpuVertex);
  std::uint64_t vertexOffset = 0, stateOffset = 0;
  if (!s.ring(s.vertices, vertexBytes, sizeof(gpu::GpuVertex), vertexOffset, error) ||
      !s.ring(s.uniforms, kPixelStateBytes, D3D12_CONSTANT_BUFFER_DATA_PLACEMENT_ALIGNMENT, stateOffset, error)) return false;
  std::memcpy(s.vertices.mapped + vertexOffset, batch.vertices->data(), static_cast<std::size_t>(vertexBytes));
  gpu::GpuPixelState state = shader_state(batch);
  std::memcpy(s.uniforms.mapped + stateOffset, state.fields, sizeof state.fields);

  // Spec 8.8: the batch samples the target it draws into, where it draws: it samples a copy taken before it.
  if (batch.selfCopy && !paletted) {
    Image *copy = s.self_copy_image(*texture, error);
    if (!copy) return false;
    const RasterScale sc = texture->scale;
    const std::int32_t left = std::max(batch.copyX0, 0), top = std::max(batch.copyY0, 0);
    const std::int32_t right = std::min(batch.copyX1 + 1, static_cast<std::int32_t>(texture->nativeWidth));
    const std::int32_t bottom = std::min(batch.copyY1 + 1, static_cast<std::int32_t>(texture->nativeHeight));
    if (right > left && bottom > top) {
      s.touch("self copy", {Use(texture)}, {Use(copy)});
      const std::uint32_t x0 = static_cast<std::uint32_t>(sc.First(left)), y0 = static_cast<std::uint32_t>(sc.First(top));
      const std::uint32_t x1 = static_cast<std::uint32_t>(sc.First(right)), y1 = static_cast<std::uint32_t>(sc.First(bottom));
      s.copy_rect(*texture, *copy, x0, y0, x1, y1);
      s.prof_end();
      s.stats.selfCopies++;
      s.stats.selfCopyPixels += std::uint64_t{x1 - x0} * (y1 - y0);
    }
    texture = copy;
  }

  const std::uint32_t pushTexScale = tex_scale_word(batch, frame->scale, texture->scale);
  ID3D12PipelineState *ropPipeline = nullptr;
  std::uint32_t ropWord = 0;
  if (s.ropOn && (batch.scanmsk & 2u) == 0) {  // IN-481
    const bool depthAttachable = depth != frame && texture != depth && depth->width == frame->width && depth->height == frame->height;
    ropWord = rop_word_of_batch(batch, state, s.ropBlend, texture == frame, depthAttachable);
    ropPipeline = s.word_pipeline(state.fields, pushTexScale, ropWord);
  }
  const RasterScale sc = frame->scale;
  const float shift = frame->scale == s.scale ? s.shift : 1.0f;
  const std::int32_t limitX = static_cast<std::int32_t>(std::min(frame->width, s.scale.AtLeast1x().Size(2048u)));
  const std::int32_t limitY = static_cast<std::int32_t>(std::min(frame->height, s.scale.AtLeast1x().Size(2048u)));

  // IN-442 and IN-494: a constant fill of rectangles as dispatches, or as clears when it is the whole target.
  if (batch.constantFill && s.computeFills && (!(ropPipeline && s.ropFills) || s.clearWhole)) {
    const gpu::GpuVertex &v0 = (*batch.vertices)[batch.draws->front().first];
    std::vector<FillRect> &rects = s.fillRects;
    const bool eligible = constant_fill_rects(batch, sc, shift, limitX, limitY, rects);
    if (eligible && s.clearWhole) {
      std::uint64_t covered = 0;
      for (const FillRect &r : rects) covered += static_cast<std::uint64_t>(r.x1 - r.x0) * static_cast<std::uint64_t>(r.y1 - r.y0);
      const bool whole = covered == std::uint64_t{frame->width} * frame->height;
      const WholeClearPlan plan = PlanWholeClear(whole_clear_fields(state), depth != frame && depth->width == frame->width && depth->height == frame->height, s.clearTopZero);
      const bool alphaGone = s.profile.skip_alpha_only_fills && state.fields[g::Fbmsk] == 0x00FFFFFFu &&
                             frame->nativeWidth >= s.profile.alpha_only_fill_min_width;
      if (whole && plan.plain && alphaGone && !plan.depthClearable) {
        s.stats.batches++;
        return true;
      }
      if (whole && plan.plain && (plan.wholeWords || plan.depthClearable)) {
        s.touch("clear", {Use(frame), Use(depth)}, {Use(frame), Use(depth)});
        if (plan.wholeWords) s.clear_words(*frame, colour_word(v0));
        if (plan.depthClearable) s.clear_words(*depth, std::min(v0.z, batch.zMax));
        s.prof_end();
        s.stats.wholeClears++;
        if (plan.wholeWords || !plan.writesFrame || alphaGone) {
          s.stats.batches++;
          return true;
        }
        state.fields[g::Ztest] = 0;  // only some lanes of the frame are left, with no depth
        std::memcpy(s.uniforms.mapped + stateOffset, state.fields, sizeof state.fields);
        ropWord = ropPipeline ? rop_word(state.fields, s.ropBlend) : 0u;
        ropPipeline = s.word_pipeline(state.fields, pushTexScale, ropWord);
      }
    }
    if (eligible && !(ropPipeline && s.ropFills)) {
      std::uint64_t fillState = 0;
      if (!s.ring(s.staging, sizeof state.fields, 256, fillState, error)) return false;
      std::memcpy(s.staging.mapped + fillState, state.fields, sizeof state.fields);
      s.touch("fill", {Use(frame), Use(depth)}, {Use(frame), Use(depth)});
      for (const FillRect &r : rects) {  // disjoint: no barrier between them
        const std::uint32_t push[9] = {static_cast<std::uint32_t>(r.x0), static_cast<std::uint32_t>(r.y0), static_cast<std::uint32_t>(r.x1),
                                       static_cast<std::uint32_t>(r.y1), colour_word(v0), v0.z, batch.zMax, sc.Above1x() ? 3u : 0u, sc.Ceil()};
        s.kernel(s.fillKernel.Get(), push, 9, s.staging.address + fillState, s.later.address, *frame, *depth, *frame);
        s.groups(static_cast<std::uint32_t>(r.x1 - r.x0), static_cast<std::uint32_t>(r.y1 - r.y0));
        s.stats.fillPixels += static_cast<std::uint64_t>(r.x1 - r.x0) * static_cast<std::uint64_t>(r.y1 - r.y0);
      }
      s.prof_end();
      s.stats.computeFills++;
      s.stats.batches++;
      return true;
    }
  }

  Impl::DeferredDraw record;
  const Image *bindings[5] = {frame, depth, texels, texture, depth};
  for (std::size_t i = 0; i < 5; ++i) record.images[i] = bindings[i]->descriptor;
  record.state = stateOffset;
  record.baseVertex = static_cast<std::uint32_t>(vertexOffset / sizeof(gpu::GpuVertex));
  record.width = frame->width;
  record.height = frame->height;
  draw_push(batch, frame->width, frame->height, sc, shift, pushTexScale, record.push);
  record.textureFromTarget = batch.texture != kNoImage;
  if (batch.texture != kNoImage) {  // IN-541
    if (const Image *sampled = s.image_of(batch.texture)) record.sampledSerial = sampled->serial;
  }
  const DepthUse use = depth_use(state);  // IN-492
  record.peeksDepth = use.peeks && depth != frame ? depth->serial : 0;
  record.lowersDepth = use.lowers ? depth->serial : 0;
  record.frameSerial = frame->serial;
  record.depthWriteSerial = use.writes ? depth->serial : 0;
  if (s.profiling) {
    char label[160];
    const auto &f = batch.state.fields;
    std::snprintf(label, sizeof label, "draw %ux%u rop=%u topo=%u tex=%s blend=%u ztst=%u zmsk=%u ate=%u", frame->width, frame->height, ropPipeline ? 1u : 0u,
                  static_cast<unsigned>(batch.draws->front().topology),
                  batch.texture != kNoImage ? "target" : batch.memoryTexture != kNoImage ? (paletted ? "indexed" : "memory") : "-", f[g::BlendOn],
                  f[g::Ztest] ? f[g::Ztst] : 0u, f[g::Zmsk], f[g::Ate]);
    record.profileLabel = label;
  }
  record.firstCommand = static_cast<std::uint32_t>(s.deferredCommands.size());
  const std::uint32_t vertexCount = static_cast<std::uint32_t>(batch.vertices->size());
  if (ropPipeline) {
    record.rop = true;
    if (rop_frame_mask(ropWord) != 0) record.ropFrame = frame->image, record.ropFrameView = frame->descriptor;
    if (rop_depth_mask(ropWord) != 0) record.ropDepth = depth->image, record.ropDepthView = depth->descriptor;
    s.stats.ropBatches++;
  }
  bool oneDraw = s.ordered || record.rop;
  for (const gpu::GpuDraw &draw : *batch.draws) oneDraw = oneDraw && draw.topology == gpu::GpuTopology::Triangles;
  if (oneDraw) {
    std::int32_t x0 = INT32_MAX, y0 = INT32_MAX, x1 = INT32_MIN, y1 = INT32_MIN;
    std::uint32_t first = UINT32_MAX, end = 0;
    for (const gpu::GpuDraw &draw : *batch.draws) {
      if (draw.count == 0 || draw.first + draw.count > vertexCount) continue;
      std::int32_t a, b, c, d;
      draw_bounds(draw, a, b, c, d);
      x0 = std::min(x0, a), y0 = std::min(y0, b), x1 = std::max(x1, c), y1 = std::max(y1, d);
      first = std::min(first, draw.first);
      end = std::max(end, draw.first + draw.count);
    }
    Impl::DeferredCommand command;
    if (end > first && scissor_rect(sc, limitX, limitY, x0, y0, x1, y1, command.scissor)) {
      command.pipeline = ropPipeline;
      // IN-496: a batch over much of the target whose triangles share no pixel needs no order inside one.
      if (!record.rop && s.ordered && s.plainDisjoint && batch.draws->size() <= 64u &&
          covers_much_of_target(x0, y0, x1, y1, sc, frame->width, frame->height, s.plainPercent) && batch_is_disjoint(batch, s.disjointGroup)) {
        // G6: here the road sheen's early out (IN-503) draws another picture than the generic core does (hw_core2_effect_toggles,
        // since G5; Vulkan is exact). Until that is understood the batch takes the plain variant, which is exact.
        constexpr bool sheen = false;
        command.pipeline = s.word_pipeline(state.fields, record.push[7], sheen ? kPlainEffectWord : kPlainWord);
        if (command.pipeline) {
          record.plain = true;
          s.stats.plainBatches++;
          if (sheen) s.stats.sheensEarly++;
        }
      }
      if (!command.pipeline) command.pipeline = s.triangle_pipeline(state.fields, record.push[7]);
      command.first = first;
      command.count = end - first;
      s.deferredCommands.push_back(command);
    }
  } else {
    // IN-466, IN-471: without ordered views a primitive waits only for earlier ones it may share a pixel with.
    std::vector<PrimitiveShape> &group = s.disjointGroup;
    if (s.ordered || record.textureFromTarget || s.deferred.empty() || s.deferred.back().rop || s.disjointFrame != frame->serial ||
        s.disjointDepth != depth->serial) {
      group.clear();
    }
    s.disjointFrame = frame->serial;
    s.disjointDepth = depth->serial;
    std::array<PrimitiveShape, 2> shapes;
    ID3D12PipelineState *const trianglePipeline = s.ordered ? s.triangles.Get() : s.triangle_pipeline(state.fields, record.push[7]);
    for (const gpu::GpuDraw &draw : *batch.draws) {
      if (draw.count == 0 || draw.first + draw.count > vertexCount) continue;
      std::int32_t a, b, c, d;
      draw_bounds(draw, a, b, c, d);
      Impl::DeferredCommand command;
      if (!scissor_rect(sc, limitX, limitY, a, b, c, d, command.scissor)) continue;
      command.topology = draw.topology;
      command.pipeline = draw.topology == gpu::GpuTopology::Points ? s.points.Get() : draw.topology == gpu::GpuTopology::Lines ? s.lines.Get() : trianglePipeline;
      command.first = draw.first;
      command.count = draw.count;
      command.barrierFirst = true;
      if (s.groupDisjoint) command.barrierFirst = waits_for_group(group, shapes, shapes_of_draw(batch, draw, shapes));
      if (draw.topology == gpu::GpuTopology::Points) {
        s.stats.points += draw.count;
        s.stats.pointQuads += draw.count;
      }
      // No wait and the next vertices of the same pipeline: the same draw, under both scissors.
      if (!command.barrierFirst && s.deferredCommands.size() > record.firstCommand) {
        Impl::DeferredCommand &previous = s.deferredCommands.back();
        if (previous.pipeline == command.pipeline && previous.first + previous.count == command.first) {
          unite_scissors(previous.scissor, command.scissor);
          previous.count += command.count;
          continue;
        }
      }
      s.deferredCommands.push_back(command);
    }
  }
  record.commandCount = static_cast<std::uint32_t>(s.deferredCommands.size()) - record.firstCommand;

  // IN-419: the batch reads its textures (their palette rows) and reads and writes its frame and depth.
  const Use textureUse = paletted ? Use(texture, static_cast<std::uint32_t>(batch.paletteRow)) : Use(texture);
  for (const Use &read : {Use(texels), textureUse, Use(frame), Use(depth)}) s.drawReads.add(read.serial, read.region);
  if (paletted && batch.segmentPaletteRows) {  // TASK-168
    for (const std::int32_t row : *batch.segmentPaletteRows) s.drawReads.add(texture->serial, static_cast<std::uint32_t>(row));
  }
  for (const Use &write : {Use(frame), Use(depth)}) s.drawWrites.add(write.serial, write.region);
  s.deferred.push_back(std::move(record));
  s.stats.batches++;
  const bool afterWait = s.afterWait;
  const std::uint32_t every = afterWait ? s.submitAfterWait : s.submitEvery;
  if (every != 0 && ++s.batchesSinceSubmit >= every) {
    if (!s.submit(false, error)) return false;
    s.stats.midFrameSubmissions++;
    if (afterWait) s.stats.afterWaitSubmissions++;
  }
  return true;
}

bool GpuDx12::UploadGlm(const std::uint8_t *memory, const std::vector<std::pair<std::uint32_t, std::uint32_t>> &ranges, std::string &error) {
  Impl &s = *impl_;
  if (ranges.empty()) return true;
  if (!s.begin_recording(error)) return false;
  struct Copy { std::uint64_t from; std::uint32_t to, size; };
  std::vector<Copy> copies;
  copies.reserve(ranges.size());
  GlmPages written;  // IN-464
  for (const auto &[offset, size] : ranges) {
    if (size == 0 || std::uint64_t{offset} + size > kGlmBytes) continue;
    std::uint64_t at = 0;
    if (!s.ring(s.staging, size, 16, at, error)) return false;
    std::memcpy(s.staging.mapped + at, memory + offset, size);
    copies.push_back({at, offset, size});
    written.merge(glm_pages_of_blocks(s.glmPages, offset / 256u, (offset + size - 1u) / 256u - offset / 256u + 1u));
  }
  s.touch("glm upload", {}, {}, 0, Impl::kGlmBuffer, nullptr, &written);
  for (const Copy &copy : copies) s.cmd->CopyBufferRegion(s.glm.buffer, copy.to, s.staging.buffer, copy.from, copy.size);
  s.prof_end();
  return true;
}

void GpuDx12::SetDecodeWindow(const std::uint8_t *memory, std::uint32_t firstPage, std::uint32_t pageCount) {
  impl_->windowMemory = memory;
  impl_->windowFirstPage = firstPage;
  impl_->windowPages = pageCount;
}

bool GpuDx12::DecodeTexture(ImageId id, std::uint32_t bp, std::uint32_t bw, std::uint32_t psm, std::uint32_t width, std::uint32_t height,
                            const std::uint32_t *palette, std::string &error, std::uint32_t originX, std::uint32_t originY) {
  Impl &s = *impl_;
  const Image *image = s.image_of(id);
  if (!image || originX + width > image->width || originY + height > image->height) {
    error = "CORE2 texture decode outside its image";
    return false;
  }
  if (!s.begin_recording(error)) return false;
  D3D12_GPU_VIRTUAL_ADDRESS glmAt = 0;
  std::uint32_t push[22] = {bp, bw, psm, width, height, palette ? 1u : 0u};
  push[12] = originX;  // IN-428
  push[13] = originY;
  std::uint64_t paletteOffset = 0;
  if (!s.bind_window(glmAt, push[20], push[21], error) || !s.ring(s.staging, 256 * 4, 256, paletteOffset, error)) return false;
  if (palette) std::memcpy(s.staging.mapped + paletteOffset, palette, 256 * 4);
  const GlmPages pages = glm_pages_of_rect(s.glmPages, bp, bw, psm, 0, 0, static_cast<std::int32_t>(width) - 1, static_cast<std::int32_t>(height) - 1);
  s.touch("decode", {}, {Use(image)}, push[21] != 0 ? 0u : Impl::kGlmBuffer, 0, &pages);
  s.decode_kernel(s.decodeKernel.Get(), push, 22, glmAt, s.glmTables.address, s.staging.address + paletteOffset, *image);
  s.groups(width, height);
  s.prof_end();
  s.stats.atlasUploads++;
  return true;
}

bool GpuDx12::DecodeTextureGpuClut(ImageId id, std::uint32_t bp, std::uint32_t bw, std::uint32_t psm, std::uint32_t width, std::uint32_t height,
                                   const GpuPalette &palette, std::string &error, std::uint32_t originX, std::uint32_t originY) {
  Impl &s = *impl_;
  const Image *image = s.image_of(id);
  if (!image || originX + width > image->width || originY + height > image->height) {
    error = "CORE2 texture decode outside its image";
    return false;
  }
  if (!s.begin_recording(error)) return false;
  D3D12_GPU_VIRTUAL_ADDRESS glmAt = 0;
  std::uint32_t push[22] = {bp, bw, psm, width, height, 2u, 0u, palette.cpsm, palette.csa,
                            static_cast<std::uint32_t>(palette.texa & 0xFFu),          // TEXA.TA0
                            static_cast<std::uint32_t>((palette.texa >> 32) & 0xFFu),  // TEXA.TA1
                            static_cast<std::uint32_t>((palette.texa >> 15) & 1u),     // TEXA.AEM
                            originX, originY};
  if (!s.bind_window(glmAt, push[20], push[21], error)) return false;
  const GlmPages pages = glm_pages_of_rect(s.glmPages, bp, bw, psm, 0, 0, static_cast<std::int32_t>(width) - 1, static_cast<std::int32_t>(height) - 1);
  s.touch("decode gpu clut", {}, {Use(image)}, (push[21] != 0 ? 0u : Impl::kGlmBuffer) | Impl::kClutBuffer, 0, &pages);
  s.decode_kernel(s.decodeKernel.Get(), push, 22, glmAt, s.glmTables.address, s.glmTables.address, *image);
  s.groups(width, height);
  s.prof_end();
  s.stats.atlasUploads++;
  return true;
}

bool GpuDx12::PaletteRowFromGpuClut(ImageId palettes, std::uint32_t row, std::uint32_t psm, const GpuPalette &palette, std::string &error) {
  Impl &s = *impl_;
  const Image *image = s.image_of(palettes);
  if (!image || image->width < 256 || row >= image->height) {
    error = "CORE2 palette row outside the palette image";
    return false;
  }
  if (!s.begin_recording(error)) return false;
  s.touch("palette row", {Use(image, row)}, {Use(image, row)}, Impl::kClutBuffer);
  const std::uint32_t push[22] = {0, 0, psm, 256, 1, 5u, 0, palette.cpsm, palette.csa, static_cast<std::uint32_t>(palette.texa & 0xFFu),
                                  static_cast<std::uint32_t>((palette.texa >> 32) & 0xFFu), static_cast<std::uint32_t>((palette.texa >> 15) & 1u), 0, row};
  s.decode_kernel(s.decodeKernel.Get(), push, 22, s.glm.address, s.glmTables.address, s.glmTables.address, *image);
  s.cmd->Dispatch(32, 1, 1);
  s.prof_end();
  s.stats.paletteRows++;
  return true;
}

bool GpuDx12::ClutFromTarget(ImageId target, const ClutTargetLoad &load, std::string &error) {
  Impl &s = *impl_;
  const Image *image = s.image_of(target);
  if (!image) {
    error = "CORE2 CLUT load from a target image that does not exist";
    return false;
  }
  if (!s.begin_recording(error)) return false;
  const GlmPages pages = load.csm == 0 ? glm_pages_of_blocks(s.glmPages, load.cbp & ~31u, 64u) : GlmPages::all();
  s.touch("clut from target", {Use(image)}, {}, Impl::kGlmBuffer, Impl::kClutBuffer, &pages);
  const std::uint32_t push[18] = {load.cbp, load.cpsm, load.csm, load.csa, load.eightBit ? 1u : 0u, load.cbw, load.cou, load.cov, load.tbp, load.tbw,
                                  image->nativeWidth, image->nativeHeight, static_cast<std::uint32_t>(load.heldX0), static_cast<std::uint32_t>(load.heldY0),
                                  static_cast<std::uint32_t>(load.heldX1), static_cast<std::uint32_t>(load.heldY1), load.fullWord ? 1u : 0u,
                                  FloatBits(image->scale.Value())};
  s.decode_kernel(s.clutTargetKernel.Get(), push, 18, s.glm.address, s.glmTables.address, s.inverseCt32.address, *image);
  s.cmd->Dispatch(4, 1, 1);
  s.prof_end();
  s.stats.clutTargetLoads++;
  return true;
}

bool GpuDx12::MaterializeTarget(ImageId id, std::uint32_t psm, std::uint32_t tbp, std::uint32_t tbw, std::int32_t x0, std::int32_t y0, std::int32_t x1,
                                std::int32_t y1, bool fullWord, std::string &error) {
  Impl &s = *impl_;
  const Image *image = s.image_of(id);
  if (!image || x0 < 0 || y0 < 0 || x1 < x0 || y1 < y0) {
    error = "CORE2 GLM write of an image or rectangle that does not exist";
    return false;
  }
  if (!s.begin_recording(error)) return false;
  const GlmPages pages = glm_pages_of_rect(s.glmPages, tbp, tbw, psm, x0, y0, x1, y1);
  s.touch("glm write (target)", {Use(image)}, {}, Impl::kGlmBuffer, Impl::kGlmBuffer, &pages, &pages);
  const std::uint32_t width = static_cast<std::uint32_t>(x1 - x0 + 1), height = static_cast<std::uint32_t>(y1 - y0 + 1);
  const std::uint32_t push[9] = {tbp, tbw, static_cast<std::uint32_t>(x0), static_cast<std::uint32_t>(y0), width, height, fullWord ? 1u : 0u,
                                 FloatBits(image->scale.Value()), psm};
  s.decode_kernel(s.materializeKernel.Get(), push, 9, s.glmTables.address, s.glmTables.address, s.glmTables.address, *image);
  s.groups(width, height);
  s.prof_end();
  s.stats.materializations++;
  return true;
}

bool GpuDx12::WriteClut(std::uint32_t first, std::uint32_t count, const std::uint16_t *halfwords, std::string &error) {
  Impl &s = *impl_;
  if (count == 0) return true;
  if (first + count > 512) {
    error = "CORE2 GPU CLUT write past its 512 halfwords";
    return false;
  }
  if (!s.begin_recording(error)) return false;
  std::uint64_t offset = 0;
  if (!s.ring(s.staging, count * 4u, 16, offset, error)) return false;
  auto *values = reinterpret_cast<std::uint32_t *>(s.staging.mapped + offset);
  for (std::uint32_t i = 0; i < count; ++i) values[i] = halfwords[first + i];
  s.touch("clut write", {}, {}, 0, Impl::kClutBuffer);
  s.cmd->CopyBufferRegion(s.clut.buffer, first * 4u, s.staging.buffer, offset, count * 4u);
  s.prof_end();
  s.stats.clutWrites++;
  return true;
}

bool GpuDx12::ReadClut(std::uint16_t halfwords[512], std::string &error) {
  Impl &s = *impl_;
  if (!s.begin_recording(error)) return false;
  s.drain_for("host read");
  s.cmd->CopyBufferRegion(s.readback.buffer, 0, s.clut.buffer, 0, 512 * 4);
  if (!s.submit(true, error)) return false;
  const auto *values = reinterpret_cast<const std::uint32_t *>(s.readback.mapped);
  for (std::uint32_t i = 0; i < 512; ++i) halfwords[i] = static_cast<std::uint16_t>(values[i]);
  s.stats.clutReads++;
  return true;
}

bool GpuDx12::PatchFromGlm(ImageId id, std::uint32_t bp, std::uint32_t bw, std::uint32_t psm, std::int32_t x0, std::int32_t y0, std::int32_t x1,
                           std::int32_t y1, std::uint32_t mask, std::string &error) {
  Impl &s = *impl_;
  const Image *image = s.image_of(id);
  if (!image || x0 < 0 || y0 < 0 || x1 < x0 || y1 < y0) {
    error = "CORE2 GLM patch of an image or rectangle that does not exist";
    return false;
  }
  if (!s.begin_recording(error)) return false;
  const GlmPages pages = glm_pages_of_rect(s.glmPages, bp, bw, psm, x0, y0, x1, y1);
  s.touch("dirty patch", {Use(image)}, {Use(image)}, Impl::kGlmBuffer, 0, &pages);
  const std::uint32_t width = static_cast<std::uint32_t>(x1 - x0 + 1), height = static_cast<std::uint32_t>(y1 - y0 + 1);
  const std::uint32_t push[9] = {bp, bw, psm, static_cast<std::uint32_t>(x0), static_cast<std::uint32_t>(y0), width, height, image->scale.Q(), mask};
  s.decode_kernel(s.patchGlmKernel.Get(), push, 9, s.glm.address, s.glmTables.address, s.glmTables.address, *image);
  s.groups(image->scale.Size(push[3] + width) - image->scale.Size(push[3]), image->scale.Size(push[4] + height) - image->scale.Size(push[4]));
  s.prof_end();
  s.stats.patches++;
  return true;
}

bool GpuDx12::Patch(ImageId id, std::int32_t x0, std::int32_t y0, std::int32_t x1, std::int32_t y1, const std::vector<std::uint32_t> &words,
                    std::uint32_t mask, std::string &error) {
  Impl &s = *impl_;
  const Image *image = s.image_of(id);
  if (!image) {
    error = "CORE2 patches an image that does not exist";
    return false;
  }
  const std::uint32_t width = static_cast<std::uint32_t>(x1 - x0 + 1), height = static_cast<std::uint32_t>(y1 - y0 + 1);
  if (x0 < 0 || y0 < 0 || x1 < x0 || y1 < y0 || words.size() != std::size_t{width} * height * (mask == 0u ? 2u : 1u)) {
    error = "CORE2 patch rectangle and words do not match";
    return false;
  }
  if (!s.begin_recording(error)) return false;
  std::uint64_t offset = 0;
  if (!s.ring(s.staging, words.size() * 4u, 256, offset, error)) return false;
  std::memcpy(s.staging.mapped + offset, words.data(), words.size() * 4u);
  const std::uint32_t region = y0 == y1 ? static_cast<std::uint32_t>(y0) : kWholeImage;
  s.touch("patch (cpu words)", {Use(image, region)}, {Use(image, region)});
  const std::uint32_t push[7] = {0u, static_cast<std::uint32_t>(x0), static_cast<std::uint32_t>(y0), width, height, image->scale.Q(), mask};
  s.kernel(s.patchKernel.Get(), push, 7, s.staging.address + offset, s.later.address, *image, *image, *image);
  s.groups(image->scale.Size(push[1] + width) - image->scale.Size(push[1]), image->scale.Size(push[2] + height) - image->scale.Size(push[2]));
  s.prof_end();
  s.stats.patches++;
  return true;
}

bool GpuDx12::Reduce(ImageId id, std::int32_t x0, std::int32_t y0, std::int32_t x1, std::int32_t y1, std::vector<std::uint32_t> &words, std::string &error) {
  std::vector<std::vector<std::uint32_t>> results;
  ReduceRequest request;
  request.id = id;
  request.x0 = x0, request.y0 = y0, request.x1 = x1, request.y1 = y1;
  if (!ReduceMany({request}, results, error)) {
    if (error.empty()) error = "CORE2 reduction larger than the readback buffer";
    return false;
  }
  words = std::move(results[0]);
  return true;
}

bool GpuDx12::ReduceMany(const std::vector<ReduceRequest> &requests, std::vector<std::vector<std::uint32_t>> &words, std::string &error) {
  Impl &s = *impl_;
  error.clear();
  std::vector<std::uint64_t> offsets;
  std::uint64_t total = 0;
  for (const ReduceRequest &r : requests) {
    if (!s.image_of(r.id) || r.x0 < 0 || r.y0 < 0 || r.x1 < r.x0 || r.y1 < r.y0) {
      error = "CORE2 reduces an image or rectangle that does not exist";
      return false;
    }
    total = (total + 255u) / 256u * 256u;
    offsets.push_back(total);
    total += static_cast<std::uint64_t>(r.x1 - r.x0 + 1) * static_cast<std::uint64_t>(r.y1 - r.y0 + 1) * 4u;
  }
  if (total > s.readbackBytes) return false;  // empty error: reduce one by one
  if (!s.begin_recording(error)) return false;
  s.drain_for("host read");
  for (std::size_t i = 0; i < requests.size(); ++i) {  // distinct ranges of the buffer: no barrier between them
    const ReduceRequest &r = requests[i];
    s.reduce(*s.image_of(r.id), r.x0, r.y0, static_cast<std::uint32_t>(r.x1 - r.x0 + 1), static_cast<std::uint32_t>(r.y1 - r.y0 + 1),
             s.readback.address + offsets[i]);
    s.stats.reductions++;
  }
  s.full_barrier();
  if (!s.submit(true, error)) return false;
  words.resize(requests.size());
  for (std::size_t i = 0; i < requests.size(); ++i) {
    const ReduceRequest &r = requests[i];
    words[i].resize(static_cast<std::size_t>(r.x1 - r.x0 + 1) * static_cast<std::size_t>(r.y1 - r.y0 + 1));
    std::memcpy(words[i].data(), s.readback.mapped + offsets[i], words[i].size() * 4u);
  }
  return true;
}

bool GpuDx12::ReduceLater(ImageId id, std::int32_t x0, std::int32_t y0, std::int32_t x1, std::int32_t y1, std::uint32_t &ticket, std::string &error) {
  Impl &s = *impl_;
  error.clear();
  const Image *image = s.image_of(id);
  if (!image || x0 < 0 || y0 < 0 || x1 < x0 || y1 < y0) {
    error = "CORE2 reduces an image or rectangle that does not exist";
    return false;
  }
  const std::uint32_t width = static_cast<std::uint32_t>(x1 - x0 + 1), height = static_cast<std::uint32_t>(y1 - y0 + 1);
  if (std::uint64_t{width} * height > Impl::kLaterWords) return false;
  const std::uint32_t index = s.laterNext;
  if (s.laterReduces[index].serial != 0) {  // its last result was never taken
    std::vector<std::uint32_t> unused;
    if (!TakeReduced(index, unused, error)) return false;
  }
  if (!s.begin_recording(error)) return false;
  s.drain_for("later read");
  s.reduce(*image, x0, y0, width, height, s.later.address + std::uint64_t{index} * Impl::kLaterWords * 4u);
  s.full_barrier();
  s.stats.reductions++;
  s.stats.laterReductions++;
  s.laterReduces[index] = {s.submitCount + 1u, width * height};  // the recording in progress
  s.laterNext = (index + 1u) % Impl::kLaterSlots;
  ticket = index;
  return true;
}

bool GpuDx12::StoreLater(ImageId id, std::int32_t x0, std::int32_t y0, std::int32_t x1, std::int32_t y1, std::string &error) {
  Impl &s = *impl_;
  error.clear();
  const Image *image = s.image_of(id);
  const std::uint32_t width = static_cast<std::uint32_t>(x1 - x0 + 1), height = static_cast<std::uint32_t>(y1 - y0 + 1);
  if (!image || x0 < 0 || y0 < 0 || x1 < x0 || y1 < y0 || std::uint64_t{width} * height > kStoreWords) {
    error = "CORE2 stores an image or rectangle that does not exist or is too large";
    return false;
  }
  if (!s.begin_recording(error)) return false;
  s.drain_for("store later");
  s.reduce(*image, x0, y0, width, height, s.storeLater.address);
  s.full_barrier();
  s.stats.reductions++;
  s.storeResult = {s.submitCount + 1u, width * height};
  return true;
}

bool GpuDx12::TakeStore(std::vector<std::uint32_t> &words, std::string &error) {
  Impl &s = *impl_;
  error.clear();
  if (s.storeResult.serial == 0) {
    error = "CORE2 has no stored rectangle";
    return false;
  }
  if (s.storeResult.serial > s.submitCount && !s.submit(false, error)) return false;
  for (std::uint32_t i = 0; i < s.slotCount; ++i) {
    if (s.slots[i].serial == s.storeResult.serial && !s.wait_slot(i, error)) return false;
  }
  words.resize(s.storeResult.count);
  std::memcpy(words.data(), s.storeLater.mapped, std::size_t{s.storeResult.count} * 4u);
  s.storeResult.serial = 0;
  return true;
}

bool GpuDx12::TakeReduced(std::uint32_t ticket, std::vector<std::uint32_t> &words, std::string &error) {
  Impl &s = *impl_;
  error.clear();
  if (ticket >= Impl::kLaterSlots || s.laterReduces[ticket].serial == 0) return false;
  Impl::LaterReduce &result = s.laterReduces[ticket];
  bool done = false;
  if (result.serial > s.submitCount || !s.completed(result.serial, done, error) || !done) return false;
  words.resize(result.count);
  std::memcpy(words.data(), s.later.mapped + std::size_t{ticket} * Impl::kLaterWords * 4u, std::size_t{result.count} * 4u);
  result.serial = 0;
  return true;
}

bool GpuDx12::Tone(ImageId id, std::uint32_t nativeWidth, std::uint32_t nativeHeight, const std::uint32_t palette[256], std::string &error) {
  Impl &s = *impl_;
  const Image *image = s.image_of(id);
  if (!image) {
    error = "CORE2 tone pass on an image that does not exist";
    return false;
  }
  if (!s.begin_recording(error)) return false;
  std::uint64_t offset = 0;
  if (!s.ring(s.staging, 256 * 4, 256, offset, error)) return false;
  std::memcpy(s.staging.mapped + offset, palette, 256 * 4);
  s.touch("tone", {Use(image)}, {Use(image)});
  const std::uint32_t push[2] = {image->scale.Size(std::min(nativeWidth, image->nativeWidth)), image->scale.Size(std::min(nativeHeight, image->nativeHeight))};
  s.kernel(s.toneKernel.Get(), push, 2, s.staging.address + offset, s.later.address, *image, *image, *image);
  s.groups(push[0], push[1]);
  s.prof_end();
  s.stats.tones++;
  return true;
}

bool GpuDx12::Compose(const std::uint32_t words[28], ImageId sourceA, ImageId sourceB, std::uint32_t outWidth, std::uint32_t outHeight, std::string &error) {
  Impl &s = *impl_;
  if (outWidth == 0 || outHeight == 0) {
    error = "CORE2 compose of an empty display";
    return false;
  }
  if (!s.begin_recording(error)) return false;
  if (!s.post_image(s.display, outWidth, outHeight, error)) return false;
  const Image *a = s.image_of(sourceA), *b = s.image_of(sourceB);
  s.touch("compose", {Use(a ? a : &s.atlas), Use(b ? b : &s.atlas)}, {Use(&s.display)});
  s.kernel(s.composeKernel.Get(), words, 28, s.staging.address, s.later.address, a ? *a : s.atlas, b ? *b : s.atlas, s.display);
  s.groups(outWidth, outHeight);
  s.prof_end();
  s.stats.composes++;
  return true;
}

std::uint64_t GpuDx12::DisplayImage() const { return reinterpret_cast<std::uint64_t>(impl_->display.image); }
std::uint64_t GpuDx12::FxaaImage() const { return reinterpret_cast<std::uint64_t>(impl_->fxaa.image); }
std::uint64_t GpuDx12::PresentImage() const { return reinterpret_cast<std::uint64_t>(impl_->presentOut.image); }

bool GpuDx12::Deinterlace(const gpu::GpuDrawer::DeinterlaceStep &step, std::string &error) {
  Impl &s = *impl_;
  if (step.width == 0 || step.height == 0 || step.width > s.display.width || step.height > s.display.height ||
      step.current >= gpu::kGpuDeinterlaceHistory || step.mode < 2 || step.mode > 6) {
    error = "CORE2 deinterlace outside the display image";
    return false;
  }
  if (!s.begin_recording(error)) return false;
  if (s.slots[s.slot].transient + gpu::kGpuDeinterlaceHistory > kTransientPerSlot && (!s.submit(false, error) || !s.begin_recording(error))) return false;
  for (Image &image : s.deinterlaceHistory) {
    if (!s.post_image(image, step.width, step.height, error)) return false;
  }
  if (!s.post_image(s.deinterlaceWoven, step.width, step.height, error) || !s.post_image(s.deinterlaceOutput, step.width, step.height, error)) return false;
  s.drain_for("deinterlace");
  s.copy_rect(s.display, s.deinterlaceHistory[step.current], 0, 0, step.width, step.height);
  s.full_barrier();
  // The shader indexes the history fields: their descriptors together, in this recording's own part of the heap.
  const std::uint32_t first = kImageDescriptors + s.slot * kTransientPerSlot + s.slots[s.slot].transient;
  s.slots[s.slot].transient += gpu::kGpuDeinterlaceHistory;
  for (std::uint32_t i = 0; i < gpu::kGpuDeinterlaceHistory; ++i) s.write_view(s.deinterlaceHistory[i].image, s.view_cpu(first + i));
  s.use_compute(s.deinterlaceRoot.Get(), s.deinterlaceKernel.Get());
  s.cmd->SetComputeRootDescriptorTable(1, s.view_gpu(first));
  s.cmd->SetComputeRootDescriptorTable(2, s.view_gpu(s.deinterlaceWoven.descriptor));
  s.cmd->SetComputeRootDescriptorTable(3, s.view_gpu(s.deinterlaceOutput.descriptor));
  s.cmd->SetComputeRootDescriptorTable(4, s.view_gpu(s.display.descriptor));
  const auto dispatch = [&](std::uint32_t mode) {
    const std::uint32_t push[14] = {mode, step.width, step.height, s.scale.Ceil(), step.rowParity, step.field, step.current, step.previousSame,
                                    step.previousOther, step.haveOutput ? 1u : 0u, step.thresholdPermille, step.initWoven ? 1u : 0u, step.rowStep,
                                    step.olderOther};
    s.cmd->SetComputeRoot32BitConstants(0, 14, push, 0);
    s.groups(step.width, step.height);
    s.full_barrier();
  };
  if (step.mode == 2 || step.mode == 3) dispatch(1);  // the weave update first
  dispatch(step.mode);
  if (step.mode >= 5) {
    s.copy_rect(s.display, s.deinterlaceOutput, 0, 0, step.width, step.height);
    s.full_barrier();
  }
  s.stats.deinterlaces++;
  return true;
}

bool GpuDx12::Fxaa(std::uint32_t width, std::uint32_t height, std::string &error) {
  Impl &s = *impl_;
  if (width == 0 || height == 0 || width > s.display.width || height > s.display.height) {
    error = "CORE2 FXAA outside the display image";
    return false;
  }
  if (!s.begin_recording(error) || !s.post_image(s.fxaa, s.display.width, s.display.height, error)) return false;
  s.drain_for("fxaa");
  s.use_compute(s.postRoot.Get(), s.fxaaKernel.Get());
  const std::uint32_t push[2] = {width, height};
  s.cmd->SetComputeRoot32BitConstants(0, 2, push, 0);
  s.cmd->SetComputeRootDescriptorTable(1, s.view_gpu(s.display.descriptor));
  s.cmd->SetComputeRootDescriptorTable(2, s.view_gpu(s.fxaa.descriptor));
  s.groups(width, height);
  s.full_barrier();
  s.stats.fxaaFrames++;
  return true;
}

bool GpuDx12::PresentScale(bool fromFxaa, std::uint32_t width, std::uint32_t height, std::uint32_t outWidth, std::uint32_t outHeight, float sharpness, std::uint32_t picture,
                           std::string &error) {
  Impl &s = *impl_;
  Image &source = fromFxaa ? s.fxaa : s.display;
  if (width == 0 || height == 0 || width > source.width || height > source.height || outWidth == 0 || outHeight == 0 || outWidth > kMaxSide ||
      outHeight > kMaxSide) {
    error = "CORE2 presentation resampling outside the display image";
    return false;
  }
  if (!s.begin_recording(error)) return false;
  s.drain_for("present scale");
  const auto pass = [&](std::uint32_t mode, Image &from, std::uint32_t fromWidth, std::uint32_t fromHeight, Image &to, std::uint32_t toWidth,
                        std::uint32_t toHeight) {
    if (!s.post_image(to, toWidth, toHeight, error)) return false;
    s.use_compute(s.postRoot.Get(), s.presentKernel.Get());
    const std::uint32_t push[6] = {fromWidth, fromHeight, toWidth, toHeight, mode, FloatBits(sharpness)};
    s.cmd->SetComputeRoot32BitConstants(0, 6, push, 0);
    s.cmd->SetComputeRootDescriptorTable(1, s.view_gpu(from.descriptor));
    s.cmd->SetComputeRootDescriptorTable(2, s.view_gpu(to.descriptor));
    s.groups(toWidth, toHeight);
    s.full_barrier();
    return true;
  };
  // The passes of IronVKGS: FSR1 EASU to grow (Lanczos-2 by axes to shrink or by request), then RCAS when sharpening.
  const std::uint32_t kHorizontal = 0u | (picture & 0xFFFFu), kVertical = 1u | picture, kIron = 4u | picture;  // `picture`: the shader's upper bits
  constexpr std::uint32_t kEasu = 2, kRcas = 3;
  const bool rcas = sharpness > 0.0f;
  Image *current = &source;
  std::uint32_t cw = width, ch = height;
  const auto next = [&](bool last) -> Image & { return last ? s.presentOut : current == &s.presentA ? s.presentB : s.presentA; };
  static const bool forceLanczos = [] {
    const char *v = Raw(Switch::COREGS_CORE2_PRESENT_FILTER);
    return v != nullptr && std::strcmp(v, "lanczos") == 0;
  }();
  static const bool iron = [] {
    const char *v = Raw(Switch::COREGS_CORE2_PRESENT_FILTER);
    return v != nullptr && std::strcmp(v, "ironscaler") == 0;
  }();
  if (iron && outWidth >= width && outHeight >= height) {
    Image &to = next(!rcas);
    if (!pass(kIron, *current, cw, ch, to, outWidth, outHeight)) return false;
    current = &to;
    cw = outWidth;
    ch = outHeight;
  } else if (!forceLanczos && outWidth >= width && outHeight >= height && (outWidth != width || outHeight != height)) {
    Image &to = next(!rcas);
    if (!pass(kEasu, *current, cw, ch, to, outWidth, outHeight)) return false;
    current = &to;
    cw = outWidth;
    ch = outHeight;
  } else {
    if (outWidth != width) {
      Image &to = next(!rcas && outHeight == height);
      if (!pass(kHorizontal, *current, cw, ch, to, outWidth, ch)) return false;
      current = &to;
      cw = outWidth;
    }
    if (outHeight != height) {
      Image &to = next(!rcas);
      if (!pass(kVertical, *current, cw, ch, to, cw, outHeight)) return false;
      current = &to;
      ch = outHeight;
    }
  }
  if ((rcas || current == &source) && !pass(kRcas, *current, cw, ch, s.presentOut, cw, ch)) return false;
  s.stats.presentScales++;
  return true;
}

bool GpuDx12::ReadDisplay(std::uint32_t width, std::uint32_t height, std::vector<std::uint32_t> &pixels, std::string &error, bool presentScaled, bool fxaa) {
  Impl &s = *impl_;
  const Image &source = presentScaled ? s.presentOut : fxaa ? s.fxaa : s.display;
  width = std::min(width, source.width);
  height = std::min(height, source.height);
  pixels.resize(std::size_t{width} * height);
  return s.read_words(source, width, height, pixels.data(), error);
}

bool GpuDx12::ReadImage(ImageId id, std::uint32_t width, std::uint32_t height, std::vector<std::uint32_t> &words, std::string &error) {
  Impl &s = *impl_;
  const Image *image = s.image_of(id);
  if (!image) {
    error = "CORE2 reads an image that does not exist";
    return false;
  }
  width = std::min(width, image->width);
  height = std::min(height, image->height);
  words.resize(std::size_t{width} * height);
  return s.read_words(*image, width, height, words.data(), error);
}

bool GpuDx12::Submit(bool wait, std::string &error) { return impl_->submit(wait, error); }

bool GpuDx12::ProfileStart(std::string &error) {
  Impl &s = *impl_;
  if (!s.timestamps) return true;
  if (!s.profileHeap) {
    D3D12_QUERY_HEAP_DESC query{};
    query.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
    query.Count = Impl::kProfileQueries;
    D3D12_HEAP_PROPERTIES back{};
    back.Type = D3D12_HEAP_TYPE_READBACK;
    if (!check(s.device->CreateQueryHeap(&query, IID_PPV_ARGS(&s.profileHeap)), "CreateQueryHeap", error) ||
        !s.make_buffer(s.profileResults, query.Count * 8u, back, false, true, error)) return false;
  }
  if (!s.begin_recording(error)) return false;
  s.flush_draws();
  s.profileNext = 0;
  s.profileLabels.clear();
  s.profileOpen = false;
  s.profiling = true;
  return true;
}

bool GpuDx12::ProfileReport(std::string &error) {
  Impl &s = *impl_;
  if (!s.profiling) return true;
  if (!s.begin_recording(error)) return false;
  s.flush_draws();
  s.prof_end();
  s.profiling = false;
  if (s.profileNext != 0) s.cmd->ResolveQueryData(s.profileHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 0, s.profileNext, s.profileResults.buffer, 0);
  if (!s.submit(true, error)) return false;
  struct Kind { double total = 0, longest = 0; std::uint32_t count = 0; };
  std::map<std::string, Kind> kinds;
  const auto *ticks = reinterpret_cast<const std::uint64_t *>(s.profileResults.mapped);
  double total = 0;
  for (std::size_t i = 0; i < s.profileNext / 2u; ++i) {
    const double ms = ticks[2 * i + 1] >= ticks[2 * i] ? static_cast<double>(ticks[2 * i + 1] - ticks[2 * i]) * s.timestampNs / 1.0e6 : 0.0;
    Kind &kind = kinds[s.profileLabels[i]];
    kind.total += ms;
    kind.longest = std::max(kind.longest, ms);
    kind.count++;
    total += ms;
  }
  std::vector<std::pair<double, std::string>> rows;
  for (const auto &[label, kind] : kinds) rows.push_back({kind.total, label});
  std::sort(rows.rbegin(), rows.rend());
  std::fprintf(stderr, "[dx12] gpu profile: %u commands, %.2f ms of isolated GPU time\n", s.profileNext / 2u, total);
  for (std::size_t i = 0; i < rows.size() && i < 40; ++i) {
    const Kind &kind = kinds[rows[i].second];
    std::fprintf(stderr, "[dx12] gpu profile %7.3f ms %5u x (max %.3f) %s\n", kind.total, kind.count, kind.longest, rows[i].second.c_str());
  }
  return true;
}

}  // namespace coregs::core2
