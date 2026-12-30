// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 IronGS Core contributors
#include "hw_dx11_device.hpp"

#include "coregs/caps.h"

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d11_4.h>
#include <d3d11sdklayers.h>
#include <d3dcompiler.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>

#include "config/irongs_config.hpp"

using Microsoft::WRL::ComPtr;

namespace coregs::dx11 {
namespace {

using ::irongs::config::Raw;
using ::irongs::config::Switch;

std::string narrow(const wchar_t *wide) {
  const int size = WideCharToMultiByte(CP_UTF8, 0, wide, -1, nullptr, 0, nullptr, nullptr);
  std::string text(size > 0 ? static_cast<std::size_t>(size - 1) : 0u, '\0');
  if (size > 1) WideCharToMultiByte(CP_UTF8, 0, wide, -1, text.data(), size, nullptr, nullptr);
  return text;
}

bool layer_wanted() {
  const char *debug = Raw(Switch::COREGS_HW_D3D11_DEBUG);
  return debug && *debug && std::strcmp(debug, "0") != 0;
}

template <typename Function>
Function system_function(const wchar_t *library, const char *name) {
  const HMODULE module = LoadLibraryExW(library, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
  return module ? reinterpret_cast<Function>(reinterpret_cast<void *>(GetProcAddress(module, name))) : nullptr;
}

// Fills `caps`; empty when the device has what the backend needs, else what is missing.
std::string probe(ID3D11Device *device, Caps &caps) {
  UINT support = 0;
  if (FAILED(device->CheckFormatSupport(DXGI_FORMAT_R32_UINT, &support)) || (support & D3D11_FORMAT_SUPPORT_TYPED_UNORDERED_ACCESS_VIEW) == 0) {
    return "unordered access to 32-bit images";
  }
  D3D11_FEATURE_DATA_D3D11_OPTIONS2 options2{};  // a system before Direct3D 11.3 does not know the question
  if (SUCCEEDED(device->CheckFeatureSupport(D3D11_FEATURE_D3D11_OPTIONS2, &options2, sizeof options2))) {
    caps.rov = options2.ROVsSupported != FALSE;
    caps.uma = options2.UnifiedMemoryArchitecture != FALSE;
  }
  // COREGS_HW_D3D11_LEVEL=11_0: as on an adapter of that generation, with none of the later options.
  if (caps.featureLevel <= D3D_FEATURE_LEVEL_11_0) caps.rov = false;
  return {};
}

}  // namespace

std::string hresult_text(long hr) {
  char text[24];
  std::snprintf(text, sizeof text, "0x%08lX", static_cast<unsigned long>(hr));
  return text;
}

bool create_device(void *adapter, void **device, void **context, std::uint32_t &featureLevel, std::string &error) {
  static const auto create = system_function<PFN_D3D11_CREATE_DEVICE>(L"d3d11.dll", "D3D11CreateDevice");
  if (!create) {
    error = "Direct3D 11 is not installed";
    return false;
  }
  const char *limit = Raw(Switch::COREGS_HW_D3D11_LEVEL);
  const bool only110 = limit && std::strcmp(limit, "11_0") == 0;
  const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_12_1, D3D_FEATURE_LEVEL_12_0, D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
  const UINT flags = layer_wanted() ? D3D11_CREATE_DEVICE_DEBUG : 0u;
  HRESULT hr = E_INVALIDARG;
  // A system that does not know a level refuses the whole list: ask again from the next one.
  for (UINT first = only110 ? 3u : 0u; first < 4u && hr == E_INVALIDARG; ++first) {
    D3D_FEATURE_LEVEL got{};
    hr = create(static_cast<IDXGIAdapter *>(adapter), D3D_DRIVER_TYPE_UNKNOWN, nullptr, flags, levels + first, 4u - first, D3D11_SDK_VERSION,
                reinterpret_cast<ID3D11Device **>(device), &got, reinterpret_cast<ID3D11DeviceContext **>(context));
    featureLevel = static_cast<std::uint32_t>(got);
  }
  if (SUCCEEDED(hr)) return true;
  if (hr == DXGI_ERROR_SDK_COMPONENT_MISSING) error = "the Direct3D 11 debug layer is not installed (Windows optional feature \"Graphics Tools\")";
  else error = "a feature level 11_0 device (" + hresult_text(hr) + ")";
  return false;
}

void ProbeAdapters(coregs::caps::Report &report) {
  const auto createFactory = system_function<HRESULT(WINAPI *)(REFIID, void **)>(L"dxgi.dll", "CreateDXGIFactory1");
  ComPtr<IDXGIFactory2> factory;
  if (!createFactory || FAILED(createFactory(IID_PPV_ARGS(&factory)))) {
    report.problem = "DXGI 1.2 is not installed";
    return;
  }
  ComPtr<IDXGIFactory6> factory6;
  factory.As(&factory6);
  ComPtr<IDXGIFactory5> factory5;
  BOOL tearing = FALSE;
  if (FAILED(factory.As(&factory5)) || FAILED(factory5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &tearing, sizeof tearing))) tearing = FALSE;
  ComPtr<IDXGIAdapter1> adapter;
  for (UINT i = 0; SUCCEEDED(factory6 ? factory6->EnumAdapterByGpuPreference(i, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, __uuidof(IDXGIAdapter1), reinterpret_cast<void **>(adapter.ReleaseAndGetAddressOf()))
                                      : factory->EnumAdapters1(i, adapter.ReleaseAndGetAddressOf())); ++i) {
      DXGI_ADAPTER_DESC1 desc{};
      adapter->GetDesc1(&desc);
      caps::Adapter a;
      a.name = narrow(desc.Description);
      a.vendor_id = desc.VendorId;
      a.device_id = desc.DeviceId;
      a.software = (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0;
      a.local_memory = desc.DedicatedVideoMemory;
      a.max_image = 16384;
      a.shown_times = true;  // DXGI's frame statistics
      a.tearing = tearing != FALSE;
      ComPtr<ID3D11Device> device;
      ComPtr<ID3D11DeviceContext> context;
      Caps found;
      std::string missing;
      if (create_device(adapter.Get(), reinterpret_cast<void **>(device.GetAddressOf()), reinterpret_cast<void **>(context.GetAddressOf()), found.featureLevel, missing)) {
        missing = probe(device.Get(), found);
        a.api_version[0] = found.featureLevel >> 12;
        a.api_version[1] = found.featureLevel >> 8 & 0xFu;
        a.shader_model[0] = 5;
        a.ordered_pixels = found.rov;
        a.integrated = found.uma && !a.software;
      }
      a.missing = missing;
      LARGE_INTEGER version{};
      if (SUCCEEDED(adapter->CheckInterfaceSupport(__uuidof(IDXGIDevice), &version))) {
        const auto v = static_cast<std::uint64_t>(version.QuadPart);
        a.driver = std::to_string(v >> 48) + "." + std::to_string(v >> 32 & 0xFFFFu) + "." + std::to_string(v >> 16 & 0xFFFFu) + "." + std::to_string(v & 0xFFFFu);
      }
      ComPtr<IDXGIAdapter3> adapter3;
      if (SUCCEEDED(adapter.As(&adapter3))) {
        DXGI_QUERY_VIDEO_MEMORY_INFO local{}, system{};
        adapter3->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &local);
        adapter3->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_NON_LOCAL, &system);
        a.local_budget = local.Budget;
        a.system_budget = system.Budget;
      }
      report.adapters.push_back(std::move(a));
  }
}

