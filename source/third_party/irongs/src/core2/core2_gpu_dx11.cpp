// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 IronGS Core contributors
//
// IronDX11GS (G5). docs/IRONDX11GS.md says why it is built this way; in short, where Direct3D 11 differs from the other two:
//  - the runtime and the driver order commands by the resources bound: there are no barriers here. The unordered writes of one
//    draw or dispatch are finished for the next, so without ordered views every group of primitives that share no pixel is a
//    draw of its own, and that is all the GS's order needs;
//  - an image cannot be in two unordered access slots, nor be read and written by one draw: textures are read through shader
//    resource views, and a batch that samples its own target reads a copy;
//  - draws are still held back (as in the other two) so that uploads and kernels they do not depend on run before them and the
//    graphics and compute bindings change places once, not at every batch;
//  - one immediate context, the GS thread's. Pixel shaders are compiled on other threads: the device is free threaded;
//  - the driver renames what is discarded and delays what is destroyed: images come back to the pool at once.
// Changed on 2026-12-30 for Tekken 5 Rollback and Tekken Tag Rollback: internal resolutions of 0.5 and 0.75 for the 3D picture; ordered draws without waits on NVIDIA cards.
#include "core2_gpu_dx11.hpp"
#include "core2_draw_rules.hpp"
#include "core2_variants.hpp"

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d11_4.h>
#include <wrl/client.h>

#include <bit>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

#include "../config/irongs_config.hpp"

#pragma clang diagnostic ignored "-Wmissing-field-initializers"

using Microsoft::WRL::ComPtr;

namespace coregs::shaders::dx11 {
#define IRONGS_BLOB(name) extern const unsigned char name[]; extern const std::size_t name##_size;
IRONGS_BLOB(hw_vertex_core2_dxbc)
IRONGS_BLOB(hw_vertex_point_quad_dxbc)
IRONGS_BLOB(core2_line_quad_dxbc)
IRONGS_BLOB(hw_pixel_uber_core2_hlsl)
IRONGS_BLOB(hw_pixel_uber_core2_ordered_hlsl)
IRONGS_BLOB(hw_pixel_uber_core2_rop_hlsl)
IRONGS_BLOB(hw_pixel_uber_core2_rop_blend_hlsl)
IRONGS_BLOB(hw_pixel_uber_core2_q0_dxbc)
IRONGS_BLOB(hw_pixel_uber_core2_q2_dxbc)
IRONGS_BLOB(hw_pixel_uber_core2_q3_dxbc)
IRONGS_BLOB(hw_pixel_uber_core2_q5_dxbc)
IRONGS_BLOB(hw_pixel_uber_core2_q6_dxbc)
IRONGS_BLOB(hw_pixel_uber_core2_q7_dxbc)
IRONGS_BLOB(hw_pixel_uber_core2_ordered_q0_dxbc)
IRONGS_BLOB(hw_pixel_uber_core2_ordered_q2_dxbc)
IRONGS_BLOB(hw_pixel_uber_core2_ordered_q3_dxbc)
IRONGS_BLOB(hw_pixel_uber_core2_ordered_q5_dxbc)
IRONGS_BLOB(hw_pixel_uber_core2_ordered_q6_dxbc)
IRONGS_BLOB(hw_pixel_uber_core2_ordered_q7_dxbc)
IRONGS_BLOB(hw_glm_decode_dxbc)
IRONGS_BLOB(core2_patch_glm_dxbc)
IRONGS_BLOB(core2_clut_target_dxbc)
IRONGS_BLOB(core2_materialize_dxbc)
IRONGS_BLOB(core2_patch_dxbc)
IRONGS_BLOB(core2_reduce_dxbc)
IRONGS_BLOB(core2_tone_dxbc)
IRONGS_BLOB(core2_compose_dxbc)
IRONGS_BLOB(core2_fill_dxbc)
IRONGS_BLOB(core2_present_scale_dxbc)
IRONGS_BLOB(hw_deinterlace_scaled_dxbc)
IRONGS_BLOB(hw_postfx_fxaa_dxbc)
#undef IRONGS_BLOB
}  // namespace coregs::shaders::dx11

namespace coregs::core2 {
namespace {

using ::irongs::config::Flag;
using ::irongs::config::Raw;
using ::irongs::config::Switch;
namespace sh = coregs::shaders::dx11;

constexpr std::uint64_t kMiB = std::uint64_t{1} << 20;
constexpr std::uint32_t kAtlasSide = 4096;
constexpr std::uint32_t kMaxSide = D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION;
constexpr std::uint32_t kGlmBytes = 4u << 20;
constexpr std::uint64_t kRecycledImageBytes = 128 * kMiB, kRecycledImageBytesIntegrated = 32 * kMiB;
constexpr std::uint64_t kReadbackBytes = 64 * kMiB;
constexpr std::uint32_t kMaxSlots = 24;
constexpr DXGI_FORMAT kImageFormat = DXGI_FORMAT_R8G8B8A8_TYPELESS;  // words as R32_UINT (unordered access), bytes as UINT and UNORM

bool check(HRESULT hr, const char *what, std::string &error) {
  if (SUCCEEDED(hr)) return true;
  error = std::string(what) + " failed (" + coregs::dx11::hresult_text(hr) + ")";
  return false;
}

struct Blob {
  const void *data = nullptr;
  std::size_t size = 0;
};
#define IRONGS_DXBC(name) Blob{sh::name##_dxbc, sh::name##_dxbc_size}
#define IRONGS_HLSL(name) Blob{sh::name##_hlsl, sh::name##_hlsl_size}

struct Image {
  ComPtr<ID3D11Texture2D> image;
  ComPtr<ID3D11UnorderedAccessView> words;  // R32_UINT
  ComPtr<ID3D11ShaderResourceView> bytes;   // R8G8B8A8_UINT: hw_read_image.glsl
  ComPtr<ID3D11RenderTargetView> target;    // R8G8B8A8_UNORM, with the output merger path
  std::uint32_t nativeWidth = 0, nativeHeight = 0, width = 0, height = 0;
  RasterScale scale;
  std::uint64_t size = 0;
  bool alive = false;
  std::uint32_t serial = 0;
};

struct WordBuffer {  // a raw buffer in GPU memory
  ComPtr<ID3D11Buffer> buffer;
  ComPtr<ID3D11ShaderResourceView> read;
  ComPtr<ID3D11UnorderedAccessView> write;
};

struct Scissor {  // the shape core2_draw_rules.hpp expects of a rectangle
  struct { std::int32_t x = 0, y = 0; } offset;
  struct { std::uint32_t width = 0, height = 0; } extent;
};

}  // namespace

struct GpuDx11::Impl {
  using Pipeline = ID3D11PixelShader *;
  using Variants = VariantStore<Pipeline>;

  ID3D11Device *device = nullptr;
  ID3D11DeviceContext *context = nullptr;
  coregs::dx11::Caps caps;
  coregs::DeviceProfile deviceProfile;
  RasterScale scale;
  float shift = 1.0f;
  bool ready = false, integrated = false;
  bool ordered = false;  // rasterizer ordered views in use
  Core2GpuStats stats;
  std::uint64_t hazardCopies = 0, hazardPixels = 0;  // copies no other backend needs: a texture that is also the batch's target
  coregs::GameProfile profile;
  std::vector<std::uint32_t> knownVariants;

  // ---- Submissions: the context's work is one stream, cut by Flush. A slot is its end (an event query) and its GPU time. --
  struct Slot {
    ComPtr<ID3D11Query> end, disjoint, first, last;
    bool inFlight = false, timed = false;
  } slots[kMaxSlots];
  std::uint32_t slotCount = 16, slot = 0, lastSubmitted = 0;
  bool recording = false;
  std::uint32_t submitEvery = 64, submitAfterWait = 0, batchesSinceSubmit = 0;
  bool afterWait = false, drainOpen = false;
  std::chrono::steady_clock::time_point drainEndCpu{};

  // ---- Memory -----------------------------------------------------------------------------------------------------------
  ComPtr<ID3D11Buffer> vertices;  // written with NO_OVERWRITE, discarded at its end
  std::uint32_t vertexBytes = 0, vertexUsed = 0;
  ComPtr<ID3D11Buffer> stateConstants, pushConstants, kernelConstants;
  std::map<std::uint32_t, WordBuffer> uploads;  // dynamic buffers of words by size: each use discards
  WordBuffer glm, glmTables, clut, inverseCt32, reduced;
  std::uint32_t reducedBytes = 0;
  ComPtr<ID3D11Buffer> readback;
  std::uint32_t readbackSize = 0;
  ComPtr<ID3D11Texture2D> readbackImage;
  std::uint32_t readbackWidth = 0, readbackHeight = 0;
  static constexpr std::uint32_t kLaterSlots = 64, kLaterWords = 1024;
  struct LaterReduce { ComPtr<ID3D11Buffer> buffer; std::uint32_t count = 0; } laterReduces[kLaterSlots];  // count 0: free
  LaterReduce storeResult;  // T4 F3: StoreLater
  std::uint32_t laterNext = 0;

  std::vector<Image> images, recycled;
  std::vector<ImageId> freeIds;
  std::uint64_t recycledBytes = 0;
  std::uint32_t nextSerial = 1;
  const bool recycleImages = Flag(Switch::COREGS_CORE2_IMAGE_POOL);

  Image atlas, display, fxaa, deinterlaceHistory[gpu::kGpuDeinterlaceHistory], deinterlaceWoven, deinterlaceOutput, presentA, presentB, presentOut;
  std::uint32_t atlasShelfX = 0, atlasShelfY = 0, atlasShelfHeight = 0;
  struct SelfCopy { Image image; std::uint64_t lastUse = 0; };
  std::vector<SelfCopy> selfCopies;
  std::uint64_t selfCopyUses = 0;

  const std::uint8_t *windowMemory = nullptr;
  std::uint32_t windowFirstPage = 0, windowPages = 0;

  // ---- Shaders and state --------------------------------------------------------------------------------------------------
  ComPtr<ID3D11VertexShader> vertexShader, pointShader;
  ComPtr<ID3D11GeometryShader> lineShader;
  ComPtr<ID3D11InputLayout> vertexLayout, pointLayout;
  ComPtr<ID3D11RasterizerState> rasterizer;
  ComPtr<ID3D11DepthStencilState> noDepth;  // the shader tests Z
  std::map<std::uint32_t, ComPtr<ID3D11BlendState>> blends;  // by output merger word (IN-481)
  ComPtr<ID3D11PixelShader> uber, orderedUber;
  ComPtr<ID3D11ComputeShader> patchKernel, reduceKernel, toneKernel, composeKernel, fillKernel, decodeKernel, patchGlmKernel, clutTargetKernel,
      materializeKernel, deinterlaceKernel, fxaaKernel, presentKernel;
  Variants variants{{"dx11", "dx11", "dxbc", "IGDXBC01", "IG11VAR1"}};
  bool ropOn = false;
  const bool ropFills = Flag(Switch::COREGS_CORE2_ROP_FILLS), ropBlend = Flag(Switch::COREGS_CORE2_ROP_BLEND);
  const bool computeFills = Flag(Switch::COREGS_CORE2_COMPUTE_FILLS);
  const char *clearWholeText = Raw(Switch::COREGS_CORE2_CLEAR_WHOLE);
  const int clearWholeSetting = clearWholeText ? std::atoi(clearWholeText) : -1;
  const bool clearWhole = clearWholeSetting != 0;
  bool clearTopZero = clearWholeSetting == 2;
  bool plainDisjoint = false;
  std::uint32_t plainPercent = 10;  // as IronDX12GS: ordered views cost per pixel
  const bool earlyZ = Flag(Switch::COREGS_CORE2_EARLY_Z);
  const bool earlyOut = earlyZ && Flag(Switch::COREGS_CORE2_EARLY_OUT);
  const bool groupDisjoint = Flag(Switch::COREGS_CORE2_GROUP_DISJOINT);

  // ---- Recording state --------------------------------------------------------------------------------------------------
  enum class Mode { none, draws, kernels };
  struct Bound {
    Mode mode = Mode::none;
    ID3D11UnorderedAccessView *frame = nullptr, *depth = nullptr;
    ID3D11RenderTargetView *ropFrame = nullptr, *ropDepth = nullptr;
    ID3D11ShaderResourceView *textures[2] = {};
    bool targetsSet = false, rop = false, texturesSet = false, stateSet = false, pushSet = false, sizeSet = false, scissorSet = false, blendSet = false;
    std::uint32_t state[std::size(gpu::GpuPixelState{}.fields)] = {};
    std::uint32_t push[8] = {}, width = 0, height = 0, blend = 0;
    Scissor scissor;
    Pipeline pixel = nullptr;
    int topology = -1;
  } bound;

