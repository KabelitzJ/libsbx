// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_ANIMATION_ANIMATION_MODULE_HPP_
#define LIBSBX_ANIMATION_ANIMATION_MODULE_HPP_

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include <libsbx/utility/noncopyable.hpp>

#include <libsbx/memory/observer_ptr.hpp>

#include <libsbx/math/matrix4x4.hpp>
#include <libsbx/math/quaternion.hpp>
#include <libsbx/math/uuid.hpp>
#include <libsbx/math/vector4.hpp>
#include <libsbx/math/vector3.hpp>

#include <libsbx/signals/signal.hpp>

#include <libsbx/core/module.hpp>

#include <libsbx/async/async_module.hpp>

#include <libsbx/assets/assets_module.hpp>

#include <libsbx/scenes/components.hpp>
#include <libsbx/scenes/scenes_module.hpp>

#include <libsbx/animation/pose_evaluation.hpp>

namespace sbx::animation {

/** @brief One animated node's root motion for the frame, offered to its scripts before the engine applies it. */
struct root_motion_event {
  math::uuid node{math::uuid::nil()};
  math::vector3 delta_position{0.0f, 0.0f, 0.0f}; // in the node's own space
  math::quaternion delta_rotation{math::quaternion::identity}; // about the node's up axis
  bool handled{false}; // set by a listener that applied the motion itself (OnAnimatorMove)
}; // struct root_motion_event

/**
 * @brief Advances every animator's state machine and poses every skinned mesh of the active scene, once per frame.
 *
 * Runs in post_update: after scripts' Update, so parameters they set apply this frame, and before the world transforms are refreshed in late_update.
 * Instances evaluate in parallel on the async pool; the renderer only reads the resulting skeleton_pose.
 */
class animation_module final : public utility::noncopyable {

public:

  using dependencies = core::dependency_list<async::async_module, assets::assets_module, scenes::scenes_module>;

  auto post_update() -> void;

  /** @brief Fired for every animation event a clip played past, after all poses of the frame are evaluated, in instance order and then time order. */
  [[nodiscard]] auto on_event() -> signals::signal<const fired_animation_event&>& {
    return _on_event;
  }

  /**
   * @brief Fired for every node whose animator has IK chains or a look-at joint, before the frame's poses are evaluated, so scripts can set goals (OnAnimatorIK).
   *
   * @return The signal.
   */
  [[nodiscard]] auto on_animator_ik() -> signals::signal<const math::uuid&>& {
    return _on_animator_ik;
  }

  /**
   * @brief Fired after the events for every node with apply_root_motion; unless a listener marks it handled, the motion then moves the node, or its character_controller on the next fixed step.
   *
   * @return The signal.
   */
  [[nodiscard]] auto on_animator_move() -> signals::signal<root_motion_event&>& {
    return _on_animator_move;
  }

private:

  /**
   * @brief Moves a node by its root motion: its transform, or its character controller's pending motion plus the turn.
   *
   * @param motion The node's root motion.
   */
  auto _apply_root_motion(const root_motion_event& motion) -> void;

  /**
   * @brief Finds the clips and nodes of a node animator.
   *
   * Needs every clip of the model loaded, which needs the model's parts cooked, so it is tried again on later frames until it succeeds.
   *
   * @param scene The active scene.
   * @param entity The animator's node.
   * @param animator The animator; node_clips, node_targets and node_joints are filled in.
   *
   * @return Whether the animator is bound and can be evaluated.
   */
  auto _bind_node_animator(scenes::scene& scene, ecs::entity entity, scenes::animator& animator) -> bool;

  /**
   * @brief Loads an animator's clip library and checks that its skeleton names the joints of the animated mesh the same way.
   *
   * Runs on the main thread before the poses are evaluated. It is tried on later frames while the library's skeleton is still loading, and gives up with a warning when the library can't be cooked or its skeleton does not fit.
   *
   * @param animator The animator; library_clips, library_skeleton and library_ready are filled in.
   * @param skeleton The skeleton of the mesh the animator poses.
   */
  auto _bind_clip_library(scenes::animator& animator, const assets::skeleton& skeleton) -> void;

