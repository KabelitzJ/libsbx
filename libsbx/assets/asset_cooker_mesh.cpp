// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/assets/asset_cooker.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <fstream>
#include <limits>
#include <map>
#include <memory>
#include <numeric>
#include <optional>
#include <span>
#include <sstream>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include <fastgltf/core.hpp>
#include <fastgltf/tools.hpp>
#include <fastgltf/types.hpp>
#include <fastgltf/math.hpp>

#include <meshoptimizer.h>

#include <libsbx/memory/observer_ptr.hpp>

#include <libsbx/utility/fourcc.hpp>
#include <libsbx/utility/logger.hpp>

#include <libsbx/math/angle.hpp>
#include <libsbx/math/matrix_cast.hpp>
#include <libsbx/math/quaternion.hpp>

#include <libsbx/core/engine.hpp>
#include <libsbx/filesystem/packed_files.hpp>

namespace sbx::assets {

inline constexpr auto mesh_magic = utility::fourcc_v<"SBSH">;

struct mesh_file_header {
  std::uint32_t magic;
  std::uint32_t version;
  std::uint32_t vertex_count;      // logical count after decoding vertex_data
  std::uint32_t index_count;       // logical count after decoding index_data, across every submesh's LOD chain
  std::uint32_t submesh_count;
  std::float_t bounds_min[3];
  std::float_t bounds_max[3];
  std::uint32_t vertex_data_size;  // bytes of meshopt-encoded vertex buffer following the header
  std::uint32_t index_data_size;   // bytes of meshopt-encoded index buffer following the vertex data
  std::uint32_t flags;             // bit 0 = has_skin_data
  std::uint32_t skin_vertex_data_size; // bytes of raw skin_vertex data after the index data; 0 when unskinned
  std::uint32_t animation_clip_count;  // uint32 original glTF animation indices following the submesh records
}; // struct mesh_file_header

inline constexpr auto mesh_flag_has_skin_data = std::uint32_t{1u << 0u};

struct submesh_file_record {
  std::uint32_t index_offset;
  std::uint32_t index_count;
  std::float_t bounds_min[3];
  std::float_t bounds_max[3];
  std::uint64_t material_uuid; // 0 = none
  std::uint32_t lod_count;     // submesh_lod_record entries immediately following this record
}; // struct submesh_file_record

struct submesh_lod_record {
  std::uint32_t index_offset;
  std::uint32_t index_count;
  std::float_t error;
}; // struct submesh_lod_record

struct primitive_attributes {
  bool has_normal;
  bool has_tangent;
}; // struct primitive_attributes

/** Reads POSITION, NORMAL, TANGENT, TEXCOORD_0, TEXCOORD_1 and COLOR_0 of a primitive into vertices[vertex_start...], transforming by world, then rotation about the up axis, then scale. The primitive must have POSITION. */
auto read_primitive_attributes(const fastgltf::Asset& gltf, const fastgltf::Primitive& primitive, const fastgltf::math::fmat4x4& world, const math::quaternion& rotation, std::float_t scale, std::vector<vertex>& vertices, std::size_t vertex_start, math::volume& submesh_volume, math::volume& mesh_volume) -> primitive_attributes {
  const auto* position = primitive.findAttribute("POSITION");
  const auto& position_accessor = gltf.accessors[position->accessorIndex];

  fastgltf::iterateAccessorWithIndex<fastgltf::math::fvec3>(gltf, position_accessor, [&](fastgltf::math::fvec3 value, std::size_t index) {
    const auto world_position = world * fastgltf::math::fvec4{value[0], value[1], value[2], 1.0f};
    const auto point = rotation * (math::vector3{world_position[0], world_position[1], world_position[2]} * scale);

    auto& current = vertices[vertex_start + index];
    current.position[0] = point.x();
    current.position[1] = point.y();
    current.position[2] = point.z();

    submesh_volume.include(point);
    mesh_volume.include(point);
  });

  const auto* normal = primitive.findAttribute("NORMAL");
  const auto has_normal = normal != primitive.attributes.end();

  if (has_normal) {
    fastgltf::iterateAccessorWithIndex<fastgltf::math::fvec3>(gltf, gltf.accessors[normal->accessorIndex], [&](fastgltf::math::fvec3 value, std::size_t index) {
      const auto transformed = world * fastgltf::math::fvec4{value[0], value[1], value[2], 0.0f};
      const auto world_normal = rotation * math::vector3{transformed[0], transformed[1], transformed[2]};

      auto length = world_normal.length();
      length = (length > 0.0f) ? length : 1.0f;

      auto& current = vertices[vertex_start + index];
      current.normal[0] = world_normal.x() / length;
      current.normal[1] = world_normal.y() / length;
      current.normal[2] = world_normal.z() / length;
    });
  }

  const auto* tangent = primitive.findAttribute("TANGENT");
  const auto has_tangent = tangent != primitive.attributes.end();

  if (has_tangent) {
    fastgltf::iterateAccessorWithIndex<fastgltf::math::fvec4>(gltf, gltf.accessors[tangent->accessorIndex], [&](fastgltf::math::fvec4 value, std::size_t index) {
      const auto transformed = world * fastgltf::math::fvec4{value[0], value[1], value[2], 0.0f};
      const auto world_tangent = rotation * math::vector3{transformed[0], transformed[1], transformed[2]};

      auto length = world_tangent.length();
      length = (length > 0.0f) ? length : 1.0f;

      auto& current = vertices[vertex_start + index];
      current.tangent[0] = world_tangent.x() / length;
      current.tangent[1] = world_tangent.y() / length;
      current.tangent[2] = world_tangent.z() / length;
      current.tangent[3] = value[3];
    });
  }

  if (const auto* uv = primitive.findAttribute("TEXCOORD_0"); uv != primitive.attributes.end()) {
    fastgltf::iterateAccessorWithIndex<fastgltf::math::fvec2>(gltf, gltf.accessors[uv->accessorIndex], [&](fastgltf::math::fvec2 value, std::size_t index) {
      vertices[vertex_start + index].uv0[0] = value[0];
      vertices[vertex_start + index].uv0[1] = value[1];
    });
  }

  if (const auto* uv1 = primitive.findAttribute("TEXCOORD_1"); uv1 != primitive.attributes.end()) {
    fastgltf::iterateAccessorWithIndex<fastgltf::math::fvec2>(gltf, gltf.accessors[uv1->accessorIndex], [&](fastgltf::math::fvec2 value, std::size_t index) {
      vertices[vertex_start + index].uv1[0] = value[0];
      vertices[vertex_start + index].uv1[1] = value[1];
    });
  }

  // Normalized integer and float colors both come out as floats; a three-component accessor has no alpha, so it stays opaque.
  if (const auto* color = primitive.findAttribute("COLOR_0"); color != primitive.attributes.end()) {
    const auto& accessor = gltf.accessors[color->accessorIndex];

    if (accessor.type == fastgltf::AccessorType::Vec3) {
      fastgltf::iterateAccessorWithIndex<fastgltf::math::fvec3>(gltf, accessor, [&](fastgltf::math::fvec3 value, std::size_t index) {
        vertices[vertex_start + index].color = math::color{value[0], value[1], value[2], 1.0f};
      });
    } else {
      fastgltf::iterateAccessorWithIndex<fastgltf::math::fvec4>(gltf, accessor, [&](fastgltf::math::fvec4 value, std::size_t index) {
        vertices[vertex_start + index].color = math::color{value[0], value[1], value[2], value[3]};
      });
    }
  }

  return primitive_attributes{has_normal, has_tangent};
}

/**
 * @brief The key that pairs a primitive of the full detail model with its counterpart in an authored LOD file.
 *
 * @param gltf The asset the primitive belongs to.
 * @param mesh_index Index of the glTF mesh.
 * @param occurrence How many nodes of the default scene drew that mesh before this one.
 * @param primitive_index Index of the primitive within its mesh.
 *
 * @return The mesh's name (or its index when unnamed), the occurrence and the primitive index.
 */
auto authored_primitive_key(const fastgltf::Asset& gltf, std::size_t mesh_index, std::size_t occurrence, std::size_t primitive_index) -> std::string {
  const auto& name = gltf.meshes[mesh_index].name;
  return fmt::format("{}|{}|{}", name.empty() ? fmt::format("mesh{}", mesh_index) : std::string{name.begin(), name.end()}, occurrence, primitive_index);
}

/**
 * @brief Calls a visitor for every primitive the default scene draws, in node order.
 *
 * @tparam Visitor Callable taking the primitive's key, the primitive, the index of its glTF mesh and its index within that mesh.
 *
 * @param gltf The parsed asset.
 * @param visitor Called once per primitive per node that draws its mesh.
 */
template<typename Visitor>
auto for_each_scene_primitive(const fastgltf::Asset& gltf, Visitor&& visitor) -> void {
  auto occurrences = std::unordered_map<std::size_t, std::size_t>{};

  const auto visit_mesh = [&](std::size_t mesh_index) {
    const auto occurrence = occurrences[mesh_index]++;
    const auto& primitives = gltf.meshes[mesh_index].primitives;

    for (auto primitive_index = std::size_t{0u}; primitive_index < primitives.size(); ++primitive_index) {
      visitor(authored_primitive_key(gltf, mesh_index, occurrence, primitive_index), primitives[primitive_index], mesh_index, primitive_index);
    }
  };

  if (gltf.scenes.empty()) {
    for (auto mesh_index = std::size_t{0u}; mesh_index < gltf.meshes.size(); ++mesh_index) {
      visit_mesh(mesh_index);
    }

    return;
  }

  fastgltf::iterateSceneNodes(gltf, gltf.defaultScene.value_or(std::size_t{0}), fastgltf::math::fmat4x4{}, [&](const fastgltf::Node& node, const fastgltf::math::fmat4x4&) {
    if (node.meshIndex.has_value()) {
      visit_mesh(node.meshIndex.value());
    }
  });
}

/** @brief A name ending in `_LOD` and a number, taken apart. */
struct lod_name {
  std::string base;
  std::uint32_t level;
}; // struct lod_name

/**
 * @brief Takes the level of detail off the end of a name.
 *
 * @param name The name of a node, mesh or file without its extension.
 *
 * @return The part before `_LOD` (in any case) and the number after it, or nothing when the name does not end that way.
 */
auto parse_lod_name(std::string_view name) -> std::optional<lod_name> {
  auto lowered = std::string{name};
  std::ranges::transform(lowered, lowered.begin(), [](unsigned char character) { return static_cast<char>(std::tolower(character)); });

  const auto marker = lowered.rfind("_lod");

  if (marker == std::string::npos) {
    return std::nullopt;
  }

  const auto digits = name.substr(marker + 4u);
  auto level = std::uint32_t{0u};
  const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), level);

  if (error != std::errc{} || end != digits.data() + digits.size()) {
    return std::nullopt;
  }

  return lod_name{std::string{name.substr(0u, marker)}, level};
}

/**
 * @brief Finds the meshes of a glTF file that are coarser levels of another mesh in the same file.
 *
 * A mesh drawn by `X_LOD1`, `X_LOD2` and so on belongs to the one drawn by `X_LOD0` or `X`.
 * The node's name counts first, then the mesh's.
 * Without such a full detail mesh it is a mesh of its own, whatever its name.
 */
class embedded_lods {

public:

  /** @brief The most levels below full detail that are used. */
  static constexpr auto max_levels = std::size_t{4u};

  /**
   * @brief Pairs the levels in a file with their full detail meshes.
   *
   * @param gltf The parsed asset; its buffers are not read.
   */
  explicit embedded_lods(const fastgltf::Asset& gltf) {
    struct candidate {
      std::size_t mesh;
      lod_name name;
    }; // struct candidate

    auto candidates = std::vector<candidate>{};
    auto full_detail = std::unordered_map<std::string, std::size_t>{};
    auto full_detail_meshes = std::unordered_set<std::size_t>{};

    const auto visit = [&](std::string_view node_name, std::size_t mesh_index) {
      const auto& gltf_name = gltf.meshes[mesh_index].name;
      const auto mesh_name = std::string{gltf_name.begin(), gltf_name.end()};

      auto name = parse_lod_name(node_name);

      if (!name.has_value()) {
        name = parse_lod_name(mesh_name);
      }

      if (name.has_value() && name->level > 0u) {
        candidates.push_back(candidate{mesh_index, std::move(*name)});
        return;
      }

      full_detail_meshes.insert(mesh_index);

      if (name.has_value()) {
        full_detail.try_emplace(name->base, mesh_index);
        return;
      }

      if (!node_name.empty()) {
        full_detail.try_emplace(std::string{node_name}, mesh_index);
      }

      if (!mesh_name.empty()) {
        full_detail.try_emplace(mesh_name, mesh_index);
      }
    };

    if (gltf.scenes.empty()) {
      for (auto mesh_index = std::size_t{0u}; mesh_index < gltf.meshes.size(); ++mesh_index) {
        visit({}, mesh_index);
      }
    } else {
      fastgltf::iterateSceneNodes(gltf, gltf.defaultScene.value_or(std::size_t{0}), fastgltf::math::fmat4x4{}, [&](const fastgltf::Node& node, const fastgltf::math::fmat4x4&) {
        if (node.meshIndex.has_value()) {
          visit(std::string_view{node.name.data(), node.name.size()}, node.meshIndex.value());
        }
      });
    }

    // Ordered by level, whatever order the file lists them in.
    auto found = std::unordered_map<std::size_t, std::map<std::uint32_t, std::size_t>>{};

    for (const auto& entry : candidates) {
      const auto base = full_detail.find(entry.name.base);

      // A mesh that is also drawn at full detail somewhere has to stay visible.
      if (base == full_detail.end() || full_detail_meshes.contains(entry.mesh)) {
        continue;
      }

      _coarser.insert(entry.mesh);
      found[base->second].try_emplace(entry.name.level, entry.mesh);
    }

    for (const auto& [base, levels] : found) {
      auto& meshes = _levels[base];

      for (const auto& [level, mesh] : levels) {
        if (meshes.size() < max_levels) {
          meshes.push_back(mesh);
        }
      }
    }
  }