  struct DeferredCommand {
    Scissor scissor;
    Pipeline pipeline = nullptr;
    std::uint32_t first = 0, count = 0;
    gpu::GpuTopology topology = gpu::GpuTopology::Triangles;
    bool inOrder = false;  // the pixel shader orders its reads and writes with those of other draws
  };
  struct DeferredDraw {
    ID3D11UnorderedAccessView *frame = nullptr, *depth = nullptr;  // depth null: the batch has none
    ID3D11RenderTargetView *ropFrame = nullptr, *ropDepth = nullptr;
    ID3D11ShaderResourceView *textures[2] = {};
    gpu::GpuPixelState state;
    std::uint32_t baseVertex = 0, width = 0, height = 0, ropWord = 0;
    std::uint32_t push[8] = {};
    std::uint32_t firstCommand = 0, commandCount = 0;
  };
  std::vector<DeferredDraw> deferred;
  std::vector<DeferredCommand> deferredCommands;
  std::vector<PrimitiveShape> disjointGroup;
  std::vector<FillRect> fillRects;
  AccessSet drawReads, drawWrites;

  // ---- Objects ----------------------------------------------------------------------------------------------------------
  bool make_dynamic(ComPtr<ID3D11Buffer> &out, std::uint32_t bytes, UINT bind, UINT misc, std::string &error) const {
    const D3D11_BUFFER_DESC desc{bytes, D3D11_USAGE_DYNAMIC, bind, D3D11_CPU_ACCESS_WRITE, misc, 0};
    return check(device->CreateBuffer(&desc, nullptr, out.ReleaseAndGetAddressOf()), "CreateBuffer (dynamic)", error);
  }
  bool make_staging(ComPtr<ID3D11Buffer> &out, std::uint32_t bytes, std::string &error) const {
    const D3D11_BUFFER_DESC desc{bytes, D3D11_USAGE_STAGING, 0, D3D11_CPU_ACCESS_READ, 0, 0};
    return check(device->CreateBuffer(&desc, nullptr, out.ReleaseAndGetAddressOf()), "CreateBuffer (staging)", error);
  }
  bool raw_read_view(WordBuffer &of, std::uint32_t bytes, std::string &error) const {
    D3D11_SHADER_RESOURCE_VIEW_DESC view{};
    view.Format = DXGI_FORMAT_R32_TYPELESS;
    view.ViewDimension = D3D11_SRV_DIMENSION_BUFFEREX;
    view.BufferEx = {0, bytes / 4u, D3D11_BUFFEREX_SRV_FLAG_RAW};
    return check(device->CreateShaderResourceView(of.buffer.Get(), &view, of.read.ReleaseAndGetAddressOf()), "CreateShaderResourceView (buffer)", error);
  }
  bool make_words(WordBuffer &out, std::uint32_t bytes, const void *content, bool writable, std::string &error) const {
    const D3D11_BUFFER_DESC desc{bytes, content && !writable ? D3D11_USAGE_IMMUTABLE : D3D11_USAGE_DEFAULT,
                                 D3D11_BIND_SHADER_RESOURCE | (writable ? D3D11_BIND_UNORDERED_ACCESS : 0u), 0,
                                 D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS, 0};
    const D3D11_SUBRESOURCE_DATA data{content};
    if (!check(device->CreateBuffer(&desc, content ? &data : nullptr, out.buffer.ReleaseAndGetAddressOf()), "CreateBuffer (words)", error) ||
        !raw_read_view(out, bytes, error)) return false;
    if (!writable) return true;
    D3D11_UNORDERED_ACCESS_VIEW_DESC view{};
    view.Format = DXGI_FORMAT_R32_TYPELESS;
    view.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
    view.Buffer = {0, bytes / 4u, D3D11_BUFFER_UAV_FLAG_RAW};
    return check(device->CreateUnorderedAccessView(out.buffer.Get(), &view, out.write.ReleaseAndGetAddressOf()), "CreateUnorderedAccessView (buffer)", error);
  }