struct Device::Impl {
  Handles handles;
  ComPtr<IDXGIFactory2> factory;
  ComPtr<IDXGIAdapter1> adapter;
  ComPtr<ID3D11Device> device;
  ComPtr<ID3D11DeviceContext> context;
  ComPtr<ID3D11InfoQueue> info;
  std::uint64_t errors = 0, warnings = 0, read = 0;

  // Direct3D 11 has no callback: the stored messages are read when somebody asks, and at the end.
  void collect() {
    if (!info) return;
    const UINT64 stored = info->GetNumStoredMessages();
    std::vector<std::uint8_t> bytes;
    for (UINT64 i = 0; i < stored; ++i) {
      SIZE_T size = 0;
      if (FAILED(info->GetMessage(i, nullptr, &size)) || size == 0) continue;
      bytes.resize(size);
      auto *message = reinterpret_cast<D3D11_MESSAGE *>(bytes.data());
      if (FAILED(info->GetMessage(i, message, &size)) || message->Severity > D3D11_MESSAGE_SEVERITY_WARNING) continue;
      const bool warning = message->Severity == D3D11_MESSAGE_SEVERITY_WARNING;
      if (++(warning ? warnings : errors) <= 50) {
        std::fprintf(stderr, "[dx11] debug layer %s %d: %s\n", warning ? "warning" : "ERROR", static_cast<int>(message->ID), message->pDescription);
      }
    }
    info->ClearStoredMessages();
  }
};