  /**
   * @brief Whether a mesh is only a coarser level, so nothing should draw it by itself.
   *
   * @param mesh_index Index of the glTF mesh.
   *
   * @return True if a full detail mesh in the file owns it.
   */
  [[nodiscard]] auto is_coarser(std::size_t mesh_index) const -> bool {
    return _coarser.contains(mesh_index);
  }

  /**
   * @brief Whether a node exists only to hold a coarser level.
   *
   * @param node The node.
   *
   * @return True if it draws a coarser level and has no children.
   */
  [[nodiscard]] auto is_coarser_node(const fastgltf::Node& node) const -> bool {
    return node.meshIndex.has_value() && node.children.empty() && is_coarser(node.meshIndex.value());
  }

  /** @return The glTF meshes of the levels below full detail, finest first, by the index of the full detail mesh. */
  [[nodiscard]] auto levels() const noexcept -> const std::unordered_map<std::size_t, std::vector<std::size_t>>& {
    return _levels;
  }

private:

  std::unordered_map<std::size_t, std::vector<std::size_t>> _levels{};
  std::unordered_set<std::size_t> _coarser{};

}; // class embedded_lods

using authored_lod_point = std::array<std::float_t, 3u>;

auto authored_lod_point_of(const vertex& value) -> authored_lod_point {
  return authored_lod_point{value.position.x(), value.position.y(), value.position.z()};
}

auto authored_lod_subtract(const authored_lod_point& a, const authored_lod_point& b) -> authored_lod_point {
  return authored_lod_point{a[0] - b[0], a[1] - b[1], a[2] - b[2]};
}

auto authored_lod_dot(const authored_lod_point& a, const authored_lod_point& b) -> std::float_t {
  return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

/** @return The point `origin + first * u + second * v`. */
auto authored_lod_combine(const authored_lod_point& origin, const authored_lod_point& first, std::float_t u, const authored_lod_point& second, std::float_t v) -> authored_lod_point {
  return authored_lod_point{origin[0] + first[0] * u + second[0] * v, origin[1] + first[1] * u + second[1] * v, origin[2] + first[2] * u + second[2] * v};
}

/** @return The squared distance from `point` to the closest point of the triangle `a`, `b`, `c`. */
auto authored_lod_triangle_distance_squared(const authored_lod_point& point, const authored_lod_point& a, const authored_lod_point& b, const authored_lod_point& c) -> std::float_t {
  const auto distance_to = [&point](const authored_lod_point& other) {
    const auto difference = authored_lod_subtract(point, other);
    return authored_lod_dot(difference, difference);
  };

  const auto ab = authored_lod_subtract(b, a);
  const auto ac = authored_lod_subtract(c, a);
  const auto ap = authored_lod_subtract(point, a);

  const auto d1 = authored_lod_dot(ab, ap);
  const auto d2 = authored_lod_dot(ac, ap);

  if (d1 <= 0.0f && d2 <= 0.0f) {
    return distance_to(a);
  }

  const auto bp = authored_lod_subtract(point, b);
  const auto d3 = authored_lod_dot(ab, bp);
  const auto d4 = authored_lod_dot(ac, bp);

  if (d3 >= 0.0f && d4 <= d3) {
    return distance_to(b);
  }

  const auto vc = d1 * d4 - d3 * d2;

  if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) {
    return distance_to(authored_lod_combine(a, ab, d1 / (d1 - d3), ab, 0.0f));
  }

  const auto cp = authored_lod_subtract(point, c);
  const auto d5 = authored_lod_dot(ab, cp);
  const auto d6 = authored_lod_dot(ac, cp);

  if (d6 >= 0.0f && d5 <= d6) {
    return distance_to(c);
  }

  const auto vb = d5 * d2 - d1 * d6;

  if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) {
    return distance_to(authored_lod_combine(a, ac, d2 / (d2 - d6), ac, 0.0f));
  }

  const auto va = d3 * d6 - d5 * d4;

  if (va <= 0.0f && (d4 - d3) >= 0.0f && (d5 - d6) >= 0.0f) {
    const auto bc = authored_lod_subtract(c, b);
    return distance_to(authored_lod_combine(b, bc, (d4 - d3) / ((d4 - d3) + (d5 - d6)), bc, 0.0f));
  }

  const auto denominator = 1.0f / (va + vb + vc);
  return distance_to(authored_lod_combine(a, ab, vb * denominator, ac, vc * denominator));
}

/**
 * @brief How far the vertices of one primitive version lie from the surface of another.
 *
 * @param vertices All vertices of the mesh being cooked.
 * @param indices All indices of the mesh being cooked, as absolute vertex indices.
 * @param from_start First vertex whose distance is measured.
 * @param from_count Number of such vertices; a long range is sampled evenly to bound the cost.
 * @param to_index_start First index of the triangles measured against.
 * @param to_index_count Number of such indices.
 *
 * @return The largest distance from a measured vertex to its closest triangle, in the units of the vertices.
 */
auto authored_lod_deviation(const std::vector<vertex>& vertices, const std::vector<std::uint32_t>& indices, std::size_t from_start, std::size_t from_count, std::size_t to_index_start, std::size_t to_index_count) -> std::float_t {
  constexpr auto max_tests = std::size_t{50'000'000u};

  const auto triangle_count = std::max(to_index_count / 3u, std::size_t{1u});
  const auto stride = std::max((from_count * triangle_count + max_tests - 1u) / max_tests, std::size_t{1u});

  auto worst = 0.0f;

  for (auto index = std::size_t{0u}; index < from_count; index += stride) {
    const auto point = authored_lod_point_of(vertices[from_start + index]);
    auto closest = std::numeric_limits<std::float_t>::max();

    for (auto triangle = std::size_t{0u}; triangle + 2u < to_index_count; triangle += 3u) {
      const auto a = authored_lod_point_of(vertices[indices[to_index_start + triangle]]);
      const auto b = authored_lod_point_of(vertices[indices[to_index_start + triangle + 1u]]);
      const auto c = authored_lod_point_of(vertices[indices[to_index_start + triangle + 2u]]);

      closest = std::min(closest, authored_lod_triangle_distance_squared(point, a, b, c));
    }

    worst = std::max(worst, closest);
  }

  return std::sqrt(worst);
}

/** @brief The hand-made coarser levels of a model, loaded and matched against the full detail asset. A level that lacks some of the model's primitives still counts; those primitives just stop at the previous level. */
class authored_lod_set {

public:

  /** @brief A set with no levels, which makes the cook generate them. */
  authored_lod_set() = default;

  /**
   * @brief Takes the levels from the model's own file, or with `lods` set to manual loads the files listed in the options.
   *
   * Levels that do not fit the model are dropped.
   *
   * @param source The full detail model; the level files are looked up beside it.
   * @param base The parsed full detail asset, which has to outlive the set.
   * @param embedded The levels found in `base`.
   * @param options The import options.
   */
  authored_lod_set(const std::filesystem::path& source, const fastgltf::Asset& base, const embedded_lods& embedded, const mesh_import_options& options) {
    if (options.lods == lod_mode::automatic) {
      _take_embedded(source, base, embedded);
      return;
    }

    if (options.authored_lods.empty()) {
      return;
    }

    constexpr auto max_levels = embedded_lods::max_levels;

    if (options.authored_lods.size() > max_levels) {
      utility::logger<"assets">::warn("Cook: '{}' lists {} authored LODs, only the first {} are used", source.generic_string(), options.authored_lods.size(), max_levels);
    }

    auto base_keys = std::vector<std::string>{};

    for_each_scene_primitive(base, [&](const std::string& key, const fastgltf::Primitive& primitive, std::size_t mesh_index, std::size_t) {
      if (!embedded.is_coarser(mesh_index) && primitive.findAttribute("POSITION") != primitive.attributes.end() && primitive.indicesAccessor.has_value()) {
        base_keys.push_back(key);
      }
    });

    const auto count = std::min(options.authored_lods.size(), max_levels);

    // Primitives are pointed at inside each level's asset, so the levels must not move once filled.
    _levels.reserve(count);

    for (auto index = std::size_t{0u}; index < count; ++index) {
      const auto& entry = options.authored_lods[index];
      const auto file = source.parent_path() / entry.file;

      auto data = fastgltf::GltfDataBuffer::FromPath(file);

      if (data.error() != fastgltf::Error::None) {
        utility::logger<"assets">::warn("Cook: authored LOD '{}' of '{}' could not be opened, skipping it", file.generic_string(), source.generic_string());
        continue;
      }

      auto parser = fastgltf::Parser{fastgltf::Extensions::KHR_materials_emissive_strength | fastgltf::Extensions::KHR_materials_ior};
      auto loaded = parser.loadGltf(data.get(), file.parent_path(), fastgltf::Options::LoadExternalBuffers | fastgltf::Options::GenerateMeshIndices);

      if (loaded.error() != fastgltf::Error::None) {
        utility::logger<"assets">::warn("Cook: authored LOD '{}' of '{}' could not be parsed, skipping it", file.generic_string(), source.generic_string());
        continue;
      }

      auto& level = _levels.emplace_back();
      level.error_override = entry.error;
      level.file = std::make_unique<fastgltf::Asset>(std::move(loaded.get()));
      level.gltf = memory::make_observer(std::as_const(*level.file));

      // A primitive without normals would shade wrongly, so it counts as missing from the level.
      for_each_scene_primitive(*level.gltf, [&](const std::string& key, const fastgltf::Primitive& primitive, std::size_t, std::size_t) {
        if (_is_complete(primitive)) {
          level.primitives.emplace(key, memory::make_observer(primitive));
        }
      });

      const auto missing = static_cast<std::size_t>(std::ranges::count_if(base_keys, [&](const std::string& key) { return !level.primitives.contains(key); }));

      if (missing == base_keys.size()) {
        utility::logger<"assets">::warn("Cook: authored LOD '{}' of '{}' shares no mesh with it, skipping it", file.generic_string(), source.generic_string());
        _levels.pop_back();
      } else if (missing > 0u) {
        // Small movable parts such as hatches and doors are often left out of coarser levels; they keep the detail of the last level that has them.
        utility::logger<"assets">::info("Cook: authored LOD '{}' of '{}' lacks {} of {} primitives, which keep their previous level", file.generic_string(), source.generic_string(), missing, base_keys.size());
      }
    }
  }

  /**
   * @brief Whether a primitive takes its levels from this set; otherwise the cook generates them.
   *
   * @param key The primitive's key, from authored_primitive_key.
   *
   * @return With level files, whether any file fits the model. With levels in the model's own file, whether this primitive has any.
   */
  [[nodiscard]] auto provides(const std::string& key) const -> bool {
    return !_levels.empty() && (!_is_embedded || _levels.front().primitives.contains(key));
  }

  /**
   * @brief Appends the counterpart of one primitive in every level to the mesh being cooked.
   *
   * @param key The primitive's key, from authored_primitive_key.
   * @param world The transform the full detail primitive was baked with.
   * @param rotation The import rotation it was baked with.
   * @param scale The import scale it was baked with.
   * @param vertices The mesh's vertices; each level's are appended.
   * @param indices The mesh's indices; each level's are appended as absolute vertex indices.
   * @param vertex_start First vertex of the full detail primitive.
   * @param vertex_count Its vertex count.
   * @param index_start First index of the full detail primitive.
   * @param index_count Its index count.
   *
   * @return One entry per level that has the primitive, finest first, with errors that never decrease; empty when the first level lacks it.
   */
  [[nodiscard]] auto append(const std::string& key, const fastgltf::math::fmat4x4& world, const math::quaternion& rotation, std::float_t scale, std::vector<vertex>& vertices, std::vector<std::uint32_t>& indices, std::size_t vertex_start, std::size_t vertex_count, std::size_t index_start, std::size_t index_count) const -> std::vector<mesh_lod> {
    auto lods = std::vector<mesh_lod>{};
    lods.reserve(_levels.size());

    // The same measure meshopt reports errors in, so measured and generated levels compare.
    const auto base_size = std::max(meshopt_simplifyScale(&vertices[vertex_start].position.x(), vertex_count, sizeof(vertex)), 1e-6f);

    // The error floor matches the lowest error the generated levels allow.
    auto previous_error = 1e-4f;

    for (const auto& level : _levels) {
      const auto found = level.primitives.find(key);

      // Levels follow each other, so a primitive missing from one has none of the coarser ones either.
      if (found == level.primitives.end()) {
        break;
      }

      const auto& primitive = *found->second;
      const auto level_vertex_count = level.gltf->accessors[primitive.findAttribute("POSITION")->accessorIndex].count;
      const auto level_vertex_start = vertices.size();
      vertices.resize(level_vertex_start + level_vertex_count);

      auto level_volume = math::volume{};
      auto unused_volume = math::volume{};

      const auto attributes = read_primitive_attributes(*level.gltf, primitive, world, rotation, scale, vertices, level_vertex_start, level_volume, unused_volume);

      const auto& index_accessor = level.gltf->accessors[primitive.indicesAccessor.value()];
      const auto level_index_start = indices.size();
      indices.reserve(level_index_start + index_accessor.count);

      fastgltf::iterateAccessor<std::uint32_t>(*level.gltf, index_accessor, [&](std::uint32_t index) {
        indices.push_back(static_cast<std::uint32_t>(level_vertex_start) + index);
      });

      if (!attributes.has_tangent) {
        asset_cooker::generate_tangents(vertices, indices, level_vertex_start, level_vertex_count, level_index_start, index_accessor.count);
      }

      auto error = level.error_override;

      if (error <= 0.0f) {
        const auto lost = authored_lod_deviation(vertices, indices, vertex_start, vertex_count, level_index_start, index_accessor.count);
        const auto added = authored_lod_deviation(vertices, indices, level_vertex_start, level_vertex_count, index_start, index_count);
        error = std::max(lost, added) / base_size;
      }

      error = std::max(error, previous_error);
      previous_error = error;

      lods.push_back(mesh_lod{static_cast<std::uint32_t>(level_index_start), static_cast<std::uint32_t>(index_accessor.count), error});
    }

    return lods;
  }

private:

  struct level_data {
    std::float_t error_override{0.0f};
    std::unique_ptr<fastgltf::Asset> file{}; // null when the level is in the model's own file
    memory::observer_ptr<const fastgltf::Asset> gltf{};
    std::unordered_map<std::string, memory::observer_ptr<const fastgltf::Primitive>> primitives{};
  }; // struct level_data

  // A primitive without normals would shade wrongly, so it counts as missing from its level.
  [[nodiscard]] static auto _is_complete(const fastgltf::Primitive& primitive) -> bool {
    return primitive.findAttribute("POSITION") != primitive.attributes.end() && primitive.indicesAccessor.has_value() && primitive.findAttribute("NORMAL") != primitive.attributes.end();
  }

  // Every level is baked with the transform of its full detail node, so levels laid out side by side in the file still line up.
  auto _take_embedded(const std::filesystem::path& source, const fastgltf::Asset& base, const embedded_lods& embedded) -> void {
    if (embedded.levels().empty()) {
      return;
    }

    _is_embedded = true;

    for_each_scene_primitive(base, [&](const std::string& key, const fastgltf::Primitive&, std::size_t mesh_index, std::size_t primitive_index) {
      const auto entry = embedded.levels().find(mesh_index);

      if (entry == embedded.levels().end()) {
        return;
      }

      const auto& meshes = entry->second;

      for (auto index = std::size_t{0u}; index < meshes.size(); ++index) {
        const auto& primitives = base.meshes[meshes[index]].primitives;

        if (primitive_index >= primitives.size() || !_is_complete(primitives[primitive_index])) {
          utility::logger<"assets">::warn("Cook: LOD {} in '{}' lacks a part of its full detail mesh, or that part has no normals; the part keeps its previous level", index + 1u, source.generic_string());
          break;
        }

        if (_levels.size() <= index) {
          auto& level = _levels.emplace_back();
          level.gltf = memory::make_observer(base);
        }

        _levels[index].primitives.emplace(key, memory::make_observer(primitives[primitive_index]));
      }
    });
  }

  std::vector<level_data> _levels{};
  bool _is_embedded{false};

}; // class authored_lod_set

auto asset_cooker::resolve_mesh(const std::filesystem::path& source, const math::uuid& id, const std::filesystem::path& cooked, const mesh_import_options& options, bool needs_cook, bool& did_cook, const math::uuid& parts_of) -> std::optional<cooked_mesh_data> {
  did_cook = false;

  // A library has no mesh to load; its clips come from the record its own cook writes.
  if (needs_cook && parts_of == math::uuid::nil() && is_animation_library(source, options)) {
    utility::logger<"assets">::debug("'{}' is an animation library, not a mesh", source.generic_string());
    return std::nullopt;
  }

  const auto cook = [&]() {
    return parts_of == math::uuid::nil() ? _cook_mesh(source, id, cooked, options) : cook_model_parts(source, parts_of, options);
  };

  if (needs_cook) {
    if (!cook()) {
      return std::nullopt;
    }
    did_cook = true;
  }

  auto data = cooked_mesh_data{};
  auto animation_clip_original_indices = std::vector<std::uint32_t>{};

  if (!_load_cooked_mesh(cooked, data.vertices, data.indices, data.submeshes, data.bounds, data.skin_vertices, animation_clip_original_indices)) {
    if (!cook() || !_load_cooked_mesh(cooked, data.vertices, data.indices, data.submeshes, data.bounds, data.skin_vertices, animation_clip_original_indices)) {
      utility::logger<"assets">::warn("Could not load cooked mesh '{}'", cooked.generic_string());
      return std::nullopt;
    }
    did_cook = true;
  }

  if (data.vertices.empty() || data.indices.empty()) {
    utility::logger<"assets">::warn("Mesh '{}' has no drawable geometry", source.generic_string());
    return std::nullopt;
  }

  if (!data.skin_vertices.empty()) {
    data.skeleton = derive_skeleton_uuid(id);

    data.animation_clips.reserve(animation_clip_original_indices.size());

    for (const auto original_index : animation_clip_original_indices) {
      data.animation_clips.push_back(derive_animation_clip_uuid(id, original_index));
    }
  }

  return data;
}

auto asset_cooker::inspect_mesh_source(const std::filesystem::path& source) -> std::optional<mesh_source_summary> {
  auto data = fastgltf::GltfDataBuffer::FromPath(source);

  if (data.error() != fastgltf::Error::None) {
    utility::logger<"assets">::warn("Inspect: could not open mesh '{}'", source.generic_string());
    return std::nullopt;
  }

  auto parser = fastgltf::Parser{fastgltf::Extensions::KHR_materials_emissive_strength | fastgltf::Extensions::KHR_materials_ior};

  // Must match _cook_mesh's options, or included_primitives/included_animations indices would mean something else here.
  auto loaded = parser.loadGltf(data.get(), source.parent_path(), fastgltf::Options::LoadExternalBuffers | fastgltf::Options::GenerateMeshIndices);

  if (loaded.error() != fastgltf::Error::None) {
    utility::logger<"assets">::warn("Inspect: could not parse mesh '{}'", source.generic_string());
    return std::nullopt;
  }

  auto& gltf = loaded.get();

  auto summary = mesh_source_summary{};

  const auto embedded = embedded_lods{gltf};

  const auto append_primitive_summaries = [&](const fastgltf::Mesh& gltf_mesh) {
    // A coarser level comes with its full detail mesh and is no choice of its own.
    if (embedded.is_coarser(static_cast<std::size_t>(&gltf_mesh - gltf.meshes.data()))) {
      return;
    }

    const auto mesh_name = gltf_mesh.name.empty() ? std::string{"Mesh"} : std::string{gltf_mesh.name.begin(), gltf_mesh.name.end()};

    for (auto primitive_index = std::size_t{0u}; primitive_index < gltf_mesh.primitives.size(); ++primitive_index) {
      summary.primitives.push_back(mesh_source_primitive_summary{mesh_name, primitive_index});
    }
  };

  // Same traversal as _cook_mesh: an instanced mesh is listed once per node, as cooking produces a submesh per instance.
  if (!gltf.scenes.empty()) {
    const auto scene_index = gltf.defaultScene.value_or(std::size_t{0});

    fastgltf::iterateSceneNodes(gltf, scene_index, fastgltf::math::fmat4x4{}, [&](const fastgltf::Node& node, const fastgltf::math::fmat4x4&) {
      if (!node.meshIndex.has_value()) {
        return;
      }

      append_primitive_summaries(gltf.meshes[node.meshIndex.value()]);
    });
  } else {
    for (const auto& gltf_mesh : gltf.meshes) {
      append_primitive_summaries(gltf_mesh);
    }
  }

  // Same "first skin wins" detection as _cook_mesh.
  if (!gltf.scenes.empty()) {
    const auto scene_index = gltf.defaultScene.value_or(std::size_t{0});

    fastgltf::iterateSceneNodes(gltf, scene_index, fastgltf::math::fmat4x4{}, [&](const fastgltf::Node& node, const fastgltf::math::fmat4x4&) {
      if (node.meshIndex.has_value() && node.skinIndex.has_value()) {
        summary.has_skeleton = true;
      }
    });
  }

  summary.animation_names.reserve(gltf.animations.size());

  for (const auto& gltf_animation : gltf.animations) {
    summary.animation_names.push_back(gltf_animation.name.empty() ? std::string{"(unnamed)"} : std::string{gltf_animation.name.begin(), gltf_animation.name.end()});
  }

  return summary;
}

auto asset_cooker::gltf_external_file_references(const std::filesystem::path& source) -> std::vector<std::filesystem::path> {
  auto references = std::vector<std::filesystem::path>{};

  auto data = fastgltf::GltfDataBuffer::FromPath(source);

  if (data.error() != fastgltf::Error::None) {
    return references;
  }

  auto parser = fastgltf::Parser{fastgltf::Extensions::KHR_materials_emissive_strength | fastgltf::Extensions::KHR_materials_ior};

  // Only the uri strings are needed, so don't load the referenced files.
  auto loaded = parser.loadGltf(data.get(), source.parent_path(), fastgltf::Options::None);

  if (loaded.error() != fastgltf::Error::None) {
    return references;
  }

  const auto& gltf = loaded.get();

  const auto collect = [&references](const auto& data_source) {
    if (const auto* uri = std::get_if<fastgltf::sources::URI>(&data_source)) {
      references.push_back(std::filesystem::path{std::string{uri->uri.path()}});
    }
  };

  for (const auto& buffer : gltf.buffers) {
    collect(buffer.data);
  }

  for (const auto& image : gltf.images) {
    collect(image.data);
  }

  return references;
}

auto asset_cooker::_generate_normals(std::vector<vertex>& vertices, const std::vector<std::uint32_t>& indices, std::size_t vertex_start, std::size_t vertex_count, std::size_t index_start, std::size_t index_count) -> void {
  // Unnormalized cross products are proportional to triangle area, so larger triangles weigh more.
  auto normal_sum = std::vector<math::vector3>(vertex_count, math::vector3::zero);

  for (auto i = std::size_t{0u}; i + 2u < index_count; i += 3u) {
    const auto i0 = indices[index_start + i];
    const auto i1 = indices[index_start + i + 1u];
    const auto i2 = indices[index_start + i + 2u];

    const auto& v0 = vertices[i0];
    const auto& v1 = vertices[i1];
    const auto& v2 = vertices[i2];

    const auto face_normal = math::vector3::cross(v1.position - v0.position, v2.position - v0.position);

    for (const auto index : {i0, i1, i2}) {
      const auto local = index - static_cast<std::uint32_t>(vertex_start);
      normal_sum[local] = normal_sum[local] + face_normal;
    }
  }

  for (auto local = std::size_t{0u}; local < vertex_count; ++local) {
    auto& current = vertices[vertex_start + local];

    // Degenerate geometry gets a fixed up vector; a zero normal would NaN the lighting.
    const auto normal = (normal_sum[local].length_squared() > 1e-12f) ? math::vector3::normalized(normal_sum[local]) : math::vector3{0.0f, 1.0f, 0.0f};

    current.normal[0] = normal.x();
    current.normal[1] = normal.y();
    current.normal[2] = normal.z();
  }
}

auto asset_cooker::generate_tangents(std::vector<vertex>& vertices, const std::vector<std::uint32_t>& indices, std::size_t vertex_start, std::size_t vertex_count, std::size_t index_start, std::size_t index_count) -> void {
  // Lengyel's method: accumulate tangent/bitangent per vertex from referencing triangles, then
  // orthogonalize against the normal and derive handedness from the bitangent sum.
  auto tangent_sum = std::vector<math::vector3>(vertex_count, math::vector3::zero);
  auto bitangent_sum = std::vector<math::vector3>(vertex_count, math::vector3::zero);

  for (auto i = std::size_t{0u}; i + 2u < index_count; i += 3u) {
    const auto i0 = indices[index_start + i];
    const auto i1 = indices[index_start + i + 1u];
    const auto i2 = indices[index_start + i + 2u];

    const auto& v0 = vertices[i0];
    const auto& v1 = vertices[i1];
    const auto& v2 = vertices[i2];

    const auto edge1 = v1.position - v0.position;
    const auto edge2 = v2.position - v0.position;

    const auto delta_uv1 = v1.uv0 - v0.uv0;
    const auto delta_uv2 = v2.uv0 - v0.uv0;

    const auto denom = delta_uv1.x() * delta_uv2.y() - delta_uv2.x() * delta_uv1.y();
    const auto f = (std::abs(denom) > 1e-8f) ? (1.0f / denom) : 0.0f;

    const auto triangle_tangent = f * (edge1 * delta_uv2.y() - edge2 * delta_uv1.y());
    const auto triangle_bitangent = f * (edge2 * delta_uv1.x() - edge1 * delta_uv2.x());

    for (const auto index : {i0, i1, i2}) {
      const auto local = index - static_cast<std::uint32_t>(vertex_start);
      tangent_sum[local] = tangent_sum[local] + triangle_tangent;
      bitangent_sum[local] = bitangent_sum[local] + triangle_bitangent;
    }
  }

  for (auto local = std::size_t{0u}; local < vertex_count; ++local) {
    auto& current = vertices[vertex_start + local];

    const auto n = current.normal;
    auto t = tangent_sum[local] - n * math::vector3::dot(n, tangent_sum[local]);

    t = (t.length_squared() < 1e-12f) ? math::vector3::orthogonal(n) : math::vector3::normalized(t);

    const auto handedness = (math::vector3::dot(math::vector3::cross(n, t), bitangent_sum[local]) < 0.0f) ? -1.0f : 1.0f;

    current.tangent[0] = t.x();
    current.tangent[1] = t.y();
    current.tangent[2] = t.z();
    current.tangent[3] = handedness;
  }
}