  // Memory a kernel reads once. The caller fills `to` before anything else is asked of the context, then calls close_upload.
  bool open_upload(std::uint32_t bytes, WordBuffer *&out, std::uint8_t *&to, std::string &error) {
    const std::uint32_t size = std::max(std::bit_ceil(bytes), 1024u);
    WordBuffer &buffer = uploads[size];
    if (!buffer.buffer) {
      if (!make_dynamic(buffer.buffer, size, D3D11_BIND_SHADER_RESOURCE, D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS, error) ||
          !raw_read_view(buffer, size, error)) {
        uploads.erase(size);
        return false;
      }
    }
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (!check(context->Map(buffer.buffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped), "Map (upload)", error)) return false;
    out = &buffer;
    to = static_cast<std::uint8_t *>(mapped.pData);
    return true;
  }
  void close_upload(WordBuffer &buffer) { context->Unmap(buffer.buffer.Get(), 0); }
  bool upload_words(const void *words, std::size_t bytes, WordBuffer *&out, std::string &error) {
    std::uint8_t *to = nullptr;
    if (!open_upload(static_cast<std::uint32_t>(bytes), out, to, error)) return false;
    std::memcpy(to, words, bytes);
    close_upload(*out);
    return true;
  }
  void constants(ID3D11Buffer *buffer, const void *words, std::size_t bytes) {
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(context->Map(buffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return;  // only a lost device
    std::memcpy(mapped.pData, words, bytes);
    context->Unmap(buffer, 0);
  }

  bool make_image(Image &out, std::uint32_t nativeWidth, std::uint32_t nativeHeight, RasterScale imageScale, std::string &error) {
    out = Image{};
    const std::uint32_t nw = std::max(nativeWidth, 1u), nh = std::max(nativeHeight, 1u);
    const std::uint32_t width = imageScale.Size(nw), height = imageScale.Size(nh);
    if (width > kMaxSide || height > kMaxSide) {
      error = "CORE2 image larger than the device limit";
      return false;
    }
    if (!begin_recording(error)) return false;
    for (std::size_t i = recycled.size(); i-- > 0;) {
      if (recycled[i].width != width || recycled[i].height != height) continue;
      out = std::move(recycled[i]);
      recycledBytes -= out.size;
      recycled.erase(recycled.begin() + static_cast<std::ptrdiff_t>(i));
      stats.recycledImages++;
      break;
    }
    if (!out.image) {
      const D3D11_TEXTURE2D_DESC desc{width, height, 1, 1, kImageFormat, {1, 0}, D3D11_USAGE_DEFAULT,
                                      D3D11_BIND_UNORDERED_ACCESS | D3D11_BIND_SHADER_RESOURCE | (ropOn ? D3D11_BIND_RENDER_TARGET : 0u), 0, 0};
      D3D11_UNORDERED_ACCESS_VIEW_DESC words{};
      words.Format = DXGI_FORMAT_R32_UINT;
      words.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE2D;
      D3D11_SHADER_RESOURCE_VIEW_DESC bytes{};
      bytes.Format = DXGI_FORMAT_R8G8B8A8_UINT;
      bytes.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
      bytes.Texture2D = {0, 1};
      D3D11_RENDER_TARGET_VIEW_DESC target{};
      target.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
      target.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
      if (!check(device->CreateTexture2D(&desc, nullptr, &out.image), "CreateTexture2D", error) ||
          !check(device->CreateUnorderedAccessView(out.image.Get(), &words, &out.words), "CreateUnorderedAccessView", error) ||
          !check(device->CreateShaderResourceView(out.image.Get(), &bytes, &out.bytes), "CreateShaderResourceView", error) ||
          (ropOn && !check(device->CreateRenderTargetView(out.image.Get(), &target, &out.target), "CreateRenderTargetView", error))) {
        out = Image{};
        return false;
      }
      out.size = std::uint64_t{width} * height * 4u;
      stats.imageBytes += out.size;
      stats.imagesCreated++;
      stats.imagesAllocated++;
    }
    out.nativeWidth = nw;
    out.nativeHeight = nh;
    out.width = width;
    out.height = height;
    out.scale = imageScale;
    out.serial = nextSerial++;
    out.alive = true;
    clear_words(out, 0);
    return true;
  }
  void clear_words(const Image &image, std::uint32_t word) {
    const UINT values[4] = {word, 0, 0, 0};
    context->ClearUnorderedAccessViewUint(image.words.Get(), values);
  }

  // The commands already given keep what they use: only the draws held back must go first.
  void doom(Image &image) {
    if (!image.alive) return;
    if (drawReads.conflicts(image.serial, kWholeImage) || drawWrites.conflicts(image.serial, kWholeImage)) flush_draws();
    forget_views(image);
    if (!recycleImages) {
      release(image);
      return;
    }
    recycledBytes += image.size;
    image.alive = false;
    recycled.push_back(std::move(image));
    image = Image{};
    while (recycledBytes > (integrated ? kRecycledImageBytesIntegrated : kRecycledImageBytes) && !recycled.empty()) {
      recycledBytes -= recycled.front().size;
      release(recycled.front());
      recycled.erase(recycled.begin());
    }
  }
  // `bound` compares views by address: none may stay there once another object can take it.
  void forget_views(const Image &image) {
    if (bound.mode != Mode::draws) return;
    if (bound.frame == image.words.Get() || bound.depth == image.words.Get() || bound.textures[0] == image.bytes.Get() ||
        bound.textures[1] == image.bytes.Get() || (image.target && (bound.ropFrame == image.target.Get() || bound.ropDepth == image.target.Get()))) {
      leave_draws();
    }
  }
  void release(Image &image) {
    stats.imageBytes -= std::min(stats.imageBytes, image.size);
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
    selfCopies.push_back(std::move(copy));
    return &selfCopies.back().image;
  }
  const Image *image_of(ImageId id) const {
    if (id < 0 || static_cast<std::size_t>(id) >= images.size() || !images[static_cast<std::size_t>(id)].alive) return nullptr;
    return &images[static_cast<std::size_t>(id)];
  }

  // Before a command that is not a draw: the draws held back go first when it depends on them (IN-420). The rest is the runtime's.
  void touch(std::initializer_list<Use> reads, std::initializer_list<Use> writes) {
    if (deferred.empty()) return;
    bool depends = false;
    for (const Use &use : reads) depends = depends || drawWrites.conflicts(use.serial, use.region);
    for (const Use &use : writes) depends = depends || drawWrites.conflicts(use.serial, use.region) || drawReads.conflicts(use.serial, use.region);
    if (depends) flush_draws();
    else stats.barriersSkipped++;
  }

  // ---- Draws ------------------------------------------------------------------------------------------------------------
  void leave_draws() {
    if (bound.mode != Mode::draws) return;
    context->OMSetRenderTargets(0, nullptr, nullptr);  // the unordered access slots too
    ID3D11ShaderResourceView *none[2] = {};
    context->PSSetShaderResources(3, 2, none);
    bound = Bound{};
  }
  void leave_kernels() {
    if (bound.mode != Mode::kernels) return;
    ID3D11UnorderedAccessView *noWrites[8] = {};
    ID3D11ShaderResourceView *noReads[6] = {};
    context->CSSetUnorderedAccessViews(0, 8, noWrites, nullptr);
    context->CSSetShaderResources(0, 6, noReads);
    bound = Bound{};
  }
  void enter_draws() {
    if (bound.mode == Mode::draws) return;
    leave_kernels();
    ID3D11Buffer *const both[2] = {stateConstants.Get(), pushConstants.Get()};
    context->VSSetConstantBuffers(0, 2, both);
    context->GSSetConstantBuffers(0, 2, both);
    context->PSSetConstantBuffers(0, 2, both);
    const UINT stride = sizeof(gpu::GpuVertex), offset = 0;
    context->IASetVertexBuffers(0, 1, vertices.GetAddressOf(), &stride, &offset);
    context->RSSetState(rasterizer.Get());
    context->OMSetDepthStencilState(noDepth.Get(), 0);
    bound.mode = Mode::draws;
    stats.renderPasses++;
  }

  ID3D11BlendState *blend_of(std::uint32_t word) {
    ComPtr<ID3D11BlendState> &state = blends[word];
    if (state) return state.Get();
    D3D11_BLEND_DESC desc{};
    desc.IndependentBlendEnable = TRUE;
    for (D3D11_RENDER_TARGET_BLEND_DESC &target : desc.RenderTarget) {
      target.SrcBlend = target.SrcBlendAlpha = D3D11_BLEND_ONE;
      target.DestBlend = target.DestBlendAlpha = D3D11_BLEND_ZERO;
      target.BlendOp = target.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    }
    desc.RenderTarget[0].RenderTargetWriteMask = static_cast<UINT8>(rop_frame_mask(word));
    desc.RenderTarget[1].RenderTargetWriteMask = static_cast<UINT8>(rop_depth_mask(word));
    if (const RopBlend *mode = rop_blend_mode(word)) {
      const auto factor = [](BlendFactor f) {
        return f == BlendFactor::Zero ? D3D11_BLEND_ZERO : f == BlendFactor::One ? D3D11_BLEND_ONE
               : f == BlendFactor::SecondAlpha ? D3D11_BLEND_SRC1_ALPHA : D3D11_BLEND_INV_SRC1_ALPHA;
      };
      D3D11_RENDER_TARGET_BLEND_DESC &target = desc.RenderTarget[0];
      target.BlendEnable = TRUE;
      target.SrcBlend = factor(mode->source);
      target.DestBlend = factor(mode->destination);
      target.BlendOp = mode->op == BlendOp::Add ? D3D11_BLEND_OP_ADD : mode->op == BlendOp::Subtract ? D3D11_BLEND_OP_SUBTRACT : D3D11_BLEND_OP_REV_SUBTRACT;
    }
    device->CreateBlendState(&desc, &state);
    return state.Get();
  }

  // Direct3D 11 finishes the unordered writes of one draw before the next one starts: with a thousand batches a picture the
  // card mostly waits. With ordered views the pixels keep the order of the draws by themselves, so between two such draws on the
  // same targets the wait is not needed. Only the driver can leave it out (NVIDIA: nvapi64.dll, a part of the driver). Every
  // change of targets ends the overlap, so a texture that was a target has all its pixels.
  using OverlapCall = int(__cdecl *)(IUnknown *);
  OverlapCall beginOverlap = nullptr, endOverlap = nullptr;
  bool overlapping = false;
  std::uint64_t overlaps = 0;
  void find_overlap() {
    if (!ordered || !Flag(Switch::COREGS_HW_D3D11_OVERLAP)) return;
    const HMODULE module = LoadLibraryExW(L"nvapi64.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!module) return;
    const auto query = reinterpret_cast<void *(__cdecl *)(unsigned)>(reinterpret_cast<void *>(GetProcAddress(module, "nvapi_QueryInterface")));
    if (!query) return;
    const auto initialize = reinterpret_cast<int(__cdecl *)()>(query(0x0150E828u));
    if (!initialize || initialize() != 0) return;
    const auto begin = reinterpret_cast<OverlapCall>(query(0x65B93CA8u)), end = reinterpret_cast<OverlapCall>(query(0x2216A357u));
    if (!begin || !end || begin(context) != 0 || end(context) != 0) return;
    beginOverlap = begin;
    endOverlap = end;
  }
  void stop_overlap() {
    if (overlapping) endOverlap(context);
    overlapping = false;
  }

  void set_targets(const DeferredDraw &draw) {
    const bool rop = draw.ropWord != 0;
    if (bound.targetsSet && bound.rop == rop && bound.frame == draw.frame && bound.depth == draw.depth && bound.ropFrame == draw.ropFrame &&
        bound.ropDepth == draw.ropDepth) return;
    stop_overlap();
    if (bound.texturesSet) {  // what was a texture may become a target now
      ID3D11ShaderResourceView *none[2] = {};
      context->PSSetShaderResources(3, 2, none);
      bound.texturesSet = false;
    }
    if (rop) {
      ID3D11RenderTargetView *const targets[2] = {draw.ropFrame, draw.ropDepth};
      context->OMSetRenderTargets(draw.ropDepth ? 2 : 1, targets, nullptr);
    } else {
      ID3D11UnorderedAccessView *const words[2] = {draw.frame, draw.depth};
      context->OMSetRenderTargetsAndUnorderedAccessViews(0, nullptr, nullptr, 1, 2, words, nullptr);
    }
    bound.targetsSet = true;
    bound.rop = rop;
    bound.frame = draw.frame;
    bound.depth = draw.depth;
    bound.ropFrame = draw.ropFrame;
    bound.ropDepth = draw.ropDepth;
  }

  void record_draw(const DeferredDraw &draw) {
    set_targets(draw);
    if (beginOverlap) {
      // A draw whose pixels are not ordered by the shader (the output merger, a plain variant, lines and points) waits as before.
      bool inOrder = draw.ropWord == 0;
      for (std::uint32_t i = 0; i < draw.commandCount; ++i) inOrder = inOrder && deferredCommands[draw.firstCommand + i].inOrder;
      if (!inOrder) stop_overlap();
      else if (!overlapping) {
        overlapping = beginOverlap(context) == 0;
        overlaps++;
      }
    }
    if (!bound.texturesSet || bound.textures[0] != draw.textures[0] || bound.textures[1] != draw.textures[1]) {
      context->PSSetShaderResources(3, 2, draw.textures);
      bound.textures[0] = draw.textures[0];
      bound.textures[1] = draw.textures[1];
      bound.texturesSet = true;
    }
    if (!bound.stateSet || std::memcmp(bound.state, draw.state.fields, sizeof bound.state) != 0) {
      static_assert(sizeof bound.state == sizeof draw.state.fields);
      constants(stateConstants.Get(), draw.state.fields, sizeof draw.state.fields);
      std::memcpy(bound.state, draw.state.fields, sizeof bound.state);
      bound.stateSet = true;
    }
    if (!bound.pushSet || std::memcmp(bound.push, draw.push, sizeof draw.push) != 0) {
      constants(pushConstants.Get(), draw.push, sizeof draw.push);
      std::memcpy(bound.push, draw.push, sizeof draw.push);
      bound.pushSet = true;
    }
    if (!bound.sizeSet || bound.width != draw.width || bound.height != draw.height) {
      const D3D11_VIEWPORT viewport{0.0f, 0.0f, static_cast<float>(draw.width), static_cast<float>(draw.height), 0.0f, 1.0f};
      context->RSSetViewports(1, &viewport);
      bound.width = draw.width;
      bound.height = draw.height;
      bound.sizeSet = true;
    }
    if (!bound.blendSet || bound.blend != draw.ropWord) {
      context->OMSetBlendState(draw.ropWord != 0 ? blend_of(draw.ropWord) : nullptr, nullptr, 0xFFFFFFFFu);
      bound.blend = draw.ropWord;
      bound.blendSet = true;
    }
    for (std::uint32_t i = 0; i < draw.commandCount; ++i) {
      const DeferredCommand &command = deferredCommands[draw.firstCommand + i];
      if (!bound.scissorSet || std::memcmp(&command.scissor, &bound.scissor, sizeof command.scissor) != 0) {
        const Scissor &s = command.scissor;
        const D3D11_RECT rect{s.offset.x, s.offset.y, s.offset.x + static_cast<LONG>(s.extent.width), s.offset.y + static_cast<LONG>(s.extent.height)};
        context->RSSetScissorRects(1, &rect);
        bound.scissor = command.scissor;
        bound.scissorSet = true;
      }
      if (bound.topology != static_cast<int>(command.topology)) {
        const bool point = command.topology == gpu::GpuTopology::Points, line = command.topology == gpu::GpuTopology::Lines;
        context->IASetPrimitiveTopology(line ? D3D11_PRIMITIVE_TOPOLOGY_LINELIST : D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->IASetInputLayout(point ? pointLayout.Get() : vertexLayout.Get());
        context->VSSetShader(point ? pointShader.Get() : vertexShader.Get(), nullptr, 0);
        context->GSSetShader(line ? lineShader.Get() : nullptr, nullptr, 0);
        bound.topology = static_cast<int>(command.topology);
      }
      if (bound.pixel != command.pipeline) {
        context->PSSetShader(command.pipeline, nullptr, 0);
        bound.pixel = command.pipeline;
      }
      if (command.topology == gpu::GpuTopology::Points) {  // two triangles each: the record is read per instance
        context->DrawInstanced(6, command.count, 0, draw.baseVertex + command.first);
      } else {
        context->Draw(command.count, draw.baseVertex + command.first);
      }
      stats.draws++;
    }
  }

  void flush_draws() {
    if (deferred.empty()) return;
    enter_draws();
    for (const DeferredDraw &draw : deferred) record_draw(draw);
    stop_overlap();
    drawReads.clear();
    drawWrites.clear();
    deferred.clear();
    deferredCommands.clear();
    stats.drawFlushes++;
  }

  // ---- Submissions ------------------------------------------------------------------------------------------------------
  template <typename Value>
  bool query_value(ID3D11Query *query, Value &value, bool wait, bool &done, std::string &error) {
    for (std::uint32_t tries = 0;; ++tries) {
      const HRESULT hr = context->GetData(query, &value, sizeof value, 0);
      if (hr == S_OK) return done = true;
      if (FAILED(hr)) {
        error = "the Direct3D 11 device was removed (" + coregs::dx11::hresult_text(device->GetDeviceRemovedReason()) + ")";
        return false;
      }
      if (!wait) {
        done = false;
        return true;
      }
      if (tries < 64) YieldProcessor();
      else SwitchToThread();
    }
  }
  bool wait_slot(std::uint32_t index, std::string &error) {
    Slot &s = slots[index];
    if (!s.inFlight) return true;
    const auto start = std::chrono::steady_clock::now();
    BOOL ended = FALSE;
    bool done = false;
    if (!query_value(s.end.Get(), ended, true, done, error)) return false;
    stats.waitNs += static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start).count());
    stats.waits++;
    if (s.timed) {
      D3D11_QUERY_DATA_TIMESTAMP_DISJOINT clock{};
      UINT64 first = 0, last = 0;
      if (!query_value(s.disjoint.Get(), clock, true, done, error) || !query_value(s.first.Get(), first, true, done, error) ||
          !query_value(s.last.Get(), last, true, done, error)) return false;
      if (!clock.Disjoint && clock.Frequency != 0 && last >= first) {
        stats.gpuNs += static_cast<std::uint64_t>(static_cast<double>(last - first) * 1.0e9 / static_cast<double>(clock.Frequency));
        stats.timedSubmissions++;
      }
    }
    s.inFlight = false;
    return true;
  }
  bool wait_all_drained(std::string &error) {
    for (std::uint32_t i = 0; i < slotCount; ++i) {
      if (!wait_slot((lastSubmitted + 1u + i) % slotCount, error)) return false;
    }
    note_drain();
    return true;
  }
  void note_drain() {
    stats.drains++;
    drainOpen = true;
    drainEndCpu = std::chrono::steady_clock::now();
    afterWait = submitAfterWait != 0;
  }

  bool begin_recording(std::string &error) {
    if (recording) return true;
    slot = (lastSubmitted + 1u) % slotCount;
    if (!wait_slot(slot, error)) return false;
    Slot &s = slots[slot];
    if (s.timed) {
      context->Begin(s.disjoint.Get());
      context->End(s.first.Get());
    }
    recording = true;
    return true;
  }
  bool submit(bool wait, std::string &error) {
    if (!recording) return wait ? wait_all_drained(error) : true;
    flush_draws();
    Slot &s = slots[slot];
    if (s.timed) {
      context->End(s.last.Get());
      context->End(s.disjoint.Get());
    }
    context->End(s.end.Get());
    if (drainOpen) {
      stats.drainGapCpuNs += static_cast<std::uint64_t>(
          std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - drainEndCpu).count());
      stats.drainGaps++;
      drainOpen = false;
    }
    context->Flush();
    recording = false;
    stats.submissions++;
    batchesSinceSubmit = 0;
    afterWait = false;
    s.inFlight = true;
    lastSubmitted = slot;
    return wait ? wait_all_drained(error) : true;
  }
  // The end of a submission a CPU read waits for: Map sleeps in the driver until the GPU is there, where a query would spin.
  template <typename Read>
  bool read_back(ID3D11Resource *from, std::string &error, Read &&read) {
    if (!submit(false, error)) return false;
    const auto start = std::chrono::steady_clock::now();
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (!check(context->Map(from, 0, D3D11_MAP_READ, 0, &mapped), "Map (read back)", error)) return false;
    stats.waitNs += static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start).count());
    stats.waits++;
    note_drain();
    read(static_cast<const std::uint8_t *>(mapped.pData), mapped.RowPitch);
    context->Unmap(from, 0);
    return true;
  }
  bool staging_bytes(std::uint32_t bytes, std::string &error) {
    if (bytes <= readbackSize) return true;
    const std::uint32_t size = std::max(std::bit_ceil(bytes), 1u << 20);
    if (!make_staging(readback, size, error)) return false;
    readbackSize = size;
    return true;
  }

