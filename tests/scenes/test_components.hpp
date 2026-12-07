// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_TESTS_SCENES_TEST_COMPONENTS_HPP_
#define LIBSBX_TESTS_SCENES_TEST_COMPONENTS_HPP_

#include <libsbx/scenes/component_registry.hpp>

#include <libsbx/physics/component_registration.hpp>

#include <libsbx/canvas/component_registration.hpp>

#include <libsbx/particles/components.hpp>

namespace sbx::scenes::test {

/**
 * @brief Every built-in component registry entry, registered in the same order as the engine: scenes, physics, canvas, particles.
 *
 * @return The registry.
 */
inline auto components() -> const component_registry& {
  static const auto registry = [] {
    auto result = component_registry{};
    register_components(result);
    sbx::physics::register_components(result);
    sbx::canvas::register_components(result);
    sbx::particles::register_components(result);
    return result;
  }();

  return registry;
}

} // namespace sbx::scenes::test

#endif // LIBSBX_TESTS_SCENES_TEST_COMPONENTS_HPP_
