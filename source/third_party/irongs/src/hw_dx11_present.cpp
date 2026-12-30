// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 IronGS Core contributors
#include "hw_dx11_present.hpp"

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <d3d11_4.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

#include <atomic>
#include <chrono>
#include <cstring>

namespace coregs::shaders::dx11 {
extern const unsigned char core2_present_blit_dxbc[];
extern const std::size_t core2_present_blit_dxbc_size;
}  // namespace coregs::shaders::dx11

namespace coregs::dx11 {
namespace {

using Microsoft::WRL::ComPtr;
using coregs::dxgi::kSlots;
using Frame = coregs::dxgi::Presenter::Frame;

bool ok(HRESULT hr, const char *what, std::string &error) {
  if (SUCCEEDED(hr)) return true;
  error = std::string(what) + " failed " + hresult_text(hr);
  return false;
}

class PresentApi final : public coregs::dxgi::Presenter::Api {
public:
  explicit PresentApi(const Handles &handles)
      : caps(handles.caps), device(static_cast<ID3D11Device *>(handles.device)), context(static_cast<ID3D11DeviceContext *>(handles.context)),
        dxgi(static_cast<IDXGIFactory2 *>(handles.factory)), adapter(static_cast<IDXGIAdapter1 *>(handles.adapter)) {}

private:
  Caps caps;
  ComPtr<ID3D11Device> device, showDevice;
  ComPtr<ID3D11DeviceContext> context, showContext;  // the GS thread's; the presentation thread's
  ComPtr<IDXGIFactory2> dxgi;
  ComPtr<IDXGIAdapter1> adapter;
  ComPtr<IDXGISwapChain1> swapchain;
  std::uint32_t width = 0, height = 0;

  struct Slot {
    ComPtr<ID3D11Texture2D> picture, shown;  // the same memory, seen by each device
    ComPtr<IDXGIKeyedMutex> drawLock, showLock;
    ComPtr<ID3D11UnorderedAccessView> words;
    ComPtr<ID3D11Query> done;  // of showDevice: the copy to the back buffer has run
    std::atomic<bool> pending{false};
  } slots[kSlots];
  ComPtr<ID3D11Query> drawIdle, showIdle;

  ComPtr<ID3D11ComputeShader> blit;
  ComPtr<ID3D11Buffer> constants;
  ComPtr<ID3D11Texture2D> source;  // a frame that has no view of its own here: composed on the CPU
  ComPtr<ID3D11UnorderedAccessView> sourceWords;
  std::uint32_t sourceWidth = 0, sourceHeight = 0;

  bool create(std::string &error) override {
    void *made = nullptr, *madeContext = nullptr;
    std::uint32_t level = 0;
    if (!create_device(adapter.Get(), &made, &madeContext, level, error)) return false;
    showDevice.Attach(static_cast<ID3D11Device *>(made));
    showContext.Attach(static_cast<ID3D11DeviceContext *>(madeContext));
    ComPtr<ID3D11Multithread> both;
    if (!ok(showContext.As(&both), "ID3D11Multithread", error)) return false;
    both->SetMultithreadProtected(TRUE);
    ComPtr<IDXGIDevice> dxgiDevice;
    if (SUCCEEDED(showDevice.As(&dxgiDevice))) dxgiDevice->SetGPUThreadPriority(7);  // one copy a picture, when the display has room for it
    const D3D11_QUERY_DESC event{D3D11_QUERY_EVENT, 0};
    const D3D11_BUFFER_DESC buffer{32, D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0};
    if (!ok(device->CreateQuery(&event, &drawIdle), "CreateQuery", error) || !ok(showDevice->CreateQuery(&event, &showIdle), "CreateQuery", error) ||
        !ok(device->CreateBuffer(&buffer, nullptr, &constants), "CreateBuffer (presentation)", error) ||
        !ok(device->CreateComputeShader(shaders::dx11::core2_present_blit_dxbc, shaders::dx11::core2_present_blit_dxbc_size, nullptr, &blit),
            "CreateComputeShader (presentation)", error)) return false;
    for (Slot &s : slots) {
      if (!ok(showDevice->CreateQuery(&event, &s.done), "CreateQuery", error)) return false;
    }
    return true;
  }

  IUnknown *swapchain_device() const override { return showDevice.Get(); }
  IDXGIFactory2 *factory() const override { return dxgi.Get(); }
  bool tearing() const override { return caps.tearing; }
  long lost() const override {
    const HRESULT hr = device->GetDeviceRemovedReason();
    return hr != S_OK ? hr : showDevice->GetDeviceRemovedReason();
  }