auto asset_cooker::_optimize_and_generate_lods(std::vector<vertex>& vertices, std::vector<std::uint32_t>& indices, std::size_t vertex_start, std::size_t vertex_count, std::size_t index_start, std::size_t index_count, std::uint32_t lod_count, std::float_t lod_reduction, std::float_t lod_max_error, std::vector<skin_vertex>* skin_vertices, std::span<const math::vector3> joint_positions) -> std::vector<mesh_lod> {
  auto lods = std::vector<mesh_lod>{};

  if (index_count == 0u || vertex_count == 0u) {
    return lods;
  }

  // meshopt works on 0-based local indices: translate down, optimize, translate back.
  auto local = std::vector<std::uint32_t>(index_count);

  for (auto i = std::size_t{0u}; i < index_count; ++i) {
    local[i] = indices[index_start + i] - static_cast<std::uint32_t>(vertex_start);
  }

  meshopt_optimizeVertexCache(local.data(), local.data(), index_count, vertex_count);
  meshopt_optimizeOverdraw(local.data(), local.data(), index_count, &vertices[vertex_start].position.x(), vertex_count, sizeof(vertex), 1.05f);

  // An explicit remap so the same permutation also applies to skin_vertices, a parallel stream meshopt doesn't know about.
  auto remap = std::vector<unsigned int>(vertex_count);
  meshopt_optimizeVertexFetchRemap(remap.data(), local.data(), index_count, vertex_count);

  auto reordered = std::vector<vertex>(vertex_count);
  meshopt_remapVertexBuffer(reordered.data(), &vertices[vertex_start], vertex_count, sizeof(vertex), remap.data());
  std::ranges::copy(reordered, vertices.begin() + static_cast<std::ptrdiff_t>(vertex_start));

  if (skin_vertices != nullptr) {
    auto reordered_skin = std::vector<skin_vertex>(vertex_count);
    meshopt_remapVertexBuffer(reordered_skin.data(), &(*skin_vertices)[vertex_start], vertex_count, sizeof(skin_vertex), remap.data());
    std::ranges::copy(reordered_skin, skin_vertices->begin() + static_cast<std::ptrdiff_t>(vertex_start));
  }

  for (auto i = std::size_t{0u}; i < index_count; ++i) {
    local[i] = remap[local[i]];
    indices[index_start + i] = local[i] + static_cast<std::uint32_t>(vertex_start);
  }

  // Skinned: each vertex's joints' bind positions, blended by its weights and scaled to the slice's extent like meshopt scales positions.
  // Vertices driven by the same joints share a value, so collapsing them is free, while collapsing across a joint costs about the distance between the joints.
  auto skin_attributes = std::vector<std::float_t>{};

  if (skin_vertices != nullptr && !joint_positions.empty()) {
    auto minimum = vertices[vertex_start].position;
    auto maximum = minimum;

    for (auto index = vertex_start; index < vertex_start + vertex_count; ++index) {
      const auto& position = vertices[index].position;

      minimum = math::vector3{std::min(minimum.x(), position.x()), std::min(minimum.y(), position.y()), std::min(minimum.z(), position.z())};
      maximum = math::vector3{std::max(maximum.x(), position.x()), std::max(maximum.y(), position.y()), std::max(maximum.z(), position.z())};
    }

    const auto extent = std::max({maximum.x() - minimum.x(), maximum.y() - minimum.y(), maximum.z() - minimum.z(), 1e-6f});

    skin_attributes.resize(vertex_count * 3u, 0.0f);

    for (auto index = std::size_t{0u}; index < vertex_count; ++index) {
      const auto& skin = (*skin_vertices)[vertex_start + index];

      auto blended = math::vector3{0.0f, 0.0f, 0.0f};

      for (auto influence = std::size_t{0u}; influence < 4u; ++influence) {
        const auto joint = skin.joint_indices[influence];

        if (joint < joint_positions.size()) {
          blended = blended + joint_positions[joint] * skin.weights[influence];
        }
      }

      skin_attributes[index * 3u + 0u] = blended.x() / extent;
      skin_attributes[index * 3u + 1u] = blended.y() / extent;
      skin_attributes[index * 3u + 2u] = blended.z() / extent;
    }
  }

  // As much say as the positions themselves: the error of a collapse is about how far apart the joints are, relative to the mesh.
  static constexpr auto skin_attribute_weights = std::array<std::float_t, 3u>{1.0f, 1.0f, 1.0f};

  // Each LOD targets a fraction of the previous triangle count, until meshopt_simplify stalls or the mesh is too small.
  // The runtime picks from at most 4 simplified levels (render::max_lod_levels - 1).
  auto previous = local;
  const auto max_levels = std::min(static_cast<std::size_t>(lod_count), std::size_t{4u});
  const auto reduction = std::clamp(lod_reduction, 0.05f, 0.95f);
  const auto max_error = std::clamp(lod_max_error, 1e-4f, 1.0f);
  constexpr auto min_triangle_count = std::size_t{8u};

  for (auto level = std::size_t{0u}; level < max_levels; ++level) {
    const auto target_triangles = static_cast<std::size_t>(static_cast<std::float_t>(previous.size() / 3u) * reduction);
    const auto target_index_count = std::max(target_triangles * 3u, min_triangle_count * 3u);

    if (target_index_count >= previous.size()) {
      break;
    }

    auto simplified = std::vector<std::uint32_t>(previous.size());
    auto result_error = 0.0f;

    const auto simplified_count = skin_attributes.empty()
      ? meshopt_simplify(
          simplified.data(), previous.data(), previous.size(),
          &vertices[vertex_start].position.x(), vertex_count, sizeof(vertex),
          target_index_count, max_error, 0u, &result_error
        )
      : meshopt_simplifyWithAttributes(
          simplified.data(), previous.data(), previous.size(),
          &vertices[vertex_start].position.x(), vertex_count, sizeof(vertex),
          skin_attributes.data(), 3u * sizeof(std::float_t), skin_attribute_weights.data(), skin_attribute_weights.size(), nullptr,
          target_index_count, max_error, 0u, &result_error
        );

    // Getting under a fifth of the requested reduction means the chain has bottomed out (topology or the error limit stopped it).
    const auto stalled_at = target_index_count + ((previous.size() - target_index_count) * 4u) / 5u;

    if (simplified_count == 0u || simplified_count >= stalled_at) {
      break;
    }

    simplified.resize(simplified_count);
    meshopt_optimizeVertexCache(simplified.data(), simplified.data(), simplified_count, vertex_count);

    const auto lod_offset = indices.size();
    indices.reserve(lod_offset + simplified_count);

    for (const auto index : simplified) {
      indices.push_back(index + static_cast<std::uint32_t>(vertex_start));
    }

    lods.push_back(mesh_lod{static_cast<std::uint32_t>(lod_offset), static_cast<std::uint32_t>(simplified_count), result_error});

    previous = std::move(simplified);
  }

  return lods;
}

/**
 * @brief Reads one glTF animation into clip data.
 *
 * @tparam Target Callable taking a glTF node index and returning an optional pair of the index its channel is stored under and the rotation applied to its keys.
 *
 * @param gltf The parsed asset, buffers loaded.
 * @param gltf_animation The animation to read.
 * @param gltf_animation_index Its index in the asset, used to name an unnamed clip.
 * @param scale_factor The import's scale, applied to translation keys.
 * @param source The model file, for warnings.
 * @param target_of Which nodes the clip drives; a channel on any other node is skipped.
 *
 * @return The clip, or nullopt when no channel applies, for instance when it only animates morph target weights.
 */
template<typename Target>
auto read_animation_clip(const fastgltf::Asset& gltf, const fastgltf::Animation& gltf_animation, std::size_t gltf_animation_index, std::float_t scale_factor, const std::filesystem::path& source, const Target& target_of) -> std::optional<animation_clip_data> {
  auto channels = std::vector<animation_joint_channel>{};

  const auto find_or_create_channel = [&](std::uint32_t joint_index) -> animation_joint_channel& {
    for (auto& existing : channels) {
      if (existing.joint_index == joint_index) {
        return existing;
      }
    }

    auto& created = channels.emplace_back();
    created.joint_index = joint_index;
    return created;
  };

  for (const auto& gltf_channel : gltf_animation.channels) {
    if (!gltf_channel.nodeIndex.has_value()) {
      continue;
    }

    const auto target = target_of(gltf_channel.nodeIndex.value());

    if (!target.has_value()) {
      continue;
    }

    const auto& sampler = gltf_animation.samplers[gltf_channel.samplerIndex];

    const auto interpolation = (sampler.interpolation == fastgltf::AnimationInterpolation::Step) ? animation_interpolation::step
      : (sampler.interpolation == fastgltf::AnimationInterpolation::CubicSpline) ? animation_interpolation::cubic_spline
      : animation_interpolation::linear;

    if (interpolation == animation_interpolation::cubic_spline) {
      utility::logger<"assets">::warn("Cook: mesh '{}' animation '{}' uses CUBICSPLINE interpolation, unsupported -- skipping channel", source.generic_string(), std::string{gltf_animation.name.begin(), gltf_animation.name.end()});
      continue;
    }

    if (gltf_channel.path != fastgltf::AnimationPath::Translation && gltf_channel.path != fastgltf::AnimationPath::Rotation && gltf_channel.path != fastgltf::AnimationPath::Scale) {
      continue; // morph target weights don't apply to skinning or to node animation
    }

    auto& channel = find_or_create_channel(target->first);
    const auto channel_rotation = target->second;

    auto times = std::vector<std::float_t>{};
    fastgltf::iterateAccessor<std::float_t>(gltf, gltf.accessors[sampler.inputAccessor], [&](std::float_t value) {
      times.push_back(value);
    });

    switch (gltf_channel.path) {
      case fastgltf::AnimationPath::Translation: {
        channel.translation_interpolation = interpolation;
        auto index = std::size_t{0u};
        fastgltf::iterateAccessor<fastgltf::math::fvec3>(gltf, gltf.accessors[sampler.outputAccessor], [&](fastgltf::math::fvec3 value) {
          if (index < times.size()) {
            channel.translation_keys.push_back({times[index], channel_rotation * (math::vector3{value[0], value[1], value[2]} * scale_factor)});
          }
          ++index;
        });
        break;
      }
      case fastgltf::AnimationPath::Rotation: {
        channel.rotation_interpolation = interpolation;
        auto index = std::size_t{0u};
        fastgltf::iterateAccessor<fastgltf::math::fvec4>(gltf, gltf.accessors[sampler.outputAccessor], [&](fastgltf::math::fvec4 value) {
          if (index < times.size()) {
            channel.rotation_keys.push_back({times[index], channel_rotation * math::quaternion::wxyz(value[3], value[0], value[1], value[2])});
          }
          ++index;
        });
        break;
      }
      case fastgltf::AnimationPath::Scale: {
        channel.scale_interpolation = interpolation;
        auto index = std::size_t{0u};
        fastgltf::iterateAccessor<fastgltf::math::fvec3>(gltf, gltf.accessors[sampler.outputAccessor], [&](fastgltf::math::fvec3 value) {
          if (index < times.size()) {
            channel.scale_keys.push_back({times[index], math::vector3{value[0], value[1], value[2]}});
          }
          ++index;
        });
        break;
      }
      default:
        break;
    }
  }

  if (channels.empty()) {
    return std::nullopt;
  }

  auto duration = 0.0f;

  for (const auto& channel : channels) {
    if (!channel.translation_keys.empty()) duration = std::max(duration, channel.translation_keys.back().time);
    if (!channel.rotation_keys.empty()) duration = std::max(duration, channel.rotation_keys.back().time);
    if (!channel.scale_keys.empty()) duration = std::max(duration, channel.scale_keys.back().time);
  }

  auto clip_data = animation_clip_data{};
  clip_data.name = gltf_animation.name.empty() ? fmt::format("clip_{}", gltf_animation_index) : std::string{gltf_animation.name.begin(), gltf_animation.name.end()};
  clip_data.duration = duration;
  clip_data.channels = std::move(channels);

  return clip_data;
}

auto asset_cooker::derive_part_mesh_uuid(const math::uuid& model, std::size_t gltf_mesh_index) -> math::uuid {
  // splitmix64 like derive_material_uuid, salted differently so part, material, skeleton and clip uuids never collide.
  auto x = model.value() ^ (0xd6e8feb86659fd93ull * (static_cast<std::uint64_t>(gltf_mesh_index) + 1ull));
  x ^= x >> 30; x *= 0xbf58476d1ce4e5b9ull;
  x ^= x >> 27; x *= 0x94d049bb133111ebull;
  x ^= x >> 31;

  return math::uuid::from_value(x == 0ull ? 1ull : x); // never nil
}

auto asset_cooker::derive_model_parts_uuid(const math::uuid& model) -> math::uuid {
  auto x = model.value() ^ 0xa0761d6478bd642full;
  x ^= x >> 30; x *= 0xbf58476d1ce4e5b9ull;
  x ^= x >> 27; x *= 0x94d049bb133111ebull;
  x ^= x >> 31;

  return math::uuid::from_value(x == 0ull ? 1ull : x); // never nil
}

/** Whether a glTF mesh has anything to draw, which is what decides if its model gets a part for it. */
auto mesh_has_geometry(const fastgltf::Mesh& gltf_mesh) -> bool {
  return std::ranges::any_of(gltf_mesh.primitives, [](const fastgltf::Primitive& primitive) {
    return primitive.findAttribute("POSITION") != primitive.attributes.end();
  });
}

/**
 * @brief Whether the default scene draws any geometry, or any mesh does when there is no scene.
 *
 * @param gltf The parsed asset.
 *
 * @return True if a drawn glTF mesh has a primitive with positions.
 */
auto draws_geometry(const fastgltf::Asset& gltf) -> bool {
  if (gltf.scenes.empty()) {
    return std::ranges::any_of(gltf.meshes, mesh_has_geometry);
  }

  auto drawn = false;

  fastgltf::iterateSceneNodes(gltf, gltf.defaultScene.value_or(std::size_t{0}), fastgltf::math::fmat4x4{}, [&](const fastgltf::Node& node, const fastgltf::math::fmat4x4&) {
    drawn = drawn || (node.meshIndex.has_value() && mesh_has_geometry(gltf.meshes[node.meshIndex.value()]));
  });

  return drawn;
}

