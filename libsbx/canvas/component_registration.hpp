// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_CANVAS_COMPONENT_REGISTRATION_HPP_
#define LIBSBX_CANVAS_COMPONENT_REGISTRATION_HPP_

#include <libsbx/scenes/component_registry.hpp>

namespace sbx::canvas {

auto register_components(scenes::component_registry& registry) -> void;

} // namespace sbx::canvas

#endif // LIBSBX_CANVAS_COMPONENT_REGISTRATION_HPP_
