// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_PHYSICS_NAV_NAV_FILTER_HPP_
#define LIBSBX_PHYSICS_NAV_NAV_FILTER_HPP_

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

#include <libsbx/physics/nav/nav_area.hpp>
#include <libsbx/physics/nav/navmesh.hpp>

namespace sbx::physics {

/**
 * @brief Which polygons a query may enter and what walking through them costs.
 *
 * The default filter allows everything at cost 1, so a query with it gives the same paths as one without a filter.
 */
struct nav_filter {
  /** @brief The cost that marks an area as not enterable. */
  inline static constexpr auto blocked_cost = std::numeric_limits<std::float_t>::infinity();

  /** @brief Cost per unit of distance for each area id. Must be above 0; blocked_cost forbids the area. */
  std::array<std::float_t, nav_areas::count> area_costs{[] {
    auto costs = std::array<std::float_t, nav_areas::count>{};
    costs.fill(1.0f);

    return costs;
  }()};

  /** @brief A polygon needs at least one of these flag bits to be entered. 0 means no requirement. */
  std::uint16_t include_flags{0u};

  /** @brief A polygon with any of these flag bits is never entered. */
  std::uint16_t exclude_flags{0u};

  /**
   * @brief Sets what walking through an area costs.
   *
   * @param area The area id, 0 to 63.
   * @param cost Cost per unit of distance, above 0, or blocked_cost.
   */
  auto set_area_cost(std::uint8_t area, std::float_t cost) noexcept -> void {
    area_costs[area & 63u] = cost;
  }

  /** @brief The cost per unit of distance of an area. */
  [[nodiscard]] auto area_cost(std::uint8_t area) const noexcept -> std::float_t {
    return area_costs[area & 63u];
  }

  /** @brief Whether a polygon with this area and flags may be entered. */
  [[nodiscard]] auto allows(std::uint8_t area, std::uint16_t flags) const noexcept -> bool {
    return std::isfinite(area_costs[area & 63u]) && (flags & exclude_flags) == 0 && (include_flags == 0 || (flags & include_flags) != 0);
  }

  [[nodiscard]] auto allows(const poly_view& poly) const noexcept -> bool {
    return allows(poly.area(), poly.flags());
  }

  /** @brief The cost per unit of distance of a polygon, or 1 for one the filter does not allow, so that a search can leave it. */
  [[nodiscard]] auto cost_of(const poly_view& poly) const noexcept -> std::float_t {
    return allows(poly) ? area_costs[poly.area() & 63u] : 1.0f;
  }

  /** @brief The smallest cost an allowed area has, at most 1: a distance heuristic scaled by it never overestimates. */
  [[nodiscard]] auto minimum_cost() const noexcept -> std::float_t {
    auto minimum = 1.0f;

    for (const auto cost : area_costs) {
      if (std::isfinite(cost)) {
        minimum = std::min(minimum, cost);
      }
    }

    return minimum;
  }
}; // struct nav_filter

/** @brief The filter that allows every polygon at cost 1. */
[[nodiscard]] auto default_nav_filter() noexcept -> const nav_filter&;

} // namespace sbx::physics

#endif // LIBSBX_PHYSICS_NAV_NAV_FILTER_HPP_
