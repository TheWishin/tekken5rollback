// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 IronGS Core contributors
//
// IronCaps (include/coregs/caps.h): the rules and the Vulkan probe. The Direct3D probes live beside their devices, so a card is
// compatible here exactly when the backend accepts it.
#include "coregs/caps.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "hw_gs_vulkan_loader.hpp"
#include "hw_vulkan_requirements.hpp"
#ifdef IRONGS_DX12
#include "hw_dx12_device.hpp"
#endif
#ifdef IRONGS_DX11
#include "hw_dx11_device.hpp"
#endif

namespace coregs::caps {
namespace {

void probe_vulkan(Report &report) {
  if (!vulkan_loader::load_loader(report.problem)) return;
  const auto create = reinterpret_cast<PFN_vkCreateInstance>(vulkan_loader::instance_proc(nullptr, "vkCreateInstance"));
  VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
  app.pApplicationName = "IronCaps";
  app.apiVersion = VK_API_VERSION_1_2;
  VkInstanceCreateInfo info{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
  info.pApplicationInfo = &app;
  VkInstance instance = VK_NULL_HANDLE;
  if (!create || create(&info, nullptr, &instance) != VK_SUCCESS) {
    report.problem = "no Vulkan 1.2 driver answers";
    return;
  }
  // Pointers of their own: the backend's are global and belong to its instance.
#define IRONCAPS_GET(function) const auto get_##function = reinterpret_cast<PFN_##function>(vulkan_loader::instance_proc(instance, #function))
  IRONCAPS_GET(vkDestroyInstance);
  IRONCAPS_GET(vkEnumeratePhysicalDevices);
  IRONCAPS_GET(vkGetPhysicalDeviceProperties2);
  IRONCAPS_GET(vkGetPhysicalDeviceFeatures2);
  IRONCAPS_GET(vkGetPhysicalDeviceMemoryProperties2);
  IRONCAPS_GET(vkGetPhysicalDeviceFormatProperties);
  IRONCAPS_GET(vkGetPhysicalDeviceQueueFamilyProperties);
  IRONCAPS_GET(vkEnumerateDeviceExtensionProperties);
#undef IRONCAPS_GET
  if (!get_vkDestroyInstance) return;
  if (!get_vkEnumeratePhysicalDevices || !get_vkGetPhysicalDeviceProperties2 || !get_vkGetPhysicalDeviceFeatures2 || !get_vkGetPhysicalDeviceMemoryProperties2 ||
      !get_vkGetPhysicalDeviceFormatProperties || !get_vkGetPhysicalDeviceQueueFamilyProperties || !get_vkEnumerateDeviceExtensionProperties) {
    report.problem = "the Vulkan loader is incomplete";
    get_vkDestroyInstance(instance, nullptr);
    return;
  }
  std::uint32_t count = 0;
  get_vkEnumeratePhysicalDevices(instance, &count, nullptr);
  std::vector<VkPhysicalDevice> devices(count);
  if (count != 0) get_vkEnumeratePhysicalDevices(instance, &count, devices.data());
  for (VkPhysicalDevice device : devices) {
    Adapter a;
    std::uint32_t extensionCount = 0;
    get_vkEnumerateDeviceExtensionProperties(device, nullptr, &extensionCount, nullptr);
    std::vector<VkExtensionProperties> extensions(extensionCount);
    get_vkEnumerateDeviceExtensionProperties(device, nullptr, &extensionCount, extensions.data());
    const auto has = [&](const char *wanted) {
      return std::any_of(extensions.begin(), extensions.end(), [&](const VkExtensionProperties &e) { return std::strcmp(e.extensionName, wanted) == 0; });
    };
    VkPhysicalDeviceDriverProperties driver{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES};
    VkPhysicalDeviceSubgroupProperties subgroup{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_PROPERTIES};
    VkPhysicalDeviceProperties2 properties{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
    get_vkGetPhysicalDeviceProperties2(device, &properties);
    const std::uint32_t version = properties.properties.apiVersion;
    if (version >= VK_API_VERSION_1_2) {  // asked again with what an older device does not know
      driver.pNext = &subgroup;
      properties.pNext = &driver;
      get_vkGetPhysicalDeviceProperties2(device, &properties);
    }
    const VkPhysicalDeviceProperties &p = properties.properties;
    VkPhysicalDeviceVulkan12Features v12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
    VkPhysicalDeviceFragmentShaderInterlockFeaturesEXT interlock{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FRAGMENT_SHADER_INTERLOCK_FEATURES_EXT};
    VkPhysicalDevicePresentWaitFeaturesKHR wait{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_WAIT_FEATURES_KHR};
    VkPhysicalDeviceFeatures2 features{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
    if (version >= VK_API_VERSION_1_2) features.pNext = &v12;
    if (has(VK_EXT_FRAGMENT_SHADER_INTERLOCK_EXTENSION_NAME)) {
      interlock.pNext = features.pNext;
      features.pNext = &interlock;
    }
    if (has(VK_KHR_PRESENT_WAIT_EXTENSION_NAME)) {
      wait.pNext = features.pNext;
      features.pNext = &wait;
    }
    get_vkGetPhysicalDeviceFeatures2(device, &features);
    VulkanFacts facts;
    facts.api_version = version;
    facts.timeline_semaphore = v12.timelineSemaphore == VK_TRUE;
    facts.dual_source_blend = features.features.dualSrcBlend == VK_TRUE;
    facts.fragment_stores = features.features.fragmentStoresAndAtomics == VK_TRUE;
    VkFormatProperties format{};
    get_vkGetPhysicalDeviceFormatProperties(device, VK_FORMAT_R32_UINT, &format);
    facts.r32_uint = format.optimalTilingFeatures;
    get_vkGetPhysicalDeviceFormatProperties(device, VK_FORMAT_R8G8B8A8_UNORM, &format);
    facts.rgba8 = format.optimalTilingFeatures;
    facts.swapchain = has(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
    std::uint32_t familyCount = 0;
    get_vkGetPhysicalDeviceQueueFamilyProperties(device, &familyCount, nullptr);
    std::vector<VkQueueFamilyProperties> families(familyCount);
    get_vkGetPhysicalDeviceQueueFamilyProperties(device, &familyCount, families.data());
    for (const VkQueueFamilyProperties &family : families) facts.graphics_queue |= (family.queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0;
    for (const std::string &item : missing_for_vulkan(facts)) a.missing += (a.missing.empty() ? "" : ", ") + item;

    a.name = p.deviceName;
    a.driver = std::string(driver.driverName) + (driver.driverInfo[0] ? " " : "") + driver.driverInfo;
    a.vendor_id = p.vendorID;
    a.device_id = p.deviceID;
    a.software = p.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU;
    a.integrated = p.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU;
    a.api_version[0] = VK_API_VERSION_MAJOR(version);
    a.api_version[1] = VK_API_VERSION_MINOR(version);
    a.ordered_pixels = interlock.fragmentShaderPixelInterlock == VK_TRUE;
    a.float16 = v12.shaderFloat16 == VK_TRUE;
    a.wave_size[0] = a.wave_size[1] = subgroup.subgroupSize;
    a.max_image = p.limits.maxImageDimension2D;
    a.tearing = facts.swapchain;  // IMMEDIATE is the surface's to offer: known when there is a window
    a.shown_times = wait.presentWait == VK_TRUE;
    VkPhysicalDeviceMemoryBudgetPropertiesEXT budget{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_BUDGET_PROPERTIES_EXT};
    VkPhysicalDeviceMemoryProperties2 memory{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2};
    if (has(VK_EXT_MEMORY_BUDGET_EXTENSION_NAME)) memory.pNext = &budget;
    get_vkGetPhysicalDeviceMemoryProperties2(device, &memory);
    for (std::uint32_t i = 0; i < memory.memoryProperties.memoryHeapCount; ++i) {
      const VkMemoryHeap &heap = memory.memoryProperties.memoryHeaps[i];
      if ((heap.flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) == 0) a.system_budget = std::max<std::uint64_t>(a.system_budget, budget.heapBudget[i]);
      else if (heap.size > a.local_memory) {
        a.local_memory = heap.size;
        a.local_budget = budget.heapBudget[i];
      }
    }
    report.adapters.push_back(std::move(a));
  }
  get_vkDestroyInstance(instance, nullptr);
  // The backend's order (hw_gs_backend.cpp, choose_device): dedicated cards first, the driver's order among equals.
  std::stable_sort(report.adapters.begin(), report.adapters.end(), [](const Adapter &a, const Adapter &b) {
    const auto rank = [](const Adapter &x) { return x.software ? 2 : x.integrated ? 1 : 0; };
    return rank(a) < rank(b);
  });
  if (report.adapters.empty()) report.problem = "no card with a Vulkan driver";
}

std::string quoted(const std::string &text) {
  std::string out = "\"";
  for (const char c : text) {
    if (c == '"' || c == '\\') out += '\\';
    if (static_cast<unsigned char>(c) >= 0x20) out += c;
  }
  return out + "\"";
}

}  // namespace

const char *name(Api api) { return api == Api::vulkan ? "vulkan" : api == Api::d3d12 ? "d3d12" : "d3d11"; }

bool parse(const std::string &text, Api &api) {
  for (const Api candidate : kAutomaticOrder) {
    if (text == name(candidate)) {
      api = candidate;
      return true;
    }
  }
  return false;
}

const Adapter *Report::best(const std::string &wanted) const {
  if (!wanted.empty()) {
    for (const Adapter &a : adapters) {
      if (a.compatible() && a.name == wanted) return &a;
    }
  }
  for (const bool software : {false, true}) {
    for (const Adapter &a : adapters) {
      if (a.compatible() && a.software == software) return &a;
    }
  }
  return nullptr;
}

std::string Report::refusal() const {
  if (!built) return "this build does not include it";
  if (!problem.empty()) return problem;
  std::string text;
  for (const Adapter &a : adapters) {
    if (!a.compatible()) text += (text.empty() ? "" : "; ") + a.name + " lacks " + a.missing;
  }
  return text.empty() ? "no card found" : text;
}

Report probe(Api api) {
  Report report;
  report.api = api;
  if (api == Api::vulkan) {
    report.built = true;
    probe_vulkan(report);
  }
#ifdef IRONGS_DX12
  if (api == Api::d3d12) {
    report.built = true;
    dx12::ProbeAdapters(report);
  }
#endif
#ifdef IRONGS_DX11
  if (api == Api::d3d11) {
    report.built = true;
    dx11::ProbeAdapters(report);
  }
#endif
  return report;
}

std::vector<Report> probe_all() {
  std::vector<Report> all;
  for (const Api api : kAutomaticOrder) all.push_back(probe(api));
  return all;
}

Choice choose(const std::vector<Report> &reports, const std::string &wanted, const std::string &adapter) {
  Choice choice;
  const auto find = [&](Api api) -> const Report * {
    for (const Report &report : reports) {
      if (report.api == api) return &report;
    }
    return nullptr;
  };
  const auto take = [&](Api api, const Adapter &card) {
    choice.ok = true;
    choice.api = api;
    choice.adapter = card.name;
  };
  choice.automatic = wanted.empty() || wanted == "auto";
  if (!choice.automatic) {
    if (!parse(wanted, choice.api)) {
      choice.explanation = "'" + wanted + "' is not auto, vulkan, d3d12 or d3d11";
      return choice;
    }
    const Report *report = find(choice.api);
    const Adapter *card = report ? report->best(adapter) : nullptr;
    if (card) take(choice.api, *card);
    else choice.explanation = std::string(name(choice.api)) + " cannot be used here: " + (report ? report->refusal() : "not asked");
    return choice;
  }
  std::string left;
  for (const bool software : {false, true}) {  // a card through any API before the CPU through the first
    for (const Api api : kAutomaticOrder) {
      const Report *report = find(api);
      const Adapter *card = report ? report->best(adapter) : nullptr;
      if (card && card->software == software) {
        take(api, *card);
        choice.explanation = left;
        return choice;
      }
      if (!software) left += (left.empty() ? "" : " | ") + std::string(name(api)) + ": " + (card ? "only drawn by the CPU" : report ? report->refusal() : "not asked");
    }
  }
  choice.explanation = "no graphics API of this computer has what IronGS Core needs: " + left;
  return choice;
}

std::string json(const std::vector<Report> &reports) {
  std::string out = "{\n  \"irongs_caps\": 2,\n  \"apis\": [";
  const auto yes = [](bool value) { return value ? "true" : "false"; };
  for (std::size_t r = 0; r < reports.size(); ++r) {
    const Report &report = reports[r];
    out += std::string(r ? "," : "") + "\n    {\"api\": \"" + name(report.api) + "\", \"built\": " + yes(report.built) + ", \"compatible\": " +
           yes(report.best() != nullptr) + ", \"problem\": " + quoted(report.best() ? "" : report.refusal()) + ", \"adapters\": [";
    for (std::size_t i = 0; i < report.adapters.size(); ++i) {
      const Adapter &a = report.adapters[i];
      char text[640];
      std::snprintf(text, sizeof text,
                    "\"vendor\": \"0x%04x\", \"device\": \"0x%04x\", \"software\": %s, \"integrated\": %s, \"api_version\": \"%u.%u\", "
                    "\"shader_model\": \"%u.%u\", \"ordered_pixels\": %s, \"float16\": %s, \"wave_size\": [%u, %u], \"local_mib\": %llu, "
                    "\"local_budget_mib\": %llu, \"system_budget_mib\": %llu, \"max_image\": %u, \"tearing\": %s, \"shown_times\": %s}",
                    a.vendor_id, a.device_id, yes(a.software), yes(a.integrated), a.api_version[0], a.api_version[1], a.shader_model[0],
                    a.shader_model[1], yes(a.ordered_pixels), yes(a.float16), a.wave_size[0], a.wave_size[1],
                    static_cast<unsigned long long>(a.local_memory >> 20), static_cast<unsigned long long>(a.local_budget >> 20),
                    static_cast<unsigned long long>(a.system_budget >> 20), a.max_image, yes(a.tearing), yes(a.shown_times));
      out += std::string(i ? "," : "") + "\n      {\"name\": " + quoted(a.name) + ", \"driver\": " + quoted(a.driver) + ", \"compatible\": " +
             yes(a.compatible()) + ", \"missing\": " + quoted(a.missing) + ", " + text;
    }
    out += "]}";
  }
  return out + "\n  ]\n}\n";
}

}  // namespace coregs::caps
