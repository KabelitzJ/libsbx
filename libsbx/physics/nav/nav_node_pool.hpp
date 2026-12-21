// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_PHYSICS_NAV_NAV_NODE_POOL_HPP_
#define LIBSBX_PHYSICS_NAV_NAV_NODE_POOL_HPP_

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include <libsbx/math/vector3.hpp>

#include <libsbx/physics/nav/navmesh.hpp>

namespace sbx::physics {

inline constexpr auto no_nav_node = std::uint32_t{0xffffffffu};

struct nav_node {
  poly_reference reference{null_poly_reference};
  std::uint32_t parent{no_nav_node};
  std::uint32_t slot{0u};
  std::float_t cost{0.0f};
  math::vector3 position{};
  bool closed{false};
}; // struct nav_node

/**
 * @brief Per polygon search state for one query, found by reference.
 *
 * Nodes live in one vector and a power of two open addressing table maps references to node indices.
 * clear() keeps both allocations, so a pool that has grown to the size of the largest search does not allocate again.
 * Indices stay valid when nodes are added, but a reference returned by operator[] does not, so hold indices across acquire().
 */
class nav_node_pool {

public:

  /**
   * @brief Forgets every node and keeps the memory.
   *
   * The cost is proportional to the nodes used since the last call, not to the table size.
   */
  auto clear() -> void;

  /**
   * @brief Finds the node of a polygon.
   *
   * @param reference The polygon.
   *
   * @return The node index, or no_nav_node if the polygon has no node yet.
   */
  [[nodiscard]] auto find(poly_reference reference) const noexcept -> std::uint32_t;

  /**
   * @brief Finds the node of a polygon or adds a fresh one.
   *
   * A fresh node has no parent, cost 0 and is not closed.
   *
   * @param reference The polygon.
   * @param created Set to whether a node was added.
   *
   * @return The node index.
   */
  auto acquire(poly_reference reference, bool& created) -> std::uint32_t;

  [[nodiscard]] auto operator[](std::uint32_t index) noexcept -> nav_node& {
    return _nodes[index];
  }

  [[nodiscard]] auto operator[](std::uint32_t index) const noexcept -> const nav_node& {
    return _nodes[index];
  }

  [[nodiscard]] auto size() const noexcept -> std::size_t {
    return _nodes.size();
  }

private:

  [[nodiscard]] static auto _hash(poly_reference reference) noexcept -> std::size_t;

  auto _grow() -> void;

  std::vector<nav_node> _nodes{};
  std::vector<std::uint32_t> _table{};

}; // class nav_node_pool

} // namespace sbx::physics

#endif // LIBSBX_PHYSICS_NAV_NAV_NODE_POOL_HPP_
