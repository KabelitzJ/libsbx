// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_SCENES_COMPONENTS_HPP_
#define LIBSBX_SCENES_COMPONENTS_HPP_

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include <libsbx/math/color.hpp>
#include <libsbx/math/matrix_cast.hpp>
#include <libsbx/math/matrix4x4.hpp>
#include <libsbx/math/quaternion.hpp>
#include <libsbx/math/uuid.hpp>
#include <libsbx/math/vector2.hpp>
#include <libsbx/math/vector3.hpp>
#include <libsbx/math/vector4.hpp>

#include <libsbx/ecs/entity.hpp>

#include <libsbx/utility/hashed_string.hpp>

#include <libsbx/reflection/annotations.hpp>

#include <libsbx/assets/material.hpp>

#include <libsbx/scenes/annotations.hpp>
#include <libsbx/scenes/post_process.hpp>
#include <libsbx/scenes/instance_buffer.hpp>
#include <libsbx/assets/mesh.hpp>
#include <libsbx/assets/texture2d.hpp>
#include <libsbx/assets/environment_map.hpp>
#include <libsbx/assets/audio_clip.hpp>
#include <libsbx/assets/skeleton.hpp>
#include <libsbx/assets/animation_clip.hpp>
#include <libsbx/assets/animation_graph.hpp>
#include <libsbx/assets/prefab.hpp>


namespace sbx::scenes {

/**
 * @brief A transform's matrix together with its inverse.
 */
struct transform_matrices {
  math::matrix4x4 matrix;
  math::matrix4x4 inverse;
}; // struct transform_matrices

/**
 * @brief The authored transform of a node, relative to its parent.
 *
 * Derived into world_transform each frame by @ref scene::update.
 */
struct local_transform {

  math::vector3 position{0.0f, 0.0f, 0.0f};
  math::quaternion rotation{math::quaternion::identity};
  math::vector3 scale{1.0f, 1.0f, 1.0f};

  [[nodiscard]] auto matrix() const -> math::matrix4x4 {
    return _matrix(math::matrix_cast<math::matrix4x4>(rotation));
  }

  /**
   * @brief matrix() together with its inverse, converting the rotation to a matrix only once.
   *
   * The inverse is built from the parts (scale⁻¹ · rotationᵀ · translation⁻¹) instead of a general 4×4 inverse. A zero scale axis has no inverse; it maps to zero instead of infinity.
   *
   * @return The matrix and its inverse.
   */
  [[nodiscard]] auto matrices() const -> transform_matrices {
    const auto rotation_matrix = math::matrix_cast<math::matrix4x4>(rotation);

    auto inverse = math::matrix4x4::identity;

    for (auto row = std::size_t{0u}; row < 3u; ++row) {
      const auto inverse_scale = scale[row] != 0.0f ? 1.0f / scale[row] : 0.0f;

      for (auto column = std::size_t{0u}; column < 3u; ++column) {
        inverse[column][row] = rotation_matrix[row][column] * inverse_scale;
      }
    }

    for (auto row = std::size_t{0u}; row < 3u; ++row) {
      inverse[3][row] = -(inverse[0][row] * position.x() + inverse[1][row] * position.y() + inverse[2][row] * position.z());
    }

    return transform_matrices{_matrix(rotation_matrix), inverse};
  }

  [[nodiscard]] auto right() const -> math::vector3 {
    return rotation * math::vector3{1.0f, 0.0f, 0.0f};
  }

  [[nodiscard]] auto up() const -> math::vector3 {
    return rotation * math::vector3{0.0f, 1.0f, 0.0f};
  }

  [[nodiscard]] auto forward() const -> math::vector3 {
    return rotation * math::vector3{0.0f, 0.0f, -1.0f};
  }

private:

  /**
   * @brief Builds matrix() from an already converted rotation matrix: rotation columns scaled per axis, position as the translation.
   *
   * @param rotation_matrix The rotation as a matrix.
   *
   * @return The transform's matrix.
   */
  [[nodiscard]] auto _matrix(math::matrix4x4 rotation_matrix) const -> math::matrix4x4 {
    for (auto axis = std::size_t{0u}; axis < 3u; ++axis) {
      rotation_matrix[axis] *= scale[axis];
    }

    rotation_matrix[3] = math::vector4{position, 1.0f};

    return rotation_matrix;
  }

}; // struct local_transform

/**
 * @brief Whether two local transforms are exactly the same.
 *
 * Callers compare against the values a result was last built from, so any change at all is picked up.
 *
 * @param lhs One transform.
 * @param rhs The other transform.
 *
 * @return Whether position, rotation and scale are equal.
 */
[[nodiscard]] inline auto is_same_local_transform(const local_transform& lhs, const local_transform& rhs) -> bool {
  return lhs.position == rhs.position && lhs.rotation == rhs.rotation && lhs.scale == rhs.scale;
}

/**
 * @brief Cached world matrix and its inverse, written by scene::update() only when the node's local transform, its parent or an ancestor changed.
 */
struct world_transform {
  math::matrix4x4 matrix{math::matrix4x4::identity};
  math::matrix4x4 inverse{math::matrix4x4::identity};
  std::uint32_t version{0u}; // bumped on every recompute, so a consumer can tell whether the node moved since it last looked
  local_transform local{}; // the local transform and parent this was last built from
  ecs::entity parent{ecs::null_entity};
}; // struct world_transform

struct relationship {
  ecs::entity parent{ecs::null_entity};
  std::vector<ecs::entity> children{};
}; // struct relationship

/**
 * @brief Marks a node as inactive -- absence of this component means active, the same
 * add/remove-a-tag convention @ref scenes::node::set_active uses (driven by the C# Node.SetActive
 * binding). Every query that should skip a disabled node/subtree excludes this component rather
 * than checking a bool field, so adding a system that needs to respect active state is just
 * adding `ecs::exclude<inactive>` to its own scene::query call.
 */
struct inactive {}; // struct inactive

/** @brief The persistent scene (DontDestroyOnLoad): survives single-mode loads. */
inline constexpr auto persistent_scene_handle = std::uint32_t{0u};

/**
 * @brief Which loaded scene a top-level node belongs to (a scenes_module handle). Descendants belong to their top-level ancestor's scene;
 * a tag on a nested node is ignored. All loaded scenes share one world, like Unity's.
 */
struct scene_membership {
  std::uint32_t handle{1u};
}; // struct scene_membership

struct id final : math::uuid {

