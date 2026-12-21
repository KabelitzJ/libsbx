// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/physics/physics_debug.hpp>

#include <array>

#include <libsbx/math/vector4.hpp>

#include <libsbx/utility/overload.hpp>

#include <libsbx/scenes/debug_draw.hpp>

#include <libsbx/physics/nav/nav_area.hpp>

namespace sbx::physics {

auto debug_color_for(body_type type, bool is_sleeping) -> math::color {
  const auto base = [&]() -> math::color {
    switch (type) {
      case body_type::dynamic_body: return math::color{0.2f, 0.9f, 0.2f, 1.0f};
      case body_type::kinematic: return math::color{0.2f, 0.5f, 1.0f, 1.0f};
      case body_type::static_body: return math::color{0.7f, 0.7f, 0.7f, 1.0f};
    }

    return math::color::white();
  }();

  return is_sleeping ? base * 0.5f : base;
}

auto draw_convex_shape(scenes::debug_draw& debug_draw, const convex_shape& shape, const math::matrix4x4& matrix, const math::vector3& scale, const math::color& color) -> void {
  std::visit(utility::overload(
    [&](const sphere& shape) {
      // Non-uniform scale draws with scale.x as the radius; collision is still exact.
      debug_draw.add_wire_sphere(matrix, shape.radius * scale.x(), color);
    },
    [&](const cylinder& shape) {
      debug_draw.add_wire_cylinder(matrix, shape.radius * scale.x(), shape.half_height * scale.x(), color);
    },
    [&](const capsule& shape) {
      debug_draw.add_wire_capsule(matrix, shape.radius * scale.x(), shape.half_height * scale.x(), color);
    },
    [&](const box& shape) {
      debug_draw.add_wire_box(matrix, shape.half_extents * scale, color);
    },
    [&]([[maybe_unused]] const triangle& shape) {
      // Mesh collider candidates only; never reached.
    },
    [&](const convex_hull& shape) {
      // Draws the hull faces, or crosses at the points for a degenerate hull. Points are scaled before the matrix, consistent with the other shapes.
      if (shape.faces.empty()) {
        constexpr auto marker_size = 0.06f;

        for (const auto& point : shape.points) {
          debug_draw.add_cross(math::vector3{matrix * math::vector4{point * scale, 1.0f}}, marker_size, color);
        }

        return;
      }

      for (const auto& face : shape.faces) {
        const auto v0 = math::vector3{matrix * math::vector4{shape.points[face.indices[0]] * scale, 1.0f}};
        const auto v1 = math::vector3{matrix * math::vector4{shape.points[face.indices[1]] * scale, 1.0f}};
        const auto v2 = math::vector3{matrix * math::vector4{shape.points[face.indices[2]] * scale, 1.0f}};

        debug_draw.add_line(v0, v1, color);
        debug_draw.add_line(v1, v2, color);
        debug_draw.add_line(v2, v0, color);
      }
    }
  ), shape);
}

// The color a polygon of an area is drawn in; the default area keeps the color the caller chose.
[[nodiscard]] auto nav_area_color(std::uint8_t area, const math::color& default_color) -> math::color {
  constexpr auto palette = std::array<std::array<std::float_t, 3u>, 8u>{{
    {1.0f, 0.85f, 0.2f}, {0.1f, 0.6f, 0.2f}, {0.55f, 0.35f, 0.15f}, {0.2f, 0.5f, 1.0f},
    {1.0f, 0.4f, 0.1f}, {0.7f, 0.2f, 0.9f}, {0.1f, 0.8f, 0.8f}, {0.9f, 0.9f, 0.9f}
  }};

  if (area == nav_areas::walkable) {
    return default_color;
  }

  const auto& rgb = palette[area % palette.size()];

  return math::color{rgb[0], rgb[1], rgb[2], 1.0f};
}

auto draw_navmesh(scenes::debug_draw& debug_draw, const navmesh& mesh, const math::color& color, const math::color& boundary_color) -> void {
  for (auto tile_index = std::uint32_t{0}; tile_index < mesh.tiles.size(); ++tile_index) {
    const auto& tile = mesh.tiles[tile_index];

    for (auto poly_index = std::uint32_t{0}; poly_index < tile.poly_count(); ++poly_index) {
      const auto poly = poly_view{tile, tile_index, poly_index};
      const auto count = poly.count();

      for (auto i = std::size_t{0}; i < count; ++i) {
        const auto& a = poly.vertex(i);
        const auto& b = poly.vertex((i + 1u) % count);

        const auto is_boundary = !edge_has_neighbor(mesh, poly, i);

        debug_draw.add_line(a, b, is_boundary ? boundary_color : nav_area_color(poly.area(), color));
      }
    }
  }
}

auto draw_nav_path(scenes::debug_draw& debug_draw, std::span<const straight_path_point> path, const math::color& color) -> void {
  constexpr auto corner_size = 0.1f;

  for (auto i = std::size_t{0}; i < path.size(); ++i) {
    debug_draw.add_cross(path[i].position, corner_size, color);

    if (i + 1 < path.size()) {
      debug_draw.add_line(path[i].position, path[i + 1].position, color);
    }
  }
}

auto draw_nav_agent(scenes::debug_draw& debug_draw, const nav_agent& agent, const math::vector3& position, const math::color& color) -> void {
  // The position is at the agent's feet, and the cylinder is centred on its matrix, so it is lifted by half the height to stand on the ground.
  const auto centre = position + math::vector3{0.0f, agent.height * 0.5f, 0.0f};
  const auto matrix = math::matrix4x4::translated(math::matrix4x4::identity, centre);

  debug_draw.add_wire_cylinder(matrix, agent.radius, agent.height * 0.5f, color);

  if (agent.velocity.length_squared() > 0.0001f) {
    debug_draw.add_line(position, position + agent.velocity, color);
  }
}

} // namespace sbx::physics
