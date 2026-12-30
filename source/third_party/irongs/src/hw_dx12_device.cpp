// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 IronGS Core contributors
#include "hw_dx12_device.hpp"

#include "coregs/caps.h"

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d12.h>
#include <d3d12sdklayers.h>
#include <dxgi1_6.h>
#include <dxcapi.h>
#include <wrl/client.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <filesystem>

#include "config/irongs_config.hpp"

using Microsoft::WRL::ComPtr;

namespace coregs::dx12 {
namespace {

std::string narrow(const wchar_t *wide) {
  const int size = WideCharToMultiByte(CP_UTF8, 0, wide, -1, nullptr, 0, nullptr, nullptr);
  std::string text(size > 0 ? static_cast<std::size_t>(size - 1) : 0u, '\0');
  if (size > 1) WideCharToMultiByte(CP_UTF8, 0, wide, -1, text.data(), size, nullptr, nullptr);
  return text;
}
std::wstring widen(const std::string &text) {
  const int size = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
  std::wstring wide(size > 0 ? static_cast<std::size_t>(size - 1) : 0u, L'\0');
  if (size > 1) MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, wide.data(), size);
  return wide;
}

// Fills `caps`; empty when the device has what the backend needs, else what is missing.
std::string probe(ID3D12Device *device, Caps &caps) {
  D3D12_FEATURE_DATA_SHADER_MODEL model{D3D_SHADER_MODEL_6_0};
  if (FAILED(device->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &model, sizeof model)) || model.HighestShaderModel < D3D_SHADER_MODEL_6_0) {
    return "shader model 6.0";
  }
  D3D12_FEATURE_DATA_D3D12_OPTIONS12 options12{};
  if (FAILED(device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS12, &options12, sizeof options12)) || !options12.EnhancedBarriersSupported) {
    return "enhanced barriers (a newer graphics driver or Windows version has them)";
  }
  D3D12_FEATURE_DATA_D3D12_OPTIONS options{};
  if (FAILED(device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS, &options, sizeof options))) return "D3D12_OPTIONS";
  if (options.ResourceBindingTier < D3D12_RESOURCE_BINDING_TIER_2) return "resource binding tier 2";
  caps.rov = options.ROVsSupported != FALSE;
  caps.mixedHeaps = options.ResourceHeapTier >= D3D12_RESOURCE_HEAP_TIER_2;
  D3D12_FEATURE_DATA_D3D12_OPTIONS19 options19{};
  if (SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS19, &options19, sizeof options19))) {
    caps.narrowLines = options19.NarrowQuadrilateralLinesSupported != FALSE;
    caps.rasterizer2 = options19.RasterizerDesc2Supported != FALSE;
  }
  D3D12_FEATURE_DATA_ARCHITECTURE1 architecture{};
  if (SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_ARCHITECTURE1, &architecture, sizeof architecture))) {
    caps.uma = architecture.UMA != FALSE;
    caps.cacheCoherentUma = architecture.CacheCoherentUMA != FALSE;
  }
  return {};
}

}  // namespace

std::string hresult_text(long hr) {
  char text[24];
  std::snprintf(text, sizeof text, "0x%08lX", static_cast<unsigned long>(hr));
  return text;
}

