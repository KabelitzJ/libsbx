// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_PHYSICS_NAV_NAV_AREA_HPP_
#define LIBSBX_PHYSICS_NAV_NAV_AREA_HPP_

#include <cstdint>

namespace sbx::physics {

/**
 * @brief The area ids the engine itself gives a meaning.
 *
 * Ids 0 to 63 exist.
 * What an id stands for is up to the game, which gives each id a cost in a nav_filter.
 */
struct nav_areas {
  /** @brief No agent can walk here. */
  inline static constexpr auto blocked = std::uint8_t{0};

  /** @brief What every walkable triangle gets without a nav_area, so a scene that never uses areas bakes to a mesh of one area. */
  inline static constexpr auto walkable = std::uint8_t{63};

  inline static constexpr auto count = std::uint32_t{64u};
}; // struct nav_areas

/**
 * @brief Sets the navigation area of the colliders of a node and of its children.
 *
 * A collider takes the area of the nearest nav_area on its node or an ancestor.
 * The area replaces the ground under it when the surfaces are level, so a patch collider laid flat on the floor paints it.
 * Where areas overlap the higher id wins, except blocked, which wins over every other area.
 */
struct nav_area {
  /** @brief The area id, 0 (blocked) to 63. The game decides what an id other than 0 and 63 means. */
  std::int32_t area{1};
}; // struct nav_area

} // namespace sbx::physics

#endif // LIBSBX_PHYSICS_NAV_NAV_AREA_HPP_