  bool make_words(ID3D11Texture2D *image, ComPtr<ID3D11UnorderedAccessView> &out, std::string &error) const {
    D3D11_UNORDERED_ACCESS_VIEW_DESC desc{};
    desc.Format = DXGI_FORMAT_R32_UINT;
    desc.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE2D;
    return ok(device->CreateUnorderedAccessView(image, &desc, out.ReleaseAndGetAddressOf()), "CreateUnorderedAccessView (presentation)", error);
  }

  bool size(IDXGISwapChain1 *of, std::uint32_t, std::uint32_t w, std::uint32_t h, std::string &error) override {
    swapchain = of;
    width = w;
    height = h;
    const D3D11_TEXTURE2D_DESC desc{w, h, 1, 1, DXGI_FORMAT_R8G8B8A8_TYPELESS, {1, 0}, D3D11_USAGE_DEFAULT,
                                    D3D11_BIND_UNORDERED_ACCESS | D3D11_BIND_SHADER_RESOURCE, 0, D3D11_RESOURCE_MISC_SHARED_KEYEDMUTEX};
    for (Slot &s : slots) {
      ComPtr<IDXGIResource> resource;
      HANDLE shared = nullptr;
      if (!ok(device->CreateTexture2D(&desc, nullptr, s.picture.ReleaseAndGetAddressOf()), "CreateTexture2D (picture)", error) ||
          !make_words(s.picture.Get(), s.words, error) || !ok(s.picture.As(&s.drawLock), "IDXGIKeyedMutex", error) ||
          !ok(s.picture.As(&resource), "IDXGIResource", error) || !ok(resource->GetSharedHandle(&shared), "GetSharedHandle", error) ||
          !ok(showDevice->OpenSharedResource(shared, IID_PPV_ARGS(s.shown.ReleaseAndGetAddressOf())), "OpenSharedResource", error) ||
          !ok(s.shown.As(&s.showLock), "IDXGIKeyedMutex", error)) return false;
      s.pending = false;
    }
    return true;
  }
  void release() override {
    for (Slot &s : slots) {
      s.showLock.Reset();
      s.shown.Reset();
      s.drawLock.Reset();
      s.words.Reset();
      s.picture.Reset();
    }
    swapchain.Reset();
    if (showContext) {  // a back buffer still referenced by the context would stop ResizeBuffers
      showContext->ClearState();
      showContext->Flush();
    }
  }

  // ---- The GS thread: the picture -----------------------------------------------------------------------------------------
  template <typename Call>
  static void timed(double &total, Call &&call) {
    const auto start = std::chrono::steady_clock::now();
    call();
    total += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count();
  }
  bool own_source(std::uint32_t w, std::uint32_t h) {
    if (source && sourceWidth == w && sourceHeight == h) return true;
    std::string error;
    const D3D11_TEXTURE2D_DESC desc{w, h, 1, 1, DXGI_FORMAT_R8G8B8A8_TYPELESS, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_UNORDERED_ACCESS, 0, 0};
    if (!ok(device->CreateTexture2D(&desc, nullptr, source.ReleaseAndGetAddressOf()), "CreateTexture2D", error) ||
        !make_words(source.Get(), sourceWords, error)) {
      source.Reset();
      return false;
    }
    sourceWidth = w;
    sourceHeight = h;
    return true;
  }