void ProbeAdapters(coregs::caps::Report &report) {
  const HMODULE d3d12 = LoadLibraryExW(L"d3d12.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
  const HMODULE dxgi = LoadLibraryExW(L"dxgi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
  const auto createDevice = d3d12 ? reinterpret_cast<PFN_D3D12_CREATE_DEVICE>(reinterpret_cast<void *>(GetProcAddress(d3d12, "D3D12CreateDevice"))) : nullptr;
  using CreateFactory = HRESULT(WINAPI *)(UINT, REFIID, void **);
  const auto createFactory = dxgi ? reinterpret_cast<CreateFactory>(reinterpret_cast<void *>(GetProcAddress(dxgi, "CreateDXGIFactory2"))) : nullptr;
  ComPtr<IDXGIFactory6> factory;
  if (!createDevice || !createFactory || FAILED(createFactory(0, IID_PPV_ARGS(&factory)))) {
    report.problem = "Direct3D 12 is not installed";
    return;
  }
  BOOL tearing = FALSE;
  if (FAILED(factory->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &tearing, sizeof tearing))) tearing = FALSE;
  ComPtr<IDXGIAdapter3> adapter;
  for (UINT i = 0; SUCCEEDED(factory->EnumAdapterByGpuPreference(i, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, __uuidof(IDXGIAdapter3), reinterpret_cast<void **>(adapter.ReleaseAndGetAddressOf()))); ++i) {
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
      ComPtr<ID3D12Device10> device;
      if (const HRESULT hr = createDevice(adapter.Get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&device)); FAILED(hr)) {
        a.missing = "a feature level 12_0 device with ID3D12Device10 (" + hresult_text(hr) + ")";
      } else {
        Caps found;
        a.missing = probe(device.Get(), found);
        a.ordered_pixels = found.rov;
        a.integrated = found.uma && !a.software;
        const D3D_FEATURE_LEVEL known[] = {D3D_FEATURE_LEVEL_12_0, D3D_FEATURE_LEVEL_12_1, D3D_FEATURE_LEVEL_12_2};
        D3D12_FEATURE_DATA_FEATURE_LEVELS levels{3, known, D3D_FEATURE_LEVEL_12_0};
        device->CheckFeatureSupport(D3D12_FEATURE_FEATURE_LEVELS, &levels, sizeof levels);
        a.api_version[0] = static_cast<std::uint32_t>(levels.MaxSupportedFeatureLevel) >> 12;
        a.api_version[1] = static_cast<std::uint32_t>(levels.MaxSupportedFeatureLevel) >> 8 & 0xFu;
        for (int model = 0x69; model >= 0x60; --model) {  // a system refuses the models it does not know
          D3D12_FEATURE_DATA_SHADER_MODEL asked{static_cast<D3D_SHADER_MODEL>(model)};
          if (FAILED(device->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &asked, sizeof asked))) continue;
          a.shader_model[0] = static_cast<std::uint32_t>(asked.HighestShaderModel) >> 4;
          a.shader_model[1] = static_cast<std::uint32_t>(asked.HighestShaderModel) & 0xFu;
          break;
        }
        D3D12_FEATURE_DATA_D3D12_OPTIONS1 waves{};
        if (SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS1, &waves, sizeof waves)) && waves.WaveOps) {
          a.wave_size[0] = waves.WaveLaneCountMin;
          a.wave_size[1] = waves.WaveLaneCountMax;
        }
        D3D12_FEATURE_DATA_D3D12_OPTIONS4 half{};
        a.float16 = SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS4, &half, sizeof half)) && half.Native16BitShaderOpsSupported;
      }
      LARGE_INTEGER version{};
      if (SUCCEEDED(adapter->CheckInterfaceSupport(__uuidof(IDXGIDevice), &version))) {
        const auto v = static_cast<std::uint64_t>(version.QuadPart);
        a.driver = std::to_string(v >> 48) + "." + std::to_string(v >> 32 & 0xFFFFu) + "." + std::to_string(v >> 16 & 0xFFFFu) + "." + std::to_string(v & 0xFFFFu);
      }
      DXGI_QUERY_VIDEO_MEMORY_INFO local{}, system{};
      adapter->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &local);
      adapter->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_NON_LOCAL, &system);
      a.local_budget = local.Budget;
      a.system_budget = system.Budget;
      report.adapters.push_back(std::move(a));
  }
}

// d3d12.h only declares these (they live in d3d12.lib, which is not linked).
constexpr UINT kSdkVersion = 618;
constexpr GUID kSdkConfiguration = {0x7cda6aca, 0xa03e, 0x49c8, {0x94, 0x58, 0x03, 0x34, 0xd2, 0x0e, 0x07, 0xce}};
constexpr GUID kDebugInterface = {0xf2352aeb, 0xdd84, 0x49fe, {0xb9, 0x7b, 0xa9, 0xdc, 0xfd, 0xcc, 0x1b, 0x4f}};

struct Device::Impl {
  Handles handles;
  ComPtr<IDXGIFactory6> factory;
  ComPtr<IDXGIAdapter3> adapter;
  ComPtr<ID3D12Device10> device;
  ComPtr<ID3D12CommandQueue> queue;
  ComPtr<ID3D12InfoQueue1> info;
  DWORD cookie = 0;
  bool layer = false;
  std::atomic<std::uint64_t> errors{0}, warnings{0};