  // ---- Kernels and copies -----------------------------------------------------------------------------------------------
  using Reads = std::initializer_list<std::pair<UINT, ID3D11ShaderResourceView *>>;
  using Writes = std::initializer_list<std::pair<UINT, ID3D11UnorderedAccessView *>>;
  void kernel(ID3D11ComputeShader *shader, const std::uint32_t *push, std::uint32_t words, Reads reads, Writes writes) {
    leave_draws();
    ID3D11ShaderResourceView *readSlots[6] = {}, *none[6] = {};
    ID3D11UnorderedAccessView *writeSlots[8] = {};
    for (const auto &[at, view] : reads) readSlots[at] = view;
    for (const auto &[at, view] : writes) writeSlots[at] = view;
    if (bound.mode == Mode::kernels) context->CSSetShaderResources(0, 6, none);  // what the last kernel read may be written now
    else context->CSSetConstantBuffers(1, 1, kernelConstants.GetAddressOf());
    bound.mode = Mode::kernels;
    context->CSSetUnorderedAccessViews(0, 8, writeSlots, nullptr);
    context->CSSetShaderResources(0, 6, readSlots);
    if (bound_kernel != shader) {
      context->CSSetShader(shader, nullptr, 0);
      bound_kernel = shader;
    }
    kernel_push(push, words);
  }
  ID3D11ComputeShader *bound_kernel = nullptr;
  void kernel_push(const std::uint32_t *push, std::uint32_t words) { constants(kernelConstants.Get(), push, words * 4u); }
  void groups(std::uint32_t width, std::uint32_t height) { context->Dispatch((width + 7u) / 8u, (height + 7u) / 8u, 1); }

  void copy_rect(const Image &from, const Image &to, std::uint32_t x0, std::uint32_t y0, std::uint32_t x1, std::uint32_t y1) {
    const D3D11_BOX box{x0, y0, 0, x1, y1, 1};
    context->CopySubresourceRegion(to.image.Get(), 0, x0, y0, 0, from.image.Get(), 0, &box);
  }
  void upload(const Image &image, std::uint32_t x, std::uint32_t y, std::uint32_t width, std::uint32_t height, const std::uint32_t *texels) {
    if (width == 0 || height == 0) return;
    touch({}, {Use(&image)});
    const D3D11_BOX box{x, y, 0, x + width, y + height, 1};
    context->UpdateSubresource(image.image.Get(), 0, &box, texels, width * 4u, 0);
  }
  bool read_words(const Image &image, std::uint32_t width, std::uint32_t height, std::uint32_t *words, std::string &error) {
    if (width == 0 || height == 0) {
      error = "CORE2 image read of nothing";
      return false;
    }
    if (!begin_recording(error)) return false;
    flush_draws();
    if (!readbackImage || readbackWidth != width || readbackHeight != height) {
      const D3D11_TEXTURE2D_DESC desc{width, height, 1, 1, kImageFormat, {1, 0}, D3D11_USAGE_STAGING, 0, D3D11_CPU_ACCESS_READ, 0};
      if (!check(device->CreateTexture2D(&desc, nullptr, readbackImage.ReleaseAndGetAddressOf()), "CreateTexture2D (staging)", error)) return false;
      readbackWidth = width;
      readbackHeight = height;
    }
    const D3D11_BOX box{0, 0, 0, width, height, 1};
    context->CopySubresourceRegion(readbackImage.Get(), 0, 0, 0, 0, image.image.Get(), 0, &box);
    return read_back(readbackImage.Get(), error, [&](const std::uint8_t *rows, std::uint32_t pitch) {
      for (std::uint32_t y = 0; y < height; ++y) std::memcpy(words + std::size_t{y} * width, rows + std::size_t{y} * pitch, std::size_t{width} * 4u);
    });
  }
  // IN-422: the decode window's pages; the GLM itself, 0 and 0 without a window.
  bool bind_window(ID3D11ShaderResourceView *&at, std::uint32_t &baseWord, std::uint32_t &words, std::string &error) {
    at = glm.read.Get();
    baseWord = words = 0;
    if (!windowMemory) return true;
    const std::uint32_t bytes = windowPages * 8192u, first = windowFirstPage % 512u, head = std::min(windowPages, 512u - first);
    WordBuffer *buffer = nullptr;
    std::uint8_t *to = nullptr;
    if (!open_upload(bytes, buffer, to, error)) return false;
    std::memcpy(to, windowMemory + std::size_t{first} * 8192u, std::size_t{head} * 8192u);
    if (head < windowPages) std::memcpy(to + std::size_t{head} * 8192u, windowMemory, std::size_t{windowPages - head} * 8192u);
    close_upload(*buffer);
    at = buffer->read.Get();
    baseWord = first * 2048u;
    words = windowPages * 2048u;
    windowMemory = nullptr;
    stats.windowDecodes++;
    stats.windowBytes += bytes;
    return true;
  }
  // Reduced words of `image` from word `at` of `reduced`.
  void reduce(const Image &image, std::int32_t x0, std::int32_t y0, std::uint32_t width, std::uint32_t height, std::uint32_t at) {
    const std::uint32_t push[6] = {at, static_cast<std::uint32_t>(x0), static_cast<std::uint32_t>(y0), width, height, FloatBits(image.scale.Value())};
    kernel(reduceKernel.Get(), push, 6, {}, {{0, reduced.write.Get()}, {1, image.words.Get()}});
    groups(width, height);
  }
  bool reduced_room(std::uint32_t bytes, std::string &error) {
    if (bytes <= reducedBytes) return true;
    leave_kernels();
    const std::uint32_t size = std::max(std::bit_ceil(bytes), 1u << 20);
    reducedBytes = 0;
    if (!make_words(reduced, size, nullptr, true, error)) return false;
    reducedBytes = size;
    return true;
  }

  // ---- Shaders --------------------------------------------------------------------------------------------------------------
  static std::string constant(std::uint32_t id, std::uint32_t value) {
    return "SPIRV_CROSS_CONSTANT_ID_" + std::to_string(id) + "=" + std::to_string(value) + "u";
  }
  void add_scale_constants(std::vector<std::string> &defines, bool sheen) const {  // as IronVKGS's make_graphics
    defines.push_back(constant(103, sheen ? 3u : earlyOut ? 2u : earlyZ ? 1u : 0u));
    defines.push_back(constant(104, scale.IsWhole() ? 0u : scale.Q()));
  }
  bool variant_code(Blob hlsl, const std::vector<std::string> &defines, bool quick, std::vector<std::uint8_t> &dxbc, std::string &error) {
    std::uint64_t key = Variants::hash_bytes(Variants::kHashStart, hlsl.data, hlsl.size);
    for (const std::string &define : defines) key = Variants::hash_bytes(key, define.c_str(), define.size() + 1);
    return variants.code(key, dxbc, [&](std::vector<std::uint8_t> &out) {
      return coregs::dx11::compile_hlsl(hlsl.data, hlsl.size, "ps_5_0", defines, out, error, quick);
    });
  }
  Pipeline make_pixel(Blob code, std::string &error) const {
    Pipeline shader = nullptr;
    check(device->CreatePixelShader(code.data, code.size, nullptr, &shader), "CreatePixelShader", error);
    return shader;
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
                      : ordered   ? IRONGS_HLSL(hw_pixel_uber_core2_ordered)
                                  : IRONGS_HLSL(hw_pixel_uber_core2);
    std::vector<std::uint8_t> dxbc;
    if (!variant_code(text, defines, false, dxbc, error)) return nullptr;
    return make_pixel({dxbc.data(), dxbc.size()}, error);
  }
  // The uber shader at this session's scale: built in for every public scale with the default early tests.
  bool make_uber(bool withOrder, ComPtr<ID3D11PixelShader> &out, std::string &error) {
    const std::uint32_t q = scale.IsWhole() ? 0u : scale.Q();
    if (earlyOut && q != 1 && q != 4 && q <= 7) {
      out.Attach(make_pixel(withOrder ? (q == 0 ? IRONGS_DXBC(hw_pixel_uber_core2_ordered_q0) : q == 2 ? IRONGS_DXBC(hw_pixel_uber_core2_ordered_q2) : q == 3 ? IRONGS_DXBC(hw_pixel_uber_core2_ordered_q3)
              : q == 5 ? IRONGS_DXBC(hw_pixel_uber_core2_ordered_q5)
                                         : q == 6 ? IRONGS_DXBC(hw_pixel_uber_core2_ordered_q6) : IRONGS_DXBC(hw_pixel_uber_core2_ordered_q7))
                                      : (q == 0 ? IRONGS_DXBC(hw_pixel_uber_core2_q0) : q == 2 ? IRONGS_DXBC(hw_pixel_uber_core2_q2) : q == 3 ? IRONGS_DXBC(hw_pixel_uber_core2_q3)
              : q == 5 ? IRONGS_DXBC(hw_pixel_uber_core2_q5)
                                         : q == 6 ? IRONGS_DXBC(hw_pixel_uber_core2_q6) : IRONGS_DXBC(hw_pixel_uber_core2_q7)), error));
      return out != nullptr;
    }
    std::vector<std::string> defines;
    add_scale_constants(defines, false);
    std::vector<std::uint8_t> dxbc;
    if (!variant_code(withOrder ? IRONGS_HLSL(hw_pixel_uber_core2_ordered) : IRONGS_HLSL(hw_pixel_uber_core2), defines, true, dxbc, error)) {
      error = "this scale or early test needs its uber shader compiled: " + error;
      return false;
    }
    out.Attach(make_pixel({dxbc.data(), dxbc.size()}, error));
    return out != nullptr;
  }
  void open_variants() {
    for (const Blob blob : {IRONGS_DXBC(hw_vertex_core2), IRONGS_HLSL(hw_pixel_uber_core2), IRONGS_HLSL(hw_pixel_uber_core2_ordered),
                            IRONGS_HLSL(hw_pixel_uber_core2_rop), IRONGS_HLSL(hw_pixel_uber_core2_rop_blend)}) {
      variants.set_hash = Variants::hash_bytes(variants.set_hash == 0 ? Variants::kHashStart : variants.set_hash, blob.data, blob.size);
    }
    variants.make = [this](const SpecKey &key, std::string &error) { return make_specialised(key, error); };
    variants.allowed = [this](const SpecKey &key) {
      const std::uint32_t word = key[kSpecFieldCount + 2];
      if (word == kPlainWord || word == kPlainEffectWord) return ordered && plainDisjoint;
      return word == 0 || (ropOn && (!rop_blend_mode(word) || ropBlend));
    };
    variants.open_folder();
  }
  Pipeline triangle_pipeline(const std::uint32_t *fields, std::uint32_t pushWord) {
    const Pipeline general = ordered ? orderedUber.Get() : uber.Get();
    if (variants.mode == Variants::Mode::off) return general;
    if (const Pipeline pipeline = variants.find(spec_key(fields, pushWord), stats)) return pipeline;
    stats.uberBatches++;
    return general;
  }
  Pipeline word_pipeline(const std::uint32_t *fields, std::uint32_t pushWord, std::uint32_t word) {  // IN-481, IN-496
    if (word == 0 || variants.mode == Variants::Mode::off) return nullptr;
    SpecKey key = spec_key(fields, pushWord);
    key[kSpecFieldCount + 2] = word;
    return variants.find(key, stats);
  }