  void draw(std::uint32_t index, const Frame *frame, const PresentRect &rect) override {
    Slot &s = slots[index];
    // The picture is this thread's again (hand_over_decision): the lock only puts the two devices' GPU work in order.
    HRESULT locked = S_OK;
    timed(fence_us, [&] { locked = s.drawLock->AcquireSync(0, INFINITE); });
    if (locked != S_OK) return;  // only a lost device
    const bool hasFrame = frame && frame->width != 0 && frame->height != 0 && rect.width != 0 && rect.height != 0;
    if (!hasFrame || rect.width != width || rect.height != height) {
      const UINT black[4] = {0, 0, 0, 0};
      context->ClearUnorderedAccessViewUint(s.words.Get(), black);
    }
    ID3D11Texture2D *from = hasFrame ? static_cast<ID3D11Texture2D *>(frame->image) : nullptr;
    if (hasFrame && !from && frame->pixels && own_source(frame->width, frame->height)) {
      context->UpdateSubresource(source.Get(), 0, nullptr, frame->pixels, frame->width * 4u, 0);
      from = source.Get();
    }
    if (from) {
      const D3D11_BOX whole{0, 0, 0, frame->width, frame->height, 1};
      if (frame->width == rect.width && frame->height == rect.height) {  // resampled to the window already (FSR or Lanczos)
        context->CopySubresourceRegion(s.picture.Get(), 0, rect.left, rect.top, 0, from, 0, &whole);
      } else {
        // The renderer's picture is made once per size: its view is made here, as cheap as keeping track of it would be.
        ComPtr<ID3D11UnorderedAccessView> view = sourceWords;
        std::string error;
        if (from == source.Get() || make_words(from, view = nullptr, error)) blit_picture(view.Get(), s.words.Get(), *frame, rect);
      }
    }
    s.drawLock->ReleaseSync(0);
    timed(submit_us, [&] { context->Flush(); });
  }
  void blit_picture(ID3D11UnorderedAccessView *from, ID3D11UnorderedAccessView *to, const Frame &frame, const PresentRect &rect) {
    std::uint32_t levels = 1;  // the levels IronVKGS gives its blit image (IN-375)
    while (levels < 4 && (frame.width >> levels) >= 320 && (frame.height >> levels) >= 224) ++levels;
    const std::uint32_t push[8] = {frame.width, frame.height, present_box_halvings(frame.width, frame.height, rect.width, rect.height, levels),
                                   rect.left,   rect.top,     rect.width, rect.height, 0};
    context->UpdateSubresource(constants.Get(), 0, nullptr, push, 0, 0);
    // The renderer knows its own kernel bindings: they are put back as they were.
    ComPtr<ID3D11ComputeShader> oldShader;
    ComPtr<ID3D11Buffer> oldConstants;
    context->CSGetShader(&oldShader, nullptr, nullptr);
    context->CSGetConstantBuffers(1, 1, &oldConstants);
    ID3D11UnorderedAccessView *const words[8] = {from, to}, *const none[8] = {};
    ID3D11ShaderResourceView *const noReads[6] = {};
    context->CSSetShaderResources(0, 6, noReads);
    context->CSSetUnorderedAccessViews(0, 8, words, nullptr);
    context->CSSetConstantBuffers(1, 1, constants.GetAddressOf());
    context->CSSetShader(blit.Get(), nullptr, 0);
    context->Dispatch((rect.width + 7u) / 8u, (rect.height + 7u) / 8u, 1);
    context->CSSetUnorderedAccessViews(0, 8, none, nullptr);
    context->CSSetConstantBuffers(1, 1, oldConstants.GetAddressOf());
    context->CSSetShader(oldShader.Get(), nullptr, 0);
  }

  // ---- The presentation thread ----------------------------------------------------------------------------------------------
  void show(std::uint32_t index) override {
    Slot &s = slots[index];
    ComPtr<ID3D11Texture2D> back;  // Direct3D 11 moves buffer 0 along by itself
    if (SUCCEEDED(swapchain->GetBuffer(0, IID_PPV_ARGS(&back))) && s.showLock->AcquireSync(0, INFINITE) == S_OK) {
      showContext->CopyResource(back.Get(), s.shown.Get());
      s.showLock->ReleaseSync(0);
    }
    showContext->End(s.done.Get());
    s.pending = true;
  }
  // The GS thread asks (the context is protected): a picture is drawn over once its copy has run, so it never waits for the lock.
  bool copied(std::uint32_t index) const override {
    BOOL ended = FALSE;
    return !slots[index].pending || showContext->GetData(slots[index].done.Get(), &ended, sizeof ended, D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_FALSE;
  }

  static void finish(ID3D11DeviceContext *of, ID3D11Query *query) {
    of->End(query);
    of->Flush();
    BOOL ended = FALSE;
    while (of->GetData(query, &ended, sizeof ended, 0) == S_FALSE) Sleep(0);
  }
  void wait_idle() override {
    finish(context.Get(), drawIdle.Get());
    finish(showContext.Get(), showIdle.Get());
    for (Slot &s : slots) s.pending = false;
  }
};

}  // namespace

std::unique_ptr<coregs::dxgi::Presenter> MakePresenter(const Handles &handles) {
  return std::make_unique<coregs::dxgi::Presenter>(std::make_unique<PresentApi>(handles));
}

}  // namespace coregs::dx11