  using base_type = math::uuid;

  id()
  : base_type{} { }

  id(const base_type& base)
  : base_type{base} { }

}; // class id

template<typename Char>
struct basic_tag final : utility::basic_hashed_string<Char> {

  using base_type = utility::basic_hashed_string<Char>;

  template<typename... Args>
  basic_tag(Args&&... args)
  : base_type{std::forward<Args>(args)...} { }

}; // class tag

using tag = basic_tag<char>;

/**
 * @brief Which of the project's 32 named layers (see core::project::layers) a node belongs to.
 * Always present -- every node gets one at creation (see scene::_create_node), defaulting to
 * layer 0 ("Default"), the same way every node always has a tag/id.
 */
struct layer {
  std::uint8_t index{0u};
}; // struct layer

/**
 * @brief A 32-bit set of layers, one bit per index -- used to filter physics queries
 * (physics_module::raycast/query_sphere_contacts) and as an inspector/scripting-editable field
 * type. Deliberately not on core::project (which must stay free of a scenes dependency) --
 * project's own layer_collision_matrix works on raw std::uint32_t rows instead.
 */
struct layer_mask {
  std::uint32_t bits{0xFFFFFFFFu}; // default: everything

  [[nodiscard]] static auto none() noexcept -> layer_mask { return layer_mask{0u}; }
  [[nodiscard]] static auto everything() noexcept -> layer_mask { return layer_mask{0xFFFFFFFFu}; }
  [[nodiscard]] static auto only(std::uint8_t layer_index) noexcept -> layer_mask { return layer_mask{std::uint32_t{1u} << layer_index}; }

  [[nodiscard]] auto test(std::uint8_t layer_index) const noexcept -> bool {
    return (bits & (std::uint32_t{1u} << layer_index)) != 0u;
  }

  auto set(std::uint8_t layer_index) noexcept -> void {
    bits |= (std::uint32_t{1u} << layer_index);
  }

  auto clear(std::uint8_t layer_index) noexcept -> void {
    bits &= ~(std::uint32_t{1u} << layer_index);
  }
}; // struct layer_mask

/** @brief How a camera projects the scene onto its image. */
enum class [[=reflection::named]] camera_projection : std::uint8_t {
  perspective,
  orthographic
}; // enum class camera_projection

/** @brief What a camera draws behind the scene. */
enum class [[=reflection::named]] camera_clear_mode : std::uint8_t {
  environment, // the environment's background: its sky, or its background color
  color, // the camera's background_color, lit by the same environment
  transparent // nothing, so lower cameras show through
}; // enum class camera_clear_mode

enum class [[=reflection::named]] camera_render_mode : std::uint8_t {
  every_frame,
  on_demand
}; // enum class camera_render_mode

struct camera {
  camera_projection projection{camera_projection::perspective};
  std::float_t fov_degrees{60.0f}; // vertical, perspective only
  std::float_t orthographic_size{5.0f}; // half the visible height in world units, orthographic only
  std::float_t near_plane{0.1f};
  std::float_t far_plane{1000.0f};
  layer_mask culling_mask{}; // the layers whose nodes this camera draws and takes sun shadows from; lights, and point and spot light shadows, ignore it
  bool render_shadows{true}; // whether this camera renders the sun's shadow cascades
  camera_clear_mode clear_mode{camera_clear_mode::environment};
  math::color background_color{0.05f, 0.05f, 0.08f, 1.0f}; // the background with clear_mode color
  [[=node_reference]] math::uuid environment{}; // a node whose world_environment this camera uses instead of the scene's; nil for the scene's
  std::int32_t priority{0}; // cameras draw to the screen in ascending priority, so a higher one lands on top
  math::vector4 viewport{0.0f, 0.0f, 1.0f, 1.0f}; // the normalized screen rectangle drawn to: x, y from the top left, then width and height
  assets::texture2d_handle target{}; // a render texture drawn into instead of the screen, at its own size; viewport is then ignored
  camera_render_mode render_mode{camera_render_mode::every_frame}; // with a target, on_demand draws only on frames a script asked for with Camera.Render()
  post_process_settings post_process{};
}; // struct camera

/**
 * @brief What a node draws.
 *
 * materials is the sole source of truth for what each submesh renders with — there is no
 * render-time fallback to the mesh's own per-submesh material. See @ref sync_materials_with_mesh.
 */
struct mesh_renderer {
  assets::mesh_handle mesh{};
  std::vector<assets::material_handle> materials{};
  std::float_t lod_bias{1.0f}; // multiplies the mesh's and the project's LOD bias: above 1 keeps detail longer, below 1 switches to coarser levels sooner
  assets::material_handle material_overlay{}; // drawn again over every submesh in the transparent pass, for highlights and hit flashes; give it a blended material, since it draws at full detail over whatever level the mesh shows
}; // struct mesh_renderer

/**
 * @brief One mesh drawn many times in one instanced draw: every submesh of mesh, once per entry of data, each placed relative to this node.
 *
 * Each submesh draws with material if set, else with its own material, like mesh_renderer.
 * Unlike a mesh_renderer per object, there's no node per instance and nothing re-uploaded per frame: the instances sit in their own GPU buffer, and frustum_cull_pass culls them one by one on the GPU (expanding only the visible ones to full transforms).
 * Opaque and alpha-masked materials only; a blended submesh is skipped.
 * data is what's saved and edited; instances, the GPU copy, is rebuilt from it by scene_renderer_module while the render thread is idle. Replace data (never mutate it in place) to change the instances.
 */
struct instanced_mesh_renderer {
  assets::mesh_handle mesh{};
  assets::material_handle material{}; // optional override for every submesh
  assets::texture2d_handle impostor_color{}; // optional color atlas in place of the mesh's own impostor atlas, in the same layout; ignored for a mesh without an impostor
  assets::texture2d_handle impostor_normal{}; // the same for the normal atlas; load it as r8g8b8a8_unorm
  std::float_t lod_bias{1.0f}; // see mesh_renderer::lod_bias
  std::shared_ptr<const std::vector<instance_data>> data{}; // shared by copies (prefab instances, duplicates) until one is replaced
  std::shared_ptr<const instance_buffer> instances{};
  bool owns_mesh{false}; // mesh was built for this component (C# SetGeometry), so replacing it releases it; an asset mesh is shared and never released here
}; // struct instanced_mesh_renderer

/**
 * @brief Fills unset material slots from the mesh's per-submesh materials.
 *
 * Resizes materials to the mesh's submesh count. Never overwrites an already-set slot.
 * No-op if no mesh is assigned.
 */
inline auto sync_materials_with_mesh(mesh_renderer& renderer) -> void {
  if (!renderer.mesh.is_valid()) {
    return;
  }

  const auto& submeshes = renderer.mesh->submeshes();

  if (renderer.materials.size() < submeshes.size()) {
    renderer.materials.resize(submeshes.size());
  }

  for (auto index = std::size_t{0u}; index < submeshes.size(); ++index) {
    if (!renderer.materials[index].is_valid()) {
      renderer.materials[index] = submeshes[index].material;
    }
  }
}

/**
 * @brief A live instance of an assets::animation_graph: which state is currently playing (and, mid-transition, which one it's crossfading into), plus this instance's own parameter values (seeded from the graph's defaults by set_graph, then driven by gameplay or the Inspector).
 *
 * Each graph layer plays in its own animator_layer. State times are normalized (0 to 1 over one cycle of the state's motion), so every clip of a blend tree plays in step.
 * The clips of a state's motion tree are resolved once, by name, against the owning node's mesh_renderer, and cached in leaf order until the state or the graph changes.
 * animation::animation_module advances and samples it once per frame in post_update, together with the skeleton_pose it drives.
 */
/** @brief One graph layer's playback inside an animator: its current state, an in-flight transition, and its weight. */
struct animator_layer {
  std::uint32_t current_state_id{0u};
  std::float_t current_time{0.0f};
  std::vector<assets::animation_clip_handle> current_clips{};

