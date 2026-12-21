// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/physics/nav/navmesh_builder.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <span>
#include <utility>
#include <variant>
#include <vector>

#include <libsbx/utility/logger.hpp>
#include <libsbx/utility/overload.hpp>

#include <libsbx/ecs/entity.hpp>

#include <libsbx/scenes/node.hpp>

#include <libsbx/core/engine.hpp>

#include <libsbx/async/async_module.hpp>

#include <libsbx/assets/assets_module.hpp>

#include <libsbx/physics/collider.hpp>
#include <libsbx/physics/rigidbody.hpp>
#include <libsbx/physics/narrowphase.hpp>
#include <libsbx/physics/mesh_collision_cache.hpp>
#include <libsbx/physics/convex_hull_cache.hpp>
#include <libsbx/physics/physics_module.hpp>
#include <libsbx/physics/nav/bake_arena.hpp>
#include <libsbx/physics/nav/nav_area.hpp>
#include <libsbx/physics/nav/nav_area_volume.hpp>
#include <libsbx/physics/nav/nav_tile_bake.hpp>
#include <libsbx/physics/nav/compact_heightfield.hpp>
#include <libsbx/physics/nav/contour.hpp>
#include <libsbx/physics/nav/poly_mesh.hpp>
#include <libsbx/physics/nav/poly_mesh_detail.hpp>

