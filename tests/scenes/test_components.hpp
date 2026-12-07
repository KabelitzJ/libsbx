// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_TESTS_SCENES_TEST_COMPONENTS_HPP_
#define LIBSBX_TESTS_SCENES_TEST_COMPONENTS_HPP_

#include <libsbx/scenes/component_registry.hpp>

namespace sbx::scenes::test {

/**
 * @brief The built-in component registry, for serializing without a running engine.
 *
 * @return The registry.
 */
inline auto components() -> const component_registry& {
  static const auto registry = [] {
    auto result = component_registry{};
    register_components(result);
    return result;
  }();

  return registry;
}

} // namespace sbx::scenes::test

#endif // LIBSBX_TESTS_SCENES_TEST_COMPONENTS_HPP_
