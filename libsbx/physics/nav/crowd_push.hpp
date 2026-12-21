// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_PHYSICS_NAV_CROWD_PUSH_HPP_
#define LIBSBX_PHYSICS_NAV_CROWD_PUSH_HPP_

#include <cmath>
#include <cstdint>

#include <libsbx/math/vector3.hpp>

namespace sbx::physics {

/** @brief What the overlap rules need to know about one agent. */
struct push_agent {
  math::vector3 position{};
  std::float_t radius{0.3f};

  /** @brief Agents with the same nonzero group never push each other. 0 means no group. */
  std::int32_t group{0};

  /** @brief The agent with the higher priority is not pushed by the other one. */
  std::int32_t priority{0};
}; // struct push_agent

/**
 * @brief How much of a shared overlap an agent has to resolve.
 *
 * @param self The agent that would move.
 * @param other The agent it overlaps.
 *
 * @return 0 if both are in the same nonzero group or self has the higher priority, 2 if self has the lower priority so it resolves the whole overlap, 1 if the priorities are equal so both resolve half.
 */
[[nodiscard]] auto push_weight(const push_agent& self, const push_agent& other) noexcept -> std::float_t;

/**
 * @brief The sideways step that moves an agent out of an overlap with another one.
 *
 * The step is in the ground plane and points away from the other agent.
 *
 * @param self The agent that would move.
 * @param other The agent it overlaps.
 * @param coincident_direction The direction to step in when both are at the same spot, which the caller picks consistently for the pair.
 * @param dead_zone Overlaps no deeper than this in meters are ignored, so an agent at rest does not jitter over small contacts.
 *
 * @return The step, or zero when they do not overlap, the overlap is inside the dead zone, or self does not have to yield.
 */
[[nodiscard]] auto push_displacement(const push_agent& self, const push_agent& other, const math::vector3& coincident_direction, std::float_t dead_zone) noexcept -> math::vector3;

/**
 * @brief Drops a step that would undo a push applied a few ticks ago.
 *
 * Two agents that each push the other back and forth would otherwise shake in place.
 *
 * @param remembered The last push applied to the agent.
 * @param ticks_left How many more ticks the remembered push counts, 0 for none.
 * @param displacement The step about to be applied.
 *
 * @return The step, or zero if it points against the remembered push.
 */
[[nodiscard]] auto suppress_undone_push(const math::vector3& remembered, std::int32_t ticks_left, const math::vector3& displacement) noexcept -> math::vector3;

/** @brief The lowest factor cohesion_speed_scale() returns, so an agent far ahead of its group still creeps forward. */
inline constexpr auto min_cohesion_speed_scale = 0.2f;

/**
 * @brief The factor on an agent's speed that keeps it from running away from its group.
 *
 * @param distance Distance in meters from the agent to the center of its moving group.
 * @param radius Distance in meters up to which nothing changes.
 * @param cohesion How strongly the agent stays with the group, 0 to 1.
 * @param ahead Whether the agent is in front of the center along its own heading, since an agent that lags behind should not slow down.
 *
 * @return 1 when the agent is within the radius, behind the center, or has no cohesion, falling to 1 - cohesion at twice the radius, but never below min_cohesion_speed_scale.
 */
[[nodiscard]] auto cohesion_speed_scale(std::float_t distance, std::float_t radius, std::float_t cohesion, bool ahead) noexcept -> std::float_t;

} // namespace sbx::physics

#endif // LIBSBX_PHYSICS_NAV_CROWD_PUSH_HPP_
