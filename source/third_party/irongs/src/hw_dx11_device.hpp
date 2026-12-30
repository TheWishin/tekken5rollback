// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 IronGS Core contributors
//
// G5: the Direct3D 11 device that IronDX11GS and its window presentation share: adapter choice, what the backend needs and what
// it may use when the adapter has it, the debug layer and the run-time shader compiler. No d3d11.h in this header.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "hw_device_profile.hpp"

namespace coregs::caps { struct Report; }

namespace coregs::dx11 {

void ProbeAdapters(coregs::caps::Report &report);  // IronCaps: every card and what it lacks, with the checks of Device::Create

struct Caps {
  std::uint32_t featureLevel = 0;  // 0xB000 is 11_0, what the backend needs
  bool rov = false;                // Rasterizer Ordered Views (Direct3D 11.3): optional
  bool uma = false;
  bool tearing = false;            // DXGI_FEATURE_PRESENT_ALLOW_TEARING
  bool software = false;           // Microsoft Basic Render Driver (WARP)
  std::uint64_t driverVersion = 0;
  std::uint64_t localBudget = 0, systemBudget = 0;  // 0: this DXGI does not say
};

// Pointers of the owner's objects (ID3D11Device, its immediate ID3D11DeviceContext, IDXGIFactory2, IDXGIAdapter1). The
// immediate context is the GS thread's alone: the presentation has a device of its own on the same adapter.
struct Handles {
  void *device = nullptr, *context = nullptr, *factory = nullptr, *adapter = nullptr;
  Caps caps;
  coregs::DeviceProfile profile;
};

class Device {
public:
  Device();
  ~Device();  // reports the debug layer's count when it was on
  Device(const Device &) = delete;
  Device &operator=(const Device &) = delete;
  // The adapter named by COREGS_HW_ADAPTER, else the fastest one with feature level 11_0. A failure names what is missing;
  // nothing falls back to another API.
  bool Create(std::string &error);
  const Handles &Get() const;
  // Messages of the debug layer (COREGS_HW_D3D11_DEBUG=1) since the device was created. Reads what is new first.
  std::uint64_t DebugErrors() const;
  std::uint64_t DebugWarnings() const;
  bool DebugLayerOn() const;

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

// A further device on `adapter`, with the same feature level rule and debug layer (ID3D11Device, ID3D11DeviceContext).
bool create_device(void *adapter, void **device, void **context, std::uint32_t &featureLevel, std::string &error);

// HLSL compiled while the game runs, by the compiler Windows itself carries (d3dcompiler_47.dll). Any thread.
bool compile_hlsl(const void *text, std::size_t size, const char *profile, const std::vector<std::string> &defines,
                  std::vector<std::uint8_t> &dxbc, std::string &error, bool quick = false);  // quick: the uber shader
bool compiler_available();

std::string hresult_text(long hr);

}  // namespace coregs::dx11
