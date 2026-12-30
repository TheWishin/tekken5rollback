// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 IronGS Core contributors
#include "hw_dx12_present.hpp"

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

#include <atomic>
#include <chrono>
#include <cstring>

namespace coregs::shaders::dx12 {
extern const unsigned char core2_present_blit_dxil[];
extern const std::size_t core2_present_blit_dxil_size;
}  // namespace coregs::shaders::dx12

namespace coregs::dx12 {
namespace {

using Microsoft::WRL::ComPtr;
using coregs::dxgi::kMaxBuffers;
using coregs::dxgi::kSlots;
using Frame = coregs::dxgi::Presenter::Frame;

constexpr std::uint32_t kViews = kSlots * 2 + 1;  // per slot its picture and the frame it shows; the uploaded CPU frame

bool ok(HRESULT hr, const char *what, std::string &error) {
  if (SUCCEEDED(hr)) return true;
  error = std::string(what) + " failed " + hresult_text(hr);
  return false;
}

class PresentApi final : public coregs::dxgi::Presenter::Api {
public:
  explicit PresentApi(const Handles &handles)
      : caps(handles.caps), device(static_cast<ID3D12Device10 *>(handles.device)), drawQueue(static_cast<ID3D12CommandQueue *>(handles.queue)),
        dxgi(static_cast<IDXGIFactory6 *>(handles.factory)) {}
  ~PresentApi() override {
    for (HANDLE handle : {drawEvent, idleEvent}) {
      if (handle) CloseHandle(handle);
    }
  }

private:
  Caps caps;
  ComPtr<ID3D12Device10> device;
  ComPtr<ID3D12CommandQueue> drawQueue, showQueue;
  ComPtr<IDXGIFactory6> dxgi;
  ComPtr<IDXGISwapChain3> swapchain;
  ComPtr<ID3D12Resource> buffers[kMaxBuffers];
  std::uint32_t width = 0, height = 0;

  struct Slot {
    ComPtr<ID3D12Resource> picture;
    ComPtr<ID3D12CommandAllocator> drawAllocator, showAllocator;
    ComPtr<ID3D12GraphicsCommandList7> drawList, showList;
    std::uint64_t drawn = 0;  // of drawFence: written before the picture is handed over
    std::atomic<std::uint64_t> copied{0};  // of showFence
  } slots[kSlots];
  ComPtr<ID3D12Fence> drawFence, showFence;
  std::uint64_t drawValue = 0;  // GS thread
  std::uint64_t showValue = 0;  // presentation thread
  HANDLE drawEvent = nullptr, idleEvent = nullptr;

  ComPtr<ID3D12DescriptorHeap> views, viewsCpu;
  UINT viewStep = 0;
  ComPtr<ID3D12RootSignature> root;
  ComPtr<ID3D12PipelineState> blit;
  ComPtr<ID3D12Resource> uploadBuffer, uploadImage;  // a frame composed on the CPU
  std::uint8_t *uploadMapped = nullptr;
  std::uint32_t uploadWidth = 0, uploadHeight = 0, uploadPitch = 0;