  std::optional<std::uint32_t> transition_target_state_id{};
  std::float_t transition_time{0.0f};
  std::float_t transition_target_time{0.0f};
  std::float_t transition_duration{0.0f};
  std::vector<assets::animation_clip_handle> transition_target_clips{};

  // Whether the state hasn't advanced since it started, so an event at its very first frame still fires.
  bool current_fresh{true};
  bool target_fresh{false};

  // Seeded from the layer's default weight; scripts change it at runtime. Ignored on the base layer.
  std::float_t weight{1.0f};

  // The layer's mask resolved against the animated skeleton, one weight per joint; empty until resolved.
  std::vector<std::float_t> joint_weights{};
}; // struct animator_layer

/**
 * @brief A two-bone limb an animator can bend toward a goal: the end joint (a foot or a hand), its parent (knee, elbow) and grandparent (hip, shoulder).
 *
 * Goals are world-space and set by scripts (Animator.SetIKPosition and friends); they persist until changed. A foot-placement chain plants itself on the ground when no script goal outweighs it.
 */
struct animator_ik_chain {
  std::string name{}; // how scripts refer to it, e.g. "LeftFoot"
  std::string end_joint{};
  bool foot_placement{false};

  // Runtime-only, not persisted.
  math::vector3 target_position{0.0f, 0.0f, 0.0f};
  math::quaternion target_rotation{math::quaternion::identity};
  math::vector3 hint_position{0.0f, 0.0f, 0.0f}; // where the middle joint should point, e.g. in front of the knee
  std::float_t position_weight{0.0f};
  std::float_t rotation_weight{0.0f};
  bool has_hint{false};
  std::array<std::int32_t, 3u> joints{-1, -1, -1}; // root, middle, end; -1 until resolved, -2 when missing
}; // struct animator_ik_chain

/** @brief What an animator keeps doing while no camera sees its mesh. */
enum class [[=reflection::named]] animator_culling_mode : std::uint8_t {
  always_animate, // everything runs, seen or not
  cull_update_transforms, // the state machine, events and root motion keep running, but the pose is not sampled and the skinning matrices stay as they were
  cull_completely // nothing runs: the animation is frozen, and picks up where it stopped when the mesh is seen again
}; // enum class animator_culling_mode

struct animator {
  assets::animation_graph_handle graph{};
  std::vector<std::pair<std::string, assets::animation_parameter_value>> parameters{}; // small N -> linear scan, same convention as static_vector-sized data elsewhere in the engine
  bool playing{true};

  /** @brief What to skip while no camera sees the mesh; only skinned mesh animators are culled. A mesh counts as seen when its bounds, padded by a few metres for limbs and shadows cast into view, touch the frustum of any camera. */
  animator_culling_mode culling_mode{animator_culling_mode::always_animate};

  /** @brief Below this share of the view's height, 0 to 1, that the mesh's bounds cover in the best camera, the pose is only refreshed every reduced_rate_interval frames and looks choppy; the state machine still runs every frame. 0 turns it off. */
  [[=reflection::range(0.0f, 1.0f)]] std::float_t reduced_rate_screen_size{0.0f};

  /** @brief With reduced_rate_screen_size, how many frames pass between pose refreshes; instances are staggered so they do not all refresh on the same frame. */
  std::uint32_t reduced_rate_interval{3u};

  /** @brief Below this share of the view's height the mesh counts as unseen, so culling_mode applies. 0 turns it off. */
  [[=reflection::range(0.0f, 1.0f)]] std::float_t culled_screen_size{0.0f};

