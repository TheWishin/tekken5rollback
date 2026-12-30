// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 João Alano and GT4Recomp contributors; IronGS Core contributors (G6).
//
// What IronVKGS needs from a card: one list for the backend (hw_gs_backend.cpp) and for IronCaps (ironcaps.cpp).
#pragma once

#include <string>
#include <vector>

#include <vulkan/vulkan.h>

namespace coregs {

struct VulkanFacts {
  std::uint32_t api_version = 0;
  bool timeline_semaphore = false, dual_source_blend = false, fragment_stores = false;
  VkFormatFeatureFlags r32_uint = 0, rgba8 = 0;  // optimal tiling
  bool swapchain = false, graphics_queue = false;
};

// The formats every path uses (chapter 12.6 as built). TASK-179: the list named D32_SFLOAT depth attachments, R16_UINT
// sampled, R16G16B16A16_UNORM blendable and R32_SFLOAT colour attachments, which nothing creates (core 2 draws into
// R32_UINT storage images and has no depth attachment), so a device without them was refused for nothing. Formats only
// one path uses are checked by that path: R8G8B8A8_UNORM blendable colour attachments by core 2's ROP path (IN-481),
// which stays off without them.
inline std::vector<std::string> missing_for_vulkan(const VulkanFacts &facts) {
  // R8G8B8A8_UNORM: the presentation's upload image, written, halved and blitted into the swapchain with a linear filter.
  constexpr VkFormatFeatureFlags kBlit =
      VK_FORMAT_FEATURE_BLIT_SRC_BIT | VK_FORMAT_FEATURE_BLIT_DST_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
  std::vector<std::string> missing;
  if (facts.api_version < VK_API_VERSION_1_2) missing.push_back("Vulkan 1.2 core");
  if (!facts.timeline_semaphore) missing.push_back("timelineSemaphore");
  if (!facts.dual_source_blend) missing.push_back("dualSrcBlend");
  if (!facts.fragment_stores) missing.push_back("fragmentStoresAndAtomics");
  if ((facts.r32_uint & VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT) == 0) missing.push_back("R32_UINT storage image");
  if ((facts.rgba8 & kBlit) != kBlit) missing.push_back("R8G8B8A8_UNORM blit with a linear filter");
  if (!facts.swapchain) missing.push_back("VK_KHR_swapchain");
  if (!facts.graphics_queue) missing.push_back("graphics queue");
  return missing;
}

}  // namespace coregs