  bool make_kernel(Blob code, ComPtr<ID3D11ComputeShader> &out, std::string &error) const {
    return check(device->CreateComputeShader(code.data, code.size, nullptr, &out), "CreateComputeShader", error);
  }
  bool make_draw_objects(std::string &error) {
    const Blob vertex = IRONGS_DXBC(hw_vertex_core2), point = IRONGS_DXBC(hw_vertex_point_quad), quad = IRONGS_DXBC(core2_line_quad);
    if (!check(device->CreateVertexShader(vertex.data, vertex.size, nullptr, &vertexShader), "CreateVertexShader", error) ||
        !check(device->CreateVertexShader(point.data, point.size, nullptr, &pointShader), "CreateVertexShader (points)", error) ||
        !check(device->CreateGeometryShader(quad.data, quad.size, nullptr, &lineShader), "CreateGeometryShader (lines)", error)) return false;
    static_assert(sizeof(gpu::GpuVertex) == 32);
    for (const bool points : {false, true}) {
      const D3D11_INPUT_CLASSIFICATION rate = points ? D3D11_INPUT_PER_INSTANCE_DATA : D3D11_INPUT_PER_VERTEX_DATA;
      const UINT step = points ? 1u : 0u;
      const D3D11_INPUT_ELEMENT_DESC elements[8] = {
          {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, rate, step},     // S, T
          {"TEXCOORD", 1, DXGI_FORMAT_R8G8B8A8_UINT, 0, 8, rate, step},    // R, G, B, A
          {"TEXCOORD", 2, DXGI_FORMAT_R32_FLOAT, 0, 12, rate, step},       // Q
          {"TEXCOORD", 3, DXGI_FORMAT_R16G16_UINT, 0, 16, rate, step},     // X, Y
          {"TEXCOORD", 4, DXGI_FORMAT_R32_UINT, 0, 20, rate, step},        // Z
          {"TEXCOORD", 5, DXGI_FORMAT_R16G16_UINT, 0, 24, rate, step},     // U, V
          {"TEXCOORD", 6, DXGI_FORMAT_R8_UNORM, 0, 28, rate, step},        // F
          {"TEXCOORD", 7, DXGI_FORMAT_R16_UINT, 0, 30, rate, step}};       // TASK-168: palette row + 1
      const Blob code = points ? point : vertex;
      if (!check(device->CreateInputLayout(elements, 8, code.data, code.size, points ? &pointLayout : &vertexLayout), "CreateInputLayout", error)) return false;
    }
    D3D11_RASTERIZER_DESC raster{};
    raster.FillMode = D3D11_FILL_SOLID;
    raster.CullMode = D3D11_CULL_NONE;
    raster.FrontCounterClockwise = TRUE;
    raster.DepthClipEnable = TRUE;
    raster.ScissorEnable = TRUE;
    D3D11_DEPTH_STENCIL_DESC off{};
    off.DepthFunc = D3D11_COMPARISON_ALWAYS;
    off.FrontFace = off.BackFace = {D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, D3D11_COMPARISON_ALWAYS};
    return check(device->CreateRasterizerState(&raster, &rasterizer), "CreateRasterizerState", error) &&
           check(device->CreateDepthStencilState(&off, &noDepth), "CreateDepthStencilState", error) &&
           make_dynamic(stateConstants, 256, D3D11_BIND_CONSTANT_BUFFER, 0, error) && make_dynamic(pushConstants, 32, D3D11_BIND_CONSTANT_BUFFER, 0, error) &&
           make_dynamic(kernelConstants, 112, D3D11_BIND_CONSTANT_BUFFER, 0, error) && make_dynamic(vertices, vertexBytes, D3D11_BIND_VERTEX_BUFFER, 0, error);
  }
  bool write_vertices(const gpu::GpuVertex *from, std::size_t count, std::uint32_t &first, std::string &error) {
    const std::uint32_t bytes = static_cast<std::uint32_t>(count * sizeof(gpu::GpuVertex));
    if (bytes > vertexBytes) {
      error = "CORE2 batch larger than the vertex ring";
      return false;
    }
    const bool restart = vertexUsed + bytes > vertexBytes;
    if (restart) {
      flush_draws();  // they read what is about to be discarded
      vertexUsed = 0;
    }
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (!check(context->Map(vertices.Get(), 0, vertexUsed == 0 ? D3D11_MAP_WRITE_DISCARD : D3D11_MAP_WRITE_NO_OVERWRITE, 0, &mapped), "Map (vertices)", error)) {
      return false;
    }
    std::memcpy(static_cast<std::uint8_t *>(mapped.pData) + vertexUsed, from, bytes);
    context->Unmap(vertices.Get(), 0);
    first = vertexUsed / static_cast<std::uint32_t>(sizeof(gpu::GpuVertex));
    vertexUsed += bytes;
    return true;
  }
};

// ---- The GsDevice interface ------------------------------------------------------------------------------------------------

GpuDx11::GpuDx11() : impl_(std::make_unique<Impl>()) {}

GpuDx11::~GpuDx11() {
  Impl &s = *impl_;
  s.variants.stop();
  if (s.context) {
    s.context->ClearState();
    s.context->Flush();
  }
  if (s.ready) {
    std::fprintf(stderr, "[dx11] draws without a wait between them: %s, %llu runs\n", s.beginOverlap ? "yes" : "no",
                 static_cast<unsigned long long>(s.overlaps));
    std::fprintf(stderr, "[dx11] shaders: %llu variants compiled, %llu taken from the disk; %llu batches sampled a copy of their own target (%.1f Mpixels)\n",
                 static_cast<unsigned long long>(s.variants.compiled.load()), static_cast<unsigned long long>(s.variants.from_disk.load()),
                 static_cast<unsigned long long>(s.hazardCopies), static_cast<double>(s.hazardPixels) / 1.0e6);
  }
}

bool GpuDx11::Ready() const { return impl_->ready; }
bool GpuDx11::Integrated() const { return impl_->integrated; }
std::uint64_t GpuDx11::LocalBudget() const { return impl_->caps.localBudget; }
bool GpuDx11::EffectPassSkipped() const { return impl_->profile.skip_effect_pass; }
RasterScale GpuDx11::Scale() const { return impl_->scale; }
std::uint32_t GpuDx11::MaxNativeSide() const { return std::min<std::uint32_t>(2048u, impl_->scale.MaxNative(kMaxSide)); }
const Core2GpuStats &GpuDx11::Stats() const { return impl_->stats; }
std::uint32_t GpuDx11::SubmitEvery() const { return impl_->submitEvery; }
std::uint32_t GpuDx11::SubmitAfterWait() const { return impl_->submitAfterWait; }
// The compile guard (TASK-170) answers a Vulkan driver that died inside a compile; the compiler here is Windows's own.
ShaderGuardState GpuDx11::ShaderGuard() const { return {}; }
std::string GpuDx11::BarrierReport() const { return " (ordered by the Direct3D 11 runtime)"; }

void GpuDx11::SetProfile(const coregs::GameProfile &profile) {
  impl_->profile = profile;
  impl_->knownVariants.clear();
  if (profile.known_shader_variants != nullptr && profile.known_shader_variant_words != 0) {
    impl_->knownVariants.assign(profile.known_shader_variants, profile.known_shader_variants + profile.known_shader_variant_words);
  }
}

bool GpuDx11::PrepareShaders(const ShaderProgress &progress, std::string &error) {
  Impl &s = *impl_;
  return s.variants.prepare(s.knownVariants,
                            {s.scale.Q(), s.ordered ? 1u : 0u, s.earlyOut ? 1u : 0u, s.deviceProfile.vendor_id, s.deviceProfile.device_id, s.caps.driverVersion},
                            progress, error);
}

bool GpuDx11::Init(const coregs::dx11::Handles &handles, RasterScale scale, float shift, std::string &error) {
  Impl &s = *impl_;
  if (s.ready) return true;
  s.device = static_cast<ID3D11Device *>(handles.device);
  s.context = static_cast<ID3D11DeviceContext *>(handles.context);
  s.caps = handles.caps;
  s.deviceProfile = handles.profile;
  s.scale = scale;
  s.shift = shift;
  if (!s.device || !s.context) {
    error = "IronDX11GS needs a device and its immediate context";
    return false;
  }
  s.integrated = handles.profile.integrated_defaults;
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
  s.lastSubmitted = s.slotCount - 1u;
  // COREGS_HW_INTERLOCK=0: without ordered views, as on an adapter that has none (A/B and tests).
  s.ordered = s.caps.rov && onOff(Switch::COREGS_HW_INTERLOCK, true);
  s.find_overlap();
  for (std::uint32_t i = 0; i < s.slotCount; ++i) {
    Impl::Slot &slot = s.slots[i];
    const auto query = [&](D3D11_QUERY kind, ComPtr<ID3D11Query> &out) {
      const D3D11_QUERY_DESC desc{kind, 0};
      return SUCCEEDED(s.device->CreateQuery(&desc, &out));
    };
    if (!query(D3D11_QUERY_EVENT, slot.end)) {
      error = "CreateQuery (event) failed";
      return false;
    }
    slot.timed = query(D3D11_QUERY_TIMESTAMP_DISJOINT, slot.disjoint) && query(D3D11_QUERY_TIMESTAMP, slot.first) && query(D3D11_QUERY_TIMESTAMP, slot.last);
  }

  s.open_variants();
  if (s.variants.mode != Impl::Variants::Mode::off && !coregs::dx11::compiler_available()) {
    std::fprintf(stderr, "[dx11] WARNING: this Windows has no d3dcompiler_47.dll: every batch uses the uber shader, the same pixels but slower\n");
    s.variants.mode = Impl::Variants::Mode::off;
  }
  s.ropOn = onOff(Switch::COREGS_CORE2_ROP, s.integrated) && s.variants.mode != Impl::Variants::Mode::off;  // IN-481
  s.vertexBytes = static_cast<std::uint32_t>((s.integrated ? 8u : 16u) * kMiB);
  if (!s.make_draw_objects(error) || !s.make_uber(false, s.uber, error) || (s.ordered && !s.make_uber(true, s.orderedUber, error))) return false;
  if (!s.make_kernel(IRONGS_DXBC(core2_patch), s.patchKernel, error) || !s.make_kernel(IRONGS_DXBC(core2_reduce), s.reduceKernel, error) ||
      !s.make_kernel(IRONGS_DXBC(core2_tone), s.toneKernel, error) || !s.make_kernel(IRONGS_DXBC(core2_compose), s.composeKernel, error) ||
      !s.make_kernel(IRONGS_DXBC(core2_fill), s.fillKernel, error) || !s.make_kernel(IRONGS_DXBC(hw_glm_decode), s.decodeKernel, error) ||
      !s.make_kernel(IRONGS_DXBC(core2_patch_glm), s.patchGlmKernel, error) || !s.make_kernel(IRONGS_DXBC(core2_clut_target), s.clutTargetKernel, error) ||
      !s.make_kernel(IRONGS_DXBC(core2_materialize), s.materializeKernel, error) ||
      !s.make_kernel(IRONGS_DXBC(hw_deinterlace_scaled), s.deinterlaceKernel, error) ||
      !s.make_kernel(IRONGS_DXBC(hw_postfx_fxaa), s.fxaaKernel, error) || !s.make_kernel(IRONGS_DXBC(core2_present_scale), s.presentKernel, error)) return false;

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
  const std::vector<std::uint8_t> zero(kGlmBytes);
  if (!s.make_words(s.glm, kGlmBytes, zero.data(), true, error) || !s.make_words(s.clut, 512 * 4, zero.data(), true, error) ||
      !s.make_words(s.glmTables, static_cast<std::uint32_t>(words.size() * 4u), words.data(), false, error) ||
      !s.make_words(s.inverseCt32, static_cast<std::uint32_t>(inverse.size() * 4u), inverse.data(), false, error)) return false;
  if (!s.make_image(s.atlas, kAtlasSide, kAtlasSide, RasterScale(), error) ||
      !s.make_image(s.display, s.scale.AtLeast1x().Size(640u), s.scale.AtLeast1x().Size(448u), RasterScale(), error)) return false;
  s.variants.queue_known();
  s.ready = true;
  std::fprintf(stderr,
               "[dx11] IronDX11GS ready: scale %g, shift %.3f, order inside a pixel by %s, output merger path %s, max native side %u; "
               "%u slots, every %u batches, after a wait %u; variants %s\n",
               static_cast<double>(s.scale.Value()), static_cast<double>(s.shift), s.ordered ? "rasterizer ordered views" : "a draw for each disjoint group",
               s.ropOn ? "on" : "off", MaxNativeSide(), s.slotCount, s.submitEvery, s.submitAfterWait,
               s.variants.mode == Impl::Variants::Mode::off ? "off" : s.variants.mode == Impl::Variants::Mode::sync ? "sync" : "async");
  return true;
}

ImageId GpuDx11::CreateImage(std::uint32_t nativeWidth, std::uint32_t nativeHeight, bool scaled, std::string &error) {
  Impl &s = *impl_;
  Image image;
  if (!s.make_image(image, nativeWidth, nativeHeight, scaled ? s.scale : RasterScale(), error)) return kNoImage;
  if (!s.freeIds.empty()) {
    const ImageId id = s.freeIds.back();
    s.freeIds.pop_back();
    s.images[static_cast<std::size_t>(id)] = std::move(image);
    return id;
  }
  s.images.push_back(std::move(image));
  return static_cast<ImageId>(s.images.size() - 1);
}