  /** @brief Fraction of a cycle, 0 to 1, that each layer's first state starts in, so a squad of identical soldiers does not idle in step. Applied when the layers are created; use animator.set_normalized_time to move a running layer. */
  [[=reflection::range(0.0f, 1.0f)]] std::float_t cycle_offset{0.0f};

  // Root motion: the base layer's root joint motion moves the node (or its character controller) instead of the mesh drifting away from it.
  bool apply_root_motion{false};
  std::string root_motion_joint{}; // empty picks the first joint whose translation the clips animate
  bool bake_vertical_root_motion{true}; // keeps vertical root motion in the pose instead of moving the node up and down
  bool bake_root_rotation{false}; // keeps the root's turning in the pose instead of turning the node

  // IK, applied after the layers and root motion.
  std::vector<animator_ik_chain> ik_chains{};
  std::string look_at_joint{}; // the head; empty for no look-at
  std::uint32_t look_at_spine_joints{2u}; // how many joints above the head share the turn
  std::float_t look_at_clamp{1.2217f}; // radians the head turns at most, about 70 degrees
  std::float_t foot_reach{0.5f}; // how far above and below each foot the ground is searched
  layer_mask foot_ground_layers{}; // what counts as ground; leave the character's own layer out

  // Node animation: the unskinned model whose clips this animator plays on its node's descendants, found through the prefab member ids the model's generated prefab gives them. Nil for the animator of a skinned mesh.
  math::uuid clip_model{math::uuid::nil()};

  // Skinned mesh animators: an animation library whose clips the graph's clip names also resolve against, after the mesh's own. Its skeleton has to name its joints like the mesh's. Nil for none.
  math::uuid clip_library{math::uuid::nil()};

  // Runtime-only, not persisted: the library's clips and skeleton as they stream in, and whether binding gave up on the library (not cooked, or its skeleton does not fit the mesh's).
  std::vector<assets::animation_clip_handle> library_clips{};
  assets::skeleton_handle library_skeleton{};
  bool library_ready{false}; // the skeleton is loaded and fits, so library_clips can be played
  bool library_failed{false};

  // One per graph layer, the base layer first; grown and seeded lazily while the graph streams in.
  std::vector<animator_layer> layers{};

  // Runtime-only, not persisted, node animation only: the model's clips as they stream in.
  std::vector<assets::animation_clip_handle> node_clips{};

  // Runtime-only: one slot per node of the model's hierarchy, up to the last one a clip drives. The id of the node it maps to (nil for one no clip drives), its name and rest pose for layer masks and blending, and the pose evaluated this frame.
  std::vector<math::uuid> node_targets{};
  std::vector<assets::skeleton::joint> node_joints{};
  std::vector<math::vector3> node_translations{};
  std::vector<math::quaternion> node_rotations{};
  std::vector<math::vector3> node_scales{};

  // Runtime-only: whether node_targets matches the current hierarchy, and the frames to wait before looking for the clips again while the model's parts are still cooking.
  bool node_bound{false};
  std::uint32_t node_retry_frames{0u};

  // Runtime-only, not persisted: this frame's root motion in the node's own space (yaw about its up axis), and the resolved root joint (-1 until resolved, or none).
  math::vector3 root_motion_delta_position{0.0f, 0.0f, 0.0f};
  math::quaternion root_motion_delta_rotation{math::quaternion::identity};
  std::int32_t root_motion_joint_index{-1};

  // Runtime-only, not persisted: the look-at goal (world space), the resolved head joint, and the pelvis drop foot placement eases toward.
  math::vector3 look_at_target{0.0f, 0.0f, 0.0f};
  std::float_t look_at_weight{0.0f};
  std::int32_t look_at_joint_index{-1};
  std::float_t foot_pelvis_offset{0.0f};

  /**
   * @brief An IK chain by name.
   *
   * @param name The chain's name.
   *
   * @return The chain, or null.
   */
  [[nodiscard]] auto find_ik_chain(std::string_view name) -> animator_ik_chain* {
    const auto entry = std::ranges::find(ik_chains, name, [](const animator_ik_chain& chain) { return std::string_view{chain.name}; });
    return entry != ik_chains.end() ? &*entry : nullptr;
  }

  // The graph generation the clip and mask caches were resolved against; an edited graph re-resolves them.
  std::uint64_t resolved_generation{0u};

  /**
   * @brief Points this instance at a new graph, resetting to its entry state and reseeding parameters from the graph's own defaults.
   *
   * Clips are re-resolved lazily the next time animation::animation_module evaluates this instance, since that needs the owning node's mesh_renderer.
   *
   * @param new_graph The graph, or an invalid handle to clear it.
   */
  auto set_graph(assets::animation_graph_handle new_graph) -> void {
    graph = std::move(new_graph);
    parameters.clear();

    if (graph.is_valid()) {
      parameters.reserve(graph->parameters().size());

      for (const auto& parameter : graph->parameters()) {
        parameters.emplace_back(parameter.name, parameter.default_value);
      }

    }

    layers.clear();
    resolved_generation = 0u;
    root_motion_joint_index = -1;
  }

  /**
   * @brief Points this instance at an animation library, or none, and plays from the entry state again.
   *
   * The library is cooked and checked against the mesh's skeleton the next time animation::animation_module evaluates this instance.
   *
   * @param library The library's uuid, or nil for none.
   */
  auto set_clip_library(const math::uuid& library) -> void {
    clip_library = library;
    library_clips.clear();
    library_skeleton = assets::skeleton_handle{};
    library_ready = false;
    library_failed = false;
    layers.clear();
    resolved_generation = 0u;
    root_motion_joint_index = -1;
  }

  /**
   * @brief Sets a layer's weight; the base layer's is ignored.
   *
   * @param layer The layer index.
   * @param weight The weight, clamped to [0, 1].
   */
  auto set_layer_weight(std::size_t layer, std::float_t weight) -> void {
    if (layer < layers.size()) {
      layers[layer].weight = std::clamp(weight, 0.0f, 1.0f);
    }
  }