Device::Device() : impl_(std::make_unique<Impl>()) {}

Device::~Device() {
  Impl &s = *impl_;
  if (!s.info) return;
  s.collect();
  std::fprintf(stderr, "[dx11] debug layer: %llu errors, %llu warnings\n", static_cast<unsigned long long>(s.errors),
               static_cast<unsigned long long>(s.warnings));
}

const Handles &Device::Get() const { return impl_->handles; }
std::uint64_t Device::DebugErrors() const { impl_->collect(); return impl_->errors; }
std::uint64_t Device::DebugWarnings() const { impl_->collect(); return impl_->warnings; }
bool Device::DebugLayerOn() const { return impl_->info != nullptr; }

bool Device::Create(std::string &error) {
  Impl &s = *impl_;
  const auto createFactory = system_function<HRESULT(WINAPI *)(REFIID, void **)>(L"dxgi.dll", "CreateDXGIFactory1");
  if (!createFactory) {
    error = "DXGI is not installed";
    return false;
  }
  HRESULT hr = createFactory(IID_PPV_ARGS(&s.factory));
  if (FAILED(hr)) {
    error = "CreateDXGIFactory1 failed " + hresult_text(hr);
    return false;
  }
  ComPtr<IDXGIFactory6> factory6;  // the fastest first; before it exists, the order of the system (the main display's first)
  s.factory.As(&factory6);
  const char *wanted = Raw(Switch::COREGS_HW_ADAPTER);
  std::string refusals;
  for (int pass = wanted && *wanted ? 0 : 1; pass < 2 && !s.device; ++pass) {  // 0: the named one, 1: the first with what is needed
    for (UINT i = 0; !s.device; ++i) {
      ComPtr<IDXGIAdapter1> adapter;
      if (FAILED(factory6 ? factory6->EnumAdapterByGpuPreference(i, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(&adapter))
                          : s.factory->EnumAdapters1(i, &adapter))) break;
      DXGI_ADAPTER_DESC1 desc{};
      adapter->GetDesc1(&desc);
      const std::string name = narrow(desc.Description);
      const bool software = (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0;
      if (pass == 0 ? name != wanted : software) continue;
      ComPtr<ID3D11Device> device;
      ComPtr<ID3D11DeviceContext> context;
      Caps caps;
      std::string missing;
      if (create_device(adapter.Get(), reinterpret_cast<void **>(device.GetAddressOf()), reinterpret_cast<void **>(context.GetAddressOf()),
                        caps.featureLevel, missing)) {
        missing = probe(device.Get(), caps);
      }
      if (!missing.empty()) {
        refusals += " " + name + ": no " + missing + ";";
        continue;
      }
      caps.software = software;
      LARGE_INTEGER version{};
      if (SUCCEEDED(adapter->CheckInterfaceSupport(__uuidof(IDXGIDevice), &version))) caps.driverVersion = static_cast<std::uint64_t>(version.QuadPart);
      ComPtr<IDXGIAdapter3> adapter3;
      if (SUCCEEDED(adapter.As(&adapter3))) {
        DXGI_QUERY_VIDEO_MEMORY_INFO local{}, system{};
        adapter3->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &local);
        adapter3->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_NON_LOCAL, &system);
        caps.localBudget = local.Budget;
        caps.systemBudget = system.Budget;
      }
      ComPtr<IDXGIFactory5> factory5;
      BOOL tearing = FALSE;
      caps.tearing = SUCCEEDED(s.factory.As(&factory5)) &&
                     SUCCEEDED(factory5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &tearing, sizeof tearing)) && tearing;
      s.device = device;
      s.context = context;
      s.adapter = adapter;
      s.handles.caps = caps;
      coregs::DeviceProfile &p = s.handles.profile;
      p.probed = true;
      p.name = name;
      p.vendor_id = desc.VendorId;
      p.device_id = desc.DeviceId;
      p.device_type = software ? kDeviceTypeOther : caps.uma ? kDeviceTypeIntegrated : kDeviceTypeDiscrete;
      p.device_class = classify_device(p.vendor_id, p.device_type);
      p.integrated_defaults = coregs::integrated_defaults(p.device_type);
    }
  }
  if (!s.device) {
    error = "no Direct3D 11 adapter has what IronDX11GS needs (choose Vulkan):" + (refusals.empty() ? " none found" : refusals);
    return false;
  }
  // G7: as Vulkan does. A card asked for by name and not there (or without what is needed) is said, never passed over in silence.
  if (wanted && *wanted && s.handles.profile.name != wanted) {
    std::fprintf(stderr, "[ironcaps] there is no compatible card named '%s' (COREGS_HW_ADAPTER): using %s\n", wanted, s.handles.profile.name.c_str());
  }
  if (layer_wanted() && SUCCEEDED(s.device.As(&s.info))) s.info->SetMessageCountLimit(65536);
  s.handles.device = s.device.Get();
  s.handles.context = s.context.Get();
  s.handles.factory = s.factory.Get();
  s.handles.adapter = s.adapter.Get();
  const Caps &c = s.handles.caps;
  auto yes = [](bool value) { return value ? "yes" : "no"; };
  std::fprintf(stderr,
               "[dx11] %s (vendor 0x%04X, device 0x%04X, driver %u.%u.%u.%u), %s, feature level %u_%u; rasterizer ordered views %s, tearing %s; "
               "budget local %llu MiB, system %llu MiB; debug layer %s\n",
               s.handles.profile.name.c_str(), s.handles.profile.vendor_id, s.handles.profile.device_id,
               static_cast<unsigned>(c.driverVersion >> 48), static_cast<unsigned>(c.driverVersion >> 32 & 0xFFFFu),
               static_cast<unsigned>(c.driverVersion >> 16 & 0xFFFFu), static_cast<unsigned>(c.driverVersion & 0xFFFFu),
               c.software ? "software" : c.uma ? "integrated" : "discrete", c.featureLevel >> 12, c.featureLevel >> 8 & 0xFu, yes(c.rov),
               yes(c.tearing), static_cast<unsigned long long>(c.localBudget >> 20), static_cast<unsigned long long>(c.systemBudget >> 20),
               s.info ? "on" : "off");
  return true;
}

