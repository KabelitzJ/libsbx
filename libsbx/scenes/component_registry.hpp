// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_SCENES_COMPONENT_REGISTRY_HPP_
#define LIBSBX_SCENES_COMPONENT_REGISTRY_HPP_

#include <cstdint>
#include <meta>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

#include <yaml-cpp/yaml.h>

#include <libsbx/utility/assert.hpp>
#include <libsbx/utility/function_ptr.hpp>
#include <libsbx/utility/type_id.hpp>

#include <libsbx/math/uuid.hpp>

#include <libsbx/memory/observer_ptr.hpp>

#include <libsbx/scenes/annotations.hpp>
#include <libsbx/scenes/component_codec.hpp>
#include <libsbx/scenes/node.hpp>

namespace sbx::scenes {

/** @brief Appends an entity's entries for one component to a node's components sequence: none if it lacks the component, several for a repeating one such as scripts. */
using component_write_function = utility::function_ptr<void, std::string_view, ecs::registry&, ecs::entity, serialization_context&, YAML::Node&>;

/** @brief Reads one entry of a node's components sequence into the node. */
using component_read_function = utility::function_ptr<void, node&, const YAML::Node&, const deserialization_context&>;

/** @brief Copies one component from a prefab prototype's node onto an instance's node, if the prototype's node has it. */
using component_copy_function = utility::function_ptr<void, const node&, node&>;

/** @brief Points a node's references to other nodes of the same prefab at their counterparts, through a map from old to new node ids. */
using component_remap_function = utility::function_ptr<void, node&, const std::unordered_map<math::uuid, math::uuid>&>;

/**
 * @brief Copies @p Component from one node to another, replacing what the target already has.
 *
 * @tparam Component The component type.
 *
 * @param from The source node.
 * @param to The target node.
 */
template<typename Component>
auto copy_component(const node& from, node& to) -> void {
  if (!from.has_component<Component>()) {
    return;
  }

  if constexpr (std::is_empty_v<Component>) {
    static_cast<void>(to.get_or_add_component<Component>());
  } else {
    to.get_or_add_component<Component>() = from.get_component<Component>();
  }
}

/**
 * @brief Whether a component has a member annotated scenes::node_reference.
 *
 * @tparam Component The component type.
 *
 * @return Whether it holds a reference to another node.
 */
template<typename Component>
consteval auto has_node_references() -> bool {
  for (const auto member : std::meta::nonstatic_data_members_of(^^Component, std::meta::access_context::current())) {
    if (!std::meta::annotations_of_with_type(member, ^^node_reference_t).empty()) {
      return true;
    }
  }

  return false;
}

/**
 * @brief Remaps every member of @p Component annotated scenes::node_reference that names a node in @p remap.
 *
 * @tparam Component The component type.
 *
 * @param target The node.
 * @param remap Old node id to new node id.
 */
template<typename Component>
auto remap_node_references(node& target, const std::unordered_map<math::uuid, math::uuid>& remap) -> void {
  if (!target.has_component<Component>()) {
    return;
  }

  auto& component = target.get_component<Component>();

  template for (constexpr auto member : std::define_static_array(std::meta::nonstatic_data_members_of(^^Component, std::meta::access_context::current()))) {
    if constexpr (!std::meta::annotations_of_with_type(member, ^^node_reference_t).empty()) {
      if (const auto entry = remap.find(component.[:member:]); entry != remap.end()) {
        component.[:member:] = entry->second;
      }
    }
  }
}

/**
 * @brief The remap function a component gets by default.
 *
 * @tparam Component The component type.
 *
 * @return remap_node_references<Component> if it has node references, otherwise null.
 */
template<typename Component>
consteval auto default_remap_function() -> component_remap_function {
  if constexpr (has_node_references<Component>()) {
    return &remap_node_references<Component>;
  } else {
    return nullptr;
  }
}

/** @brief How one component type is saved, loaded and copied into prefab instances. */
struct component_descriptor {
  std::string key; // its entries' `type`; empty for a component that is copied but never saved
  std::uint32_t type;
  component_write_function write; // null when never saved
  component_read_function read; // null when never saved
  component_copy_function copy;
  component_remap_function remap; // null without node references
}; // struct component_descriptor

/**
 * @brief The serializable component types, in the order a node's components are written.
 *
 * Owned by scenes_module; tests fill their own with each module's register_components().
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
   * @param remap Remaps its references to other nodes, for references reflection can't see.
   */
  template<typename Component>
  auto add(std::string key, component_write_function write = &write_component<Component>, component_read_function read = &read_component<Component>, component_remap_function remap = default_remap_function<Component>()) -> void {
    utility::assert_that(!find(key), "Component key registered twice");
    utility::assert_that(key_of<Component>().empty(), "Component type registered twice");

    _descriptors.push_back(component_descriptor{std::move(key), utility::type_id<Component>::value(), write, read, &copy_component<Component>, remap});
  }

  /**
   * @brief Registers a component that prefab instances copy from their prototype but scene files never hold, because loading derives it from another component.
   *
   * @tparam Component The component type.
   */
  template<typename Component>
  auto add_unsaved() -> void {
    _descriptors.push_back(component_descriptor{std::string{}, utility::type_id<Component>::value(), nullptr, nullptr, &copy_component<Component>, default_remap_function<Component>()});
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
      if (descriptor.read && descriptor.key == key) {
        return memory::make_observer(descriptor);
      }
    }

    return nullptr;
  }

  /**
   * @brief The key a component type is saved under.
   *
   * @tparam Component The component type.
   *
   * @return The key, or empty if the type isn't registered or never saved.
   */
  template<typename Component>
  [[nodiscard]] auto key_of() const -> std::string_view {
    const auto type = utility::type_id<Component>::value();

    for (const auto& descriptor : _descriptors) {
      if (descriptor.type == type) {
        return descriptor.key;
      }
    }

    return {};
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
 * @brief Registers the components scenes itself defines, transform, layer and inactive first.
 *
 * Physics, canvas and particles register their own from their modules' constructors.
 *
 * @param registry The registry to fill.
 */
auto register_components(component_registry& registry) -> void;

} // namespace sbx::scenes

#endif // LIBSBX_SCENES_COMPONENT_REGISTRY_HPP_