/**
 * @brief Whether a parsed glTF file imports as an animation library.
 *
 * @param gltf The parsed asset.
 * @param options The import options whose role decides.
 *
 * @return True for the `animation_library` role, and for `automatic` when the file has a skin and clips but draws nothing.
 */
auto is_library_source(const fastgltf::Asset& gltf, const mesh_import_options& options) -> bool {
  switch (options.role) {
    case model_role::mesh: {
      return false;
    }
    case model_role::animation_library: {
      return true;
    }
    case model_role::lod_source: {
      return false;
    }
    case model_role::automatic: {
      return !gltf.skins.empty() && !gltf.animations.empty() && !draws_geometry(gltf);
    }
  }

  return false;
}

/**
 * @brief Writes the record that lists a model's clips, one "id<tab>name" line each after the tag line.
 *
 * @param path Where the record goes; its folder is created.
 * @param tag The first line, which tells what kind of record it is.
 * @param clips The clips cooked alongside.
 *
 * @return False if the file can't be written.
 */
auto write_clip_record(const std::filesystem::path& path, std::string_view tag, const std::vector<model_clip>& clips) -> bool {
  auto error = std::error_code{};
  std::filesystem::create_directories(path.parent_path(), error);

  auto out = std::ofstream{path, std::ios::binary};
  out << tag << '\n';

  for (const auto& clip : clips) {
    out << clip.id.value() << '\t' << clip.name << '\n';
  }

  return static_cast<bool>(out);
}

/**
 * @brief The glTF node indices of the default scene in depth-first order, parents before their children.
 *
 * A model_hierarchy lists its nodes in this order, and node clips address nodes by position in it.
 *
 * @param gltf The parsed asset.
 *
 * @return The node indices.
 */
auto scene_node_order(const fastgltf::Asset& gltf) -> std::vector<std::size_t> {
  auto order = std::vector<std::size_t>{};

  if (gltf.scenes.empty()) {
    return order;
  }

  const auto embedded = embedded_lods{gltf};

  const auto visit = [&](const auto& self, std::size_t node_index) -> void {
    if (embedded.is_coarser_node(gltf.nodes[node_index])) {
      return;
    }

    order.push_back(node_index);

    for (const auto child : gltf.nodes[node_index].children) {
      self(self, child);
    }
  };

  for (const auto root : gltf.scenes[gltf.defaultScene.value_or(std::size_t{0})].nodeIndices) {
    visit(visit, root);
  }

  return order;
}

/**
 * @brief Whether a glTF animation channel animates a node's translation, rotation or scale in a way node clips support.
 *
 * @param gltf_animation The animation the channel belongs to.
 * @param gltf_channel The channel.
 *
 * @return False for morph target weights, cubic spline samplers and channels without a node.
 */
auto drives_node(const fastgltf::Animation& gltf_animation, const fastgltf::AnimationChannel& gltf_channel) -> bool {
  if (!gltf_channel.nodeIndex.has_value()) {
    return false;
  }

  const auto path = gltf_channel.path;

  if (path != fastgltf::AnimationPath::Translation && path != fastgltf::AnimationPath::Rotation && path != fastgltf::AnimationPath::Scale) {
    return false;
  }

  return gltf_animation.samplers[gltf_channel.samplerIndex].interpolation != fastgltf::AnimationInterpolation::CubicSpline;
}

auto asset_cooker::describe_model_hierarchy(const std::filesystem::path& source, const math::uuid& id, const mesh_import_options& options) -> std::optional<model_hierarchy> {
  if (options.flatten || !options.included_primitives.empty()) {
    return std::nullopt;
  }

  auto data = fastgltf::GltfDataBuffer::FromPath(source);

  if (data.error() != fastgltf::Error::None) {
    return std::nullopt;
  }

  auto parser = fastgltf::Parser{fastgltf::Extensions::KHR_materials_emissive_strength | fastgltf::Extensions::KHR_materials_ior};

  // Structure only: no buffers are read.
  auto loaded = parser.loadGltf(data.get(), source.parent_path(), fastgltf::Options::None);

  if (loaded.error() != fastgltf::Error::None) {
    return std::nullopt;
  }

  const auto& gltf = loaded.get();

  if (gltf.scenes.empty()) {
    return std::nullopt;
  }

  const auto& scene = gltf.scenes[gltf.defaultScene.value_or(std::size_t{0})];

  auto hierarchy = model_hierarchy{};
  auto is_skinned = false;
  auto has_geometry = false;

  // The first node to draw a glTF mesh names it when the mesh itself is unnamed.
  auto mesh_names = std::unordered_map<std::size_t, std::string>{};

  const auto embedded = embedded_lods{gltf};

  const auto visit = [&](const auto& self, std::size_t node_index, std::int32_t parent) -> void {
    const auto& node = gltf.nodes[node_index];

    // scene_node_order leaves out the same nodes, which keeps clip channels pointing at the right ones.
    if (embedded.is_coarser_node(node)) {
      return;
    }

    auto result = model_node{};
    result.name = node.name.empty() ? fmt::format("Node {}", node_index) : std::string{node.name.begin(), node.name.end()};
    result.parent = parent;
    result.translation = math::vector3::zero;
    result.rotation = math::quaternion::identity;
    result.scale = math::vector3{1.0f, 1.0f, 1.0f};
    result.mesh = math::uuid::nil();

    if (const auto* trs = std::get_if<fastgltf::TRS>(&node.transform)) {
      result.translation = math::vector3{trs->translation.x(), trs->translation.y(), trs->translation.z()};
      result.rotation = math::quaternion::wxyz(trs->rotation.w(), trs->rotation.x(), trs->rotation.y(), trs->rotation.z());
      result.scale = math::vector3{trs->scale.x(), trs->scale.y(), trs->scale.z()};
    } else if (const auto* node_matrix = std::get_if<fastgltf::math::fmat4x4>(&node.transform)) {
      auto local = math::matrix4x4::identity;

      for (auto column = std::size_t{0u}; column < 4u; ++column) {
        for (auto row = std::size_t{0u}; row < 4u; ++row) {
          local[column][row] = (*node_matrix)[column][row];
        }
      }

      const auto decomposed = math::decompose(local);
      result.translation = decomposed.position;
      result.rotation = decomposed.rotation;
      result.scale = decomposed.scale;
    }

    result.translation = result.translation * options.scale_factor;

    if (node.meshIndex.has_value()) {
      is_skinned = is_skinned || node.skinIndex.has_value();

      const auto& gltf_mesh = gltf.meshes[node.meshIndex.value()];

      if (mesh_has_geometry(gltf_mesh) && !embedded.is_coarser(node.meshIndex.value())) {
        result.mesh = derive_part_mesh_uuid(id, node.meshIndex.value());
        has_geometry = true;

        const auto name = mesh_names.try_emplace(node.meshIndex.value(), gltf_mesh.name.empty() ? result.name : std::string{gltf_mesh.name.begin(), gltf_mesh.name.end()});
        result.mesh_name = name.first->second;
      }
    }

    const auto index = static_cast<std::int32_t>(hierarchy.nodes.size());
    hierarchy.nodes.push_back(std::move(result));

    for (const auto child : node.children) {
      self(self, child, index);
    }
  };

  for (const auto root : scene.nodeIndices) {
    visit(visit, root, -1);
  }

  if (is_skinned || !has_geometry) {
    return std::nullopt;
  }

  const auto order = scene_node_order(gltf);

  for (auto animation_index = std::size_t{0u}; animation_index < gltf.animations.size(); ++animation_index) {
    const auto& gltf_animation = gltf.animations[animation_index];

    if (!options.included_animations.empty() && std::ranges::find(options.included_animations, animation_index) == options.included_animations.end()) {
      continue;
    }

    const auto drives = std::ranges::any_of(gltf_animation.channels, [&](const fastgltf::AnimationChannel& channel) {
      return drives_node(gltf_animation, channel) && std::ranges::find(order, channel.nodeIndex.value()) != order.end();
    });

    if (drives) {
      hierarchy.clips.push_back(model_clip{gltf_animation.name.empty() ? fmt::format("clip_{}", animation_index) : std::string{gltf_animation.name.begin(), gltf_animation.name.end()}, derive_animation_clip_uuid(id, animation_index)});
    }
  }

  return hierarchy;
}

auto asset_cooker::cook_model_parts(const std::filesystem::path& source, const math::uuid& id, const mesh_import_options& options) -> bool {
  const auto marker = cooked_path(derive_model_parts_uuid(id), ".sbxprt");

  // Judged stale by this file, so it is written even when the model has no parts to cook. It lists the node clips cooked alongside, one "id<tab>name" line each.
  auto clips = std::vector<model_clip>{};

  const auto write_marker = [&]() -> bool {
    return write_clip_record(marker, "parts", clips);
  };

  if (options.flatten || !options.included_primitives.empty()) {
    return write_marker();
  }

  auto data = fastgltf::GltfDataBuffer::FromPath(source);

  if (data.error() != fastgltf::Error::None) {
    utility::logger<"assets">::warn("Cook: could not open mesh '{}'", source.generic_string());
    return false;
  }

  auto parser = fastgltf::Parser{fastgltf::Extensions::KHR_materials_emissive_strength | fastgltf::Extensions::KHR_materials_ior};

  auto loaded = parser.loadGltf(data.get(), source.parent_path(), fastgltf::Options::LoadExternalBuffers | fastgltf::Options::GenerateMeshIndices);

  if (loaded.error() != fastgltf::Error::None) {
    utility::logger<"assets">::warn("Cook: could not parse mesh '{}'", source.generic_string());
    return false;
  }

  const auto& gltf = loaded.get();

  if (gltf.scenes.empty()) {
    return write_marker();
  }

  // The meshes the default scene draws, and whether any is skinned; a skinned model stays one mesh with its skeleton.
  const auto embedded = embedded_lods{gltf};
  auto mesh_indices = std::vector<std::size_t>{};
  auto is_skinned = false;

  fastgltf::iterateSceneNodes(gltf, gltf.defaultScene.value_or(std::size_t{0}), fastgltf::math::fmat4x4{}, [&](const fastgltf::Node& node, const fastgltf::math::fmat4x4&) {
    if (!node.meshIndex.has_value()) {
      return;
    }

    is_skinned = is_skinned || node.skinIndex.has_value();

    if (!embedded.is_coarser(node.meshIndex.value()) && std::ranges::find(mesh_indices, node.meshIndex.value()) == mesh_indices.end()) {
      mesh_indices.push_back(node.meshIndex.value());
    }
  });

  if (is_skinned || mesh_indices.empty()) {
    return write_marker();
  }

  // Materials are cooked under the model's id, so a part's submeshes name the same materials the model's own mesh does.
  const auto materials = _cook_gltf_materials(source, id);

  if (!materials.has_value()) {
    return false;
  }

  const auto material_uuid_for = [&](fastgltf::Optional<std::size_t> index) -> math::uuid {
    if (index.has_value() && index.value() < materials->size()) {
      return (*materials)[index.value()];
    }

    return math::uuid::nil();
  };

  // Pivots are kept: a part is in its glTF mesh's own space, and the prefab's node transforms place it.
  const auto identity = fastgltf::math::fmat4x4{};

  const auto authored = authored_lod_set{source, gltf, embedded, options};

  for (const auto mesh_index : mesh_indices) {
    const auto& gltf_mesh = gltf.meshes[mesh_index];

    auto vertices = std::vector<vertex>{};
    auto indices = std::vector<std::uint32_t>{};
    auto submeshes = std::vector<cooked_submesh>{};
    auto mesh_volume = math::volume{};

    for (const auto& primitive : gltf_mesh.primitives) {
      const auto* position = primitive.findAttribute("POSITION");

      if (position == primitive.attributes.end() || !primitive.indicesAccessor.has_value()) {
        continue;
      }

      const auto primitive_index = static_cast<std::size_t>(&primitive - gltf_mesh.primitives.data());

      const auto vertex_start = vertices.size();
      const auto vertex_count = gltf.accessors[position->accessorIndex].count;
      vertices.resize(vertex_start + vertex_count);

      auto submesh_volume = math::volume{};

      const auto attributes = read_primitive_attributes(gltf, primitive, identity, math::quaternion::identity, options.scale_factor, vertices, vertex_start, submesh_volume, mesh_volume);

      const auto& index_accessor = gltf.accessors[primitive.indicesAccessor.value()];
      const auto index_start = indices.size();
      indices.reserve(index_start + index_accessor.count);

      fastgltf::iterateAccessor<std::uint32_t>(gltf, index_accessor, [&](std::uint32_t index) {
        indices.push_back(static_cast<std::uint32_t>(vertex_start) + index);
      });

      if (!attributes.has_normal) {
        _generate_normals(vertices, indices, vertex_start, vertex_count, index_start, index_accessor.count);
      }

      if (!attributes.has_tangent) {
        generate_tangents(vertices, indices, vertex_start, vertex_count, index_start, index_accessor.count);
      }

      // A part is cooked once however many nodes draw it, so its first occurrence names its levels.
      const auto key = authored_primitive_key(gltf, mesh_index, 0u, primitive_index);

      auto lods = authored.provides(key)
        ? authored.append(key, identity, math::quaternion::identity, options.scale_factor, vertices, indices, vertex_start, vertex_count, index_start, index_accessor.count)
        : _optimize_and_generate_lods(vertices, indices, vertex_start, vertex_count, index_start, index_accessor.count, options.generate_lods && options.lods == lod_mode::automatic ? options.lod_count : 0u, options.lod_reduction, options.lod_max_error);

      submeshes.push_back(cooked_submesh{
        static_cast<std::uint32_t>(index_start),
        static_cast<std::uint32_t>(index_accessor.count),
        submesh_volume,
        material_uuid_for(primitive.materialIndex),
        std::move(lods)
      });
    }

    if (submeshes.empty()) {
      continue;
    }

    if (!write_cooked_mesh(cooked_path(derive_part_mesh_uuid(id, mesh_index), ".sbxmsh"), vertices, indices, submeshes, mesh_volume)) {
      return false;
    }
  }

  // Node clips: channels address nodes by position in the hierarchy, which scene_node_order and describe_model_hierarchy agree on.
  const auto order = scene_node_order(gltf);
  auto node_to_index = std::unordered_map<std::size_t, std::uint32_t>{};

  for (auto index = std::size_t{0u}; index < order.size(); ++index) {
    node_to_index.emplace(order[index], static_cast<std::uint32_t>(index));
  }

  for (auto animation_index = std::size_t{0u}; animation_index < gltf.animations.size(); ++animation_index) {
    if (!options.included_animations.empty() && std::ranges::find(options.included_animations, animation_index) == options.included_animations.end()) {
      continue;
    }

    const auto& gltf_animation = gltf.animations[animation_index];

    const auto clip = read_animation_clip(gltf, gltf_animation, animation_index, options.scale_factor, source, [&](std::size_t node_index) -> std::optional<std::pair<std::uint32_t, math::quaternion>> {
      const auto entry = node_to_index.find(node_index);

      if (entry == node_to_index.end()) {
        return std::nullopt;
      }

      return std::pair{entry->second, math::quaternion::identity};
    });

    if (!clip.has_value()) {
      continue;
    }

    const auto clip_id = derive_animation_clip_uuid(id, animation_index);

    if (!_cook_animation_clip(clip_id, *clip)) {
      return false;
    }

    clips.push_back(model_clip{clip->name, clip_id});
  }

  utility::logger<"assets">::debug("Cooked {} part meshes and {} clips of '{}'", mesh_indices.size(), clips.size(), source.generic_string());

  return write_marker();
}