bool GpuDx11::GrowImage(ImageId id, std::uint32_t nativeWidth, std::uint32_t nativeHeight, std::string &error) {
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
  s.copy_rect(old, grown, 0, 0, old.width, old.height);
  s.doom(old);
  old = std::move(grown);
  return true;
}

void GpuDx11::DestroyImage(ImageId id) {
  Impl &s = *impl_;
  if (!s.image_of(id)) return;
  s.doom(s.images[static_cast<std::size_t>(id)]);
  s.freeIds.push_back(id);
}

void GpuDx11::ImageSize(ImageId id, std::uint32_t &nativeWidth, std::uint32_t &nativeHeight) const {
  const Image *image = impl_->image_of(id);
  nativeWidth = image ? image->nativeWidth : 0;
  nativeHeight = image ? image->nativeHeight : 0;
}

bool GpuDx11::CopyImage(ImageId from, ImageId to, std::int32_t x0, std::int32_t y0, std::int32_t x1, std::int32_t y1, std::string &error) {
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
  s.touch({Use(source)}, {Use(destination)});
  s.copy_rect(*source, *destination, static_cast<std::uint32_t>(sc.First(left)), static_cast<std::uint32_t>(sc.First(top)),
              static_cast<std::uint32_t>(sc.First(right)), static_cast<std::uint32_t>(sc.First(bottom)));
  return true;
}

bool GpuDx11::CopyShifted(ImageId from, ImageId to, std::int32_t dx, std::int32_t dy, std::string &error) {
  Impl &s = *impl_;
  const Image *source = s.image_of(from), *destination = s.image_of(to);
  if (!source || !destination || source->scale != destination->scale) {
    error = "CORE2 shifted copy between images that do not match";
    return false;
  }
  if (!s.begin_recording(error)) return false;
  s.touch({Use(source)}, {Use(destination)});
  for (const CopySpan &y : ShiftedSpans(dy, static_cast<std::int32_t>(source->height), static_cast<std::int32_t>(destination->height))) {
    for (const CopySpan &x : ShiftedSpans(dx, static_cast<std::int32_t>(source->width), static_cast<std::int32_t>(destination->width))) {
      const D3D11_BOX box{static_cast<UINT>(x.from), static_cast<UINT>(y.from), 0, static_cast<UINT>(x.from + x.count), static_cast<UINT>(y.from + y.count), 1};
      s.context->CopySubresourceRegion(destination->image.Get(), 0, static_cast<UINT>(x.to), static_cast<UINT>(y.to), 0, source->image.Get(), 0, &box);
    }
  }
  return true;
}

