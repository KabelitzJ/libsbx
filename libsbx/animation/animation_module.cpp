// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/animation/animation_module.hpp>

#include <algorithm>
#include <cstdint>
#include <optional>
#include <unordered_map>
#include <vector>

#include <libsbx/utility/profiler.hpp>
#include <libsbx/utility/logger.hpp>

#include <libsbx/core/engine.hpp>

#include <libsbx/ecs/view.hpp>

#include <libsbx/scenes/view.hpp>

#include <libsbx/math/frustum.hpp>
#include <libsbx/math/matrix_cast.hpp>
#include <libsbx/math/volume.hpp>
#include <libsbx/math/ray.hpp>
#include <libsbx/math/vector4.hpp>

#include <libsbx/physics/character_controller.hpp>
#include <libsbx/physics/physics_module.hpp>

#include <libsbx/utility/stats_registry.hpp>

namespace sbx::animation {

auto animation_module::_collect_views(scenes::scene& scene) -> void {
  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();

  const auto& scene_view = scenes_module.view();

  _view_frustums.clear();
  _view_spheres.clear();

  const auto add_frustum = [this](const scenes::camera_data& camera, const math::vector2u& extent) {
    if (extent.x() == 0u || extent.y() == 0u) {
      return;
    }

    const auto aspect = static_cast<std::float_t>(extent.x()) / static_cast<std::float_t>(extent.y());
    const auto orthographic = camera.projection == scenes::camera_projection::orthographic;

    auto& frustum = _view_frustums.emplace_back();

    frustum.planes = math::extract_frustum_planes(scenes::projection_matrix(camera, aspect) * camera.view);
    frustum.position = camera.position;
    frustum.orthographic = orthographic;
    frustum.half_height_scale = orthographic ? camera.orthographic_size : std::tan(math::to_radians(math::degree{camera.fov_degrees}).value() * 0.5f);
  };

  if (scene_view.camera_override) {
    add_frustum(*scene_view.camera_override, scene_view.target_extent);
  }

  for (auto&& [entity, camera, world] : scene.query<scenes::camera, scenes::world_transform>(ecs::exclude<scenes::inactive>).each()) {
    // With the editor camera, the scene's cameras draw nowhere but into textures and the inset.
    if (camera.target.is_valid() || scene_view.camera_override) {
      _view_spheres.push_back(view_sphere{math::vector3{world.matrix[3]}, camera.far_plane});
    } else {
      add_frustum(scenes::make_camera_data(camera, world.matrix, world.inverse), scenes::viewport_pixel_rect(camera.viewport, scene_view.target_extent).extent);
    }
  }
}

auto animation_module::_screen_size(const scenes::mesh_renderer& renderer, const math::matrix4x4& world) const -> std::optional<std::float_t> {
  if (_view_frustums.empty() && _view_spheres.empty()) {
    return 1.0f;
  }

  if (!renderer.mesh.is_valid() || renderer.mesh->bounds().is_empty()) {
    return 1.0f;
  }

  // Meters around the bind-pose bounds: a swung arm or a raised weapon leaves them, and a caster just outside the screen still throws its shadow into it.
  static constexpr auto padding = 3.0f;

  const auto bounds = math::volume::transformed(renderer.mesh->bounds(), world);
  const auto center = bounds.center();
  const auto half = bounds.extend().length() * 0.5f;
  const auto radius = half + padding;

  auto best = std::optional<std::float_t>{};

  for (const auto& view : _view_frustums) {
    const auto inside = std::ranges::all_of(view.planes, [&](const auto& plane) {
      return plane.x() * center.x() + plane.y() * center.y() + plane.z() * center.z() + plane.w() >= -radius;
    });

    if (!inside) {
      continue;
    }

    const auto visible_height = view.orthographic ? 2.0f * view.half_height_scale : 2.0f * std::max((center - view.position).length(), 0.01f) * view.half_height_scale;
    const auto size = 2.0f * half / visible_height;

    best = std::max(best.value_or(0.0f), size);
  }

  for (const auto& sphere : _view_spheres) {
    if ((center - sphere.center).length() <= sphere.radius + radius) {
      best = 1.0f;
    }
  }

  return best;
}

auto animation_module::_culling_for(const scenes::animator& animator, const scenes::mesh_renderer& renderer, const math::matrix4x4& world, const math::uuid& node) const -> scenes::animator_culling_mode {
  const auto culls = animator.culling_mode != scenes::animator_culling_mode::always_animate;
  const auto reduces = animator.reduced_rate_screen_size > 0.0f && animator.reduced_rate_interval > 1u;

  if (!culls && !reduces) {
    return scenes::animator_culling_mode::always_animate;
  }

  const auto size = _screen_size(renderer, world);

  if (!size) {
    return animator.culling_mode;
  }

  if (animator.culled_screen_size > 0.0f && *size < animator.culled_screen_size) {
    return animator.culling_mode;
  }

  if (reduces && *size < animator.reduced_rate_screen_size && (_frame + node.value()) % animator.reduced_rate_interval != 0u) {
    return scenes::animator_culling_mode::cull_update_transforms;
  }

  return scenes::animator_culling_mode::always_animate;
}

auto animation_module::post_update() -> void {
  SBX_PROFILE_SCOPE("animation_module::post_update");

  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();
  auto& scene = scenes_module.active_scene();

  const auto delta_time = scenes_module.simulation_delta_time().value();

  // Scripts set IK goals first; handlers may change the scene, so this runs before any component is looked at.
  _ik_nodes.clear();

  for (auto&& [entity, animator, id] : scene.query<scenes::animator, scenes::id>(ecs::exclude<scenes::inactive>).each()) {
    if (!animator.ik_chains.empty() || !animator.look_at_joint.empty()) {
      _ik_nodes.push_back(static_cast<math::uuid>(id));
    }
  }

  {
    SBX_STATS_SCOPE("animation::ik_callbacks");

    for (const auto& node : _ik_nodes) {
      _on_animator_ik.emit(node);
    }
  }

  _entries.clear();

  _collect_views(scene);

  _frame += 1u;

  auto needs_ground = false;

  for (auto&& [entity, renderer, pose, world, id] : scene.query<scenes::mesh_renderer, scenes::skeleton_pose, scenes::world_transform, scenes::id>(ecs::exclude<scenes::inactive>).each()) {
    if (!renderer.mesh.is_valid() || !pose.skeleton.is_valid()) {
      continue;
    }

    auto animator = scene.node_of(entity).try_get_component<scenes::animator>();

    if (animator != nullptr) {
      _bind_clip_library(*animator, *pose.skeleton);

      needs_ground |= std::ranges::any_of(animator->ik_chains, &scenes::animator_ik_chain::foot_placement);
    }

    pose.unseen = animator != nullptr && animator->culling_mode != scenes::animator_culling_mode::always_animate && !_screen_size(renderer, world.matrix);

    const auto culling = animator != nullptr ? _culling_for(*animator, renderer, world.matrix, static_cast<math::uuid>(id)) : scenes::animator_culling_mode::always_animate;

    _entries.push_back(skinned_entry{static_cast<math::uuid>(id), memory::make_observer<const scenes::mesh_renderer>(renderer), memory::make_observer(pose), animator, world.matrix, world.inverse, culling});
  }

  // Foot placement probes the physics world from the workers; only while simulating, when the broadphase holds the scene.
  auto ground = ground_query{};

  if (needs_ground && scenes_module.is_simulating()) {
    SBX_STATS_SCOPE("animation::prepare_ground_queries");

    auto& physics_module = core::engine::get_module<physics::physics_module>();

    physics_module.prepare_parallel_queries(scene);

    ground = [&physics_module, &scene](const math::vector3& origin, std::float_t distance, const scenes::layer_mask& mask) -> std::optional<ground_hit> {
      const auto hit = physics_module.raycast(scene, math::ray{origin, math::vector3{0.0f, -1.0f, 0.0f}}, distance, mask);

      if (!hit) {
        return std::nullopt;
      }

      return ground_hit{hit->point, hit->normal};
    };
  }

  // Poses are independent per instance.
  static constexpr auto poses_per_chunk = std::size_t{4u};

  _scratch.resize(std::max(_scratch.size(), (_entries.size() + poses_per_chunk - 1u) / poses_per_chunk));

  {
    // Timed on the main thread around the whole job, since workers can't record stats.
    SBX_STATS_SCOPE("animation::poses");

    core::engine::get_module<async::async_module>().pool().parallel_for_chunks(0u, _entries.size(), poses_per_chunk, [&](std::size_t begin, std::size_t end) {
      SBX_PROFILE_SCOPE("Skeleton poses");

      auto& scratch = _scratch[begin / poses_per_chunk];

      scratch.fired_events.clear();
      scratch.ground = ground;

      for (auto index = begin; index < end; ++index) {
        const auto& entry = _entries[index];
        const auto first_event = scratch.fired_events.size();

        scratch.world = entry.world;
        scratch.world_inverse = entry.world_inverse;

        evaluate_skeleton_pose(*entry.pose->skeleton, *entry.renderer, entry.animator, *entry.pose, delta_time, entry.culling, scratch);

        for (auto event = first_event; event < scratch.fired_events.size(); ++event) {
          scratch.fired_events[event].node = entry.node;
        }
      }
    });
  }

  // Node animation writes local transforms, so it only runs while simulating: in the editor the scene stays at rest, and stopping play restores the scene from its snapshot.
  _node_entries.clear();

  if (scenes_module.is_simulating()) {
    for (auto&& [entity, animator] : scene.query<scenes::animator>(ecs::exclude<scenes::inactive>).each()) {
      if (animator.clip_model == math::uuid::nil() || !animator.graph.is_valid()) {
        continue;
      }

      if (animator.node_bound || _bind_node_animator(scene, entity, animator)) {
        _node_entries.push_back(memory::make_observer(animator));
      }
    }
  }

  if (!_node_entries.empty()) {
    SBX_STATS_SCOPE("animation::node_poses");

    _node_scratch.resize(std::max(_node_scratch.size(), (_node_entries.size() + poses_per_chunk - 1u) / poses_per_chunk));

    core::engine::get_module<async::async_module>().pool().parallel_for_chunks(0u, _node_entries.size(), poses_per_chunk, [&](std::size_t begin, std::size_t end) {
      SBX_PROFILE_SCOPE("Node poses");

      auto& scratch = _node_scratch[begin / poses_per_chunk];

      for (auto index = begin; index < end; ++index) {
        evaluate_node_pose(*_node_entries[index], delta_time, scratch);
      }
    });

    // Written serially: the poses only read their own animator, but the transforms belong to other nodes.
    for (const auto& entry : _node_entries) {
      auto& animator = *entry;

      if (animator.node_translations.size() != animator.node_targets.size()) {
        continue; // no pose evaluated yet: the graph's layers are still being set up
      }

      for (auto index = std::size_t{0u}; index < animator.node_targets.size(); ++index) {
        const auto& target = animator.node_targets[index];

        if (target == math::uuid::nil()) {
          continue;
        }

        auto node = scene.find(target);

        if (!node.is_valid()) {
          animator.node_bound = false;
          break;
        }

        auto& local = node.get_component<scenes::local_transform>();

        local.position = animator.node_translations[index];
        local.rotation = animator.node_rotations[index];
        local.scale = animator.node_scales[index];
      }
    }
  }

  // Before late_update builds world transforms, so attachments follow this frame's pose.
  for (auto&& [entity, attachment, relationship, local] : scene.query<scenes::bone_attachment, scenes::relationship, scenes::local_transform>(ecs::exclude<scenes::inactive>).each()) {
    const auto pose = scene.node_of(relationship.parent).try_get_component<scenes::skeleton_pose>();

    if (pose == nullptr || !pose->skeleton.is_valid()) {
      continue;
    }

    const auto& joints = pose->skeleton->joints();

    const auto cached = attachment.joint_index >= 0 && static_cast<std::size_t>(attachment.joint_index) < joints.size() && joints[static_cast<std::size_t>(attachment.joint_index)].name == attachment.joint;

    if (!cached) {
      const auto joint = std::ranges::find(joints, attachment.joint, &assets::skeleton::joint::name);

      attachment.joint_index = joint == joints.end() ? std::int32_t{-1} : static_cast<std::int32_t>(std::distance(joints.begin(), joint));
    }

    const auto index = static_cast<std::size_t>(attachment.joint_index);

    if (attachment.joint_index < 0 || index >= pose->joint_world_matrices.size()) {
      continue;
    }

    const auto [position, rotation, scale] = math::decompose(pose->joint_world_matrices[index]);

    local.position = position;
    local.rotation = rotation;
    local.scale = scale;
  }

  // Collected before any handler runs: a handler may destroy nodes, and the entries point into their components.
  _root_motions.clear();

  for (const auto& entry : _entries) {
    if (entry.animator != nullptr && entry.animator->apply_root_motion) {
      _root_motions.push_back(root_motion_event{entry.node, entry.animator->root_motion_delta_position, entry.animator->root_motion_delta_rotation});
    }
  }

  // Chunks cover consecutive instances, so walking them in order keeps instance order.
  const auto chunk_count = (_entries.size() + poses_per_chunk - 1u) / poses_per_chunk;

  SBX_STATS_SCOPE("animation::events_and_root_motion");

  for (auto chunk = std::size_t{0u}; chunk < chunk_count; ++chunk) {
    for (const auto& event : _scratch[chunk].fired_events) {
      _on_event.emit(event);
    }

    _scratch[chunk].fired_events.clear();
  }

  for (auto& motion : _root_motions) {
    _on_animator_move.emit(motion);

    if (!motion.handled) {
      _apply_root_motion(motion);
    }
  }
}

auto animation_module::_bind_clip_library(scenes::animator& animator, const assets::skeleton& skeleton) -> void {
  if (animator.clip_library == math::uuid::nil() || animator.library_ready || animator.library_failed) {
    return;
  }

  if (animator.library_clips.empty()) {
    auto library = core::engine::get_module<assets::assets_module>().load_animation_library(animator.clip_library);

    if (library.clips.empty() || !library.skeleton.is_valid()) {
      utility::logger<"animation">::warn("Animation library {} has no clips to play: it is not an animation library or its cook failed", animator.clip_library);
      animator.library_failed = true;
      return;
    }

    animator.library_clips = std::move(library.clips);
    animator.library_skeleton = std::move(library.skeleton);
  }

  if (!animator.library_skeleton.is_loaded()) {
    return;
  }

  const auto& library_joints = animator.library_skeleton->joints();
  const auto& joints = skeleton.joints();

  // The mesh's own skeleton is still streaming in.
  if (joints.empty()) {
    return;
  }

  for (auto index = std::size_t{0u}; index < library_joints.size(); ++index) {
    if (index >= joints.size() || joints[index].name != library_joints[index].name) {
      utility::logger<"animation">::warn("Animation library {} does not fit the skeleton: joint {} is '{}' there and '{}' here", animator.clip_library, index, library_joints[index].name, index < joints.size() ? joints[index].name : std::string{"missing"});
      animator.library_failed = true;
      return;
    }
  }

  animator.library_ready = true;
}

auto animation_module::_bind_node_animator(scenes::scene& scene, ecs::entity entity, scenes::animator& animator) -> bool {
  // How long to wait before looking for the model's clips again while they are not there yet.
  static constexpr auto retry_frames = std::uint32_t{30u};

  if (animator.node_retry_frames > 0u) {
    --animator.node_retry_frames;
    return false;
  }

  auto& assets_module = core::engine::get_module<assets::assets_module>();

  if (animator.node_clips.empty()) {
    animator.node_clips = assets_module.load_model_clips(animator.clip_model);

    if (animator.node_clips.empty()) {
      animator.node_retry_frames = retry_frames;
      return false;
    }
  }

  // Which nodes the clips drive is only known once their channels are in.
  if (!std::ranges::all_of(animator.node_clips, [](const assets::animation_clip_handle& clip) { return clip.is_valid() && clip.is_loaded(); })) {
    return false;
  }

  auto count = std::size_t{0u};

  for (const auto& clip : animator.node_clips) {
    for (const auto& channel : clip->channels()) {
      count = std::max(count, static_cast<std::size_t>(channel.joint_index) + 1u);
    }
  }

  // The generated prefab gives every node an id the model and its position determine, which each instance keeps as its member id.
  auto members = std::unordered_map<math::uuid, math::uuid>{};
  auto pending = std::vector<ecs::entity>{entity};

  while (!pending.empty()) {
    const auto current = pending.back();
    pending.pop_back();

    auto node = scene.node_of(current);

    if (const auto member = node.try_get_component<scenes::prefab_member>()) {
      members.emplace(member->member_id, node.id());
    }

    for (const auto child : node.get_component<scenes::relationship>().children) {
      pending.push_back(child);
    }
  }

  animator.node_targets.assign(count, math::uuid::nil());
  animator.node_joints.assign(count, assets::skeleton::joint{});

  auto driven = std::vector<bool>(count, false);

  for (const auto& clip : animator.node_clips) {
    for (const auto& channel : clip->channels()) {
      driven[channel.joint_index] = true;
    }
  }

  for (auto index = std::size_t{0u}; index < count; ++index) {
    if (!driven[index]) {
      continue;
    }

    const auto member = members.find(assets::generated_node_id(animator.clip_model, index + 1u));

    if (member == members.end()) {
      continue; // a node of the model this instance does not have
    }

    auto node = scene.find(member->second);
    const auto& local = node.get_component<scenes::local_transform>();

    animator.node_targets[index] = member->second;

    auto& joint = animator.node_joints[index];
    joint.name = node.name().str();
    joint.bind_local_translation = local.position;
    joint.bind_local_rotation = local.rotation;
    joint.bind_local_scale = local.scale;
  }

  animator.node_translations.clear();
  animator.node_rotations.clear();
  animator.node_scales.clear();
  animator.node_bound = true;

  return true;
}

auto animation_module::_apply_root_motion(const root_motion_event& motion) -> void {
  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();

  auto& scene = scenes_module.active_scene();

  auto node = scene.find(motion.node);

  if (!node.is_valid()) {
    return;
  }

  auto& transform = node.get_component<scenes::local_transform>();

  // A controller moves on the next fixed step, so the character still collides, climbs steps and slides along walls.
  if (auto controller = node.try_get_component<physics::character_controller>()) {
    const auto& world = node.get_component<scenes::world_transform>().matrix;

    controller->pending_motion = controller->pending_motion + math::vector3{world * math::vector4{motion.delta_position, 0.0f}};
  } else {
    transform.position = transform.position + transform.rotation * (transform.scale * motion.delta_position);
  }

  transform.rotation = math::quaternion::normalized(transform.rotation * motion.delta_rotation);
}

} // namespace sbx::animation