auto asset_cooker::is_lod_source(const std::filesystem::path& source, const mesh_import_options& options) -> bool {
  if (options.role != model_role::automatic) {
    return options.role == model_role::lod_source;
  }

  const auto name = parse_lod_name(source.stem().string());

  return name.has_value() && name->level >= 1u;
}

auto asset_cooker::find_authored_lods(const std::filesystem::path& source) -> std::vector<std::string> {
  auto base = source.stem().string();

  if (base.size() > 5u && base.ends_with("_LOD0")) {
    base.resize(base.size() - 5u);
  }

  auto found = std::vector<std::string>{};

  for (auto level = std::uint32_t{1u}; level <= 4u; ++level) {
    const auto name = fmt::format("{}_LOD{}{}", base, level, source.extension().string());

    if (!std::filesystem::exists(source.parent_path() / name)) {
      break;
    }

    found.push_back(name);
  }

  return found;
}

auto asset_cooker::is_animation_library(const std::filesystem::path& source, const mesh_import_options& options) -> bool {
  if (options.role != model_role::automatic) {
    return options.role == model_role::animation_library;
  }

  auto data = fastgltf::GltfDataBuffer::FromPath(source);

  if (data.error() != fastgltf::Error::None) {
    return false;
  }

  auto parser = fastgltf::Parser{fastgltf::Extensions::KHR_materials_emissive_strength | fastgltf::Extensions::KHR_materials_ior};

  // Structure only: no buffers are read.
  auto loaded = parser.loadGltf(data.get(), source.parent_path(), fastgltf::Options::None);

  return loaded.error() == fastgltf::Error::None && is_library_source(loaded.get(), options);
}

auto asset_cooker::cook_animation_library(const std::filesystem::path& source, const math::uuid& id, const mesh_import_options& options) -> bool {
  auto library = options;
  library.role = model_role::animation_library;

  return _cook_mesh(source, id, cooked_path(id, ".sbxmsh"), library);
}

auto asset_cooker::library_record_path(const math::uuid& library) -> std::filesystem::path {
  return cooked_path(library, ".sbxlib");
}

auto asset_cooker::resolve_model_clips(const math::uuid& model) -> std::vector<model_clip> {
  auto clips = std::vector<model_clip>{};

  auto text = filesystem::read_file(library_record_path(model));

  if (!text.has_value()) {
    text = filesystem::read_file(cooked_path(derive_model_parts_uuid(model), ".sbxprt"));
  }

  if (!text.has_value()) {
    return clips;
  }

  auto stream = std::istringstream{*text};
  auto line = std::string{};

  // The first line is the record's own tag.
  std::getline(stream, line);

  while (std::getline(stream, line)) {
    const auto separator = line.find('\t');

    auto value = std::uint64_t{0u};

    if (separator == std::string::npos || std::from_chars(line.data(), line.data() + separator, value).ec != std::errc{}) {
      continue;
    }

    clips.push_back(model_clip{line.substr(separator + 1u), math::uuid::from_value(value)});
  }

  return clips;
}

auto asset_cooker::_cook_gltf_materials(const std::filesystem::path& source, const math::uuid& id) -> std::optional<std::vector<math::uuid>> {
  auto data = fastgltf::GltfDataBuffer::FromPath(source);

  if (data.error() != fastgltf::Error::None) {
    utility::logger<"assets">::warn("Cook: could not open mesh '{}'", source.generic_string());
    return std::nullopt;
  }

  auto parser = fastgltf::Parser{fastgltf::Extensions::KHR_materials_emissive_strength | fastgltf::Extensions::KHR_materials_ior};

  // Only material and texture records are read, never the buffers.
  auto loaded = parser.loadGltf(data.get(), source.parent_path(), fastgltf::Options::None);

  if (loaded.error() != fastgltf::Error::None) {
    utility::logger<"assets">::warn("Cook: could not parse mesh '{}'", source.generic_string());
    return std::nullopt;
  }

  const auto& gltf = loaded.get();

  // Textures become assets-relative paths, not uuids: asset_manifest is main-thread only, so asset_residency resolves them when finalizing.
  const auto& project = core::engine::project();
  auto assets_files = std::optional<std::unordered_map<std::string, std::filesystem::path>>{};

  const auto texture_path = [&](std::size_t texture_index) -> std::string {
    const auto& gltf_texture = gltf.textures[texture_index];

    if (!gltf_texture.imageIndex.has_value()) {
      return {};
    }

    const auto& image = gltf.images[gltf_texture.imageIndex.value()];

    if (const auto* uri = std::get_if<fastgltf::sources::URI>(&image.data)) {
      const auto absolute = (source.parent_path() / std::filesystem::path{std::string{uri->uri.path()}}).lexically_normal();
      const auto relative = std::filesystem::relative(absolute, project.assets_directory());

      // A texture beside the model is the normal case; one that escapes the assets directory (a shared texture folder the model was exported against) is found by file name instead.
      if (!relative.empty() && *relative.begin() != "..") {
        return relative.generic_string();
      }

      if (!assets_files.has_value()) {
        assets_files.emplace();

        for (const auto& entry : std::filesystem::recursive_directory_iterator{project.assets_directory()}) {
          if (entry.is_regular_file()) {
            assets_files->emplace(entry.path().filename().string(), entry.path());
          }
        }
      }

      if (const auto found = assets_files->find(absolute.filename().string()); found != assets_files->end()) {
        return std::filesystem::relative(found->second, project.assets_directory()).generic_string();
      }

      utility::logger<"assets">::warn("Cook: texture '{}' of mesh '{}' is not in the assets directory", absolute.generic_string(), source.generic_string());
      return {};
    }

    utility::logger<"assets">::warn("Cook: mesh '{}' has a non-file image, using default", source.generic_string());
    return {};
  };

  auto material_uuids = std::vector<math::uuid>{};
  material_uuids.reserve(gltf.materials.size());

  for (const auto& gltf_material : gltf.materials) {
    const auto& pbr = gltf_material.pbrData;

    auto description = material_description{};
    // Extraction names `.material` files after this, so unnamed materials need unique names or they all resolve to the first one extracted.
    description.name = gltf_material.name.empty() ? fmt::format("material_{}", material_uuids.size()) : std::string{gltf_material.name.begin(), gltf_material.name.end()};
    description.base_color_factor = math::color{pbr.baseColorFactor[0], pbr.baseColorFactor[1], pbr.baseColorFactor[2], pbr.baseColorFactor[3]};
    description.emissive_factor = math::vector3{gltf_material.emissiveFactor[0], gltf_material.emissiveFactor[1], gltf_material.emissiveFactor[2]};
    description.metallic_factor = pbr.metallicFactor;
    description.roughness_factor = pbr.roughnessFactor;
    description.alpha = (gltf_material.alphaMode == fastgltf::AlphaMode::Blend) ? alpha_mode::blend : (gltf_material.alphaMode == fastgltf::AlphaMode::Mask) ? alpha_mode::mask : alpha_mode::opaque;
    description.alpha_cutoff = gltf_material.alphaCutoff;
    description.is_double_sided = gltf_material.doubleSided;
    description.normal_scale = gltf_material.normalTexture.has_value() ? gltf_material.normalTexture->scale : 1.0f;
    description.occlusion_strength = gltf_material.occlusionTexture.has_value() ? gltf_material.occlusionTexture->strength : 1.0f;
    description.emissive_strength = gltf_material.emissiveStrength;
    description.ior = gltf_material.ior;

    if (pbr.baseColorTexture.has_value())         description.albedo             = texture_path(pbr.baseColorTexture->textureIndex);
    if (pbr.metallicRoughnessTexture.has_value()) description.metallic_roughness = texture_path(pbr.metallicRoughnessTexture->textureIndex);
    if (gltf_material.normalTexture.has_value())  description.normal             = texture_path(gltf_material.normalTexture->textureIndex);
    if (gltf_material.occlusionTexture.has_value()) description.occlusion        = texture_path(gltf_material.occlusionTexture->textureIndex);
    if (gltf_material.emissiveTexture.has_value()) description.emissive          = texture_path(gltf_material.emissiveTexture->textureIndex);

    // Every embedded material is cooked; asset_residency decides at finalize whether an extracted `.material` supersedes it.
    const auto material_uuid = derive_material_uuid(id, material_uuids.size());

    if (!_cook_material(material_uuid, description)) {
      return std::nullopt;
    }

    material_uuids.push_back(material_uuid);
  }

  return material_uuids;
}

