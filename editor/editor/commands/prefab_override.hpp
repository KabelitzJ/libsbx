// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef EDITOR_COMMANDS_PREFAB_OVERRIDE_HPP_
#define EDITOR_COMMANDS_PREFAB_OVERRIDE_HPP_

#include <string_view>

#include <libsbx/core/engine.hpp>

#include <libsbx/scenes/node.hpp>
#include <libsbx/scenes/scene_serializer.hpp>
#include <libsbx/scenes/scenes_module.hpp>

namespace editor {

/**
 * @brief The key a component is saved under. Components without one aren't tracked, so instances always follow the prefab for them.
 *
 * @tparam Component The component type.
 *
 * @return The key, or empty for a component that isn't saved.
 */
template<typename Component>
auto component_key() -> std::string_view {
  const auto& scenes_module = sbx::core::engine::get_module<sbx::scenes::scenes_module>();

  const auto& components = scenes_module.components();

  return components.key_of<Component>();
}

/**
 * @brief Records a prefab override for a property edit. No-op for untracked components or nodes outside a prefab instance.
 *
 * @tparam Component The edited component.
 *
 * @param scene The scene passed to the calling command.
 * @param member_node The edited node.
 * @param kind The override kind.
 */
template<typename Component>
auto mark_prefab_override(sbx::scenes::scene& scene, const sbx::scenes::node& member_node, sbx::scenes::prefab_override_kind kind) -> void {
  if (const auto key = component_key<Component>(); !key.empty()) {
    sbx::scenes::scene_serializer::mark_prefab_override(scene, member_node, key, kind);
  }
}

} // namespace editor

#endif // EDITOR_COMMANDS_PREFAB_OVERRIDE_HPP_