  static void CALLBACK message(D3D12_MESSAGE_CATEGORY, D3D12_MESSAGE_SEVERITY severity, D3D12_MESSAGE_ID id, LPCSTR text, void *context) {
    Impl &s = *static_cast<Impl *>(context);
    if (severity > D3D12_MESSAGE_SEVERITY_WARNING) return;  // CORRUPTION 0, ERROR 1, WARNING 2, INFO 3
    const bool warning = severity == D3D12_MESSAGE_SEVERITY_WARNING;
    const std::uint64_t n = (warning ? s.warnings : s.errors).fetch_add(1) + 1;
    if (n <= 50) std::fprintf(stderr, "[dx12] debug layer %s %d: %s\n", warning ? "warning" : "ERROR", static_cast<int>(id), text);
  }
};

Device::Device() : impl_(std::make_unique<Impl>()) {}

Device::~Device() {
  Impl &s = *impl_;
  if (s.layer) {
    std::fprintf(stderr, "[dx12] debug layer: %llu errors, %llu warnings\n", static_cast<unsigned long long>(s.errors.load()),
                 static_cast<unsigned long long>(s.warnings.load()));
  }
  if (s.info && s.cookie != 0) s.info->UnregisterMessageCallback(s.cookie);
}

const Handles &Device::Get() const { return impl_->handles; }
std::uint64_t Device::DebugErrors() const { return impl_->errors.load(); }
std::uint64_t Device::DebugWarnings() const { return impl_->warnings.load(); }
bool Device::DebugLayerOn() const { return impl_->layer; }