bool GpuDx11::AllocateAtlas(std::uint32_t width, std::uint32_t height, std::uint32_t &x, std::uint32_t &y) {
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

void GpuDx11::ResetAtlas() {
  Impl &s = *impl_;
  s.atlasShelfX = s.atlasShelfY = s.atlasShelfHeight = 0;
  s.stats.atlasResets++;
}

bool GpuDx11::UploadAtlas(std::uint32_t x, std::uint32_t y, std::uint32_t width, std::uint32_t height, const std::uint32_t *texels, std::string &error) {
  Impl &s = *impl_;
  if (!s.begin_recording(error)) return false;
  s.upload(s.atlas, x, y, width, height, texels);
  s.stats.atlasUploads++;
  return true;
}

bool GpuDx11::UploadImage(ImageId id, std::uint32_t width, std::uint32_t height, const std::uint32_t *texels, std::string &error) {
  Impl &s = *impl_;
  const Image *image = s.image_of(id);
  if (!image || width > image->width || height > image->height) {
    error = "CORE2 texture upload outside its image";
    return false;
  }
  if (!s.begin_recording(error)) return false;
  s.upload(*image, 0, 0, width, height, texels);
  s.stats.atlasUploads++;
  return true;
}

bool GpuDx11::Draw(const DrawBatch &batch, std::string &error) {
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
  const bool paletted = is_paletted(batch);  // IN-409
  if (paletted) texture = s.image_of(batch.palettes);
  if (!depth || !texture || !texels) {
    error = "CORE2 draw names a depth or texture image that does not exist";
    return false;
  }
  if (batch.texture != kNoImage && (batch.texture == batch.frame || batch.texture == batch.depth)) s.stats.selfTextureBatches++;
  if (!s.begin_recording(error)) return false;
  gpu::GpuPixelState state = shader_state(batch);

  // Spec 8.8: the batch samples the target it draws into, where it draws: it samples a copy taken before it.
  if (batch.selfCopy && !paletted) {
    Image *copy = s.self_copy_image(*texture, error);
    if (!copy) return false;
    const RasterScale sc = texture->scale;
    const std::int32_t left = std::max(batch.copyX0, 0), top = std::max(batch.copyY0, 0);
    const std::int32_t right = std::min(batch.copyX1 + 1, static_cast<std::int32_t>(texture->nativeWidth));
    const std::int32_t bottom = std::min(batch.copyY1 + 1, static_cast<std::int32_t>(texture->nativeHeight));
    if (right > left && bottom > top) {
      s.touch({Use(texture)}, {Use(copy)});
      const std::uint32_t x0 = static_cast<std::uint32_t>(sc.First(left)), y0 = static_cast<std::uint32_t>(sc.First(top));
      const std::uint32_t x1 = static_cast<std::uint32_t>(sc.First(right)), y1 = static_cast<std::uint32_t>(sc.First(bottom));
      s.copy_rect(*texture, *copy, x0, y0, x1, y1);
      s.stats.selfCopies++;
      s.stats.selfCopyPixels += std::uint64_t{x1 - x0} * (y1 - y0);
    }
    texture = copy;
  }

  const std::uint32_t pushTexScale = tex_scale_word(batch, frame->scale, texture->scale);
  Impl::Pipeline ropPipeline = nullptr;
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
        s.touch({Use(frame), Use(depth)}, {Use(frame), Use(depth)});
        if (plan.wholeWords) s.clear_words(*frame, colour_word(v0));
        if (plan.depthClearable) s.clear_words(*depth, std::min(v0.z, batch.zMax));
        s.stats.wholeClears++;
        if (plan.wholeWords || !plan.writesFrame || alphaGone) {
          s.stats.batches++;
          return true;
        }
        state.fields[g::Ztest] = 0;  // only some lanes of the frame are left, with no depth
        ropWord = ropPipeline ? rop_word(state.fields, s.ropBlend) : 0u;
        ropPipeline = s.word_pipeline(state.fields, pushTexScale, ropWord);
      }
    }
    if (eligible && !(ropPipeline && s.ropFills)) {
      WordBuffer *fields = nullptr;
      if (!s.upload_words(state.fields, sizeof state.fields, fields, error)) return false;
      s.touch({Use(frame), Use(depth)}, {Use(frame), Use(depth)});
      bool first = true;
      for (const FillRect &r : rects) {
        const std::uint32_t push[9] = {static_cast<std::uint32_t>(r.x0), static_cast<std::uint32_t>(r.y0), static_cast<std::uint32_t>(r.x1),
                                       static_cast<std::uint32_t>(r.y1), colour_word(v0), v0.z, batch.zMax, sc.Above1x() ? 3u : 0u, sc.Ceil()};
        if (first) s.kernel(s.fillKernel.Get(), push, 9, {{0, fields->read.Get()}}, {{1, frame->words.Get()}, {2, depth != frame ? depth->words.Get() : nullptr}});
        else s.kernel_push(push, 9);
        first = false;
        s.groups(static_cast<std::uint32_t>(r.x1 - r.x0), static_cast<std::uint32_t>(r.y1 - r.y0));
        s.stats.fillPixels += static_cast<std::uint64_t>(r.x1 - r.x0) * static_cast<std::uint64_t>(r.y1 - r.y0);
      }
      s.stats.computeFills++;
      s.stats.batches++;
      return true;
    }
  }

  // Direct3D 11 does not read and write one image in a draw: where the others sample the target beside what they draw (the
  // renderer knows the two do not meet), this batch samples a copy of it.
  const bool writesSampled = ropPipeline ? (texture == frame && rop_frame_mask(ropWord) != 0) || (texture == depth && rop_depth_mask(ropWord) != 0)
                                         : texture == frame || texture == depth;
  if (writesSampled) {
    Image *copy = s.self_copy_image(*texture, error);
    if (!copy) return false;
    s.touch({Use(texture)}, {Use(copy)});
    s.copy_rect(*texture, *copy, 0, 0, texture->width, texture->height);
    s.hazardCopies++;
    s.hazardPixels += std::uint64_t{texture->width} * texture->height;
    texture = copy;
  }

  Impl::DeferredDraw record;
  if (!s.write_vertices(batch.vertices->data(), batch.vertices->size(), record.baseVertex, error)) return false;
  record.frame = frame->words.Get();
  record.depth = depth != frame ? depth->words.Get() : nullptr;
  record.textures[0] = texels->bytes.Get();
  record.textures[1] = texture->bytes.Get();
  record.state = state;
  record.width = frame->width;
  record.height = frame->height;
  draw_push(batch, frame->width, frame->height, sc, shift, pushTexScale, record.push);
  record.firstCommand = static_cast<std::uint32_t>(s.deferredCommands.size());
  const std::uint32_t vertexCount = static_cast<std::uint32_t>(batch.vertices->size());
  if (ropPipeline) {
    record.ropWord = ropWord;
    if (rop_frame_mask(ropWord) != 0) record.ropFrame = frame->target.Get();
    if (rop_depth_mask(ropWord) != 0) record.ropDepth = depth->target.Get();
    record.frame = record.depth = nullptr;
    s.stats.ropBatches++;
  }
  bool oneDraw = s.ordered || ropPipeline;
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
      if (!ropPipeline && s.plainDisjoint && batch.draws->size() <= 64u &&
          covers_much_of_target(x0, y0, x1, y1, sc, frame->width, frame->height, s.plainPercent) && batch_is_disjoint(batch, s.disjointGroup)) {
        // G6: here the road sheen's early out (IN-503) draws another picture than the generic core does (hw_core2_effect_toggles,
        // since G5; Vulkan is exact). Until that is understood the batch takes the plain variant, which is exact.
        constexpr bool sheen = false;
        command.pipeline = s.word_pipeline(state.fields, record.push[7], sheen ? kPlainEffectWord : kPlainWord);
        if (command.pipeline) {
          s.stats.plainBatches++;
          if (sheen) s.stats.sheensEarly++;
        }
      }
      if (!command.pipeline) {
        command.pipeline = s.triangle_pipeline(state.fields, record.push[7]);
        command.inOrder = s.ordered;
      }
      command.first = first;
      command.count = end - first;
      s.deferredCommands.push_back(command);
    }
  } else {
    // IN-466, IN-471: a primitive goes into the same draw as the ones before it until it may share a pixel with one of them.
    std::vector<PrimitiveShape> &group = s.disjointGroup;
    group.clear();
    std::array<PrimitiveShape, 2> shapes;
    const Impl::Pipeline trianglePipeline = s.ordered ? s.uber.Get() : s.triangle_pipeline(state.fields, record.push[7]);
    for (const gpu::GpuDraw &draw : *batch.draws) {
      if (draw.count == 0 || draw.first + draw.count > vertexCount) continue;
      std::int32_t a, b, c, d;
      draw_bounds(draw, a, b, c, d);
      Impl::DeferredCommand command;
      if (!scissor_rect(sc, limitX, limitY, a, b, c, d, command.scissor)) continue;
      command.topology = draw.topology;
      command.pipeline = draw.topology == gpu::GpuTopology::Triangles ? trianglePipeline : s.uber.Get();
      command.first = draw.first;
      command.count = draw.count;
      const bool waits = !s.groupDisjoint || waits_for_group(group, shapes, shapes_of_draw(batch, draw, shapes));
      if (draw.topology == gpu::GpuTopology::Points) {
        s.stats.points += draw.count;
        s.stats.pointQuads += draw.count;
      }
      // No wait and the next vertices of the same shader: the same draw, under both scissors.
      if (!waits && s.deferredCommands.size() > record.firstCommand) {
        Impl::DeferredCommand &previous = s.deferredCommands.back();
        if (previous.pipeline == command.pipeline && previous.topology == command.topology && previous.first + previous.count == command.first) {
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
  s.deferred.push_back(record);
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

bool GpuDx11::UploadGlm(const std::uint8_t *memory, const std::vector<std::pair<std::uint32_t, std::uint32_t>> &ranges, std::string &error) {
  Impl &s = *impl_;
  if (ranges.empty()) return true;
  if (!s.begin_recording(error)) return false;
  for (const auto &[offset, size] : ranges) {  // no draw reads the GLM
    if (size == 0 || std::uint64_t{offset} + size > kGlmBytes) continue;
    const D3D11_BOX box{offset, 0, 0, offset + size, 1, 1};
    s.context->UpdateSubresource(s.glm.buffer.Get(), 0, &box, memory + offset, 0, 0);
  }
  return true;
}

void GpuDx11::SetDecodeWindow(const std::uint8_t *memory, std::uint32_t firstPage, std::uint32_t pageCount) {
  impl_->windowMemory = memory;
  impl_->windowFirstPage = firstPage;
  impl_->windowPages = pageCount;
}

bool GpuDx11::DecodeTexture(ImageId id, std::uint32_t bp, std::uint32_t bw, std::uint32_t psm, std::uint32_t width, std::uint32_t height,
                            const std::uint32_t *palette, std::string &error, std::uint32_t originX, std::uint32_t originY) {
  Impl &s = *impl_;
  const Image *image = s.image_of(id);
  if (!image || originX + width > image->width || originY + height > image->height) {
    error = "CORE2 texture decode outside its image";
    return false;
  }
  if (!s.begin_recording(error)) return false;
  ID3D11ShaderResourceView *memory = nullptr;
  WordBuffer *colours = nullptr;
  std::uint32_t push[22] = {bp, bw, psm, width, height, palette ? 1u : 0u};
  push[12] = originX;  // IN-428
  push[13] = originY;
  if (!s.bind_window(memory, push[20], push[21], error)) return false;
  // The window and a palette of one size would share a buffer: the palette is 1 KiB, a window 8 at least.
  if (palette && !s.upload_words(palette, 256 * 4, colours, error)) return false;
  s.touch({}, {Use(image)});
  s.kernel(s.decodeKernel.Get(), push, 22,
           {{0, memory}, {1, s.glmTables.read.Get()}, {2, colours ? colours->read.Get() : s.glmTables.read.Get()}, {5, s.clut.read.Get()}}, {{3, image->words.Get()}});
  s.groups(width, height);
  s.stats.atlasUploads++;
  return true;
}

bool GpuDx11::DecodeTextureGpuClut(ImageId id, std::uint32_t bp, std::uint32_t bw, std::uint32_t psm, std::uint32_t width, std::uint32_t height,
                                   const GpuPalette &palette, std::string &error, std::uint32_t originX, std::uint32_t originY) {
  Impl &s = *impl_;
  const Image *image = s.image_of(id);
  if (!image || originX + width > image->width || originY + height > image->height) {
    error = "CORE2 texture decode outside its image";
    return false;
  }
  if (!s.begin_recording(error)) return false;
  ID3D11ShaderResourceView *memory = nullptr;
  std::uint32_t push[22] = {bp, bw, psm, width, height, 2u, 0u, palette.cpsm, palette.csa,
                            static_cast<std::uint32_t>(palette.texa & 0xFFu),          // TEXA.TA0
                            static_cast<std::uint32_t>((palette.texa >> 32) & 0xFFu),  // TEXA.TA1
                            static_cast<std::uint32_t>((palette.texa >> 15) & 1u),     // TEXA.AEM
                            originX, originY};
  if (!s.bind_window(memory, push[20], push[21], error)) return false;
  s.touch({}, {Use(image)});
  s.kernel(s.decodeKernel.Get(), push, 22,
           {{0, memory}, {1, s.glmTables.read.Get()}, {2, s.glmTables.read.Get()}, {5, s.clut.read.Get()}}, {{3, image->words.Get()}});
  s.groups(width, height);
  s.stats.atlasUploads++;
  return true;
}

bool GpuDx11::PaletteRowFromGpuClut(ImageId palettes, std::uint32_t row, std::uint32_t psm, const GpuPalette &palette, std::string &error) {
  Impl &s = *impl_;
  const Image *image = s.image_of(palettes);
  if (!image || image->width < 256 || row >= image->height) {
    error = "CORE2 palette row outside the palette image";
    return false;
  }
  if (!s.begin_recording(error)) return false;
  s.touch({Use(image, row)}, {Use(image, row)});
  const std::uint32_t push[22] = {0, 0, psm, 256, 1, 5u, 0, palette.cpsm, palette.csa, static_cast<std::uint32_t>(palette.texa & 0xFFu),
                                  static_cast<std::uint32_t>((palette.texa >> 32) & 0xFFu), static_cast<std::uint32_t>((palette.texa >> 15) & 1u), 0, row};
  s.kernel(s.decodeKernel.Get(), push, 22,
           {{0, s.glm.read.Get()}, {1, s.glmTables.read.Get()}, {2, s.glmTables.read.Get()}, {5, s.clut.read.Get()}}, {{3, image->words.Get()}});
  s.context->Dispatch(32, 1, 1);
  s.stats.paletteRows++;
  return true;
}

bool GpuDx11::ClutFromTarget(ImageId target, const ClutTargetLoad &load, std::string &error) {
  Impl &s = *impl_;
  const Image *image = s.image_of(target);
  if (!image) {
    error = "CORE2 CLUT load from a target image that does not exist";
    return false;
  }
  if (!s.begin_recording(error)) return false;
  s.touch({Use(image)}, {});
  const std::uint32_t push[18] = {load.cbp, load.cpsm, load.csm, load.csa, load.eightBit ? 1u : 0u, load.cbw, load.cou, load.cov, load.tbp, load.tbw,
                                  image->nativeWidth, image->nativeHeight, static_cast<std::uint32_t>(load.heldX0), static_cast<std::uint32_t>(load.heldY0),
                                  static_cast<std::uint32_t>(load.heldX1), static_cast<std::uint32_t>(load.heldY1), load.fullWord ? 1u : 0u,
                                  FloatBits(image->scale.Value())};
  s.kernel(s.clutTargetKernel.Get(), push, 18, {{0, s.glm.read.Get()}, {1, s.glmTables.read.Get()}, {2, s.inverseCt32.read.Get()}},
           {{3, image->words.Get()}, {5, s.clut.write.Get()}});
  s.context->Dispatch(4, 1, 1);
  s.stats.clutTargetLoads++;
  return true;
}

bool GpuDx11::MaterializeTarget(ImageId id, std::uint32_t psm, std::uint32_t tbp, std::uint32_t tbw, std::int32_t x0, std::int32_t y0, std::int32_t x1,
                                std::int32_t y1, bool fullWord, std::string &error) {
  Impl &s = *impl_;
  const Image *image = s.image_of(id);
  if (!image || x0 < 0 || y0 < 0 || x1 < x0 || y1 < y0) {
    error = "CORE2 GLM write of an image or rectangle that does not exist";
    return false;
  }
  if (!s.begin_recording(error)) return false;
  s.touch({Use(image)}, {});
  const std::uint32_t width = static_cast<std::uint32_t>(x1 - x0 + 1), height = static_cast<std::uint32_t>(y1 - y0 + 1);
  const std::uint32_t push[9] = {tbp, tbw, static_cast<std::uint32_t>(x0), static_cast<std::uint32_t>(y0), width, height, fullWord ? 1u : 0u,
                                 FloatBits(image->scale.Value()), psm};
  s.kernel(s.materializeKernel.Get(), push, 9, {{1, s.glmTables.read.Get()}}, {{0, s.glm.write.Get()}, {3, image->words.Get()}});
  s.groups(width, height);
  s.stats.materializations++;
  return true;
}

bool GpuDx11::WriteClut(std::uint32_t first, std::uint32_t count, const std::uint16_t *halfwords, std::string &error) {
  Impl &s = *impl_;
  if (count == 0) return true;
  if (first + count > 512) {
    error = "CORE2 GPU CLUT write past its 512 halfwords";
    return false;
  }
  if (!s.begin_recording(error)) return false;
  std::uint32_t values[512];
  for (std::uint32_t i = 0; i < count; ++i) values[i] = halfwords[first + i];
  const D3D11_BOX box{first * 4u, 0, 0, (first + count) * 4u, 1, 1};
  s.context->UpdateSubresource(s.clut.buffer.Get(), 0, &box, values, 0, 0);
  s.stats.clutWrites++;
  return true;
}

bool GpuDx11::ReadClut(std::uint16_t halfwords[512], std::string &error) {
  Impl &s = *impl_;
  if (!s.begin_recording(error) || !s.staging_bytes(512 * 4, error)) return false;
  const D3D11_BOX box{0, 0, 0, 512 * 4, 1, 1};
  s.context->CopySubresourceRegion(s.readback.Get(), 0, 0, 0, 0, s.clut.buffer.Get(), 0, &box);
  if (!s.read_back(s.readback.Get(), error, [&](const std::uint8_t *bytes, std::uint32_t) {
        const auto *values = reinterpret_cast<const std::uint32_t *>(bytes);
        for (std::uint32_t i = 0; i < 512; ++i) halfwords[i] = static_cast<std::uint16_t>(values[i]);
      })) return false;
  s.stats.clutReads++;
  return true;
}

bool GpuDx11::PatchFromGlm(ImageId id, std::uint32_t bp, std::uint32_t bw, std::uint32_t psm, std::int32_t x0, std::int32_t y0, std::int32_t x1,
                           std::int32_t y1, std::uint32_t mask, std::string &error) {
  Impl &s = *impl_;
  const Image *image = s.image_of(id);
  if (!image || x0 < 0 || y0 < 0 || x1 < x0 || y1 < y0) {
    error = "CORE2 GLM patch of an image or rectangle that does not exist";
    return false;
  }
  if (!s.begin_recording(error)) return false;
  s.touch({Use(image)}, {Use(image)});
  const std::uint32_t width = static_cast<std::uint32_t>(x1 - x0 + 1), height = static_cast<std::uint32_t>(y1 - y0 + 1);
  const std::uint32_t push[9] = {bp, bw, psm, static_cast<std::uint32_t>(x0), static_cast<std::uint32_t>(y0), width, height, image->scale.Q(), mask};
  s.kernel(s.patchGlmKernel.Get(), push, 9, {{0, s.glm.read.Get()}, {1, s.glmTables.read.Get()}}, {{3, image->words.Get()}});
  s.groups(image->scale.Size(push[3] + width) - image->scale.Size(push[3]), image->scale.Size(push[4] + height) - image->scale.Size(push[4]));
  s.stats.patches++;
  return true;
}

bool GpuDx11::Patch(ImageId id, std::int32_t x0, std::int32_t y0, std::int32_t x1, std::int32_t y1, const std::vector<std::uint32_t> &words,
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
  WordBuffer *source = nullptr;
  if (!s.upload_words(words.data(), words.size() * 4u, source, error)) return false;
  const std::uint32_t region = y0 == y1 ? static_cast<std::uint32_t>(y0) : kWholeImage;
  s.touch({Use(image, region)}, {Use(image, region)});
  const std::uint32_t push[7] = {0u, static_cast<std::uint32_t>(x0), static_cast<std::uint32_t>(y0), width, height, image->scale.Q(), mask};
  s.kernel(s.patchKernel.Get(), push, 7, {{0, source->read.Get()}}, {{1, image->words.Get()}});
  s.groups(image->scale.Size(push[1] + width) - image->scale.Size(push[1]), image->scale.Size(push[2] + height) - image->scale.Size(push[2]));
  s.stats.patches++;
  return true;
}

bool GpuDx11::Reduce(ImageId id, std::int32_t x0, std::int32_t y0, std::int32_t x1, std::int32_t y1, std::vector<std::uint32_t> &words, std::string &error) {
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

bool GpuDx11::ReduceMany(const std::vector<ReduceRequest> &requests, std::vector<std::vector<std::uint32_t>> &words, std::string &error) {
  Impl &s = *impl_;
  error.clear();
  std::vector<std::uint64_t> offsets;
  std::uint64_t total = 0;
  for (const ReduceRequest &r : requests) {
    if (!s.image_of(r.id) || r.x0 < 0 || r.y0 < 0 || r.x1 < r.x0 || r.y1 < r.y0) {
      error = "CORE2 reduces an image or rectangle that does not exist";
      return false;
    }
    offsets.push_back(total);
    total += static_cast<std::uint64_t>(r.x1 - r.x0 + 1) * static_cast<std::uint64_t>(r.y1 - r.y0 + 1) * 4u;
  }
  if (total > kReadbackBytes) return false;  // empty error: reduce one by one
  if (!s.begin_recording(error)) return false;
  s.flush_draws();
  const std::uint32_t bytes = static_cast<std::uint32_t>(total);
  if (!s.reduced_room(bytes, error) || !s.staging_bytes(bytes, error)) return false;
  for (std::size_t i = 0; i < requests.size(); ++i) {
    const ReduceRequest &r = requests[i];
    s.reduce(*s.image_of(r.id), r.x0, r.y0, static_cast<std::uint32_t>(r.x1 - r.x0 + 1), static_cast<std::uint32_t>(r.y1 - r.y0 + 1),
             static_cast<std::uint32_t>(offsets[i] / 4u));
    s.stats.reductions++;
  }
  const D3D11_BOX box{0, 0, 0, bytes, 1, 1};
  s.context->CopySubresourceRegion(s.readback.Get(), 0, 0, 0, 0, s.reduced.buffer.Get(), 0, &box);
  words.resize(requests.size());
  return s.read_back(s.readback.Get(), error, [&](const std::uint8_t *from, std::uint32_t) {
    for (std::size_t i = 0; i < requests.size(); ++i) {
      const ReduceRequest &r = requests[i];
      words[i].resize(static_cast<std::size_t>(r.x1 - r.x0 + 1) * static_cast<std::size_t>(r.y1 - r.y0 + 1));
      std::memcpy(words[i].data(), from + offsets[i], words[i].size() * 4u);
    }
  });
}

bool GpuDx11::ReduceLater(ImageId id, std::int32_t x0, std::int32_t y0, std::int32_t x1, std::int32_t y1, std::uint32_t &ticket, std::string &error) {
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
  Impl::LaterReduce &later = s.laterReduces[index];
  if (later.count != 0) {  // its last result was never taken
    std::vector<std::uint32_t> unused;
    if (!TakeReduced(index, unused, error)) return false;
  }
  if (!s.begin_recording(error)) return false;
  s.flush_draws();
  const std::uint32_t bytes = width * height * 4u;
  if (!s.reduced_room(bytes, error) || (!later.buffer && !s.make_staging(later.buffer, Impl::kLaterWords * 4u, error))) return false;
  s.reduce(*image, x0, y0, width, height, 0);
  const D3D11_BOX box{0, 0, 0, bytes, 1, 1};
  s.context->CopySubresourceRegion(later.buffer.Get(), 0, 0, 0, 0, s.reduced.buffer.Get(), 0, &box);
  s.stats.reductions++;
  s.stats.laterReductions++;
  later.count = width * height;
  s.laterNext = (index + 1u) % Impl::kLaterSlots;
  ticket = index;
  return true;
}

bool GpuDx11::StoreLater(ImageId id, std::int32_t x0, std::int32_t y0, std::int32_t x1, std::int32_t y1, std::string &error) {
  Impl &s = *impl_;
  error.clear();
  const Image *image = s.image_of(id);
  const std::uint32_t width = static_cast<std::uint32_t>(x1 - x0 + 1), height = static_cast<std::uint32_t>(y1 - y0 + 1);
  if (!image || x0 < 0 || y0 < 0 || x1 < x0 || y1 < y0 || std::uint64_t{width} * height > kStoreWords) {
    error = "CORE2 stores an image or rectangle that does not exist or is too large";
    return false;
  }
  if (!s.begin_recording(error)) return false;
  s.flush_draws();
  const std::uint32_t bytes = width * height * 4u;
  if (!s.reduced_room(bytes, error) || (!s.storeResult.buffer && !s.make_staging(s.storeResult.buffer, kStoreWords * 4u, error))) return false;
  s.reduce(*image, x0, y0, width, height, 0);
  const D3D11_BOX box{0, 0, 0, bytes, 1, 1};
  s.context->CopySubresourceRegion(s.storeResult.buffer.Get(), 0, 0, 0, 0, s.reduced.buffer.Get(), 0, &box);
  s.stats.reductions++;
  s.storeResult.count = width * height;
  return true;
}

bool GpuDx11::TakeStore(std::vector<std::uint32_t> &words, std::string &error) {
  Impl &s = *impl_;
  error.clear();
  if (s.storeResult.count == 0) {
    error = "CORE2 has no stored rectangle";
    return false;
  }
  const std::uint32_t count = s.storeResult.count;
  s.storeResult.count = 0;
  return s.read_back(s.storeResult.buffer.Get(), error, [&](const std::uint8_t *from, std::uint32_t) {
    words.resize(count);
    std::memcpy(words.data(), from, std::size_t{count} * 4u);
  });
}

bool GpuDx11::TakeReduced(std::uint32_t ticket, std::vector<std::uint32_t> &words, std::string &error) {
  Impl &s = *impl_;
  error.clear();
  if (ticket >= Impl::kLaterSlots || s.laterReduces[ticket].count == 0) return false;
  Impl::LaterReduce &result = s.laterReduces[ticket];
  D3D11_MAPPED_SUBRESOURCE mapped{};
  const HRESULT hr = s.context->Map(result.buffer.Get(), 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &mapped);
  if (hr == DXGI_ERROR_WAS_STILL_DRAWING || !check(hr, "Map (later)", error)) return false;
  words.resize(result.count);
  std::memcpy(words.data(), mapped.pData, std::size_t{result.count} * 4u);
  s.context->Unmap(result.buffer.Get(), 0);
  result.count = 0;
  return true;
}

bool GpuDx11::Tone(ImageId id, std::uint32_t nativeWidth, std::uint32_t nativeHeight, const std::uint32_t palette[256], std::string &error) {
  Impl &s = *impl_;
  const Image *image = s.image_of(id);
  if (!image) {
    error = "CORE2 tone pass on an image that does not exist";
    return false;
  }
  if (!s.begin_recording(error)) return false;
  WordBuffer *colours = nullptr;
  if (!s.upload_words(palette, 256 * 4, colours, error)) return false;
  s.touch({Use(image)}, {Use(image)});
  const std::uint32_t push[2] = {image->scale.Size(std::min(nativeWidth, image->nativeWidth)), image->scale.Size(std::min(nativeHeight, image->nativeHeight))};
  s.kernel(s.toneKernel.Get(), push, 2, {{0, colours->read.Get()}}, {{1, image->words.Get()}});
  s.groups(push[0], push[1]);
  s.stats.tones++;
  return true;
}

bool GpuDx11::Compose(const std::uint32_t words[28], ImageId sourceA, ImageId sourceB, std::uint32_t outWidth, std::uint32_t outHeight, std::string &error) {
  Impl &s = *impl_;
  if (outWidth == 0 || outHeight == 0) {
    error = "CORE2 compose of an empty display";
    return false;
  }
  if (!s.begin_recording(error)) return false;
  if (!s.post_image(s.display, outWidth, outHeight, error)) return false;
  const Image *a = s.image_of(sourceA), *b = s.image_of(sourceB);
  if (!a) a = &s.atlas;
  if (!b) b = &s.atlas;
  s.touch({Use(a), Use(b)}, {Use(&s.display)});
  s.kernel(s.composeKernel.Get(), words, 28, {{1, a->bytes.Get()}, {2, b->bytes.Get()}}, {{3, s.display.words.Get()}});
  s.groups(outWidth, outHeight);
  s.stats.composes++;
  return true;
}

std::uint64_t GpuDx11::DisplayImage() const { return reinterpret_cast<std::uint64_t>(impl_->display.image.Get()); }
std::uint64_t GpuDx11::FxaaImage() const { return reinterpret_cast<std::uint64_t>(impl_->fxaa.image.Get()); }
std::uint64_t GpuDx11::PresentImage() const { return reinterpret_cast<std::uint64_t>(impl_->presentOut.image.Get()); }

bool GpuDx11::Deinterlace(const gpu::GpuDrawer::DeinterlaceStep &step, std::string &error) {
  Impl &s = *impl_;
  if (step.width == 0 || step.height == 0 || step.width > s.display.width || step.height > s.display.height ||
      step.current >= gpu::kGpuDeinterlaceHistory || step.mode < 2 || step.mode > 6) {
    error = "CORE2 deinterlace outside the display image";
    return false;
  }
  static_assert(gpu::kGpuDeinterlaceHistory == 4);
  if (!s.begin_recording(error)) return false;
  for (Image &image : s.deinterlaceHistory) {
    if (!s.post_image(image, step.width, step.height, error)) return false;
  }
  if (!s.post_image(s.deinterlaceWoven, step.width, step.height, error) || !s.post_image(s.deinterlaceOutput, step.width, step.height, error)) return false;
  s.copy_rect(s.display, s.deinterlaceHistory[step.current], 0, 0, step.width, step.height);  // no draw uses the display's images
  const auto dispatch = [&](std::uint32_t mode) {
    const std::uint32_t push[14] = {mode, step.width, step.height, s.scale.Ceil(), step.rowParity, step.field, step.current, step.previousSame,
                                    step.previousOther, step.haveOutput ? 1u : 0u, step.thresholdPermille, step.initWoven ? 1u : 0u, step.rowStep,
                                    step.olderOther};
    s.kernel(s.deinterlaceKernel.Get(), push, 14, {},
             {{0, s.deinterlaceHistory[0].words.Get()}, {1, s.deinterlaceHistory[1].words.Get()}, {2, s.deinterlaceHistory[2].words.Get()},
              {3, s.deinterlaceHistory[3].words.Get()}, {4, s.deinterlaceWoven.words.Get()}, {5, s.deinterlaceOutput.words.Get()}, {6, s.display.words.Get()}});
    s.groups(step.width, step.height);
  };
  if (step.mode == 2 || step.mode == 3) dispatch(1);  // the weave update first
  dispatch(step.mode);
  if (step.mode >= 5) s.copy_rect(s.display, s.deinterlaceOutput, 0, 0, step.width, step.height);
  s.stats.deinterlaces++;
  return true;
}

bool GpuDx11::Fxaa(std::uint32_t width, std::uint32_t height, std::string &error) {
  Impl &s = *impl_;
  if (width == 0 || height == 0 || width > s.display.width || height > s.display.height) {
    error = "CORE2 FXAA outside the display image";
    return false;
  }
  if (!s.begin_recording(error) || !s.post_image(s.fxaa, s.display.width, s.display.height, error)) return false;
  const std::uint32_t push[2] = {width, height};
  s.kernel(s.fxaaKernel.Get(), push, 2, {}, {{0, s.display.words.Get()}, {1, s.fxaa.words.Get()}});
  s.groups(width, height);
  s.stats.fxaaFrames++;
  return true;
}

bool GpuDx11::PresentScale(bool fromFxaa, std::uint32_t width, std::uint32_t height, std::uint32_t outWidth, std::uint32_t outHeight, float sharpness, std::uint32_t picture,
                           std::string &error) {
  Impl &s = *impl_;
  Image &source = fromFxaa ? s.fxaa : s.display;
  if (width == 0 || height == 0 || width > source.width || height > source.height || outWidth == 0 || outHeight == 0 || outWidth > kMaxSide ||
      outHeight > kMaxSide) {
    error = "CORE2 presentation resampling outside the display image";
    return false;
  }
  if (!s.begin_recording(error)) return false;
  const auto pass = [&](std::uint32_t mode, Image &from, std::uint32_t fromWidth, std::uint32_t fromHeight, Image &to, std::uint32_t toWidth,
                        std::uint32_t toHeight) {
    if (!s.post_image(to, toWidth, toHeight, error)) return false;
    const std::uint32_t push[6] = {fromWidth, fromHeight, toWidth, toHeight, mode, FloatBits(sharpness)};
    s.kernel(s.presentKernel.Get(), push, 6, {}, {{0, from.words.Get()}, {1, to.words.Get()}});
    s.groups(toWidth, toHeight);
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

bool GpuDx11::ReadDisplay(std::uint32_t width, std::uint32_t height, std::vector<std::uint32_t> &pixels, std::string &error, bool presentScaled, bool fxaa) {
  Impl &s = *impl_;
  const Image &source = presentScaled ? s.presentOut : fxaa ? s.fxaa : s.display;
  width = std::min(width, source.width);
  height = std::min(height, source.height);
  pixels.resize(std::size_t{width} * height);
  return s.read_words(source, width, height, pixels.data(), error);
}

bool GpuDx11::ReadImage(ImageId id, std::uint32_t width, std::uint32_t height, std::vector<std::uint32_t> &words, std::string &error) {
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

bool GpuDx11::Submit(bool wait, std::string &error) { return impl_->submit(wait, error); }

// The profile of isolated commands is IronVKGS's and IronDX12GS's: here the runtime joins and orders them as it likes.
bool GpuDx11::ProfileStart(std::string &) { return true; }
bool GpuDx11::ProfileReport(std::string &) { return true; }

}  // namespace coregs::core2