  [[nodiscard]] auto find_parameter(std::string_view name) -> assets::animation_parameter_value* {
    const auto entry = std::ranges::find(parameters, name, [](const auto& pair) { return std::string_view{pair.first}; });
    return (entry != parameters.end()) ? &entry->second : nullptr;
  }

  auto set_float(std::string_view name, std::float_t value) -> void {
    if (auto* found = find_parameter(name)) {
      *found = value;
    }
  }

  auto set_bool(std::string_view name, bool value) -> void {
    if (auto* found = find_parameter(name)) {
      *found = value;
    }
  }

  auto set_int(std::string_view name, std::int32_t value) -> void {
    if (auto* found = find_parameter(name)) {
      *found = value;
    }
  }

  /** @brief Fires a trigger parameter. The evaluator resets it at the end of the first frame in which every layer looked for transitions, whether or not it caused one; while a layer is crossfading it does not look, so the trigger waits for the end of the fade. */
  auto set_trigger(std::string_view name) -> void {
    if (auto* found = find_parameter(name); found != nullptr && std::holds_alternative<assets::animation_trigger>(*found)) {
      std::get<assets::animation_trigger>(*found).set = true;
    }
  }
}; // struct animator

/**
 * @brief The evaluated joint pose of a skinned mesh_renderer, recomputed every frame.
 *
 * animation::animation_module evaluates it in post_update (walking @ref skeleton's topologically sorted joints); scene_renderer_module uploads skinning_matrices into the frame's render_packet::joint_matrices, which skin_pass reads.
 * A skeleton_pose with no animator (or a paused one) is still evaluated, to seed the bind pose.
 */
struct skeleton_pose {
  assets::skeleton_handle skeleton{};
  std::vector<math::matrix4x4> joint_world_matrices{};
  std::vector<math::matrix4x4> skinning_matrices{};

  /** @brief Set by the animation module each frame, runtime only: no camera sees the mesh and its animator culls, so the renderer neither skins nor draws it. Shadows it would cast into view are lost. */
  [[=reflection::skip]] bool unseen{false};
}; // struct skeleton_pose

/**
 * @brief Makes its node follow one joint of the skinned mesh on its parent node, to hold a sword in a hand or a lamp on a belt.
 *
 * The animation module overwrites the node's local transform with the joint's pose every frame, so offset the prop with a child node.
 */
struct bone_attachment {
  std::string joint{}; // the joint's name in the parent's skeleton

