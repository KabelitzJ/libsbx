// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/graphics/devices/layers.hpp>

#include <algorithm>
#include <cstring>

#include <vulkan/vulkan.h>

#include <libsbx/utility/iterator.hpp>
#include <libsbx/utility/target.hpp>
#include <libsbx/utility/logger.hpp>

namespace sbx::graphics {

auto layers::instance() -> std::vector<const char*> {
  auto layers = std::vector<const char*>{};

  if constexpr (utility::is_build_type_debug_v) {
    static constexpr auto validation_layer = "VK_LAYER_KHRONOS_validation";

    auto available_layer_count = std::uint32_t{0};
    vkEnumerateInstanceLayerProperties(&available_layer_count, nullptr);

    auto available_layers = utility::make_vector<VkLayerProperties>(available_layer_count);
    vkEnumerateInstanceLayerProperties(&available_layer_count, available_layers.data());

    // Validation comes with the Vulkan SDK, so a debug build on a machine without it runs unvalidated instead of not at all.
    if (std::ranges::any_of(available_layers, [](const auto& layer) { return std::strcmp(layer.layerName, validation_layer) == 0; })) {
      layers.push_back(validation_layer);
    } else {
      utility::logger<"graphics">::warn("{} is not installed; running without Vulkan validation", validation_layer);
    }
  }

  return layers;
}

} // namespace sbx::graphics
