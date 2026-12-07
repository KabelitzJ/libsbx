// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/physics/mesh_collision_cache.hpp>

#include <cstring>
#include <string_view>
#include <tuple>
#include <vector>

#include <libsbx/core/engine.hpp>

#include <libsbx/assets/assets_module.hpp>

#include <libsbx/utility/fourcc.hpp>
#include <libsbx/utility/hash.hpp>

#include <libsbx/physics/collision_cache_io.hpp>

namespace sbx::physics {

using tree_type = containers::dynamic_tree<std::uint32_t>;

constexpr auto cache_magic = utility::fourcc_v<"SBCM">;
constexpr auto cache_format_version = std::uint32_t{1};
constexpr auto cache_extension = std::string_view{".sbxcol"};

// The BVH depends on positions and connectivity (LOD0 indices of all submeshes).
[[nodiscard]] auto compute_source_hash(const std::vector<math::vector3>& vertices, const std::vector<std::uint32_t>& indices) -> std::uint64_t {
  auto bytes = std::vector<std::uint8_t>{};
  bytes.resize(vertices.size() * sizeof(math::vector3) + indices.size() * sizeof(std::uint32_t));

  std::memcpy(bytes.data(), vertices.data(), vertices.size() * sizeof(math::vector3));
  std::memcpy(bytes.data() + vertices.size() * sizeof(math::vector3), indices.data(), indices.size() * sizeof(std::uint32_t));

  return utility::djb2_hash<std::uint64_t>{}(bytes);
}

// Only the BVH is persisted; the vertices and indices come cheaply from the cooked mesh every time.
[[nodiscard]] auto try_read_disk_cache(const math::uuid& mesh_id, std::uint64_t source_hash, mesh_collision_data& data) -> bool {
  auto stream = open_collision_cache_for_read(collision_cache_path(cache_extension, mesh_id), cache_magic, cache_format_version, source_hash);

  if (!stream) {
    return false;
  }

  auto bounds_min = math::vector3{};
  auto bounds_max = math::vector3{};
  stream->read(reinterpret_cast<char*>(&bounds_min), sizeof(bounds_min));
  stream->read(reinterpret_cast<char*>(&bounds_max), sizeof(bounds_max));

  auto node_count = std::uint32_t{0};
  stream->read(reinterpret_cast<char*>(&node_count), sizeof(node_count));

  auto nodes = std::vector<tree_type::node>{};
  nodes.reserve(node_count);

  for (auto index = std::uint32_t{0}; index < node_count; ++index) {
    auto node = tree_type::node{};
    stream->read(reinterpret_cast<char*>(&node), sizeof(node));
    nodes.push_back(node);
  }

  auto root = tree_type::id{0};
  stream->read(reinterpret_cast<char*>(&root), sizeof(root));

  if (!*stream) {
    return false;
  }

  data.local_bounds = math::volume{bounds_min, bounds_max};
  data.triangle_bvh.rebuild(std::move(nodes), root);

  return true;
}

auto write_disk_cache(const math::uuid& mesh_id, const mesh_collision_data& data, std::uint64_t source_hash) -> void {
  auto stream = open_collision_cache_for_write(collision_cache_path(cache_extension, mesh_id), cache_magic, cache_format_version, source_hash);

  if (!stream) {
    return;
  }

  const auto bounds_min = data.local_bounds.min();
  const auto bounds_max = data.local_bounds.max();
  stream->write(reinterpret_cast<const char*>(&bounds_min), sizeof(bounds_min));
  stream->write(reinterpret_cast<const char*>(&bounds_max), sizeof(bounds_max));

  const auto node_count = static_cast<std::uint32_t>(data.triangle_bvh.node_count());
  stream->write(reinterpret_cast<const char*>(&node_count), sizeof(node_count));

  for (auto index = tree_type::id{0}; index < node_count; ++index) {
    const auto& node = data.triangle_bvh.node_at(index);
    stream->write(reinterpret_cast<const char*>(&node), sizeof(node));
  }

  const auto root = data.triangle_bvh.root_id();
  stream->write(reinterpret_cast<const char*>(&root), sizeof(root));
}

auto mesh_collision_cache::get_or_build(const math::uuid& mesh_id) -> const mesh_collision_data& {
  {
    auto lock = std::shared_lock{_mutex};

    if (const auto entry = _cache.find(mesh_id); entry != _cache.end()) {
      return *entry->second;
    }
  }

  auto lock = std::unique_lock{_mutex};

  // Another thread may have built it between the two locks.
  if (const auto entry = _cache.find(mesh_id); entry != _cache.end()) {
    return *entry->second;
  }

  return *_cache.emplace(mesh_id, std::make_unique<const mesh_collision_data>(_build(mesh_id))).first->second;
}

auto mesh_collision_cache::clear() -> void {
  auto lock = std::unique_lock{_mutex};
  _cache.clear();
}

auto mesh_collision_cache::_build(const math::uuid& mesh_id) -> mesh_collision_data {
  auto& assets_module = core::engine::get_module<assets::assets_module>();

  auto data = mesh_collision_data{};

  const auto cooked = assets_module.resolve_mesh_collision_data(mesh_id);

  if (!cooked) {
    return data;
  }

  data.vertices.reserve(cooked->vertices.size());

  for (const auto& vertex : cooked->vertices) {
    data.vertices.push_back(vertex.position);
  }

  // LOD0 of every submesh; LODs are render-only.
  for (const auto& submesh : cooked->submeshes) {
    const auto begin = submesh.index_offset;
    const auto end = submesh.index_offset + submesh.index_count;

    for (auto index = begin; index < end; ++index) {
      data.indices.push_back(cooked->indices[index]);
    }
  }

  const auto source_hash = compute_source_hash(data.vertices, data.indices);

  if (try_read_disk_cache(mesh_id, source_hash, data)) {
    return data;
  }

  const auto triangle_count = static_cast<std::uint32_t>(data.indices.size() / 3u);

  for (auto triangle_index = std::uint32_t{0}; triangle_index < triangle_count; ++triangle_index) {
    const auto i0 = data.indices[triangle_index * 3u + 0u];
    const auto i1 = data.indices[triangle_index * 3u + 1u];
    const auto i2 = data.indices[triangle_index * 3u + 2u];

    auto bounds = math::volume{};
    bounds.include(data.vertices[i0]);
    bounds.include(data.vertices[i1]);
    bounds.include(data.vertices[i2]);

    data.local_bounds.include(bounds);
    [[maybe_unused]] const auto id = data.triangle_bvh.insert(triangle_index, bounds);
  }

  write_disk_cache(mesh_id, data, source_hash);

  return data;
}

} // namespace sbx::physics