  [[=reflection::skip]] std::int32_t joint_index{-1}; // where joint was last found, so the name is only searched for again after it or the skeleton changed
}; // struct bone_attachment

struct directional_light {
  math::color color{1.0f, 1.0f, 1.0f, 1.0f};
  std::float_t intensity{1.0f};
  bool casts_shadows{true};
  std::float_t shadow_distance{75.0f}; // How far from the camera cascaded shadow maps extend.
  std::float_t shadow_depth_bias{1.0f}; // In shadow-map texels.
  std::float_t shadow_normal_bias{1.0f}; // 1.0 = just enough receiver offset to cover the PCF footprint on a flat surface.
  std::float_t shadow_angular_diameter{0.53f}; // Apparent size of the light in degrees (the real sun is ~0.53); drives PCSS penumbra width.
  std::float_t contact_shadow_length{0.0f}; // Screen-space contact shadow ray length in world units; 0 disables them.
}; // struct directional_light

struct point_light {
  math::color color{1.0f, 1.0f, 1.0f, 1.0f};
  std::float_t intensity{25.0f}; // Higher than directional's 1.0: shader applies inverse-square falloff to this, so it needs headroom to still read at a few units' distance.
  std::float_t range{10.0f};
  bool casts_shadows{false}; // Six atlas tiles (one per cube face) while there's room; see spot_light::casts_shadows.
  std::float_t shadow_depth_bias{1.0f}; // See spot_light::shadow_depth_bias.
  std::float_t shadow_normal_bias{1.0f}; // See spot_light::shadow_normal_bias.
  std::uint32_t shadow_resolution{512u}; // Each face's tile side in texels: 256, 512, 1024 or 2048.
  layer_mask shadow_caster_mask{}; // See spot_light::shadow_caster_mask.
}; // struct point_light

struct spot_light {
  math::color color{1.0f, 1.0f, 1.0f, 1.0f};
  std::float_t intensity{25.0f}; // See point_light::intensity.
  std::float_t range{10.0f};
  std::float_t inner_angle{0.4f}; // radians
  std::float_t outer_angle{0.6f}; // radians
  bool casts_shadows{false}; // Rendered into the local shadow atlas while there's room; the most important lights win.
  std::float_t shadow_depth_bias{1.0f}; // In shadow-map texels, along the light direction.
  std::float_t shadow_normal_bias{1.0f}; // 1.0 = just enough receiver offset to cover the PCF footprint on a flat surface.
  std::uint32_t shadow_resolution{512u}; // The atlas tile's side in texels: 256, 512, 1024 or 2048.
  layer_mask shadow_caster_mask{}; // the layers whose objects cast this light's shadows; leave out a carrier's own layer so a lamp it holds isn't blocked by its body
}; // struct spot_light

/**
 * @brief Projects textures onto the opaque surfaces inside its box: the unit cube under the node's world transform, projecting along the node's -Z.
 *
 * Scale the node to size the box. Transparent surfaces don't receive decals.
 */
struct decal {
  assets::texture2d_handle albedo{}; // sRGB, its alpha masks the decal; none projects the color alone
  [[=linear_texture]] assets::texture2d_handle normal{}; // tangent-space normal map, in the decal's X/Y
  math::color color{1.0f, 1.0f, 1.0f, 1.0f}; // multiplies albedo
  std::float_t opacity{1.0f};
  std::float_t normal_strength{1.0f};
  std::float_t angle_fade_start{1.0472f}; // radians between the surface normal and the decal's +Z where fading starts
  std::float_t angle_fade_end{1.3963f}; // radians where the decal is gone
  std::float_t edge_fade{0.1f}; // fraction of the box depth faded out at its near and far faces
  std::int32_t sort_order{0}; // higher draws over lower
}; // struct decal

/** @brief The shape a fog_volume fills, fitted inside its size. */
enum class [[=reflection::named]] fog_volume_shape : std::uint8_t {
  ellipsoid,
  cone, // tip at +Y, base at -Y
  cylinder, // along Y
  box,
  world // the whole volumetric fog range; size and edge fade are ignored
}; // enum class fog_volume_shape

/**
 * @brief Adds fog inside a shape, or removes it with a negative density.
 *
 * Needs the world environment's volumetric fog, whose density may be 0 to have fog only inside volumes.
 * The shape fits inside size, centered on the node and scaled and turned with it.
 */
struct fog_volume {
  fog_volume_shape shape{fog_volume_shape::box};
  [[=reflection::min(0.0f)]] math::vector3 size{2.0f, 2.0f, 2.0f};
  [[=reflection::step(0.01f)]] std::float_t density{1.0f}; // added to the fog's extinction per world unit; negative removes fog
  math::color albedo{1.0f, 1.0f, 1.0f, 1.0f};
  math::color emission{0.0f, 0.0f, 0.0f, 1.0f}; // light given off per unit of density
  [[=reflection::min(0.0f), =reflection::step(0.01f)]] std::float_t height_falloff{0.0f}; // thins by e per 1 / height_falloff world units above the node
  [[=reflection::range(0.0f, 1.0f), =reflection::step(0.01f)]] std::float_t edge_fade{0.1f}; // fraction of the shape, from its surface inward, over which the density fades in
}; // struct fog_volume

/**
 * @brief Captures the scene around it into an environment map that surfaces inside its box reflect instead of the sky.
 *
 * The box is centered on the node and turns with it; its size ignores the node's scale.
 * Bake it in the editor to fill `baked`.
 */
struct reflection_probe {
  math::vector3 box_extents{5.0f, 5.0f, 5.0f}; // half extents along the node's axes
  std::float_t blend_distance{1.0f}; // how far inside the box the probe fades in from its faces
  std::float_t intensity{1.0f};
  std::int32_t importance{1}; // where boxes overlap, higher wins; equal importance prefers the smaller box
  std::uint32_t resolution{128u}; // 128, 256 or 512 pixels per captured face
  bool box_projection{true}; // corrects reflections for the box's walls, for rooms; off treats the capture as infinitely far, for open areas
  std::float_t near_plane{0.1f};
  std::float_t far_plane{1000.0f};
  assets::environment_map_handle baked{};
}; // struct reflection_probe

/** @brief What a world_environment shows behind the scene. */
enum class [[=reflection::named]] environment_background : std::uint8_t {
  sky,
  color
}; // enum class environment_background

/** @brief What draws a world_environment's sky. */
enum class [[=reflection::named]] sky_mode : std::uint8_t {
  panorama,
  physical
}; // enum class sky_mode

/** @brief Where the ambient light on every surface comes from. */
enum class [[=reflection::named]] environment_ambient_source : std::uint8_t {
  sky,
  color,
  disabled
}; // enum class environment_ambient_source

/** @brief Where the reflections on every surface come from, outside reflection probes. */
enum class [[=reflection::named]] environment_reflection_source : std::uint8_t {
  sky,
  disabled
}; // enum class environment_reflection_source

/**
 * @brief How the world around the scene looks and lights it: background, sky, ambient light, reflections and fog.
 *
 * A scene uses the first active one it has; a camera can name another in camera::environment.
 */
struct world_environment {
  /** @brief The sky shown as background and used for ambient light and reflections. */
  struct sky_settings {
    /**
     * @brief A physically based atmosphere lit by the scene's sun: the shadow-casting directional light, else the first one.
     *
     * Scattering and absorption coefficients are per megameter (1e-3 per km); heights and radii are in km.
     * The defaults are Earth's.
     */
    struct atmosphere_settings {
      math::color ground_color{0.1f, 0.07f, 0.034f, 1.0f}; // below the horizon, and the light the ground bounces back up
      [[=reflection::range(0.0f, 0.99f), =reflection::step(0.01f)]] std::float_t mie_eccentricity{0.8f}; // how strongly haze scatters forward, around the sun
      [[=reflection::min(0.0f), =reflection::step(0.01f)]] std::float_t sun_disk_scale{1.0f}; // times the light's angular diameter
      [[=reflection::min(0.0f), =reflection::step(0.01f)]] std::float_t energy_multiplier{1.0f};
      assets::texture2d_handle night_sky{}; // an equirectangular panorama behind the atmosphere, seen where the sky is dark
      bool use_debanding{true};
      bool tint_sun{true}; // the sun's light reaching the scene takes the atmosphere's color, red at sunset
      [[=reflection::min(1.0f), =reflection::step(1.0f)]] std::float_t planet_radius{6360.0f};
      [[=reflection::min(0.1f), =reflection::step(0.1f)]] std::float_t atmosphere_height{100.0f};
      [[=reflection::min(0.0f), =reflection::step(0.001f)]] math::vector3 rayleigh_scattering{5.802f, 13.558f, 33.1f};
      [[=reflection::min(0.01f), =reflection::step(0.01f)]] std::float_t rayleigh_scale_height{8.0f};
      [[=reflection::min(0.0f), =reflection::step(0.001f)]] std::float_t mie_scattering{3.996f};
      [[=reflection::min(0.0f), =reflection::step(0.001f)]] std::float_t mie_absorption{4.4f};
      [[=reflection::min(0.01f), =reflection::step(0.01f)]] std::float_t mie_scale_height{1.2f};
      [[=reflection::min(0.0f), =reflection::step(0.001f)]] math::vector3 ozone_absorption{0.65f, 1.881f, 0.085f};
    }; // struct atmosphere_settings

    sky_mode mode{sky_mode::panorama};
    assets::environment_map_handle environment{}; // the panorama
    [[=reflection::range(0.0f, 16.0f), =reflection::step(0.01f)]] std::float_t intensity{1.0f}; // the visible background's brightness only
    atmosphere_settings atmosphere{};
  }; // struct sky_settings

