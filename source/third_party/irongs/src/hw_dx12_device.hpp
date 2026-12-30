// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 IronGS Core contributors
//
// G4: the Direct3D 12 device that IronDX12GS and its window presentation share: adapter choice, what the backend needs and
// what it may use when the adapter has it, the debug layer and the run-time shader compiler. No d3d12.h in this header.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "hw_device_profile.hpp"

namespace coregs::caps { struct Report; }

namespace coregs::dx12 {

void ProbeAdapters(coregs::caps::Report &report);  // IronCaps: every card and what it lacks, with the checks of Device::Create

struct Caps {
  bool rov = false;                  // Rasterizer Ordered Views: the GS's order inside a pixel without splitting batches
  bool uma = false, cacheCoherentUma = false;
  bool narrowLines = false;          // D3D12_LINE_RASTERIZATION_MODE_QUADRILATERAL_NARROW (the lines of Vulkan's strictLines)
  bool rasterizer2 = false;          // the pipeline subobject that names it
  bool mixedHeaps = false;           // resource heap tier 2: buffers, textures and render targets in one heap
  bool tearing = false;              // DXGI_FEATURE_PRESENT_ALLOW_TEARING
  bool software = false;             // Microsoft Basic Render Driver (WARP)
  std::uint64_t driverVersion = 0;
  std::uint64_t localBudget = 0, systemBudget = 0;  // QueryVideoMemoryInfo at creation
};

// Pointers of the owner's objects (ID3D12Device10, ID3D12CommandQueue, IDXGIFactory6, IDXGIAdapter3).
struct Handles {
  void *device = nullptr, *queue = nullptr, *factory = nullptr, *adapter = nullptr;
  Caps caps;
  coregs::DeviceProfile profile;
};

class Device {
public:
  Device();
  ~Device();  // reports the debug layer's count when it was on
  Device(const Device &) = delete;
  Device &operator=(const Device &) = delete;
  // The adapter named by COREGS_HW_ADAPTER, else the fastest one that has what the backend needs. A failure names what is
  // missing; nothing falls back to another API.
  bool Create(std::string &error);
  const Handles &Get() const;
  // Messages of the debug layer (COREGS_HW_D3D12_DEBUG) since the device was created: errors and corruption, and warnings.
  std::uint64_t DebugErrors() const;
  std::uint64_t DebugWarnings() const;
  bool DebugLayerOn() const;

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

// HLSL compiled while the game runs (dxcompiler.dll beside the executable, or COREGS_HW_DXC=<path>). Any thread.
class ShaderCompiler {
public:
  static ShaderCompiler &Instance();
  bool Available() const { return create_ != nullptr; }
  const std::string &Reason() const { return reason_; }  // why it is not available
  // `defines`: NAME=value. The optimisation and float flags are the build's own (IRONGS_DXC_FLAGS).
  bool Compile(const void *text, std::size_t size, const char *profile, const std::vector<std::string> &defines,
               std::vector<std::uint8_t> &dxil, std::string &error) const;

private:
  ShaderCompiler();
  void *create_ = nullptr;  // DxcCreateInstance
  std::string reason_;
};

std::string hresult_text(long hr);

}  // namespace coregs::dx12
