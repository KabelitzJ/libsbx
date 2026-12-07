// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_PHYSICS_COMPONENT_REGISTRATION_HPP_
#define LIBSBX_PHYSICS_COMPONENT_REGISTRATION_HPP_

#include <libsbx/scenes/component_registry.hpp>

namespace sbx::physics {

/**
 * @brief Registers the physics components: rigidbody, character_controller, nav_agent, shape_collider and mesh_collider.
 *
 * Reading a rigidbody or a collider recomputes the body's local inverse inertia, which isn't saved and needs both.
 *
 * @param registry The registry to fill.
 */
auto register_components(scenes::component_registry& registry) -> void;

} // namespace sbx::physics

#endif // LIBSBX_PHYSICS_COMPONENT_REGISTRATION_HPP_