bool Device::Create(std::string &error) {
  Impl &s = *impl_;
  using ::irongs::config::Raw;
  using ::irongs::config::Switch;
  const HMODULE d3d12 = LoadLibraryExW(L"d3d12.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
  const HMODULE dxgi = LoadLibraryExW(L"dxgi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
  const auto createDevice = d3d12 ? reinterpret_cast<PFN_D3D12_CREATE_DEVICE>(reinterpret_cast<void *>(GetProcAddress(d3d12, "D3D12CreateDevice"))) : nullptr;
  using CreateFactory = HRESULT(WINAPI *)(UINT, REFIID, void **);
  const auto createFactory = dxgi ? reinterpret_cast<CreateFactory>(reinterpret_cast<void *>(GetProcAddress(dxgi, "CreateDXGIFactory2"))) : nullptr;
  if (!createDevice || !createFactory) {
    error = "Direct3D 12 is not installed";
    return false;
  }
  // COREGS_HW_D3D12_SDK=<folder>: D3D12Core.dll and d3d12SDKLayers.dll of the Direct3D 12 Agility SDK 1.618 in place of the
  // system's, for validated runs. The "Graphics Tools" feature of Windows must be installed all the same; its own layer is not
  // updated with the system and an updated core refuses it (E_INVALIDARG). Diagnostics: nothing ships with them.
  ComPtr<ID3D12DeviceFactory> sdk;
  if (const char *folder = Raw(Switch::COREGS_HW_D3D12_SDK); folder && *folder) {
    const auto getInterface = reinterpret_cast<PFN_D3D12_GET_INTERFACE>(reinterpret_cast<void *>(GetProcAddress(d3d12, "D3D12GetInterface")));
    ComPtr<ID3D12SDKConfiguration1> configuration;
    HRESULT hr = getInterface ? getInterface(kSdkConfiguration, IID_PPV_ARGS(&configuration)) : E_NOINTERFACE;
    if (SUCCEEDED(hr)) hr = configuration->CreateDeviceFactory(kSdkVersion, folder, IID_PPV_ARGS(&sdk));
    if (FAILED(hr)) {
      error = std::string("COREGS_HW_D3D12_SDK: no Direct3D 12 SDK 618 in ") + folder + " (" + hresult_text(hr) + ")";
      return false;
    }
  }
  // COREGS_HW_D3D12_DEBUG=1: the debug layer; =gpu: GPU-based validation too (very slow). Asked for and absent: an error, so
  // that a run without it never passes for a validated one.
  const char *debug = Raw(Switch::COREGS_HW_D3D12_DEBUG);
  UINT factoryFlags = 0;
  if (debug && *debug && std::strcmp(debug, "0") != 0) {
    const auto getDebug = reinterpret_cast<PFN_D3D12_GET_DEBUG_INTERFACE>(reinterpret_cast<void *>(GetProcAddress(d3d12, "D3D12GetDebugInterface")));
    ComPtr<ID3D12Debug3> layer;
    const HRESULT hr = sdk ? sdk->GetConfigurationInterface(kDebugInterface, IID_PPV_ARGS(&layer)) : getDebug ? getDebug(IID_PPV_ARGS(&layer)) : E_NOINTERFACE;
    if (FAILED(hr)) {
      error = "the Direct3D 12 debug layer is not installed (Windows optional feature \"Graphics Tools\"): " + hresult_text(hr);
      return false;
    }
    layer->EnableDebugLayer();
    if (std::strcmp(debug, "gpu") == 0) layer->SetEnableGPUBasedValidation(TRUE);
    s.layer = true;
  }
  HRESULT hr = createFactory(factoryFlags, IID_PPV_ARGS(&s.factory));
  if (FAILED(hr)) {
    error = "CreateDXGIFactory2 failed " + hresult_text(hr);
    return false;
  }
  const char *wanted = Raw(Switch::COREGS_HW_ADAPTER);
  std::string refusals;
  for (int pass = wanted && *wanted ? 0 : 1; pass < 2 && !s.device; ++pass) {  // 0: the named one, 1: the fastest
    for (UINT i = 0; !s.device; ++i) {
      ComPtr<IDXGIAdapter3> adapter;
      if (FAILED(s.factory->EnumAdapterByGpuPreference(i, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(&adapter)))) break;
      DXGI_ADAPTER_DESC1 desc{};
      adapter->GetDesc1(&desc);
      const std::string name = narrow(desc.Description);
      const bool software = (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0;
      if (pass == 0 ? name != wanted : software) continue;
      ComPtr<ID3D12Device10> device;
      hr = sdk ? sdk->CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&device))
               : createDevice(adapter.Get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&device));
      Caps caps;
      const std::string missing = FAILED(hr) ? "a feature level 12_0 device with ID3D12Device10 (" + hresult_text(hr) + ")" : probe(device.Get(), caps);
      if (!missing.empty()) {
        refusals += " " + name + ": no " + missing + ";";
        continue;
      }
      caps.software = software;
      LARGE_INTEGER version{};
      if (SUCCEEDED(adapter->CheckInterfaceSupport(__uuidof(IDXGIDevice), &version))) caps.driverVersion = static_cast<std::uint64_t>(version.QuadPart);
      DXGI_QUERY_VIDEO_MEMORY_INFO local{}, system{};
      adapter->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &local);
      adapter->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_NON_LOCAL, &system);
      caps.localBudget = local.Budget;
      caps.systemBudget = system.Budget;
      BOOL tearing = FALSE;
      caps.tearing = SUCCEEDED(s.factory->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &tearing, sizeof tearing)) && tearing;
      s.device = device;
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
    error = "no Direct3D 12 adapter has what IronDX12GS needs (choose Vulkan):" + (refusals.empty() ? " none found" : refusals);
    return false;
  }
  // G7: as Vulkan does. A card asked for by name and not there (or without what is needed) is said, never passed over in silence.
  if (wanted && *wanted && s.handles.profile.name != wanted) {
    std::fprintf(stderr, "[ironcaps] there is no compatible card named '%s' (COREGS_HW_ADAPTER): using %s\n", wanted, s.handles.profile.name.c_str());
  }
  if (s.layer && SUCCEEDED(s.device.As(&s.info))) {
    s.info->RegisterMessageCallback(&Impl::message, D3D12_MESSAGE_CALLBACK_FLAG_NONE, &s, &s.cookie);
  }
  D3D12_COMMAND_QUEUE_DESC queueDesc{};
  queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
  hr = s.device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&s.queue));
  if (FAILED(hr)) {
    error = "CreateCommandQueue failed " + hresult_text(hr);
    return false;
  }
  s.handles.device = s.device.Get();
  s.handles.queue = s.queue.Get();
  s.handles.factory = s.factory.Get();
  s.handles.adapter = s.adapter.Get();
  const Caps &c = s.handles.caps;
  auto yes = [](bool value) { return value ? "yes" : "no"; };
  std::fprintf(stderr,
               "[dx12] %s (vendor 0x%04X, device 0x%04X, driver %u.%u.%u.%u), %s; rasterizer ordered views %s, narrow quad lines %s, "
               "mixed heaps %s, tearing %s; budget local %llu MiB, system %llu MiB; debug layer %s\n",
               s.handles.profile.name.c_str(), s.handles.profile.vendor_id, s.handles.profile.device_id,
               static_cast<unsigned>(c.driverVersion >> 48), static_cast<unsigned>(c.driverVersion >> 32 & 0xFFFFu),
               static_cast<unsigned>(c.driverVersion >> 16 & 0xFFFFu), static_cast<unsigned>(c.driverVersion & 0xFFFFu),
               c.software ? "software" : c.uma ? (c.cacheCoherentUma ? "integrated, cache coherent" : "integrated") : "discrete", yes(c.rov),
               yes(c.narrowLines), yes(c.mixedHeaps), yes(c.tearing), static_cast<unsigned long long>(c.localBudget >> 20),
               static_cast<unsigned long long>(c.systemBudget >> 20), s.layer ? "on" : "off");
  return true;
}