  /**
   * @brief Exponential height fog, applied in tonemap_pass from the depth buffer.
   *
   * Density is per world unit at base_height, thinning by e per 1 / height_falloff units above it (0 is the same at every height).
   * It starts start units from the camera and is never more opaque than max_opacity.
   * color is linear.
   * The sky (nothing in the depth buffer) only gets it with affects_sky.
   */
  struct fog_settings {
    bool enabled{false};
    math::color color{0.6f, 0.7f, 0.8f, 1.0f};
    [[=reflection::range(0.0f, 1.0f), =reflection::step(0.0001f)]] std::float_t density{0.01f};
    [[=reflection::min(0.0f), =reflection::step(0.1f)]] std::float_t start{0.0f};
    [[=reflection::range(0.0f, 10.0f), =reflection::step(0.001f)]] std::float_t height_falloff{0.0f};
    [[=reflection::step(0.1f)]] std::float_t base_height{0.0f};
    [[=reflection::range(0.0f, 1.0f), =reflection::step(0.01f)]] std::float_t max_opacity{1.0f};
    bool affects_sky{false};
  }; // struct fog_settings

  /**
   * @brief Fog that fills the view frustum and is lit by the scene's lights and their shadows, giving light shafts.
   *
   * It covers length world units in front of the camera; beyond that, surfaces get the fog of the last slice.
   */
  struct volumetric_fog_settings {
    bool enabled{false};
    [[=reflection::min(0.0f), =reflection::step(0.001f)]] std::float_t density{0.05f}; // extinction per world unit
    math::color albedo{1.0f, 1.0f, 1.0f, 1.0f}; // the share of light the fog scatters rather than absorbs
    math::color emission{0.0f, 0.0f, 0.0f, 1.0f}; // light the fog gives off itself, without lighting anything else
    [[=reflection::min(0.0f), =reflection::step(0.01f)]] std::float_t emission_energy{1.0f};
    [[=reflection::range(-0.9f, 0.9f), =reflection::step(0.01f)]] std::float_t anisotropy{0.2f}; // above 0 scatters forward, toward a camera looking at the light
    [[=reflection::min(0.1f), =reflection::step(0.1f)]] std::float_t length{64.0f};
    [[=reflection::range(0.1f, 8.0f), =reflection::step(0.01f)]] std::float_t detail_spread{2.0f}; // above 1 puts more slices near the camera
    [[=reflection::min(0.0f), =reflection::step(0.01f)]] std::float_t ambient_inject{0.0f}; // how much ambient light the fog scatters
    [[=reflection::range(0.0f, 1.0f), =reflection::step(0.01f)]] std::float_t sky_affect{1.0f}; // how much the fog covers the sky
    bool temporal_reprojection_enabled{true};
    [[=reflection::range(0.5f, 0.99f), =reflection::step(0.01f)]] std::float_t temporal_reprojection_amount{0.9f}; // more is smoother but slower to react
  }; // struct volumetric_fog_settings

  environment_background background{environment_background::sky};
  math::color background_color{0.05f, 0.05f, 0.08f, 1.0f}; // with background color, or a sky without an environment map
  sky_settings sky{};
  environment_ambient_source ambient_source{environment_ambient_source::sky};
  math::color ambient_color{0.03f, 0.03f, 0.03f, 1.0f}; // with ambient_source color, or sky without an environment map
  [[=reflection::range(0.0f, 16.0f), =reflection::step(0.01f)]] std::float_t ambient_intensity{1.0f}; // scales ambient light and sky reflections
  environment_reflection_source reflection_source{environment_reflection_source::sky};

  /**
   * @brief The wind that foliage in shader graphs sways with, read through the Wind Direction, Wind Speed, Wind Turbulence and Wind Gust Frequency nodes.
   *
   * The engine applies no wind itself; a graph decides what moves.
   */
  struct wind_settings {
    math::vector3 direction{1.0f, 0.0f, 0.55f}; // world direction the wind blows toward; normalized when read, so only its heading matters
    [[=reflection::min(0.0f), =reflection::step(0.01f)]] std::float_t speed{1.0f}; // metres per second; 0 is calm
    [[=reflection::range(0.0f, 1.0f), =reflection::step(0.01f)]] std::float_t turbulence{0.5f}; // how much of the sway is fast flutter rather than slow bending
    [[=reflection::min(0.0f), =reflection::step(0.01f)]] std::float_t gust_frequency{0.35f}; // gusts per second
  }; // struct wind_settings

  fog_settings fog{};
  volumetric_fog_settings volumetric_fog{};
  wind_settings wind{};
}; // struct world_environment

enum class [[=reflection::named]] audio_playback_state : std::uint8_t {
  stopped,
  playing,
  paused
}; // enum class audio_playback_state

/** @brief How a spatial source fades between min_distance and max_distance. */
enum class [[=reflection::named]] audio_rolloff : std::uint8_t {
  inverse, // natural falloff, never quite silent; constant past max_distance
  linear   // reaches silence at max_distance
}; // enum class audio_rolloff

/** @brief An audio_module voice a source currently owns; stale once that voice's generation moves on (stolen or released). */
struct audio_voice_ref {
  inline static constexpr auto invalid_index = std::numeric_limits<std::uint32_t>::max();