  /**
   * @brief Gathers what the cameras of this frame see, for deciding which skinned meshes are culled.
   *
   * Screen cameras and the editor camera contribute their frustums.
   * A camera that renders to a texture, or only to an inset, contributes a sphere of its far plane's radius around it, since the size it renders at is not known here.
   *
   * @param scene The active scene.
   */
  auto _collect_views(scenes::scene& scene) -> void;

  /**
   * @brief How large a skinned mesh looks in the camera that sees it best.
   *
   * A mesh counts as seen when its bounds, padded for limbs the pose moves out of the bind bounds and for shadows cast into view, touch a camera's frustum.
   *
   * @param renderer The mesh renderer whose mesh bounds are measured.
   * @param world The mesh's world matrix.
   *
   * @return The share of the view's height the bounds' diameter covers, or nothing if no camera sees it. 1 if there is nothing to tell it by (no cameras, no bounds).
   */
  [[nodiscard]] auto _screen_size(const scenes::mesh_renderer& renderer, const math::matrix4x4& world) const -> std::optional<std::float_t>;

  /**
   * @brief What to skip for one animator this frame: its culling mode while it is unseen or too small, a pose refresh on the frames its reduced rate leaves out, nothing otherwise.
   *
   * @param animator The animator.
   * @param renderer Its mesh renderer.
   * @param world Its mesh's world matrix.
   * @param node Its node, which staggers the frames it refreshes on.
   *
   * @return always_animate if the pose is to be fully evaluated.
   */
  [[nodiscard]] auto _culling_for(const scenes::animator& animator, const scenes::mesh_renderer& renderer, const math::matrix4x4& world, const math::uuid& node) const -> scenes::animator_culling_mode;

  struct view_frustum {
    std::array<math::vector4, 6u> planes{};
    math::vector3 position{0.0f, 0.0f, 0.0f};
    bool orthographic{false};
    std::float_t half_height_scale{1.0f}; // perspective: tan of half the field of view, so the visible height at a distance is twice the distance times this; orthographic: the half height itself
  }; // struct view_frustum

  struct view_sphere {
    math::vector3 center{0.0f, 0.0f, 0.0f};
    std::float_t radius{0.0f};
  }; // struct view_sphere

  struct skinned_entry {
    math::uuid node{math::uuid::nil()};
    memory::observer_ptr<const scenes::mesh_renderer> renderer{};
    memory::observer_ptr<scenes::skeleton_pose> pose{};
    memory::observer_ptr<scenes::animator> animator{};
    math::matrix4x4 world{math::matrix4x4::identity}; // last frame's, IK's bridge between world-space goals and the mesh
    math::matrix4x4 world_inverse{math::matrix4x4::identity};
    scenes::animator_culling_mode culling{scenes::animator_culling_mode::always_animate}; // what to skip this frame: always_animate while seen
  }; // struct skinned_entry

  std::vector<view_frustum> _view_frustums{};
  std::uint64_t _frame{0u};
  std::vector<view_sphere> _view_spheres{};

  std::vector<skinned_entry> _entries{};

  // Animators that play a model's clips on their node's descendants, evaluated like skeletons but written to local transforms.
  std::vector<memory::observer_ptr<scenes::animator>> _node_entries{};
  std::vector<pose_scratch> _node_scratch{};

  // One per parallel chunk.
  std::vector<pose_scratch> _scratch{};

  signals::signal<const fired_animation_event&> _on_event{};
  signals::signal<root_motion_event&> _on_animator_move{};
  signals::signal<const math::uuid&> _on_animator_ik{};

  std::vector<math::uuid> _ik_nodes{};

  std::vector<root_motion_event> _root_motions{};

}; // class animation_module

} // namespace sbx::animation

#endif // LIBSBX_ANIMATION_ANIMATION_MODULE_HPP_