auto asset_cooker::_cook_mesh(const std::filesystem::path& source, const math::uuid& id, const std::filesystem::path& cooked, const mesh_import_options& options) -> bool {
  auto data = fastgltf::GltfDataBuffer::FromPath(source);

  if (data.error() != fastgltf::Error::None) {
    utility::logger<"assets">::warn("Cook: could not open mesh '{}'", source.generic_string());
    return false;
  }

  auto parser = fastgltf::Parser{fastgltf::Extensions::KHR_materials_emissive_strength | fastgltf::Extensions::KHR_materials_ior};

  auto loaded = parser.loadGltf(data.get(), source.parent_path(), fastgltf::Options::LoadExternalBuffers | fastgltf::Options::GenerateMeshIndices);

  if (loaded.error() != fastgltf::Error::None) {
    utility::logger<"assets">::warn("Cook: could not parse mesh '{}'", source.generic_string());
    return false;
  }

  auto& gltf = loaded.get();

  // A library keeps only the skeleton and the clips: no geometry, no materials.
  const auto library = is_library_source(gltf, options);

  auto materials = library ? std::optional<std::vector<math::uuid>>{std::vector<math::uuid>{}} : _cook_gltf_materials(source, id);

  if (!materials.has_value()) {
    return false;
  }

  const auto& material_uuids = *materials;

  const auto material_uuid_for = [&](fastgltf::Optional<std::size_t> index) -> math::uuid {
    if (index.has_value() && index.value() < material_uuids.size()) {
      return material_uuids[index.value()];
    }

    return math::uuid::nil();
  };

  auto vertices = std::vector<vertex>{};
  auto skin_vertices = std::vector<skin_vertex>{};
  auto indices = std::vector<std::uint32_t>{};
  auto submeshes = std::vector<cooked_submesh>{};
  auto mesh_volume = math::volume{};

  // The import rotation turns the whole model about the up axis: vertices, root joints and root joint animation keys, with the inverse bind matrices undoing it for skinned vertices.
  const auto root_rotation = math::quaternion{math::vector3::up, math::angle{math::degree{options.rotation_y}}};
  const auto inverse_root_matrix = math::matrix_cast<math::matrix4x4>(math::quaternion::inverted(root_rotation));

  // One skeleton per mesh: the first skinned node's skin wins, later skins only warn.
  // Skinned vertices stay in the inverse-bind space; placement comes from the joint hierarchy, so node transforms aren't baked in.
  auto joints = std::vector<skeleton::joint>{};
  auto joint_remap = std::vector<std::uint32_t>{}; // skin-local (JOINTS_0) index -> topologically sorted index
  auto primary_skin_index = std::optional<std::size_t>{};
  auto node_to_joint = std::unordered_map<std::size_t, std::size_t>{}; // glTF node index -> joints index

  if (!gltf.scenes.empty()) {
    const auto scene_index = gltf.defaultScene.value_or(std::size_t{0});

    fastgltf::iterateSceneNodes(gltf, scene_index, fastgltf::math::fmat4x4{}, [&](const fastgltf::Node& node, const fastgltf::math::fmat4x4&) {
      if (!node.meshIndex.has_value() || !node.skinIndex.has_value()) {
        return;
      }

      if (!primary_skin_index.has_value()) {
        primary_skin_index = node.skinIndex.value();
      } else if (*primary_skin_index != node.skinIndex.value()) {
        utility::logger<"assets">::warn("Cook: mesh '{}' references multiple skins; only the first is used", source.generic_string());
      }
    });
  }

  // No mesh uses the skin of a library, so its first skin is the skeleton.
  if (library && !primary_skin_index.has_value() && !gltf.skins.empty()) {
    primary_skin_index = std::size_t{0u};
  }

  if (primary_skin_index.has_value()) {
    const auto& skin = gltf.skins[*primary_skin_index];
    const auto joint_count = skin.joints.size();

    auto node_to_skin_local = std::unordered_map<std::size_t, std::uint32_t>{};
    node_to_skin_local.reserve(joint_count);

    for (auto index = std::size_t{0u}; index < joint_count; ++index) {
      node_to_skin_local.emplace(skin.joints[index], static_cast<std::uint32_t>(index));
    }

    auto node_parent = std::unordered_map<std::size_t, std::size_t>{};

    for (auto node_index = std::size_t{0u}; node_index < gltf.nodes.size(); ++node_index) {
      for (const auto child : gltf.nodes[node_index].children) {
        node_parent.emplace(child, node_index);
      }
    }

    // Parent in the original skin.joints order; -1 if the parent isn't a joint of this skin.
    auto skin_local_parent = std::vector<std::int32_t>(joint_count, -1);

    for (auto index = std::size_t{0u}; index < joint_count; ++index) {
      if (const auto parent_entry = node_parent.find(skin.joints[index]); parent_entry != node_parent.end()) {
        if (const auto joint_entry = node_to_skin_local.find(parent_entry->second); joint_entry != node_to_skin_local.end()) {
          skin_local_parent[index] = static_cast<std::int32_t>(joint_entry->second);
        }
      }
    }

    // Parents always have a smaller depth, so a stable sort on depth puts parents before children.
    auto depth = std::vector<std::uint32_t>(joint_count, 0u);

    for (auto index = std::size_t{0u}; index < joint_count; ++index) {
      auto current = skin_local_parent[index];

      while (current >= 0) {
        ++depth[index];
        current = skin_local_parent[static_cast<std::size_t>(current)];
      }
    }

    auto order = std::vector<std::uint32_t>(joint_count);
    std::iota(order.begin(), order.end(), std::uint32_t{0u});
    std::stable_sort(order.begin(), order.end(), [&](std::uint32_t a, std::uint32_t b) { return depth[a] < depth[b]; });

    joint_remap.resize(joint_count);

    for (auto new_index = std::uint32_t{0u}; new_index < joint_count; ++new_index) {
      joint_remap[order[new_index]] = new_index;
    }

    auto inverse_binds = std::vector<fastgltf::math::fmat4x4>(joint_count, fastgltf::math::fmat4x4{});

    if (skin.inverseBindMatrices.has_value()) {
      fastgltf::iterateAccessorWithIndex<fastgltf::math::fmat4x4>(gltf, gltf.accessors[skin.inverseBindMatrices.value()], [&](fastgltf::math::fmat4x4 value, std::size_t index) {
        inverse_binds[index] = value;
      });
    }

    joints.resize(joint_count);

    for (auto old_index = std::size_t{0u}; old_index < joint_count; ++old_index) {
      const auto new_index = joint_remap[old_index];
      const auto node_index = skin.joints[old_index];
      const auto& node = gltf.nodes[node_index];

      node_to_joint.emplace(node_index, new_index);

      auto& joint = joints[new_index];
      joint.name = node.name.empty() ? fmt::format("joint_{}", new_index) : std::string{node.name.begin(), node.name.end()};
      joint.parent_index = (skin_local_parent[old_index] < 0) ? -1 : static_cast<std::int32_t>(joint_remap[static_cast<std::size_t>(skin_local_parent[old_index])]);

      if (const auto* trs = std::get_if<fastgltf::TRS>(&node.transform)) {
        joint.bind_local_translation = math::vector3{trs->translation.x(), trs->translation.y(), trs->translation.z()};
        joint.bind_local_rotation = math::quaternion::wxyz(trs->rotation.w(), trs->rotation.x(), trs->rotation.y(), trs->rotation.z());
        joint.bind_local_scale = math::vector3{trs->scale.x(), trs->scale.y(), trs->scale.z()};
      } else if (const auto* node_matrix = std::get_if<fastgltf::math::fmat4x4>(&node.transform)) {
        auto local = math::matrix4x4::identity;

        for (auto column = std::size_t{0u}; column < 4u; ++column) {
          for (auto row = std::size_t{0u}; row < 4u; ++row) {
            local[column][row] = (*node_matrix)[column][row];
          }
        }

        const auto decomposed = math::decompose(local);
        joint.bind_local_translation = decomposed.position;
        joint.bind_local_rotation = decomposed.rotation;
        joint.bind_local_scale = decomposed.scale;
      }

      const auto& inverse_bind = inverse_binds[old_index];

      for (auto column = std::size_t{0u}; column < 4u; ++column) {
        for (auto row = std::size_t{0u}; row < 4u; ++row) {
          joint.inverse_bind_matrix[column][row] = inverse_bind[column][row];
        }
      }

      // A uniform scale conjugates every joint transform, which scales only the translations.
      joint.bind_local_translation = joint.bind_local_translation * options.scale_factor;

      for (auto row = std::size_t{0u}; row < 3u; ++row) {
        joint.inverse_bind_matrix[3u][row] *= options.scale_factor;
      }

      joint.inverse_bind_matrix = joint.inverse_bind_matrix * inverse_root_matrix;

      if (joint.parent_index < 0) {
        joint.bind_local_translation = root_rotation * joint.bind_local_translation;
        joint.bind_local_rotation = root_rotation * joint.bind_local_rotation;
      }
    }
  }

  const auto has_skin_data = options.import_skeleton && !joints.empty();

  // Each joint's bind-pose position in mesh space (the inverse of its inverse bind matrix), for joint-aware LOD simplification.
  auto joint_positions = std::vector<math::vector3>{};
  joint_positions.reserve(joints.size());

  for (const auto& joint : joints) {
    joint_positions.push_back(math::vector3{math::matrix4x4::inverted_affine(joint.inverse_bind_matrix)[3]});
  }

  // The Nth primitive overall is what included_primitives indexes, so this increments once per primitive, matching inspect_mesh_source.
  auto global_primitive_index = std::size_t{0u};

  // Hand-made levels are laid over the same node transforms as the full detail mesh; a skinned mesh has no such pairing and keeps generated levels.
  if (has_skin_data && options.lods == lod_mode::manual) {
    utility::logger<"assets">::warn("Cook: '{}' is skinned, so its authored LODs are ignored and levels are generated", source.generic_string());
  }

  const auto embedded = embedded_lods{gltf};

  if (has_skin_data && !embedded.levels().empty()) {
    utility::logger<"assets">::warn("Cook: '{}' is skinned, so the coarser levels in it are ignored and levels are generated", source.generic_string());
  }

  const auto authored = (library || has_skin_data) ? authored_lod_set{} : authored_lod_set{source, gltf, embedded, options};
  auto authored_occurrences = std::unordered_map<std::size_t, std::size_t>{};

  const auto append = [&](const fastgltf::Mesh& gltf_mesh, const fastgltf::math::fmat4x4& world, bool is_skinned) {
    const auto mesh_index = static_cast<std::size_t>(&gltf_mesh - gltf.meshes.data());

    // Drawn only as a level of its full detail mesh. Not counted in global_primitive_index either, like in inspect_mesh_source.
    if (embedded.is_coarser(mesh_index)) {
      return;
    }

    const auto occurrence = authored_occurrences[mesh_index]++;

    for (const auto& primitive : gltf_mesh.primitives) {
      const auto primitive_index = static_cast<std::size_t>(&primitive - gltf_mesh.primitives.data());
      const auto this_primitive_index = global_primitive_index++;

      if (!options.included_primitives.empty() && std::ranges::find(options.included_primitives, this_primitive_index) == options.included_primitives.end()) {
        continue;
      }

      const auto* position = primitive.findAttribute("POSITION");

      if (position == primitive.attributes.end()) {
        continue;
      }

      const auto vertex_start = vertices.size();

      const auto& position_accessor = gltf.accessors[position->accessorIndex];
      vertices.resize(vertex_start + position_accessor.count);

      // skin_vertices stays parallel to vertices; static primitives in a skinned file bind rigidly to joints[0].
      if (has_skin_data) {
        skin_vertices.resize(vertex_start + position_accessor.count, skin_vertex{{0u, 0u, 0u, 0u}, math::vector4{1.0f, 0.0f, 0.0f, 0.0f}});
      }

      auto submesh_volume = math::volume{};

      const auto attributes = read_primitive_attributes(gltf, primitive, world, root_rotation, options.scale_factor, vertices, vertex_start, submesh_volume, mesh_volume);
      const auto has_explicit_normal = attributes.has_normal;
      const auto has_explicit_tangent = attributes.has_tangent;

      if (is_skinned) {
        const auto* joints0 = primitive.findAttribute("JOINTS_0");
        const auto* weights0 = primitive.findAttribute("WEIGHTS_0");

        if (joints0 != primitive.attributes.end()) {
          fastgltf::iterateAccessorWithIndex<fastgltf::math::u32vec4>(gltf, gltf.accessors[joints0->accessorIndex], [&](fastgltf::math::u32vec4 value, std::size_t index) {
            auto& current = skin_vertices[vertex_start + index];

            for (auto component = std::size_t{0u}; component < 4u; ++component) {
              const auto skin_local = value[component];
              current.joint_indices[component] = (skin_local < joint_remap.size()) ? joint_remap[skin_local] : std::uint32_t{0u};
            }
          });
        }

        if (weights0 != primitive.attributes.end()) {
          fastgltf::iterateAccessorWithIndex<fastgltf::math::fvec4>(gltf, gltf.accessors[weights0->accessorIndex], [&](fastgltf::math::fvec4 value, std::size_t index) {
            const auto sum = value[0] + value[1] + value[2] + value[3];
            const auto inverse_sum = (sum > 0.0f) ? (1.0f / sum) : 0.0f;

            skin_vertices[vertex_start + index].weights = math::vector4{value[0] * inverse_sum, value[1] * inverse_sum, value[2] * inverse_sum, value[3] * inverse_sum};
          });
        }
      }

      if (!primitive.indicesAccessor.has_value()) {
        continue;
      }

      const auto& index_accessor = gltf.accessors[primitive.indicesAccessor.value()];
      const auto index_start = indices.size();
      indices.reserve(index_start + index_accessor.count);

      fastgltf::iterateAccessor<std::uint32_t>(gltf, index_accessor, [&](std::uint32_t index) {
        indices.push_back(static_cast<std::uint32_t>(vertex_start) + index);
      });

      // Positions are already in world space, so generated normals need no transform.
      if (!has_explicit_normal) {
        _generate_normals(vertices, indices, vertex_start, position_accessor.count, index_start, index_accessor.count);
      }

      if (!has_explicit_tangent) {
        generate_tangents(vertices, indices, vertex_start, position_accessor.count, index_start, index_accessor.count);
      }

      const auto key = authored_primitive_key(gltf, mesh_index, occurrence, primitive_index);

      auto lods = authored.provides(key)
        ? authored.append(key, world, root_rotation, options.scale_factor, vertices, indices, vertex_start, position_accessor.count, index_start, index_accessor.count)
        : _optimize_and_generate_lods(vertices, indices, vertex_start, position_accessor.count, index_start, index_accessor.count, options.generate_lods && (options.lods == lod_mode::automatic || has_skin_data) ? options.lod_count : 0u, options.lod_reduction, options.lod_max_error, has_skin_data ? &skin_vertices : nullptr, has_skin_data ? std::span<const math::vector3>{joint_positions} : std::span<const math::vector3>{});

      submeshes.push_back(cooked_submesh{
        static_cast<std::uint32_t>(index_start),
        static_cast<std::uint32_t>(index_accessor.count),
        submesh_volume,
        material_uuid_for(primitive.materialIndex),
        std::move(lods)
      });
    }
  };

  if (!gltf.scenes.empty() && !library) {
    const auto scene_index = gltf.defaultScene.value_or(std::size_t{0});

    fastgltf::iterateSceneNodes(gltf, scene_index, fastgltf::math::fmat4x4{}, [&](const fastgltf::Node& node, const fastgltf::math::fmat4x4& world) {
      if (!node.meshIndex.has_value()) {
        return;
      }

      const auto is_skinned = has_skin_data && node.skinIndex.has_value() && node.skinIndex.value() == *primary_skin_index;

      append(gltf.meshes[node.meshIndex.value()], is_skinned ? fastgltf::math::fmat4x4{} : world, is_skinned);
    });
  } else if (!library) {
    for (const auto& gltf_mesh : gltf.meshes) {
      append(gltf_mesh, fastgltf::math::fmat4x4{}, false);
    }
  }

  if (!library && (vertices.empty() || indices.empty())) {
    utility::logger<"assets">::warn("Cook: mesh '{}' has no drawable geometry", source.generic_string());
    return false;
  }

  auto animation_clip_original_indices = std::vector<std::uint32_t>{};
  auto library_clips = std::vector<model_clip>{};

  if (has_skin_data) {
    if (!_cook_skeleton(derive_skeleton_uuid(id), joints)) {
      return false;
    }

    for (auto gltf_animation_index = std::size_t{0u}; gltf_animation_index < gltf.animations.size(); ++gltf_animation_index) {
      // included_animations selects by original glTF index, which derive_animation_clip_uuid relies on staying stable.
      if (!options.included_animations.empty() && std::ranges::find(options.included_animations, gltf_animation_index) == options.included_animations.end()) {
        continue;
      }

      const auto& gltf_animation = gltf.animations[gltf_animation_index];

      const auto clip = read_animation_clip(gltf, gltf_animation, gltf_animation_index, options.scale_factor, source, [&](std::size_t node_index) -> std::optional<std::pair<std::uint32_t, math::quaternion>> {
        const auto joint_entry = node_to_joint.find(node_index);

        if (joint_entry == node_to_joint.end()) {
          return std::nullopt; // not one of this skin's joints
        }

        return std::pair{static_cast<std::uint32_t>(joint_entry->second), joints[joint_entry->second].parent_index < 0 ? root_rotation : math::quaternion::identity};
      });

      if (!clip.has_value()) {
        continue;
      }

      const auto& clip_data = *clip;

      const auto clip_id = derive_animation_clip_uuid(id, static_cast<std::uint32_t>(gltf_animation_index));

      if (!_cook_animation_clip(clip_id, clip_data)) {
        return false;
      }

      animation_clip_original_indices.push_back(static_cast<std::uint32_t>(gltf_animation_index));
      library_clips.push_back(model_clip{clip_data.name, clip_id});
    }
  }

  if (library) {
    if (!has_skin_data) {
      utility::logger<"assets">::warn("Cook: animation library '{}' has no skin to take clips from", source.generic_string());
      return false;
    }

    utility::logger<"assets">::debug("Cooked animation library '{}' ({} joints, {} clips)", source.generic_string(), joints.size(), library_clips.size());

    return write_clip_record(library_record_path(id), "library", library_clips);
  }

  auto error = std::error_code{};
  std::filesystem::create_directories(cooked.parent_path(), error);

  auto out = std::ofstream{cooked, std::ios::binary};

  if (!out) {
    utility::logger<"assets">::warn("Cook: could not write '{}'", cooked.generic_string());
    return false;
  }

  // meshopt-compressed on disk; decoded transparently by _load_cooked_mesh.
  auto encoded_vertices = std::vector<unsigned char>(meshopt_encodeVertexBufferBound(vertices.size(), sizeof(vertex)));
  const auto vertex_data_size = meshopt_encodeVertexBuffer(encoded_vertices.data(), encoded_vertices.size(), vertices.data(), vertices.size(), sizeof(vertex));
  encoded_vertices.resize(vertex_data_size);

  auto encoded_indices = std::vector<unsigned char>(meshopt_encodeIndexBufferBound(indices.size(), vertices.size()));
  const auto index_data_size = meshopt_encodeIndexBuffer(encoded_indices.data(), encoded_indices.size(), indices.data(), indices.size());
  encoded_indices.resize(index_data_size);

  auto header = mesh_file_header{};
  header.magic = mesh_magic;
  header.version = mesh_cook_version;
  header.vertex_count = static_cast<std::uint32_t>(vertices.size());
  header.index_count = static_cast<std::uint32_t>(indices.size());
  header.submesh_count = static_cast<std::uint32_t>(submeshes.size());
  header.bounds_min[0] = mesh_volume.min().x();
  header.bounds_min[1] = mesh_volume.min().y();
  header.bounds_min[2] = mesh_volume.min().z();
  header.bounds_max[0] = mesh_volume.max().x();
  header.bounds_max[1] = mesh_volume.max().y();
  header.bounds_max[2] = mesh_volume.max().z();
  header.vertex_data_size = static_cast<std::uint32_t>(vertex_data_size);
  header.index_data_size = static_cast<std::uint32_t>(index_data_size);
  header.flags = has_skin_data ? mesh_flag_has_skin_data : 0u;
  header.skin_vertex_data_size = static_cast<std::uint32_t>(skin_vertices.size() * sizeof(skin_vertex));
  header.animation_clip_count = static_cast<std::uint32_t>(animation_clip_original_indices.size());

  out.write(reinterpret_cast<const char*>(&header), sizeof(header));
  out.write(reinterpret_cast<const char*>(encoded_vertices.data()), static_cast<std::streamsize>(vertex_data_size));
  out.write(reinterpret_cast<const char*>(encoded_indices.data()), static_cast<std::streamsize>(index_data_size));

  // Raw: meshopt's vertex codec targets quantizable floats, not packed joint indices.
  if (has_skin_data) {
    out.write(reinterpret_cast<const char*>(skin_vertices.data()), static_cast<std::streamsize>(header.skin_vertex_data_size));
  }

  for (const auto& submesh : submeshes) {
    auto record = submesh_file_record{};
    record.index_offset = submesh.index_offset;
    record.index_count = submesh.index_count;
    record.bounds_min[0] = submesh.bounds.min().x();
    record.bounds_min[1] = submesh.bounds.min().y();
    record.bounds_min[2] = submesh.bounds.min().z();
    record.bounds_max[0] = submesh.bounds.max().x();
    record.bounds_max[1] = submesh.bounds.max().y();
    record.bounds_max[2] = submesh.bounds.max().z();
    record.material_uuid = submesh.material.value();
    record.lod_count = static_cast<std::uint32_t>(submesh.lods.size());

    out.write(reinterpret_cast<const char*>(&record), sizeof(record));

    for (const auto& lod : submesh.lods) {
      auto lod_record = submesh_lod_record{lod.index_offset, lod.index_count, lod.error};
      out.write(reinterpret_cast<const char*>(&lod_record), sizeof(lod_record));
    }
  }

  // The original glTF index of each clip; derive_animation_clip_uuid needs it on every load.
  if (!animation_clip_original_indices.empty()) {
    out.write(reinterpret_cast<const char*>(animation_clip_original_indices.data()), static_cast<std::streamsize>(animation_clip_original_indices.size() * sizeof(std::uint32_t)));
  }

  if (has_skin_data) {
    utility::logger<"assets">::debug("Cooked mesh '{}' -> '{}' ({} joints, {} animation clips)", source.generic_string(), cooked.generic_string(), joints.size(), animation_clip_original_indices.size());
  } else {
    utility::logger<"assets">::debug("Cooked mesh '{}' -> '{}'", source.generic_string(), cooked.generic_string());
  }

  return true;
}

