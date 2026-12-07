// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_PARTICLES_COMPONENTS_HPP_
#define LIBSBX_PARTICLES_COMPONENTS_HPP_

#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

#include <libsbx/math/uuid.hpp>
#include <libsbx/math/vector3.hpp>

#include <libsbx/assets/particle_effect.hpp>

#include <libsbx/reflection/annotations.hpp>

#include <libsbx/scenes/component_registry.hpp>

#include <libsbx/particles/particle.hpp>

namespace sbx::particles {

/**
 * @brief Per-instance runtime state for one emitter, index-paired with assets::particle_effect::emitters().
 *
 * Never serialized: a loaded scene starts with an empty particles array and re-simulates from the saved particle_effect::elapsed.
 */
struct particle_emitter {
  // Two clocks by assets::particle_emitter::simulation_mode: cpu advances at particles_module's fixed timestep; gpu advances via scene_renderer_module's extraction loop at render rate to match particle_simulate_pass's dispatch cadence.
  // Don't unify — see particle-system plan doc.
  std::float_t emission_accumulator{0.0f};
  bool burst_fired{false};

  // GPU-path only: claimed slot in render::particle_pool for this emitter's blend_mode, or invalid_slot if unclaimed.
  // Owned by scene_renderer_module's extraction loop; reset to invalid_slot by particles_module on stop.
  inline static constexpr auto invalid_slot = std::numeric_limits<std::uint32_t>::max();
  std::uint32_t slot{invalid_slot};

  std::uint32_t next_particle_id{0u};
  std::vector<particle> particles{};
  std::vector<trail> trails{}; // only populated when the matching assets::particle_emitter::trail.enabled
  // Pooled child nodes for sub_emitters, identified by scenes::id (not ecs::entity) so a pool entry can be resolved back to a node via scenes::scene::find() without scenes::node exposing its raw entity.
  std::vector<math::uuid> sub_emitter_pool{};
}; // struct particle_emitter

enum class [[=reflection::named]] particle_playback_state : std::uint8_t {
  playing,
  paused,
  stopped
}; // enum class particle_playback_state

struct particle_effect {
  assets::particle_effect_handle effect{};
  particle_playback_state playback{particle_playback_state::playing};
  bool loop{true};
  [[=reflection::skip]] std::float_t elapsed{0.0f};
  std::float_t duration{5.0f}; // Ignored while looping; otherwise emission stops once elapsed reaches this.
  [[=reflection::skip]] std::vector<particle_emitter> emitters{};
  // Runtime-only: set once by a sub_emitter_binding with inherit_velocity, added to every particle this effect's emitters roll for as long as it exists.
  [[=reflection::skip]] math::vector3 inherited_velocity{0.0f, 0.0f, 0.0f};
}; // struct particle_effect

/**
 * @brief Registers particle_effect.
 *
 * @param registry The registry to fill.
 */
auto register_components(scenes::component_registry& registry) -> void;

} // namespace sbx::particles

#endif // LIBSBX_PARTICLES_COMPONENTS_HPP_
