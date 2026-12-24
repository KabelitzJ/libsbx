// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_PHYSICS_NAV_PATH_FOLLOW_HPP_
#define LIBSBX_PHYSICS_NAV_PATH_FOLLOW_HPP_

#include <cmath>

#include <libsbx/math/vector3.hpp>

namespace sbx::physics {

/**
 * @brief The point a vehicle steers toward so that it rounds a corner instead of turning on the spot.
 *
 * Further than @p smoothing_radius from @p corner the result is the corner itself.
 * Closer, it slides along the straight line from the corner to @p after_corner, reaching the midpoint at the corner and @p after_corner when the vehicle is on it.
 *
 * @param position The agent position.
 * @param corner The next path corner.
 * @param after_corner The corner after it.
 * @param smoothing_radius Distance in meters at which rounding starts, 0 to turn it off.
 *
 * @return The point to steer toward.
 */
[[nodiscard]] auto smoothed_corner_target(const math::vector3& position, const math::vector3& corner, const math::vector3& after_corner, std::float_t smoothing_radius) noexcept -> math::vector3;

/** @brief The slowest speed in meters per second that min_turn_radius is evaluated at, so an agent that is almost at rest can still turn. */
inline constexpr auto min_turn_radius_speed = 0.5f;

/**
 * @brief The heading change an agent may make per second given both of its turning limits.
 *
 * @param max_turn_rate Largest heading change in radians per second, 0 or less for none.
 * @param min_turn_radius Tightest turn in meters, 0 or less for none.
 * @param speed Current speed in meters per second.
 *
 * @return The smaller of the two limits that are set, speed divided by the radius for the second one (at least min_turn_radius_speed), or 0 if neither is set.
 */
[[nodiscard]] auto effective_turn_rate(std::float_t max_turn_rate, std::float_t min_turn_radius, std::float_t speed) noexcept -> std::float_t;

/**
 * @brief The fastest an agent with turning limits may drive and still reach a point, so that a point inside its turning circle makes it slow down instead of circling the point forever.
 *
 * The agent needs an arc that leaves along its current heading and passes through the point.
 * Below min_turn_radius_speed the radius shrinks with the speed, so slowing down always gets the agent there.
 * A point behind the agent is treated like one at its side, which asks for a turn as wide as half the distance.
 *
 * @param velocity The current velocity, whose direction is the heading. Almost at rest the agent may head anywhere, so there is no limit.
 * @param to_target From the agent to the point it steers toward. Only x and z are used.
 * @param max_turn_rate Largest heading change in radians per second, 0 or less for none.
 * @param min_turn_radius Tightest turn in meters at speed, 0 or less for none.
 * @param max_speed The speed in meters per second the agent would drive without the limit.
 *
 * @return max_speed, or less if the agent could not make the turn at that speed.
 */
[[nodiscard]] auto turn_limited_speed(const math::vector3& velocity, const math::vector3& to_target, std::float_t max_turn_rate, std::float_t min_turn_radius, std::float_t max_speed) noexcept -> std::float_t;

/**
 * @brief Turns a wanted velocity so that its heading differs from the current heading by at most a turn rate times a time step.
 *
 * An agent that is almost at rest can head in any direction, so a vehicle may pick its first heading freely.
 * The speed of the wanted velocity is kept.
 *
 * @param current The current velocity.
 * @param wanted The velocity the agent would like to have.
 * @param max_turn_rate Largest heading change in radians per second, 0 or less for no limit.
 * @param dt The time step in seconds.
 *
 * @return The wanted velocity turned toward the current heading as far as the limit requires.
 */
[[nodiscard]] auto limit_turn_rate(const math::vector3& current, const math::vector3& wanted, std::float_t max_turn_rate, std::float_t dt) noexcept -> math::vector3;

} // namespace sbx::physics

#endif // LIBSBX_PHYSICS_NAV_PATH_FOLLOW_HPP_