auto asset_cooker::is_cooked_mesh_current(const std::filesystem::path& cooked) -> bool {
  auto in = filesystem::input_file{cooked};

  auto header = mesh_file_header{};
  in.read(reinterpret_cast<char*>(&header), sizeof(header));

  return in && header.magic == mesh_magic && header.version == mesh_cook_version;
}

auto asset_cooker::_load_cooked_mesh(const std::filesystem::path& cooked, std::vector<vertex>& vertices, std::vector<std::uint32_t>& indices, std::vector<cooked_submesh>& submeshes, math::volume& bounds, std::vector<skin_vertex>& skin_vertices, std::vector<std::uint32_t>& animation_clip_original_indices) -> bool {
  auto in = filesystem::input_file{cooked};

  if (!in) {
    return false;
  }

  auto header = mesh_file_header{};
  in.read(reinterpret_cast<char*>(&header), sizeof(header));

  if (!in || header.magic != mesh_magic || header.version != mesh_cook_version) {
    return false; // missing, corrupt or stale: the caller recooks
  }

  auto encoded_vertices = std::vector<unsigned char>(header.vertex_data_size);
  in.read(reinterpret_cast<char*>(encoded_vertices.data()), static_cast<std::streamsize>(header.vertex_data_size));

  vertices.resize(header.vertex_count);

  if (!in || meshopt_decodeVertexBuffer(vertices.data(), header.vertex_count, sizeof(vertex), encoded_vertices.data(), encoded_vertices.size()) != 0) {
    return false; // corrupt or truncated: the caller recooks
  }

  auto encoded_indices = std::vector<unsigned char>(header.index_data_size);
  in.read(reinterpret_cast<char*>(encoded_indices.data()), static_cast<std::streamsize>(header.index_data_size));

  indices.resize(header.index_count);

  if (!in || meshopt_decodeIndexBuffer(indices.data(), header.index_count, sizeof(std::uint32_t), encoded_indices.data(), encoded_indices.size()) != 0) {
    return false;
  }

  // Raw, right after the index data, in _cook_mesh's write order.
  skin_vertices.clear();

  if ((header.flags & mesh_flag_has_skin_data) != 0u) {
    skin_vertices.resize(header.vertex_count);
    in.read(reinterpret_cast<char*>(skin_vertices.data()), static_cast<std::streamsize>(header.skin_vertex_data_size));

    if (!in) {
      return false;
    }
  }

  submeshes.clear();
  submeshes.reserve(header.submesh_count);

  for (auto i = std::uint32_t{0u}; i < header.submesh_count; ++i) {
    auto record = submesh_file_record{};
    in.read(reinterpret_cast<char*>(&record), sizeof(record));

    if (!in) {
      return false;
    }

    auto lods = std::vector<mesh_lod>{};
    lods.reserve(record.lod_count);

    for (auto l = std::uint32_t{0u}; l < record.lod_count; ++l) {
      auto lod_record = submesh_lod_record{};
      in.read(reinterpret_cast<char*>(&lod_record), sizeof(lod_record));

      if (!in) {
        return false;
      }

      lods.push_back(mesh_lod{lod_record.index_offset, lod_record.index_count, lod_record.error});
    }

    submeshes.push_back(cooked_submesh{
      record.index_offset,
      record.index_count,
      math::volume{math::vector3{record.bounds_min[0], record.bounds_min[1], record.bounds_min[2]}, math::vector3{record.bounds_max[0], record.bounds_max[1], record.bounds_max[2]}},
      math::uuid::from_value(record.material_uuid),
      std::move(lods)
    });
  }

  if (!in) {
    return false;
  }

  bounds = math::volume{math::vector3{header.bounds_min[0], header.bounds_min[1], header.bounds_min[2]}, math::vector3{header.bounds_max[0], header.bounds_max[1], header.bounds_max[2]}};

  animation_clip_original_indices.clear();
  animation_clip_original_indices.resize(header.animation_clip_count);

  if (header.animation_clip_count > 0u) {
    in.read(reinterpret_cast<char*>(animation_clip_original_indices.data()), static_cast<std::streamsize>(header.animation_clip_count) * static_cast<std::streamsize>(sizeof(std::uint32_t)));

    if (!in) {
      return false;
    }
  }

  return true;
}

auto asset_cooker::write_cooked_mesh(const std::filesystem::path& cooked, const std::vector<vertex>& vertices, const std::vector<std::uint32_t>& indices, const std::vector<cooked_submesh>& submeshes, const math::volume& bounds) -> bool {
  auto error = std::error_code{};
  std::filesystem::create_directories(cooked.parent_path(), error);

  auto out = std::ofstream{cooked, std::ios::binary};

  if (!out) {
    utility::logger<"assets">::warn("Cook: could not write '{}'", cooked.generic_string());
    return false;
  }

  auto encoded_vertices = std::vector<unsigned char>(meshopt_encodeVertexBufferBound(vertices.size(), sizeof(vertex)));
  const auto vertex_data_size = meshopt_encodeVertexBuffer(encoded_vertices.data(), encoded_vertices.size(), vertices.data(), vertices.size(), sizeof(vertex));
  encoded_vertices.resize(vertex_data_size);

  auto encoded_indices = std::vector<unsigned char>(meshopt_encodeIndexBufferBound(indices.size(), vertices.size()));
  const auto index_data_size = meshopt_encodeIndexBuffer(encoded_indices.data(), encoded_indices.size(), indices.data(), indices.size());
  encoded_indices.resize(index_data_size);

  auto header = mesh_file_header{};
  header.magic = mesh_magic;
  header.version = mesh_cook_version;
  header.vertex_count = static_cast<std::uint32_t>(vertices.size());
  header.index_count = static_cast<std::uint32_t>(indices.size());
  header.submesh_count = static_cast<std::uint32_t>(submeshes.size());
  header.bounds_min[0] = bounds.min().x();
  header.bounds_min[1] = bounds.min().y();
  header.bounds_min[2] = bounds.min().z();
  header.bounds_max[0] = bounds.max().x();
  header.bounds_max[1] = bounds.max().y();
  header.bounds_max[2] = bounds.max().z();
  header.vertex_data_size = static_cast<std::uint32_t>(vertex_data_size);
  header.index_data_size = static_cast<std::uint32_t>(index_data_size);
  header.flags = 0u;
  header.skin_vertex_data_size = 0u;
  header.animation_clip_count = 0u;

  out.write(reinterpret_cast<const char*>(&header), sizeof(header));
  out.write(reinterpret_cast<const char*>(encoded_vertices.data()), static_cast<std::streamsize>(vertex_data_size));
  out.write(reinterpret_cast<const char*>(encoded_indices.data()), static_cast<std::streamsize>(index_data_size));

  for (const auto& submesh : submeshes) {
    auto record = submesh_file_record{};
    record.index_offset = submesh.index_offset;
    record.index_count = submesh.index_count;
    record.bounds_min[0] = submesh.bounds.min().x();
    record.bounds_min[1] = submesh.bounds.min().y();
    record.bounds_min[2] = submesh.bounds.min().z();
    record.bounds_max[0] = submesh.bounds.max().x();
    record.bounds_max[1] = submesh.bounds.max().y();
    record.bounds_max[2] = submesh.bounds.max().z();
    record.material_uuid = submesh.material.value();
    record.lod_count = static_cast<std::uint32_t>(submesh.lods.size());

    out.write(reinterpret_cast<const char*>(&record), sizeof(record));

    for (const auto& lod : submesh.lods) {
      auto lod_record = submesh_lod_record{lod.index_offset, lod.index_count, lod.error};
      out.write(reinterpret_cast<const char*>(&lod_record), sizeof(lod_record));
    }
  }

  utility::logger<"assets">::debug("Wrote generated mesh '{}'", cooked.generic_string());

  return true;
}


} // namespace sbx::assets
