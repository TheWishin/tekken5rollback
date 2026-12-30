// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 IronGS Core contributors
//
// G5: IronPresent over DXGI, taken out of IronDX12GS's presenter (G4) so that Direct3D 12 and Direct3D 11 share one: the flip
// model swapchain, the presentation thread, the place of every picture in time and the times DXGI gives for them. What an API
// does with a picture (draw it, copy it to the back buffer, wait for the GPU) is behind Presenter::Api.
#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>

#include "hw_gs_present_rect.hpp"
#include "ironpresent.hpp"

struct IUnknown;
struct IDXGIFactory2;
struct IDXGISwapChain1;

namespace coregs::dxgi {

constexpr std::uint32_t kSlots = 3;  // pictures, as IronVKGS's frame_slots
constexpr std::uint32_t kMaxBuffers = 8;

class Presenter {
public:
  struct Frame {
    void *image = nullptr;  // the renderer's finished picture (ID3D12Resource in DIRECT_QUEUE_COMMON, or ID3D11Texture2D); or
    const std::uint32_t *pixels = nullptr;  // RGBA8 rows of `width` pixels
    std::uint32_t width = 0, height = 0;
  };
  struct Counters {
    std::uint64_t requests = 0, shown = 0, dropped = 0, failed = 0, left_out = 0;
    std::uint64_t not_shown[static_cast<std::size_t>(ironpresent::NotShown::count)] = {};  // `dropped`, by cause
    std::uint64_t hidden = 0;  // presented while the window could not be seen
    std::uint64_t held = 0;    // pictures that stayed up too long, as far as the display tells
    double gs_step_us = 0, gs_fence_us = 0, gs_submit_us = 0;  // GS thread
    double display_wait_us = 0, present_call_us = 0, present_call_longest_us = 0;  // presentation thread
  };

  class Api {
  public:
    virtual ~Api() = default;
    virtual bool create(std::string &error) = 0;  // once, at the first window
    virtual IUnknown *swapchain_device() const = 0;  // the queue (Direct3D 12) or the device (Direct3D 11) that presents
    virtual IDXGIFactory2 *factory() const = 0;
    virtual bool tearing() const = 0;
    virtual bool size(IDXGISwapChain1 *swapchain, std::uint32_t buffers, std::uint32_t width, std::uint32_t height, std::string &error) = 0;
    virtual void release() = 0;  // back buffers and pictures: nothing is in flight
    // GS thread: the window's picture `slot`, after everything the renderer submitted before.
    virtual void draw(std::uint32_t slot, const Frame *frame, const PresentRect &rect) = 0;
    // Presentation thread: picture `slot` to the back buffer. copied(): whether that copy has run (any thread).
    virtual void show(std::uint32_t slot) = 0;
    virtual bool copied(std::uint32_t slot) const = 0;
    virtual void wait_idle() = 0;  // both threads are idle: waits for the GPU, the work Present queued included
    virtual long lost() const = 0;  // why the device was removed (an HRESULT)
    double fence_us = 0, submit_us = 0;  // GS thread
  };

  explicit Presenter(std::unique_ptr<Api> api);
  ~Presenter();  // shows what is queued, then waits for the GPU
  Presenter(const Presenter &) = delete;
  Presenter &operator=(const Presenter &) = delete;

  bool Attach(void *window, std::uint32_t width, std::uint32_t height, ironpresent::Intent want, std::string &error);
  void Detach();
  // Back buffers and pictures of the client area's present size; false while the window has no area.
  bool Resize(std::string &error);
  bool Ready() const;
  std::uint32_t Width() const;
  std::uint32_t Height() const;

  // GS thread. No frame: a black window. `frames_left_out`: the host is leaving frames out, so each is shown at its place.
  void Present(const Frame *frame, const PresentRect &rect, bool frames_left_out);
  void Drain();     // nothing on its way to the screen
  void WaitIdle();  // and nothing left on the GPU

  ironpresent::Method Method() const;
  Counters Count() const;

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace coregs::dxgi