  std::uint32_t index{invalid_index};
  std::uint32_t generation{0u};
}; // struct audio_voice_ref

struct audio_source {
  assets::audio_clip_handle clip{};
  math::uuid mixer_group{math::uuid::nil()}; // nil or unknown routes to Master
  std::float_t volume{1.0f};
  std::float_t pitch{1.0f};
  bool loop{false};
  bool play_on_awake{true};
  bool spatial{true};
  std::float_t min_distance{1.0f};
  std::float_t max_distance{50.0f};
  audio_rolloff rolloff{audio_rolloff::inverse};
  std::float_t doppler_level{1.0f};
  std::uint8_t priority{128u}; // 0 is most important; a full voice pool takes voices from the highest values first
  [[=reflection::skip]] audio_playback_state playback{audio_playback_state::stopped};
  [[=reflection::skip]] bool restart{false}; // set by a play request so an already-playing source starts over
  [[=reflection::skip]] bool seek{false}; // set alongside a new time so the playing voice jumps there
  [[=reflection::skip]] bool awoken{false}; // play_on_awake has been evaluated
  [[=reflection::skip]] std::float_t time{0.0f}; // playback position in seconds; keeps advancing while the source has no voice
  [[=reflection::skip]] audio_voice_ref voice{};
}; // struct audio_source

/** @brief Where the scene is heard from. Without one, the active camera listens. */
struct audio_listener {
  std::float_t volume{1.0f};
}; // struct audio_listener

enum class script_field_type : std::uint8_t {
  float32,
  int32,
  boolean,
  string,
  vector2,
  vector3,
  node, // a Sbx.Core.Node-typed field, stored as the referenced node's own scenes::id uuid (nil = unassigned)
  layer_mask, // a Sbx.Core.Physics.LayerMask-typed field -- blittable (one uint), so it round-trips through get/set_field_value directly, same as vector3
  material, // a Sbx.Core.Material-typed field, stored as the referenced material asset's own uuid (nil = unassigned), same INativeHandle convention as node
  color, // a Sbx.Core.Math.Color-typed field -- blittable (four sequential floats), same direct get/set_field_value path as vector3
  enumeration, // any C# enum field, stored as its integer value in int_value
  texture, // a Sbx.Core.Texture2D-typed field, stored as the texture asset's uuid (nil = unassigned), same INativeHandle convention as material
  audio_clip, // a Sbx.Core.AudioClip-typed field, stored as the clip asset's uuid (nil = unassigned)
  mesh // a Sbx.Core.Mesh-typed field, stored as the mesh asset's uuid (nil = unassigned)
}; // enum class script_field_type

struct script_field_override {
  std::string name;
  script_field_type type{script_field_type::float32};
  std::float_t float_value{0.0f};
  std::int64_t int_value{0}; // 64 bits so any enum's underlying type fits
  bool bool_value{false};
  std::string string_value{};
  math::vector2 vector2_value{0.0f, 0.0f};
  math::vector3 vector3_value{0.0f, 0.0f, 0.0f};
  math::uuid node_value{math::uuid::nil()};
  std::uint32_t layer_mask_value{0xFFFFFFFFu};
  math::uuid material_value{math::uuid::nil()};
  math::uuid texture_value{math::uuid::nil()};
  math::uuid audio_clip_value{math::uuid::nil()};
  math::uuid mesh_value{math::uuid::nil()};
  math::color color_value{};
}; // struct script_field_override

/**
 * @brief One C# Behavior-derived script attached to a node, by class name and per-field overrides.
 *
 * This is the persisted authoring record, separate from the runtime-only scripting::scripts
 * component (populated from this list by scripting_module::instantiate() when simulation starts).
 * Kept separate because a managed object handle can't be serialized.
 */
struct script_entry {
  std::string class_name;
  math::uuid script{math::uuid::nil()}; // the .cs asset, so a renamed class can be found again; nil in scenes saved before scripts had ids
  std::vector<script_field_override> field_overrides{};
}; // struct script_entry

struct script_component {
  std::vector<script_entry> scripts{};
}; // struct script_component

/**
 * @brief Marks a node as one slot of an instantiated prefab subtree, correlating it back to its
 * counterpart node in the prefab's own snapshot (scene_serializer::instantiate_prefab mints a fresh
 * scenes::id for every instantiated node, since two instances can't share ids -- member_id is the
 * stable identity that survives that, letting sync_prefab_instances/apply_prefab_override/
 * revert_prefab_override find "the same" node across the prefab and any number of instances).
 *
 * Present on every node of an instantiated subtree, including the root. A node under an instance
 * with no prefab_member was added locally by the user and has no prefab counterpart -- resync never
 * touches it.
 */
struct prefab_member {
  math::uuid member_id{math::uuid::nil()};
}; // struct prefab_member

enum class prefab_override_kind : std::uint8_t {
  component_value,   // this instance's component_key value differs from the prefab's and stays put
  component_removed, // this instance dropped a component the prefab still has
  node_removed       // this instance deleted a node the prefab still has (component_key unused)
}; // enum class prefab_override_kind

struct prefab_override {
  math::uuid member_id{math::uuid::nil()};
  std::string component_key{}; // empty for node_removed
  prefab_override_kind kind{prefab_override_kind::component_value};
  // component_value only: which keys of the component's serialized entry differ from the prefab ("fov_degrees", "position",
  // ...) -- a prefab edit still flows into every other key. Empty means the whole component (scripts, a component the prefab
  // doesn't have, and overrides saved before per-field tracking).
  std::vector<std::string> fields{};
}; // struct prefab_override

/**
 * @brief Root-only marker of a prefab instance: which prefab it was stamped from, the prefab
 * generation it currently matches, and every component-level (or node-level) divergence this
 * instance has chosen to keep instead of following the prefab -- see scene_serializer::
 * sync_prefab_instances, apply_prefab_override, revert_prefab_override.
 */
struct prefab_instance {
  assets::prefab_handle source{};
  std::uint64_t applied_generation{0u};
  std::vector<prefab_override> overrides{};
}; // struct prefab_instance

} // namespace sbx::scenes

template<typename Char>
struct fmt::formatter<sbx::scenes::basic_tag<Char>> : fmt::formatter<sbx::utility::basic_hashed_string<Char>> {

  template<typename ParseContext>
  constexpr auto parse(ParseContext& ctx) -> decltype(ctx.begin()) {
    return ctx.begin();
  }

  template<typename FormatContext>
  auto format(const sbx::scenes::basic_tag<Char>& tag, FormatContext& ctx) const -> decltype(ctx.out()) {
    return fmt::format_to(ctx.out(), "{}", tag.c_str());
  }

}; // struct fmt::formatter

#endif // LIBSBX_SCENES_COMPONENTS_HPP_
