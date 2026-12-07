// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_SCENES_COMPONENT_REGISTRY_HPP_
#define LIBSBX_SCENES_COMPONENT_REGISTRY_HPP_

#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <yaml-cpp/yaml.h>

#include <libsbx/utility/assert.hpp>
#include <libsbx/utility/function_ptr.hpp>

#include <libsbx/memory/observer_ptr.hpp>

#include <libsbx/scenes/component_codec.hpp>
#include <libsbx/scenes/node.hpp>

namespace sbx::scenes {

/** @brief Appends an entity's entries for one component to a node's components sequence: none if it lacks the component, several for a repeating one such as scripts. */
using component_write_function = utility::function_ptr<void, std::string_view, ecs::registry&, ecs::entity, serialization_context&, YAML::Node&>;

/** @brief Reads one entry of a node's components sequence into the node. */
using component_read_function = utility::function_ptr<void, node&, const YAML::Node&, const deserialization_context&>;

/** @brief How one component type is saved and loaded, under the key its entries carry as `type`. */
struct component_descriptor {
  std::string key;
  component_write_function write;
  component_read_function read;
}; // struct component_descriptor

/**
 * @brief The serializable component types, in the order a node's components are written.
 *
 * Owned by scenes_module; tests fill their own with register_components().
 */
class component_registry {

public:

  /**
   * @brief Registers a component type, by default saved and loaded field by field through reflection (see write_fields()).
   *
   * @tparam Component The component type.
   *
   * @param key The key its entries carry as `type`; unique.
   * @param write Writes its entries, for a component whose entries don't map to its fields.
   * @param read Reads one entry, likewise.
   */
  template<typename Component>
  auto add(std::string key, component_write_function write = &write_component<Component>, component_read_function read = &read_component<Component>) -> void {
    utility::assert_that(!find(key), "Component key registered twice");

    _descriptors.push_back(component_descriptor{std::move(key), write, read});
  }

  /**
   * @brief The descriptor registered under a key.
   *
   * @param key The key.
   *
   * @return The descriptor, or null for an unknown key.
   */
  [[nodiscard]] auto find(std::string_view key) const -> memory::observer_ptr<const component_descriptor> {
    for (const auto& descriptor : _descriptors) {
      if (descriptor.key == key) {
        return memory::make_observer(descriptor);
      }
    }

    return nullptr;
  }

  /**
   * @brief Every descriptor, in registration order.
   *
   * @return The descriptors.
   */
  [[nodiscard]] auto descriptors() const noexcept -> std::span<const component_descriptor> {
    return _descriptors;
  }

private:

  std::vector<component_descriptor> _descriptors{};

}; // class component_registry

/**
 * @brief Registers every built-in serializable component, transform, layer and inactive first.
 *
 * @param registry The registry to fill.
 */
auto register_components(component_registry& registry) -> void;

} // namespace sbx::scenes

#endif // LIBSBX_SCENES_COMPONENT_REGISTRY_HPP_
