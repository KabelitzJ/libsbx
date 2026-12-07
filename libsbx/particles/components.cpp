// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/particles/components.hpp>

namespace sbx::particles {

auto register_components(scenes::component_registry& registry) -> void {
  registry.add<particle_effect>("particle_effect");
}

} // namespace sbx::particles