// ---- The compiler ---------------------------------------------------------------------------------------------------------

static pD3DCompile compiler() {
  static const auto compile = system_function<pD3DCompile>(L"d3dcompiler_47.dll", "D3DCompile");
  return compile;
}
bool compiler_available() { return compiler() != nullptr; }

bool compile_hlsl(const void *text, std::size_t size, const char *profile, const std::vector<std::string> &defines,
                  std::vector<std::uint8_t> &dxbc, std::string &error, bool quick) {
  if (!compiler()) {
    error = "this Windows has no d3dcompiler_47.dll";
    return false;
  }
  std::vector<std::string> names, values;
  for (const std::string &define : defines) {
    const std::size_t equals = define.find('=');
    names.push_back(define.substr(0, equals));
    values.push_back(equals == std::string::npos ? "1" : define.substr(equals + 1));
  }
  std::vector<D3D_SHADER_MACRO> macros;
  for (std::size_t i = 0; i < names.size(); ++i) macros.push_back({names[i].c_str(), values[i].c_str()});
  macros.push_back({nullptr, nullptr});
  ComPtr<ID3DBlob> code, messages;
  const HRESULT hr = compiler()(text, size, nullptr, macros.data(), nullptr, "main", profile,
                                quick ? D3DCOMPILE_OPTIMIZATION_LEVEL1 : D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &messages);
  if (FAILED(hr) || !code) {
    error = "D3DCompile failed " + hresult_text(hr);
    if (messages) error += ": " + std::string(static_cast<const char *>(messages->GetBufferPointer()), std::min<std::size_t>(messages->GetBufferSize(), 2000));
    return false;
  }
  const auto *bytes = static_cast<const std::uint8_t *>(code->GetBufferPointer());
  dxbc.assign(bytes, bytes + code->GetBufferSize());
  return true;
}

}  // namespace coregs::dx11