  // ---- Creation -----------------------------------------------------------------------------------------------------------
  bool create(std::string &error) override {
    D3D12_COMMAND_QUEUE_DESC queueDesc{};
    queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    queueDesc.Priority = D3D12_COMMAND_QUEUE_PRIORITY_HIGH;  // one copy a picture, when the display has room for it
    ComPtr<ID3D12CommandQueue> queue;
    if (!ok(device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&queue)), "CreateCommandQueue (presentation)", error) ||
        !ok(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&drawFence)), "CreateFence", error) ||
        !ok(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&showFence)), "CreateFence", error)) return false;
    drawEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    idleEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    for (Slot &s : slots) {
      if (!ok(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&s.drawAllocator)), "CreateCommandAllocator", error) ||
          !ok(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&s.showAllocator)), "CreateCommandAllocator", error) ||
          !ok(device->CreateCommandList1(0, D3D12_COMMAND_LIST_TYPE_DIRECT, D3D12_COMMAND_LIST_FLAG_NONE, IID_PPV_ARGS(&s.drawList)), "CreateCommandList1", error) ||
          !ok(device->CreateCommandList1(0, D3D12_COMMAND_LIST_TYPE_DIRECT, D3D12_COMMAND_LIST_FLAG_NONE, IID_PPV_ARGS(&s.showList)), "CreateCommandList1", error)) {
        return false;
      }
    }
    D3D12_DESCRIPTOR_HEAP_DESC heap{};
    heap.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    heap.NumDescriptors = kViews;
    heap.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if (!ok(device->CreateDescriptorHeap(&heap, IID_PPV_ARGS(&views)), "CreateDescriptorHeap", error)) return false;
    heap.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;  // ClearUnorderedAccessView reads its descriptor from one like this
    if (!ok(device->CreateDescriptorHeap(&heap, IID_PPV_ARGS(&viewsCpu)), "CreateDescriptorHeap", error)) return false;
    viewStep = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

    // The bilinear blit: constants b1, source u0, picture u1.
    D3D12_DESCRIPTOR_RANGE1 ranges[2] = {{D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 1, 0, 0, D3D12_DESCRIPTOR_RANGE_FLAG_NONE, 0},
                                         {D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 1, 1, 0, D3D12_DESCRIPTOR_RANGE_FLAG_NONE, 0}};
    D3D12_ROOT_PARAMETER1 parameters[3] = {};
    parameters[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    parameters[0].Constants = {1, 0, 7};
    for (int i = 0; i < 2; ++i) {
      parameters[1 + i].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
      parameters[1 + i].DescriptorTable = {1, &ranges[i]};
    }
    D3D12_VERSIONED_ROOT_SIGNATURE_DESC desc{};
    desc.Version = D3D_ROOT_SIGNATURE_VERSION_1_1;
    desc.Desc_1_1 = {3, parameters, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_NONE};
    const auto serialize = reinterpret_cast<PFN_D3D12_SERIALIZE_VERSIONED_ROOT_SIGNATURE>(
        reinterpret_cast<void *>(GetProcAddress(GetModuleHandleW(L"d3d12.dll"), "D3D12SerializeVersionedRootSignature")));
    ComPtr<ID3DBlob> blob, messages;
    if (!serialize || FAILED(serialize(&desc, &blob, &messages))) {
      error = "the presentation's root signature was not accepted";
      return false;
    }
    if (!ok(device->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&root)), "CreateRootSignature", error)) return false;
    D3D12_COMPUTE_PIPELINE_STATE_DESC pipeline{};
    pipeline.pRootSignature = root.Get();
    pipeline.CS = {shaders::dx12::core2_present_blit_dxil, shaders::dx12::core2_present_blit_dxil_size};
    if (!ok(device->CreateComputePipelineState(&pipeline, IID_PPV_ARGS(&blit)), "CreateComputePipelineState (presentation)", error)) return false;
    showQueue = queue;
    return true;
  }

  D3D12_CPU_DESCRIPTOR_HANDLE cpu(std::uint32_t i, ID3D12DescriptorHeap *heap) const {
    D3D12_CPU_DESCRIPTOR_HANDLE at = heap->GetCPUDescriptorHandleForHeapStart();
    at.ptr += std::size_t{i} * viewStep;
    return at;
  }
  D3D12_GPU_DESCRIPTOR_HANDLE gpu(std::uint32_t i) const {
    D3D12_GPU_DESCRIPTOR_HANDLE at = views->GetGPUDescriptorHandleForHeapStart();
    at.ptr += std::uint64_t{i} * viewStep;
    return at;
  }
  void write_view(std::uint32_t i, ID3D12Resource *image, bool clearable = false) {
    D3D12_UNORDERED_ACCESS_VIEW_DESC desc{};
    desc.Format = DXGI_FORMAT_R32_UINT;
    desc.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D;
    device->CreateUnorderedAccessView(image, nullptr, &desc, cpu(i, views.Get()));
    if (clearable) device->CreateUnorderedAccessView(image, nullptr, &desc, cpu(i, viewsCpu.Get()));
  }
  bool make_image(std::uint32_t w, std::uint32_t h, ComPtr<ID3D12Resource> &out, std::string &error) {
    const D3D12_HEAP_PROPERTIES heap{D3D12_HEAP_TYPE_DEFAULT};
    D3D12_RESOURCE_DESC1 desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width = w;
    desc.Height = h;
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_TYPELESS;
    desc.SampleDesc = {1, 0};
    desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    return ok(device->CreateCommittedResource3(&heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_BARRIER_LAYOUT_DIRECT_QUEUE_COMMON, nullptr, nullptr, 0,
                                               nullptr, IID_PPV_ARGS(out.ReleaseAndGetAddressOf())),
              "CreateCommittedResource3 (picture)", error);
  }

  IUnknown *swapchain_device() const override { return showQueue.Get(); }
  IDXGIFactory2 *factory() const override { return dxgi.Get(); }
  bool tearing() const override { return caps.tearing; }
  long lost() const override { return device->GetDeviceRemovedReason(); }

  bool size(IDXGISwapChain1 *of, std::uint32_t count, std::uint32_t w, std::uint32_t h, std::string &error) override {
    width = w;
    height = h;
    if (!ok(of->QueryInterface(IID_PPV_ARGS(swapchain.ReleaseAndGetAddressOf())), "IDXGISwapChain3", error)) return false;
    for (std::uint32_t i = 0; i < count; ++i) {
      if (!ok(swapchain->GetBuffer(i, IID_PPV_ARGS(buffers[i].ReleaseAndGetAddressOf())), "GetBuffer", error)) return false;
    }
    for (std::uint32_t i = 0; i < kSlots; ++i) {
      if (!make_image(width, height, slots[i].picture, error)) return false;
      write_view(i * 2, slots[i].picture.Get(), true);
    }
    return true;
  }
  void release() override {
    for (auto &buffer : buffers) buffer.Reset();
    for (Slot &s : slots) s.picture.Reset();
    swapchain.Reset();
  }

  // ---- The GS thread: the picture -----------------------------------------------------------------------------------------
  template <typename Call>
  void timed(double &total, Call &&call) {
    const auto start = std::chrono::steady_clock::now();
    call();
    total += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count();
  }
  void wait_drawn(std::uint64_t value) {
    if (drawFence->GetCompletedValue() >= value) return;
    timed(fence_us, [&] {
      if (SUCCEEDED(drawFence->SetEventOnCompletion(value, drawEvent))) WaitForSingleObject(drawEvent, INFINITE);
    });
  }
  static void everything_before(ID3D12GraphicsCommandList7 *list) {
    const D3D12_GLOBAL_BARRIER all{D3D12_BARRIER_SYNC_ALL, D3D12_BARRIER_SYNC_ALL, D3D12_BARRIER_ACCESS_COMMON, D3D12_BARRIER_ACCESS_COMMON};
    D3D12_BARRIER_GROUP group{};
    group.Type = D3D12_BARRIER_TYPE_GLOBAL;
    group.NumBarriers = 1;
    group.pGlobalBarriers = &all;
    list->Barrier(1, &group);
  }
  static D3D12_TEXTURE_COPY_LOCATION whole(ID3D12Resource *image) {
    D3D12_TEXTURE_COPY_LOCATION at{};
    at.pResource = image;
    at.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    return at;
  }
  bool upload(ID3D12GraphicsCommandList7 *list, const Frame &frame) {  // a frame composed on the CPU: the previous one's copy finishes first
    std::string error;
    wait_drawn(drawValue);
    if (!uploadImage || uploadWidth != frame.width || uploadHeight != frame.height) {
      uploadPitch = (frame.width * 4u + D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1u) & ~(D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1u);
      const D3D12_HEAP_PROPERTIES heap{D3D12_HEAP_TYPE_UPLOAD};
      D3D12_RESOURCE_DESC desc{};
      desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
      desc.Width = std::uint64_t{uploadPitch} * frame.height;
      desc.Height = desc.DepthOrArraySize = desc.MipLevels = 1;
      desc.SampleDesc = {1, 0};
      desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
      void *mapped = nullptr;
      uploadMapped = nullptr;
      if (!make_image(frame.width, frame.height, uploadImage, error) ||
          FAILED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                                 IID_PPV_ARGS(uploadBuffer.ReleaseAndGetAddressOf()))) ||
          FAILED(uploadBuffer->Map(0, nullptr, &mapped))) {
        uploadImage.Reset();
        return false;
      }
      uploadMapped = static_cast<std::uint8_t *>(mapped);
      uploadWidth = frame.width;
      uploadHeight = frame.height;
      write_view(kSlots * 2, uploadImage.Get());
    }
    for (std::uint32_t y = 0; y < frame.height; ++y) {
      std::memcpy(uploadMapped + std::size_t{y} * uploadPitch, frame.pixels + std::size_t{y} * frame.width, std::size_t{frame.width} * 4u);
    }
    D3D12_TEXTURE_COPY_LOCATION from{};
    from.pResource = uploadBuffer.Get();
    from.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    from.PlacedFootprint.Footprint = {DXGI_FORMAT_R8G8B8A8_UNORM, frame.width, frame.height, 1, uploadPitch};
    const D3D12_TEXTURE_COPY_LOCATION to = whole(uploadImage.Get());
    list->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
    everything_before(list);
    return true;
  }

  void draw(std::uint32_t index, const Frame *frame, const PresentRect &rect) override {
    Slot &s = slots[index];
    wait_drawn(s.drawn);
    s.drawAllocator->Reset();
    s.drawList->Reset(s.drawAllocator.Get(), nullptr);
    ID3D12GraphicsCommandList7 *list = s.drawList.Get();
    ID3D12DescriptorHeap *heaps[] = {views.Get()};
    list->SetDescriptorHeaps(1, heaps);
    everything_before(list);  // the composed frame, written by the renderer's submission before this one
    const bool hasFrame = frame && frame->width != 0 && frame->height != 0 && rect.width != 0 && rect.height != 0;
    if (!hasFrame || rect.width != width || rect.height != height) {
      const UINT black[4] = {0, 0, 0, 0};
      list->ClearUnorderedAccessViewUint(gpu(index * 2), cpu(index * 2, viewsCpu.Get()), s.picture.Get(), black, 0, nullptr);
      everything_before(list);
    }
    if (hasFrame && (frame->image || (frame->pixels && upload(list, *frame)))) {
      ID3D12Resource *source = frame->image ? static_cast<ID3D12Resource *>(frame->image) : uploadImage.Get();
      if (frame->width == rect.width && frame->height == rect.height) {  // resampled to the window already (FSR or Lanczos)
        const D3D12_TEXTURE_COPY_LOCATION from = whole(source), to = whole(s.picture.Get());
        const D3D12_BOX box{0, 0, 0, rect.width, rect.height, 1};
        list->CopyTextureRegion(&to, rect.left, rect.top, 0, &from, &box);
      } else {
        std::uint32_t view = kSlots * 2;
        if (frame->image) write_view(view = index * 2 + 1, source);  // this slot's own: its last list has run
        std::uint32_t levels = 1;  // the levels IronVKGS gives its blit image (IN-375)
        while (levels < 4 && (frame->width >> levels) >= 320 && (frame->height >> levels) >= 224) ++levels;
        const std::uint32_t push[7] = {frame->width, frame->height, present_box_halvings(frame->width, frame->height, rect.width, rect.height, levels),
                                       rect.left,    rect.top,      rect.width, rect.height};
        list->SetComputeRootSignature(root.Get());
        list->SetPipelineState(blit.Get());
        list->SetComputeRoot32BitConstants(0, 7, push, 0);
        list->SetComputeRootDescriptorTable(1, gpu(view));
        list->SetComputeRootDescriptorTable(2, gpu(index * 2));
        list->Dispatch((rect.width + 7u) / 8u, (rect.height + 7u) / 8u, 1);
      }
      everything_before(list);
    }
    list->Close();
    timed(submit_us, [&] {
      ID3D12CommandList *lists[] = {list};
      drawQueue->ExecuteCommandLists(1, lists);
      drawQueue->Signal(drawFence.Get(), s.drawn = ++drawValue);
    });
  }

  // ---- The presentation thread ----------------------------------------------------------------------------------------------
  void show(std::uint32_t slot) override {
    Slot &s = slots[slot];
    const UINT index = swapchain->GetCurrentBackBufferIndex();
    s.showAllocator->Reset();  // the copy of this slot's last picture has run (hand_over_decision)
    s.showList->Reset(s.showAllocator.Get(), nullptr);
    ID3D12GraphicsCommandList7 *list = s.showList.Get();
    D3D12_TEXTURE_BARRIER barrier{};
    barrier.pResource = buffers[index].Get();
    barrier.Subresources.IndexOrFirstMipLevel = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    D3D12_BARRIER_GROUP group{};
    group.Type = D3D12_BARRIER_TYPE_TEXTURE;
    group.NumBarriers = 1;
    group.pTextureBarriers = &barrier;
    const auto change = [&](bool toCopy) {
      barrier.SyncBefore = toCopy ? D3D12_BARRIER_SYNC_NONE : D3D12_BARRIER_SYNC_COPY;
      barrier.SyncAfter = toCopy ? D3D12_BARRIER_SYNC_COPY : D3D12_BARRIER_SYNC_NONE;
      barrier.AccessBefore = toCopy ? D3D12_BARRIER_ACCESS_NO_ACCESS : D3D12_BARRIER_ACCESS_COPY_DEST;
      barrier.AccessAfter = toCopy ? D3D12_BARRIER_ACCESS_COPY_DEST : D3D12_BARRIER_ACCESS_NO_ACCESS;
      barrier.LayoutBefore = toCopy ? D3D12_BARRIER_LAYOUT_PRESENT : D3D12_BARRIER_LAYOUT_COPY_DEST;
      barrier.LayoutAfter = toCopy ? D3D12_BARRIER_LAYOUT_COPY_DEST : D3D12_BARRIER_LAYOUT_PRESENT;
      list->Barrier(1, &group);
    };
    change(true);
    const D3D12_TEXTURE_COPY_LOCATION from = whole(s.picture.Get()), to = whole(buffers[index].Get());
    list->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
    change(false);
    list->Close();
    showQueue->Wait(drawFence.Get(), s.drawn);  // on the GPU
    ID3D12CommandList *lists[] = {list};
    showQueue->ExecuteCommandLists(1, lists);
    const std::uint64_t value = ++showValue;
    showQueue->Signal(showFence.Get(), value);
    s.copied = value;
  }
  bool copied(std::uint32_t slot) const override { return showFence->GetCompletedValue() >= slots[slot].copied; }

  void wait_idle() override {
    // Present queues work of its own behind the copy's signal, on the back buffer about to be released: a later value covers it.
    // The presentation thread, the only other user of this queue and of showValue, is idle.
    showQueue->Signal(showFence.Get(), ++showValue);
    for (const auto &[fence, value] : {std::pair{drawFence.Get(), drawValue}, {showFence.Get(), showValue}}) {
      if (fence->GetCompletedValue() < value && SUCCEEDED(fence->SetEventOnCompletion(value, idleEvent))) WaitForSingleObject(idleEvent, INFINITE);
    }
  }
};

}  // namespace

std::unique_ptr<coregs::dxgi::Presenter> MakePresenter(const Handles &handles) {
  return std::make_unique<coregs::dxgi::Presenter>(std::make_unique<PresentApi>(handles));
}

}  // namespace coregs::dx12