namespace sbx::physics {

[[nodiscard]] auto transform_point(const transform& pose, const math::vector3& local) -> math::vector3 {
  const auto scaled = math::vector3{local.x() * pose.scale.x(), local.y() * pose.scale.y(), local.z() * pose.scale.z()};
  return pose.position + (pose.rotation * scaled);
}

auto append_triangle_mesh(const std::vector<math::vector3>& local_vertices, const std::vector<std::uint32_t>& local_indices, const transform& pose, std::pmr::vector<math::vector3>& vertices, std::pmr::vector<std::uint32_t>& indices) -> void {
  const auto base = static_cast<std::uint32_t>(vertices.size());

  for (const auto& local_vertex : local_vertices) {
    vertices.push_back(transform_point(pose, local_vertex));
  }

  for (const auto index : local_indices) {
    indices.push_back(base + index);
  }
}

auto triangulate_box(const box& shape, const transform& pose, std::pmr::vector<math::vector3>& vertices, std::pmr::vector<std::uint32_t>& indices) -> void {
  const auto& e = shape.half_extents;

  const auto corners = std::array<math::vector3, 8>{
    math::vector3{-e.x(), -e.y(), -e.z()}, math::vector3{e.x(), -e.y(), -e.z()},
    math::vector3{e.x(), -e.y(), e.z()}, math::vector3{-e.x(), -e.y(), e.z()},
    math::vector3{-e.x(), e.y(), -e.z()}, math::vector3{e.x(), e.y(), -e.z()},
    math::vector3{e.x(), e.y(), e.z()}, math::vector3{-e.x(), e.y(), e.z()}
  };

  constexpr auto faces = std::array<std::array<std::uint32_t, 4>, 6>{{
    {0u, 1u, 2u, 3u},
    {4u, 7u, 6u, 5u},
    {0u, 4u, 5u, 1u},
    {3u, 2u, 6u, 7u},
    {0u, 3u, 7u, 4u},
    {1u, 5u, 6u, 2u}
  }};

  const auto base = static_cast<std::uint32_t>(vertices.size());

  for (const auto& corner : corners) {
    vertices.push_back(transform_point(pose, corner));
  }

  for (const auto& face : faces) {
    indices.push_back(base + face[0]);
    indices.push_back(base + face[1]);
    indices.push_back(base + face[2]);

    indices.push_back(base + face[0]);
    indices.push_back(base + face[2]);
    indices.push_back(base + face[3]);
  }
}

auto triangulate_convex_hull(const convex_hull& shape, const transform& pose, std::pmr::vector<math::vector3>& vertices, std::pmr::vector<std::uint32_t>& indices) -> void {
  const auto base = static_cast<std::uint32_t>(vertices.size());

  for (const auto& point : shape.points) {
    vertices.push_back(transform_point(pose, point));
  }

  for (const auto& face : shape.faces) {
    indices.push_back(base + face.indices[0]);
    indices.push_back(base + face.indices[1]);
    indices.push_back(base + face.indices[2]);
  }
}

auto triangulate_cylinder_band(std::float_t radius, std::float_t bottom_y, std::float_t top_y, std::int32_t segments, const transform& pose, std::pmr::vector<math::vector3>& vertices, std::pmr::vector<std::uint32_t>& indices) -> void {
  const auto base = static_cast<std::uint32_t>(vertices.size());

  for (auto row = 0; row < 2; ++row) {
    const auto y = (row == 0) ? bottom_y : top_y;

    for (auto seg = 0; seg < segments; ++seg) {
      const auto theta = 2.0f * std::numbers::pi_v<std::float_t> * static_cast<std::float_t>(seg) / static_cast<std::float_t>(segments);

      vertices.push_back(transform_point(pose, math::vector3{radius * std::cos(theta), y, radius * std::sin(theta)}));
    }
  }

  const auto bottom_base = base;
  const auto top_base = base + static_cast<std::uint32_t>(segments);

  for (auto seg = std::int32_t{0}; seg < segments; ++seg) {
    const auto next = (seg + 1) % segments;

    const auto i0 = bottom_base + static_cast<std::uint32_t>(seg);
    const auto i1 = bottom_base + static_cast<std::uint32_t>(next);
    const auto i2 = top_base + static_cast<std::uint32_t>(next);
    const auto i3 = top_base + static_cast<std::uint32_t>(seg);

    indices.push_back(i0);
    indices.push_back(i2);
    indices.push_back(i1);
    indices.push_back(i0);
    indices.push_back(i3);
    indices.push_back(i2);
  }
}

auto triangulate_disc_cap(std::float_t radius, std::float_t y, bool facing_up, std::int32_t segments, const transform& pose, std::pmr::vector<math::vector3>& vertices, std::pmr::vector<std::uint32_t>& indices) -> void {
  const auto center_index = static_cast<std::uint32_t>(vertices.size());

  vertices.push_back(transform_point(pose, math::vector3{0.0f, y, 0.0f}));

  const auto rim_base = static_cast<std::uint32_t>(vertices.size());

  for (auto seg = std::int32_t{0}; seg < segments; ++seg) {
    const auto theta = 2.0f * std::numbers::pi_v<std::float_t> * static_cast<std::float_t>(seg) / static_cast<std::float_t>(segments);

    vertices.push_back(transform_point(pose, math::vector3{radius * std::cos(theta), y, radius * std::sin(theta)}));
  }

  for (auto seg = std::int32_t{0}; seg < segments; ++seg) {
    const auto a = rim_base + static_cast<std::uint32_t>(seg);
    const auto b = rim_base + static_cast<std::uint32_t>((seg + 1) % segments);

    if (facing_up) {
      indices.push_back(center_index);
      indices.push_back(b);
      indices.push_back(a);
    } else {
      indices.push_back(center_index);
      indices.push_back(a);
      indices.push_back(b);
    }
  }
}

auto triangulate_hemisphere_rings(std::float_t radius, std::float_t y_offset, bool top, std::int32_t segments, std::int32_t rings, const transform& pose, std::pmr::vector<math::vector3>& vertices, std::pmr::vector<std::uint32_t>& indices) -> void {
  const auto base = static_cast<std::uint32_t>(vertices.size());

  for (auto ring = std::int32_t{0}; ring <= rings; ++ring) {
    const auto phi = (std::numbers::pi_v<std::float_t> * 0.5f) * static_cast<std::float_t>(ring) / static_cast<std::float_t>(rings);
    const auto y = top ? radius * std::cos(phi) : -radius * std::sin(phi);
    const auto ring_radius = top ? radius * std::sin(phi) : radius * std::cos(phi);

    for (auto seg = std::int32_t{0}; seg < segments; ++seg) {
      const auto theta = 2.0f * std::numbers::pi_v<std::float_t> * static_cast<std::float_t>(seg) / static_cast<std::float_t>(segments);

      vertices.push_back(transform_point(pose, math::vector3{ring_radius * std::cos(theta), y + y_offset, ring_radius * std::sin(theta)}));
    }
  }

  for (auto ring = std::int32_t{0}; ring < rings; ++ring) {
    for (auto seg = std::int32_t{0}; seg < segments; ++seg) {
      const auto next = (seg + 1) % segments;

      const auto i0 = base + static_cast<std::uint32_t>(ring * segments + seg);
      const auto i1 = base + static_cast<std::uint32_t>(ring * segments + next);
      const auto i2 = base + static_cast<std::uint32_t>((ring + 1) * segments + next);
      const auto i3 = base + static_cast<std::uint32_t>((ring + 1) * segments + seg);

      indices.push_back(i0);
      indices.push_back(i1);
      indices.push_back(i2);
      indices.push_back(i0);
      indices.push_back(i2);
      indices.push_back(i3);
    }
  }
}

auto triangulate_cylinder(const cylinder& shape, const transform& pose, std::pmr::vector<math::vector3>& vertices, std::pmr::vector<std::uint32_t>& indices) -> void {
  constexpr auto segments = std::int32_t{16};

  triangulate_cylinder_band(shape.radius, -shape.half_height, shape.half_height, segments, pose, vertices, indices);
  triangulate_disc_cap(shape.radius, shape.half_height, true, segments, pose, vertices, indices);
  triangulate_disc_cap(shape.radius, -shape.half_height, false, segments, pose, vertices, indices);
}

auto triangulate_capsule(const capsule& shape, const transform& pose, std::pmr::vector<math::vector3>& vertices, std::pmr::vector<std::uint32_t>& indices) -> void {
  constexpr auto segments = std::int32_t{16};
  constexpr auto rings = std::int32_t{6};

  triangulate_hemisphere_rings(shape.radius, shape.half_height, true, segments, rings, pose, vertices, indices);
  triangulate_cylinder_band(shape.radius, -shape.half_height, shape.half_height, segments, pose, vertices, indices);
  triangulate_hemisphere_rings(shape.radius, -shape.half_height, false, segments, rings, pose, vertices, indices);
}

auto triangulate_sphere(const sphere& shape, const transform& pose, std::pmr::vector<math::vector3>& vertices, std::pmr::vector<std::uint32_t>& indices) -> void {
  constexpr auto segments = std::int32_t{16};
  constexpr auto rings = std::int32_t{6};

  triangulate_hemisphere_rings(shape.radius, 0.0f, true, segments, rings, pose, vertices, indices);
  triangulate_hemisphere_rings(shape.radius, 0.0f, false, segments, rings, pose, vertices, indices);
}

auto gather_convex_shape(const convex_shape& shape, const transform& pose, std::pmr::vector<math::vector3>& vertices, std::pmr::vector<std::uint32_t>& indices) -> void {
  std::visit(utility::overload(
    [&](const box& value) { triangulate_box(value, pose, vertices, indices); },
    [&](const convex_hull& value) { triangulate_convex_hull(value, pose, vertices, indices); },
    [&](const cylinder& value) { triangulate_cylinder(value, pose, vertices, indices); },
    [&](const capsule& value) { triangulate_capsule(value, pose, vertices, indices); },
    [&](const sphere& value) { triangulate_sphere(value, pose, vertices, indices); },
    [&](const auto&) { }
  ), shape);
}

auto triangulate_heightfield(const physics::heightmap& map, std::pmr::vector<math::vector3>& vertices, std::pmr::vector<std::uint32_t>& indices) -> void {
  const auto width = map.width();
  const auto depth = map.depth();

  if (width < 2u || depth < 2u) {
    return;
  }

  const auto extent = map.half_extent();
  const auto cell_size = map.cell_size();
  const auto base = static_cast<std::uint32_t>(vertices.size());

  for (auto z = std::uint32_t{0u}; z < depth; ++z) {
    for (auto x = std::uint32_t{0u}; x < width; ++x) {
      vertices.push_back(math::vector3{static_cast<std::float_t>(x) * cell_size - extent.x(), map.height_at(x, z), static_cast<std::float_t>(z) * cell_size - extent.y()});
    }
  }

  for (auto z = std::uint32_t{0u}; z < depth - 1u; ++z) {
    for (auto x = std::uint32_t{0u}; x < width - 1u; ++x) {
      const auto i00 = base + z * width + x;
      const auto i10 = i00 + 1u;
      const auto i01 = i00 + width;
      const auto i11 = i01 + 1u;

      indices.insert(indices.end(), {i00, i01, i10, i10, i01, i11});
    }
  }
}

// The area of the nearest nav_area on a node or its ancestors, or no_area_override if there is none.
[[nodiscard]] auto nav_area_of(scenes::scene& scene, const scenes::node& node) -> std::uint8_t {
  auto current = node;
  const auto root = scene.root();

  while (!(current == root)) {
    if (const auto area = current.try_get_component<nav_area>()) {
      return static_cast<std::uint8_t>(std::clamp(area->area, std::int32_t{0}, std::int32_t{nav_areas::walkable}));
    }

    const auto& relationship = current.get_component<scenes::relationship>();
    current = scene.node_of(relationship.parent);
  }

  return no_area_override;
}

auto gather_area_regions(scenes::scene& scene, pose_cache& cache, std::pmr::vector<nav_area_region>& regions) -> void {
  for (auto&& [entity, volume] : scene.query<nav_area_volume>(ecs::exclude<scenes::inactive>).each()) {
    const auto pose = compose_world_pose(scene, scene.node_of(entity), cache);
    const auto axis = pose.rotation * math::vector3{1.0f, 0.0f, 0.0f};

    auto region = nav_area_region{};
    region.center_x = pose.position.x();
    region.center_y = pose.position.y();
    region.center_z = pose.position.z();

    if (volume.shape == nav_volume_shape::cylinder) {
      region.shape = 1u;
      region.half_x = std::abs(volume.size.x() * pose.scale.x()) * 0.5f;
      region.half_y = std::abs(volume.size.y() * pose.scale.y()) * 0.5f;
      region.half_z = region.half_x;
    } else {
      region.half_x = std::abs(volume.size.x() * pose.scale.x()) * 0.5f;
      region.half_y = std::abs(volume.size.y() * pose.scale.y()) * 0.5f;
      region.half_z = std::abs(volume.size.z() * pose.scale.z()) * 0.5f;
    }

    region.yaw = std::atan2(-axis.z(), axis.x());
    region.area = static_cast<std::uint32_t>(std::clamp(volume.area, std::int32_t{0}, std::int32_t{nav_areas::walkable}));
    region.priority = volume.priority;

    regions.push_back(region);
  }

  std::stable_sort(regions.begin(), regions.end(), [](const nav_area_region& lhs, const nav_area_region& rhs) {
    return lhs.priority < rhs.priority;
  });
}

auto gather_walkable_triangles(scenes::scene& scene, mesh_collision_cache& mesh_cache, convex_hull_cache& hull_cache, pose_cache& cache, std::pmr::vector<math::vector3>& vertices, std::pmr::vector<std::uint32_t>& indices, std::pmr::vector<std::uint8_t>& areas) -> void {
  for (auto&& [entity, collider] : scene.query<heightfield_collider>(ecs::exclude<scenes::inactive>).each()) {
    if (collider.data) {
      triangulate_heightfield(*collider.data, vertices, indices);
      areas.resize(indices.size() / 3u, nav_area_of(scene, scene.node_of(entity)));
    }
  }

  for (auto&& [entity, collider] : scene.query<mesh_collider>(ecs::exclude<rigidbody, scenes::inactive>).each()) {
    auto node = scene.node_of(entity);

    if (find_owning_rigidbody(scene, node) || !collider.mesh.is_valid()) {
      continue;
    }

    const auto pose = compose_pose(compose_world_pose(scene, node, cache), collider.offset, collider.rotation);
    const auto& data = mesh_cache.get_or_build(collider.mesh->id());

    append_triangle_mesh(data.vertices, data.indices, pose, vertices, indices);
    areas.resize(indices.size() / 3u, nav_area_of(scene, node));
  }

  for (auto&& [entity, body, collider] : scene.query<rigidbody, mesh_collider>(ecs::exclude<scenes::inactive>).each()) {
    if (body.type != body_type::static_body || !collider.mesh.is_valid()) {
      continue;
    }

    auto node = scene.node_of(entity);

    const auto pose = compose_pose(compose_world_pose(scene, node, cache), collider.offset, collider.rotation);
    const auto& data = mesh_cache.get_or_build(collider.mesh->id());

    append_triangle_mesh(data.vertices, data.indices, pose, vertices, indices);
    areas.resize(indices.size() / 3u, nav_area_of(scene, node));
  }

  for (auto&& [entity, collider] : scene.query<shape_collider>(ecs::exclude<rigidbody, scenes::inactive>).each()) {
    static_cast<void>(collider);

    auto node = scene.node_of(entity);

    if (find_owning_rigidbody(scene, node)) {
      continue;
    }

    if (auto resolved = resolve_convex(scene, node, hull_cache, cache)) {
      gather_convex_shape(resolved->shape, resolved->pose, vertices, indices);
      areas.resize(indices.size() / 3u, nav_area_of(scene, node));
    }
  }

  for (auto&& [entity, body] : scene.query<rigidbody>(ecs::exclude<mesh_collider, scenes::inactive>).each()) {
    if (body.type != body_type::static_body) {
      continue;
    }

    auto node = scene.node_of(entity);

    for (const auto& shape : resolve_body_shapes(scene, node, hull_cache, cache)) {
      gather_convex_shape(shape.shape, shape.pose, vertices, indices);
      areas.resize(indices.size() / 3u, nav_area_of(scene, node));
    }
  }
}

[[nodiscard]] auto run_tile_pipeline(const config& cfg, const tile_layout& layout, std::span<const math::vector3> vertices, std::span<const std::uint32_t> triangle_indices, std::span<const std::uint8_t> triangle_areas, std::span<const std::uint32_t> triangles, std::span<const nav_obstacle> obstacles, std::span<const nav_area_region> regions, std::int32_t tile_x, std::int32_t tile_z, tile_scratch& scratch) -> tile_bake_result {
  auto result = tile_bake_result{};
  auto& arena = scratch.arena;

  scratch.indices.clear();
  scratch.areas.clear();

  for (const auto triangle : triangles) {
    scratch.areas.push_back(static_cast<std::size_t>(triangle) < triangle_areas.size() ? triangle_areas[triangle] : no_area_override);
    scratch.indices.push_back(triangle_indices[static_cast<std::size_t>(triangle) * 3u + 0u]);
    scratch.indices.push_back(triangle_indices[static_cast<std::size_t>(triangle) * 3u + 1u]);
    scratch.indices.push_back(triangle_indices[static_cast<std::size_t>(triangle) * 3u + 2u]);
  }

  const auto first_x = tile_x * layout.tile_cells;
  const auto first_z = tile_z * layout.tile_cells;
  const auto cells_x = std::min(layout.tile_cells, layout.width - first_x) + layout.border * 2;
  const auto cells_z = std::min(layout.tile_cells, layout.depth - first_z) + layout.border * 2;

  const auto min_corner = math::vector3{layout.origin.x() + static_cast<std::float_t>(first_x - layout.border) * cfg.cell_size, layout.height_min, layout.origin.z() + static_cast<std::float_t>(first_z - layout.border) * cfg.cell_size};
  const auto max_corner = math::vector3{min_corner.x() + static_cast<std::float_t>(cells_x) * cfg.cell_size, layout.height_max, min_corner.z() + static_cast<std::float_t>(cells_z) * cfg.cell_size};

  auto hf = create_heightfield(cells_x, cells_z, math::volume{min_corner, max_corner}, cfg.cell_size, cfg.cell_height, arena.permanent());

  rasterize_triangles(hf, vertices, scratch.indices, scratch.areas, cfg.walkable_slope_angle);
  filter_low_hanging_walkable_obstacles(hf, cfg.walkable_climb);
  filter_ledge_spans(hf, cfg.walkable_height, cfg.walkable_climb);
  filter_walkable_low_height_spans(hf, cfg.walkable_height);

  arena.reset_temp();

  auto chf = build_compact_heightfield(cfg.walkable_height, cfg.walkable_climb, hf, arena);

  for (const auto& region : regions) {
    auto shape = nav_obstacle{};
    shape.shape = region.shape == 1u ? nav_obstacle_shape::cylinder : nav_obstacle_shape::box;
    shape.center = math::vector3{region.center_x, region.center_y, region.center_z};
    shape.half_extents = math::vector3{region.half_x, region.half_y, region.half_z};
    shape.yaw = region.yaw;

    mark_obstacle_area(chf, shape, static_cast<std::uint8_t>(region.area));
  }

  for (const auto& obstacle : obstacles) {
    mark_obstacle_area(chf, obstacle, null_area);
  }

  erode_walkable_area(cfg.walkable_radius, chf, arena);

  arena.reset_temp();

  if (!build_regions_watershed(chf, layout.border, cfg.min_region_area, cfg.merge_region_area, arena)) {
    result.failed = true;

    return result;
  }

  arena.reset_temp();

  const auto contours = build_contours(chf, cfg.max_simplification_error, cfg.max_edge_length, arena);

  if (contours.contours.empty()) {
    return result;
  }

  arena.reset_temp();

  const auto pmesh = build_poly_mesh(contours, cfg.max_verts_per_poly, arena);

  if (pmesh.num_polys == 0) {
    return result;
  }

  arena.reset_temp();

  const auto dmesh = build_poly_mesh_detail(pmesh, chf, cfg.detail_sample_distance, cfg.detail_sample_max_error, arena);

  result.tile = build_nav_tile(pmesh, dmesh, tile_x, tile_z);
  result.failed = result.tile.poly_count() == 0u;

  return result;
}

// The pipeline's heightfields and meshes live in the arena, so they must be gone before the arena is reset.
[[nodiscard]] auto bake_tile(const config& cfg, const tile_layout& layout, std::span<const math::vector3> vertices, std::span<const std::uint32_t> triangle_indices, std::span<const std::uint8_t> triangle_areas, std::span<const std::uint32_t> triangles, std::span<const nav_obstacle> obstacles, std::span<const nav_area_region> regions, std::int32_t tile_x, std::int32_t tile_z, tile_scratch& scratch) -> tile_bake_result {
  auto result = run_tile_pipeline(cfg, layout, vertices, triangle_indices, triangle_areas, triangles, obstacles, regions, tile_x, tile_z, scratch);

  scratch.arena.reset_all();

  return result;
}

[[nodiscard]] auto make_tile_layout(const config& cfg, std::span<const math::vector3> vertices, math::volume& bounds, tile_layout& layout) -> bool {
  if (vertices.empty()) {
    return false;
  }

  bounds = math::volume::construct(vertices);

  const auto padding = math::vector3{cfg.walkable_radius * cfg.cell_size, cfg.cell_height, cfg.walkable_radius * cfg.cell_size};
  bounds = math::volume{bounds.min() - padding, bounds.max() + padding};

  layout = tile_layout{};
  layout.origin = bounds.min();
  layout.height_min = bounds.min().y();
  layout.height_max = bounds.max().y();

  const auto [width, depth] = calc_grid_size(bounds, cfg.cell_size);

  layout.width = width;
  layout.depth = depth;
  layout.tile_cells = cfg.tile_size > 0 ? cfg.tile_size : std::max({width, depth, 1});
  layout.tiles_x = (width + layout.tile_cells - 1) / layout.tile_cells;
  layout.tiles_z = (depth + layout.tile_cells - 1) / layout.tile_cells;
  layout.border = layout.tiles_x * layout.tiles_z > 1 ? cfg.border_size : 0;

  const auto tile_count = static_cast<std::size_t>(layout.tiles_x) * static_cast<std::size_t>(layout.tiles_z);

  if (width <= 0 || depth <= 0 || tile_count >= (std::size_t{1u} << poly_reference_layout::tile_bits)) {
    utility::logger<"physics">::error("Navmesh bake needs {} by {} cells in tiles of {}, which is not a valid layout", width, depth, layout.tile_cells);

    return false;
  }

  return true;
}

auto box_tile_range(const tile_layout& layout, std::float_t cell_size, const math::vector3& min, const math::vector3& max, std::int32_t& x0, std::int32_t& x1, std::int32_t& z0, std::int32_t& z1) -> void {
  const auto tile_width = static_cast<std::float_t>(layout.tile_cells) * cell_size;
  const auto border_width = static_cast<std::float_t>(layout.border) * cell_size;

  const auto low_x = min.x() - layout.origin.x() - border_width;
  const auto high_x = max.x() - layout.origin.x() + border_width;
  const auto low_z = min.z() - layout.origin.z() - border_width;
  const auto high_z = max.z() - layout.origin.z() + border_width;

  x0 = std::clamp(static_cast<std::int32_t>(std::floor(low_x / tile_width)), 0, layout.tiles_x - 1);
  x1 = std::clamp(static_cast<std::int32_t>(std::floor(high_x / tile_width)), 0, layout.tiles_x - 1);
  z0 = std::clamp(static_cast<std::int32_t>(std::floor(low_z / tile_width)), 0, layout.tiles_z - 1);
  z1 = std::clamp(static_cast<std::int32_t>(std::floor(high_z / tile_width)), 0, layout.tiles_z - 1);
}

auto triangle_tile_range(const tile_layout& layout, std::float_t cell_size, std::span<const math::vector3> vertices, std::span<const std::uint32_t> indices, std::size_t triangle, std::int32_t& x0, std::int32_t& x1, std::int32_t& z0, std::int32_t& z1) -> void {
  const auto& a = vertices[indices[triangle * 3u + 0u]];
  const auto& b = vertices[indices[triangle * 3u + 1u]];
  const auto& c = vertices[indices[triangle * 3u + 2u]];

  const auto min = math::vector3{std::min({a.x(), b.x(), c.x()}), 0.0f, std::min({a.z(), b.z(), c.z()})};
  const auto max = math::vector3{std::max({a.x(), b.x(), c.x()}), 0.0f, std::max({a.z(), b.z(), c.z()})};

  box_tile_range(layout, cell_size, min, max, x0, x1, z0, z1);
}

auto collect_tile_triangles(const tile_layout& layout, std::float_t cell_size, std::span<const math::vector3> vertices, std::span<const std::uint32_t> indices, std::int32_t tile_x, std::int32_t tile_z, std::vector<std::uint32_t>& triangles) -> void {
  triangles.clear();

  const auto triangle_count = indices.size() / 3u;

  for (auto triangle = std::size_t{0}; triangle < triangle_count; ++triangle) {
    auto x0 = std::int32_t{0};
    auto x1 = std::int32_t{0};
    auto z0 = std::int32_t{0};
    auto z1 = std::int32_t{0};

    triangle_tile_range(layout, cell_size, vertices, indices, triangle, x0, x1, z0, z1);

    if (tile_x >= x0 && tile_x <= x1 && tile_z >= z0 && tile_z <= z1) {
      triangles.push_back(static_cast<std::uint32_t>(triangle));
    }
  }
}

[[nodiscard]] auto build_navmesh_from_triangles(const config& cfg, std::span<const math::vector3> vertices, std::span<const std::uint32_t> indices, std::span<const std::uint8_t> areas, std::span<const nav_area_region> regions, memory::observer_ptr<async::worker_pool> pool) -> navmesh_build_result {
  if (vertices.empty() || indices.size() < 3u) {
    return navmesh_build_result{};
  }

  auto bounds = math::volume{};
  auto layout = tile_layout{};

  if (!make_tile_layout(cfg, vertices, bounds, layout)) {
    return navmesh_build_result{};
  }

  const auto tile_count = static_cast<std::size_t>(layout.tiles_x) * static_cast<std::size_t>(layout.tiles_z);
  const auto triangle_count = indices.size() / 3u;

  const auto tile_range = [&](std::size_t triangle, std::int32_t& x0, std::int32_t& x1, std::int32_t& z0, std::int32_t& z1) {
    triangle_tile_range(layout, cfg.cell_size, vertices, indices, triangle, x0, x1, z0, z1);
  };

  auto tile_starts = std::vector<std::uint32_t>(tile_count + 1u, 0u);

  for (auto triangle = std::size_t{0}; triangle < triangle_count; ++triangle) {
    auto x0 = std::int32_t{0};
    auto x1 = std::int32_t{0};
    auto z0 = std::int32_t{0};
    auto z1 = std::int32_t{0};

    tile_range(triangle, x0, x1, z0, z1);

    for (auto z = z0; z <= z1; ++z) {
      for (auto x = x0; x <= x1; ++x) {
        ++tile_starts[static_cast<std::size_t>(z) * static_cast<std::size_t>(layout.tiles_x) + static_cast<std::size_t>(x) + 1u];
      }
    }
  }

  for (auto i = std::size_t{0}; i < tile_count; ++i) {
    tile_starts[i + 1u] += tile_starts[i];
  }

  auto tile_triangles = std::vector<std::uint32_t>(tile_starts.back());

  {
    auto fill = std::vector<std::uint32_t>(tile_starts.begin(), tile_starts.end() - 1);

    for (auto triangle = std::size_t{0}; triangle < triangle_count; ++triangle) {
      auto x0 = std::int32_t{0};
      auto x1 = std::int32_t{0};
      auto z0 = std::int32_t{0};
      auto z1 = std::int32_t{0};

      tile_range(triangle, x0, x1, z0, z1);

      for (auto z = z0; z <= z1; ++z) {
        for (auto x = x0; x <= x1; ++x) {
          tile_triangles[fill[static_cast<std::size_t>(z) * static_cast<std::size_t>(layout.tiles_x) + static_cast<std::size_t>(x)]++] = static_cast<std::uint32_t>(triangle);
        }
      }
    }
  }

  auto slots = std::vector<tile_bake_result>(tile_count);

  const auto bake_range = [&](std::size_t begin, std::size_t end) {
    auto scratch = tile_scratch{};

    for (auto i = begin; i < end; ++i) {
      const auto triangles = std::span<const std::uint32_t>{tile_triangles.data() + tile_starts[i], tile_starts[i + 1u] - tile_starts[i]};

      if (triangles.empty()) {
        continue;
      }

      const auto tile_x = static_cast<std::int32_t>(i % static_cast<std::size_t>(layout.tiles_x));
      const auto tile_z = static_cast<std::int32_t>(i / static_cast<std::size_t>(layout.tiles_x));

      slots[i] = bake_tile(cfg, layout, vertices, indices, areas, triangles, {}, regions, tile_x, tile_z, scratch);
    }
  };

  const auto workers = pool ? static_cast<std::size_t>(pool->worker_count()) + 1u : std::size_t{1u};

  if (pool) {
    pool->parallel_for_chunks(0u, tile_count, std::max((tile_count + workers - 1u) / workers, std::size_t{1u}), bake_range);
  } else {
    bake_range(0u, tile_count);
  }

  auto mesh = navmesh{};
  mesh.bounds = bounds;
  mesh.walkable_climb = static_cast<std::float_t>(cfg.walkable_climb) * cfg.cell_height;

  auto failed = std::size_t{0};

  for (auto& slot : slots) {
    failed += slot.failed ? 1u : 0u;

    if (slot.tile.poly_count() > 0u) {
      mesh.tiles.push_back(std::move(slot.tile));
    }
  }

  if (failed > 0u) {
    utility::logger<"physics">::warn("Navmesh bake skipped {} of {} tiles that were too complex or had no walkable surface", failed, tile_count);
  }

  if (mesh.tiles.empty()) {
    return navmesh_build_result{};
  }

  build_tile_grid(mesh);

  auto links = std::vector<std::pair<std::vector<nav_link>, std::vector<std::uint32_t>>>(mesh.tiles.size());

  const auto link_range = [&](std::size_t begin, std::size_t end) {
    for (auto i = begin; i < end; ++i) {
      links[i] = compute_tile_links(mesh, static_cast<std::uint32_t>(i));
    }
  };

  if (pool) {
    pool->parallel_for_chunks(0u, mesh.tiles.size(), std::max((mesh.tiles.size() + workers - 1u) / workers, std::size_t{1u}), link_range);
  } else {
    link_range(0u, mesh.tiles.size());
  }

  for (auto i = std::size_t{0}; i < mesh.tiles.size(); ++i) {
    mesh.tiles[i].links = std::move(links[i].first);
    mesh.tiles[i].poly_link_starts = std::move(links[i].second);
  }

  return navmesh_build_result{std::move(mesh), true};
}

[[nodiscard]] auto build_navmesh(const config& cfg, scenes::scene& scene) -> navmesh_build_result {
  auto& physics = core::engine::get_module<physics_module>();
  auto& pool = core::engine::get_module<async::async_module>().pool();

  auto cache = pose_cache{};

  auto vertices = std::pmr::vector<math::vector3>{};
  auto indices = std::pmr::vector<std::uint32_t>{};
  auto areas = std::pmr::vector<std::uint8_t>{};

  auto regions = std::pmr::vector<nav_area_region>{};

  gather_walkable_triangles(scene, physics.mesh_cache(), physics.hull_cache(), cache, vertices, indices, areas);
  gather_area_regions(scene, cache, regions);

  return build_navmesh_from_triangles(cfg, vertices, indices, areas, regions, memory::make_observer(pool));
}

[[nodiscard]] auto build_navmesh(const nav_settings& settings, scenes::scene& scene) -> navmesh_build_result {
  return build_navmesh(to_config(settings), scene);
}

[[nodiscard]] auto build_navmeshes(std::span<const nav_settings> profiles, scenes::scene& scene) -> navmesh_build_set {
  auto& physics = core::engine::get_module<physics_module>();
  auto& pool = core::engine::get_module<async::async_module>().pool();

  auto cache = pose_cache{};

  auto vertices = std::pmr::vector<math::vector3>{};
  auto indices = std::pmr::vector<std::uint32_t>{};
  auto areas = std::pmr::vector<std::uint8_t>{};

  auto regions = std::pmr::vector<nav_area_region>{};

  gather_walkable_triangles(scene, physics.mesh_cache(), physics.hull_cache(), cache, vertices, indices, areas);
  gather_area_regions(scene, cache, regions);

  auto set = navmesh_build_set{};
  set.results.reserve(profiles.size());

  auto keep = false;

  for (const auto& settings : profiles) {
    set.results.push_back(build_navmesh_from_triangles(to_config(settings), vertices, indices, areas, regions, memory::make_observer(pool)));
    keep = keep || settings.runtime_obstacles != 0;
  }

  if (keep) {
    set.geometry.vertices = std::move(vertices);
    set.geometry.indices = std::move(indices);
    set.geometry.areas = std::move(areas);
    set.geometry.regions = std::move(regions);
  }

  return set;
}

} // namespace sbx::physics