// ---- DXC ---------------------------------------------------------------------------------------------------------------

ShaderCompiler &ShaderCompiler::Instance() {
  static ShaderCompiler compiler;
  return compiler;
}

ShaderCompiler::ShaderCompiler() {
  const auto *path = ::irongs::config::Path(::irongs::config::Switch::COREGS_HW_DXC);
  std::filesystem::path file;
  if (path && *path) {
    file = std::filesystem::path(path);
  } else {  // beside the executable only: never from the current folder or PATH
    wchar_t module[4096];
    const DWORD length = GetModuleFileNameW(nullptr, module, 4096);
    file = std::filesystem::path(std::wstring(module, length)).parent_path() / L"dxcompiler.dll";
  }
  std::error_code ignored;
  if (!std::filesystem::exists(file, ignored)) {
    reason_ = "no " + narrow(file.c_str());
    return;
  }
  const HMODULE library = LoadLibraryExW(std::filesystem::absolute(file, ignored).c_str(), nullptr,
                                         LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
  if (library) create_ = reinterpret_cast<void *>(GetProcAddress(library, "DxcCreateInstance"));
  if (!create_) reason_ = narrow(file.c_str()) + " does not load (error " + std::to_string(GetLastError()) + ")";
}

bool ShaderCompiler::Compile(const void *text, std::size_t size, const char *profile, const std::vector<std::string> &defines,
                             std::vector<std::uint8_t> &dxil, std::string &error) const {
  if (!create_) {
    error = reason_;
    return false;
  }
  ComPtr<IDxcCompiler3> compiler;
  HRESULT hr = reinterpret_cast<DxcCreateInstanceProc>(create_)(CLSID_DxcCompiler, IID_PPV_ARGS(&compiler));
  if (FAILED(hr)) {
    error = "DxcCreateInstance failed " + hresult_text(hr);
    return false;
  }
  std::vector<std::wstring> arguments = {L"-T", widen(profile), L"-E", L"main", L"-Wno-ambig-lit-shift"};
  const std::string flags = IRONGS_DXC_FLAGS;
  for (std::size_t at = 0; at < flags.size();) {
    const std::size_t end = std::min(flags.find(' ', at), flags.size());
    if (end > at) arguments.push_back(widen(flags.substr(at, end - at)));
    at = end + 1;
  }
  for (const std::string &define : defines) {
    arguments.push_back(L"-D");
    arguments.push_back(widen(define));
  }
  std::vector<LPCWSTR> list;
  for (const std::wstring &argument : arguments) list.push_back(argument.c_str());
  const DxcBuffer source{text, size, DXC_CP_UTF8};
  ComPtr<IDxcResult> result;
  hr = compiler->Compile(&source, list.data(), static_cast<UINT32>(list.size()), nullptr, IID_PPV_ARGS(&result));
  HRESULT status = hr;
  if (SUCCEEDED(hr)) result->GetStatus(&status);
  ComPtr<IDxcBlob> object;
  if (SUCCEEDED(status)) result->GetOutput(DXC_OUT_OBJECT, IID_PPV_ARGS(&object), nullptr);
  if (FAILED(status) || !object || object->GetBufferSize() < 20) {
    error = "DXC failed " + hresult_text(status);
    ComPtr<IDxcBlobUtf8> messages;
    if (result && SUCCEEDED(result->GetOutput(DXC_OUT_ERRORS, IID_PPV_ARGS(&messages), nullptr)) && messages && messages->GetStringLength() != 0) {
      error += ": " + std::string(messages->GetStringPointer(), std::min<std::size_t>(messages->GetStringLength(), 2000));
    }
    return false;
  }
  const auto *bytes = static_cast<const std::uint8_t *>(object->GetBufferPointer());
  dxil.assign(bytes, bytes + object->GetBufferSize());
  return true;
}

}  // namespace coregs::dx12
