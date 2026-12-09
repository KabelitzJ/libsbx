// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <editor/viewport_overlays.hpp>

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <numbers>
#include <optional>
#include <utility>

#include <libsbx/render/ui/fonts/material_design_icons.hpp>

#include <libsbx/core/engine.hpp>

#include <libsbx/ecs/view.hpp>

#include <libsbx/math/angle.hpp>
#include <libsbx/math/color.hpp>
#include <libsbx/math/matrix4x4.hpp>
#include <libsbx/math/vector2.hpp>
#include <libsbx/math/vector3.hpp>
#include <libsbx/math/vector4.hpp>

#include <libsbx/scenes/components.hpp>
#include <libsbx/scenes/node.hpp>
#include <libsbx/scenes/scene.hpp>
#include <libsbx/scenes/scenes_module.hpp>
#include <libsbx/scenes/view.hpp>

#include <libsbx/physics/character_controller.hpp>

#include <libsbx/assets/assets_module.hpp>

#include <libsbx/graphics/graphics_module.hpp>

#include <libsbx/render/scene_renderer_module.hpp>
#include <libsbx/render/ui/ui_module.hpp>
#include <libsbx/render/probes/cubemap_capture.hpp>

#include <editor/editor_module.hpp>
#include <editor/viewport_camera.hpp>
#include <editor/viewport_picking.hpp>

namespace editor {

auto draw_node_icons(editor_state& state, const ImVec2& viewport_origin, const ImVec2& viewport_size, bool gizmo_capturing_input) -> bool {
  if (viewport_size.x <= 0.0f || viewport_size.y <= 0.0f) {
    return false;
  }

  auto& scenes_module = sbx::core::engine::get_module<sbx::scenes::scenes_module>();
  auto& scene = scenes_module.active_scene();

  auto& editor_module = sbx::core::engine::get_module<editor::editor_module>();

  const auto pose = editor_module.viewport_camera(scene);

  if (!pose) {
    return false;
  }

  const auto aspect = viewport_size.x / viewport_size.y;
  const auto matrices = compute_viewport_camera_matrices(pose->world_matrix, pose->params, aspect);
  const auto view_projection = matrices.projection * matrices.view;

  constexpr auto icon_size = 24.0f;

  auto* font = ImGui::GetIO().FontDefault;
  auto* draw_list = ImGui::GetWindowDrawList();

  auto any_active = false;

  const auto viewport_size_u = sbx::math::vector2u{static_cast<std::uint32_t>(viewport_size.x), static_cast<std::uint32_t>(viewport_size.y)};

  const auto draw_icon = [&](sbx::ecs::entity entity, const sbx::math::vector3& world_position, const char* icon) {
    const auto projected = project_to_viewport_position(view_projection, world_position, viewport_size_u);

    if (!projected.visible) {
      return;
    }

    const auto screen_position = ImVec2{viewport_origin.x + projected.position.x(), viewport_origin.y + projected.position.y()};
    const auto text_size = font->CalcTextSizeA(icon_size, FLT_MAX, 0.0f, icon);
    const auto icon_min = ImVec2{screen_position.x - text_size.x * 0.5f, screen_position.y - text_size.y * 0.5f};

    ImGui::SetCursorScreenPos(icon_min);
    ImGui::PushID(static_cast<std::int32_t>(entity));

    const auto node = scene.node_of(entity);
    auto hovered = false;

    // The glyph still draws, but the gizmo keeps input priority.
    if (!gizmo_capturing_input) {
      ImGui::InvisibleButton("##node_icon", text_size);

      hovered = ImGui::IsItemHovered();

      if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
        if (ImGui::GetIO().KeyCtrl) {
          state.toggle_node_selection(node);
        } else if (ImGui::GetIO().KeyShift) {
          state.add_node_to_selection(node);
        } else {
          state.select_node(node);
        }
      }

      any_active |= hovered || ImGui::IsItemActive();
    }

    ImGui::PopID();

    const auto color = state.is_node_selected(node) ? IM_COL32(255, 200, 60, 255) : hovered ? IM_COL32(255, 255, 255, 255) : IM_COL32(220, 220, 220, 200);

    draw_list->AddText(font, icon_size, icon_min, color, icon);
  };

  for (auto&& [entity, transform, light] : scene.query<sbx::scenes::world_transform, sbx::scenes::point_light>(sbx::ecs::exclude<sbx::scenes::mesh_renderer, sbx::scenes::inactive>).each()) {
    draw_icon(entity, sbx::math::vector3{transform.matrix[3]}, ICON_MDI_LIGHTBULB);
  }

  for (auto&& [entity, transform, light] : scene.query<sbx::scenes::world_transform, sbx::scenes::spot_light>(sbx::ecs::exclude<sbx::scenes::mesh_renderer, sbx::scenes::inactive>).each()) {
    draw_icon(entity, sbx::math::vector3{transform.matrix[3]}, ICON_MDI_FLASHLIGHT);
  }

  for (auto&& [entity, transform, projector] : scene.query<sbx::scenes::world_transform, sbx::scenes::decal>(sbx::ecs::exclude<sbx::scenes::mesh_renderer, sbx::scenes::inactive>).each()) {
    draw_icon(entity, sbx::math::vector3{transform.matrix[3]}, ICON_MDI_STICKER_OUTLINE);
  }

  for (auto&& [entity, transform, probe] : scene.query<sbx::scenes::world_transform, sbx::scenes::reflection_probe>(sbx::ecs::exclude<sbx::scenes::mesh_renderer, sbx::scenes::inactive>).each()) {
    draw_icon(entity, sbx::math::vector3{transform.matrix[3]}, ICON_MDI_MIRROR);
  }

  auto fog_volumes = scene.query<sbx::scenes::world_transform, sbx::scenes::fog_volume>(sbx::ecs::exclude<sbx::scenes::mesh_renderer, sbx::scenes::inactive>);

  for (auto&& [entity, transform, volume] : fog_volumes.each()) {
    draw_icon(entity, sbx::math::vector3{transform.matrix[3]}, ICON_MDI_WEATHER_FOG);
  }

  for (auto&& [entity, transform, light] : scene.query<sbx::scenes::world_transform, sbx::scenes::directional_light>(sbx::ecs::exclude<sbx::scenes::mesh_renderer, sbx::scenes::inactive>).each()) {
    draw_icon(entity, sbx::math::vector3{transform.matrix[3]}, ICON_MDI_WHITE_BALANCE_SUNNY);
  }

  for (auto&& [entity, transform, source] : scene.query<sbx::scenes::world_transform, sbx::scenes::audio_source>(sbx::ecs::exclude<sbx::scenes::mesh_renderer, sbx::scenes::inactive>).each()) {
    draw_icon(entity, sbx::math::vector3{transform.matrix[3]}, ICON_MDI_VOLUME_HIGH);
  }

  // Hidden while viewing through it in Play mode: at the eye position the projection degenerates and flickers.
  const auto is_viewing_through_active_camera = editor_module.play_state() != editor::play_state::edit;
  const auto active_camera_id = (is_viewing_through_active_camera && scene.has_active_camera()) ? static_cast<sbx::math::uuid>(scene.active_camera().id()) : sbx::math::uuid::nil();

  for (auto&& [entity, transform, node_camera] : scene.query<sbx::scenes::world_transform, sbx::scenes::camera>(sbx::ecs::exclude<sbx::scenes::mesh_renderer, sbx::scenes::inactive>).each()) {
    if (scene.node_of(entity).id() == active_camera_id) {
      continue;
    }

    draw_icon(entity, sbx::math::vector3{transform.matrix[3]}, ICON_MDI_CAMERA);
  }

  return any_active;
}

auto draw_camera_frustum_gizmo(editor_state& state, const ImVec2& viewport_size) -> void {
  if (viewport_size.x <= 0.0f || viewport_size.y <= 0.0f) {
    return;
  }

  auto& scenes_module = sbx::core::engine::get_module<sbx::scenes::scenes_module>();
  auto& scene = scenes_module.active_scene();

  auto node = state.selected_node(scene);

  if (!node.is_valid() || !node.has_component<sbx::scenes::camera>()) {
    return;
  }

  const auto& camera = node.get_component<sbx::scenes::camera>();
  const auto world = node.world_matrix();
  const auto aspect = camera_aspect(camera, viewport_size);

  const auto half_height_near = sbx::scenes::half_height_at(camera, camera.near_plane);
  const auto half_width_near = half_height_near * aspect;
  const auto half_height_far = sbx::scenes::half_height_at(camera, camera.far_plane);
  const auto half_width_far = half_height_far * aspect;

  // Camera-local, forward along -Z.
  const auto near_corners = std::array<sbx::math::vector3, 4u>{
    sbx::math::vector3{-half_width_near,  half_height_near, -camera.near_plane},
    sbx::math::vector3{ half_width_near,  half_height_near, -camera.near_plane},
    sbx::math::vector3{ half_width_near, -half_height_near, -camera.near_plane},
    sbx::math::vector3{-half_width_near, -half_height_near, -camera.near_plane}
  };

  const auto far_corners = std::array<sbx::math::vector3, 4u>{
    sbx::math::vector3{-half_width_far,  half_height_far, -camera.far_plane},
    sbx::math::vector3{ half_width_far,  half_height_far, -camera.far_plane},
    sbx::math::vector3{ half_width_far, -half_height_far, -camera.far_plane},
    sbx::math::vector3{-half_width_far, -half_height_far, -camera.far_plane}
  };

  const auto to_world = [&world](const sbx::math::vector3& local) -> sbx::math::vector3 {
    const auto point = world * sbx::math::vector4{local, 1.0f};
    return sbx::math::vector3{point.x(), point.y(), point.z()};
  };

  auto& debug_draw = sbx::core::engine::get_module<sbx::scenes::scenes_module>().debug_draw();
  const auto color = sbx::math::color::yellow();

  for (auto i = std::size_t{0u}; i < 4u; ++i) {
    const auto next = (i + 1u) % 4u;

    debug_draw.add_line(to_world(near_corners[i]), to_world(near_corners[next]), color);
    debug_draw.add_line(to_world(far_corners[i]), to_world(far_corners[next]), color);
    debug_draw.add_line(to_world(near_corners[i]), to_world(far_corners[i]), color);
  }
}

auto camera_aspect(const sbx::scenes::camera& camera, const ImVec2& viewport_size) -> std::float_t {
  auto& assets_module = sbx::core::engine::get_module<sbx::assets::assets_module>();

  if (const auto image = assets_module.image_handle_for(camera.target); image.is_valid()) {
    auto& registry = sbx::core::engine::get_module<sbx::graphics::graphics_module>().resource_registry();

    const auto& extent = registry.get<sbx::graphics::image>(image).extent();

    return static_cast<std::float_t>(extent.x()) / static_cast<std::float_t>(extent.y());
  }

  const auto width = viewport_size.x * camera.viewport.z();
  const auto height = viewport_size.y * camera.viewport.w();

  return width > 0.0f && height > 0.0f ? width / height : 1.0f;
}

auto draw_camera_inset(editor_state& state, const ImVec2& viewport_origin, const ImVec2& viewport_size, const sbx::graphics::sampler& sampler) -> void {
  auto& scenes_module = sbx::core::engine::get_module<sbx::scenes::scenes_module>();
  auto& assets_module = sbx::core::engine::get_module<sbx::assets::assets_module>();
  auto& editor_module = sbx::core::engine::get_module<editor::editor_module>();

  auto& view = scenes_module.view();

  view.inset_camera = sbx::math::uuid::nil();
  view.inset_extent = sbx::math::vector2u{0u, 0u};

  if (!state.show_camera_inset) {
    return;
  }

  auto& scene = scenes_module.active_scene();

  auto node = state.selected_node(scene);

  // A camera the whole Viewport already looks through needs no inset.
  if (!node.is_valid() || !node.has_component<sbx::scenes::camera>() || node.id() == editor_module.preview_camera()) {
    return;
  }

  const auto& camera = node.get_component<sbx::scenes::camera>();
  const auto aspect = camera_aspect(camera, viewport_size);

  auto width = viewport_size.x * 0.25f;
  auto height = width / aspect;

  if (height > viewport_size.y * 0.4f) {
    height = viewport_size.y * 0.4f;
    width = height * aspect;
  }

  auto image_view = VkImageView{VK_NULL_HANDLE};

  if (camera.target.is_valid()) {
    image_view = assets_module.image_view_of(camera.target);
  } else {
    view.inset_camera = node.id();
    view.inset_extent = sbx::math::vector2u{static_cast<std::uint32_t>(std::max(width, 1.0f)), static_cast<std::uint32_t>(std::max(height, 1.0f))};

    auto& renderer = sbx::core::engine::get_module<sbx::render::scene_renderer_module>();

    if (const auto image = renderer.inset_image(); image.is_valid()) {
      auto& registry = sbx::core::engine::get_module<sbx::graphics::graphics_module>().resource_registry();

      image_view = registry.get<sbx::graphics::image>(image).view();
    }
  }

  if (image_view == VK_NULL_HANDLE) {
    return;
  }

  auto& ui_module = sbx::core::engine::get_module<sbx::render::ui_module>();

  const auto margin = ImGui::GetFontSize() * 0.5f;
  const auto min = ImVec2{viewport_origin.x + viewport_size.x - width - margin, viewport_origin.y + viewport_size.y - height - margin};
  const auto max = ImVec2{min.x + width, min.y + height};

  auto* draw_list = ImGui::GetWindowDrawList();

  draw_list->AddImage(ui_module.texture_id(image_view, sampler), min, max);
  draw_list->AddRect(min, max, ImGui::GetColorU32(ImGuiCol_Border));
}

auto draw_audio_source_gizmo(editor_state& state) -> void {
  auto& scene = sbx::core::engine::get_module<sbx::scenes::scenes_module>().active_scene();

  auto node = state.selected_node(scene);

  if (!node.is_valid() || !node.has_component<sbx::scenes::audio_source>()) {
    return;
  }

  const auto& source = node.get_component<sbx::scenes::audio_source>();

  if (!source.spatial) {
    return;
  }

  const auto center = sbx::math::vector3{node.world_matrix()[3]};

  auto& debug_draw = sbx::core::engine::get_module<sbx::scenes::scenes_module>().debug_draw();

  debug_draw.add_wire_sphere(center, source.min_distance, sbx::math::color::cyan(), 32u);
  debug_draw.add_wire_sphere(center, source.max_distance, sbx::math::color::blue(), 48u);
}

// A unit circle in the shape space, around center in the plane of axis_a and axis_b, mapped through volume_to_world (so its scale stretches it into an ellipse).
auto draw_fog_volume_ring(const sbx::math::matrix4x4& volume_to_world, const sbx::math::vector3& center, const sbx::math::vector3& axis_a, const sbx::math::vector3& axis_b, const sbx::math::color& color) -> void {
  auto& debug_draw = sbx::core::engine::get_module<sbx::scenes::scenes_module>().debug_draw();

  constexpr auto segments = 32u;
  constexpr auto tau = 2.0f * std::numbers::pi_v<std::float_t>;

  const auto point = [&](std::uint32_t index) {
    const auto angle = tau * static_cast<std::float_t>(index) / static_cast<std::float_t>(segments);
    const auto local = center + axis_a * std::cos(angle) + axis_b * std::sin(angle);

    return sbx::math::vector3{volume_to_world * sbx::math::vector4{local, 1.0f}};
  };

  for (auto index = 0u; index < segments; ++index) {
    debug_draw.add_line(point(index), point(index + 1u), color);
  }
}

// The fog volume's shape, fitted inside its size under the node's transform; nothing for the world shape, which has no bounds.
auto draw_fog_volume_gizmo(const sbx::math::matrix4x4& world, const sbx::scenes::fog_volume& volume) -> void {
  auto& debug_draw = sbx::core::engine::get_module<sbx::scenes::scenes_module>().debug_draw();

  const auto color = sbx::math::color{0.7f, 0.7f, 0.9f, 1.0f};
  const auto half_size = volume.size * 0.5f;
  const auto volume_to_world = sbx::math::matrix4x4::scaled(world, half_size);

  const auto to_world = [&](std::float_t x, std::float_t y, std::float_t z) {
    return sbx::math::vector3{volume_to_world * sbx::math::vector4{x, y, z, 1.0f}};
  };

  // Where the side lines of the cylinder and cone meet the base ring, in the ring's plane.
  constexpr auto silhouette_points = std::array{std::pair{1.0f, 0.0f}, std::pair{-1.0f, 0.0f}, std::pair{0.0f, 1.0f}, std::pair{0.0f, -1.0f}};

  switch (volume.shape) {
    case sbx::scenes::fog_volume_shape::box: {
      debug_draw.add_wire_box(world, half_size, color);
      break;
    }
    case sbx::scenes::fog_volume_shape::ellipsoid: {
      draw_fog_volume_ring(volume_to_world, sbx::math::vector3::zero, sbx::math::vector3::right, sbx::math::vector3::backward, color);
      draw_fog_volume_ring(volume_to_world, sbx::math::vector3::zero, sbx::math::vector3::right, sbx::math::vector3::up, color);
      draw_fog_volume_ring(volume_to_world, sbx::math::vector3::zero, sbx::math::vector3::backward, sbx::math::vector3::up, color);
      break;
    }
    case sbx::scenes::fog_volume_shape::cylinder: {
      draw_fog_volume_ring(volume_to_world, sbx::math::vector3::up, sbx::math::vector3::right, sbx::math::vector3::backward, color);
      draw_fog_volume_ring(volume_to_world, sbx::math::vector3::down, sbx::math::vector3::right, sbx::math::vector3::backward, color);

      for (const auto& [x, z] : silhouette_points) {
        debug_draw.add_line(to_world(x, 1.0f, z), to_world(x, -1.0f, z), color);
      }

      break;
    }
    case sbx::scenes::fog_volume_shape::cone: {
      draw_fog_volume_ring(volume_to_world, sbx::math::vector3::down, sbx::math::vector3::right, sbx::math::vector3::backward, color);

      for (const auto& [x, z] : silhouette_points) {
        debug_draw.add_line(to_world(0.0f, 1.0f, 0.0f), to_world(x, -1.0f, z), color);
      }

      break;
    }
    case sbx::scenes::fog_volume_shape::world: {
      break;
    }
  }
}

auto draw_volume_gizmos(editor_state& state) -> void {
  auto& scene = sbx::core::engine::get_module<sbx::scenes::scenes_module>().active_scene();

  auto node = state.selected_node(scene);

  if (!node.is_valid()) {
    return;
  }

  auto& debug_draw = sbx::core::engine::get_module<sbx::scenes::scenes_module>().debug_draw();
  const auto& world = node.world_matrix();

  // The unit cube under the node's transform, with an arrow along the projection direction.
  if (node.has_component<sbx::scenes::decal>()) {
    const auto color = sbx::math::color{1.0f, 0.6f, 0.2f, 1.0f};
    const auto center = sbx::math::vector3{world[3]};

    debug_draw.add_wire_box(world, sbx::math::vector3{0.5f, 0.5f, 0.5f}, color);
    debug_draw.add_line(center, center - sbx::math::vector3{world[2]} * 0.5f, color);
  }

  if (node.has_component<sbx::scenes::fog_volume>()) {
    draw_fog_volume_gizmo(world, node.get_component<sbx::scenes::fog_volume>());
  }

  // The probe's box, which ignores the node's scale, and inside it where the blend reaches full weight.
  if (node.has_component<sbx::scenes::reflection_probe>()) {
    const auto& probe = node.get_component<sbx::scenes::reflection_probe>();
    const auto box = sbx::render::reflection_probe_box(world);

    debug_draw.add_wire_box(box, probe.box_extents, sbx::math::color{0.3f, 0.8f, 1.0f, 1.0f});

    if (probe.blend_distance > 0.0f) {
      const auto inner = sbx::math::vector3{std::max(probe.box_extents.x() - probe.blend_distance, 0.0f), std::max(probe.box_extents.y() - probe.blend_distance, 0.0f), std::max(probe.box_extents.z() - probe.blend_distance, 0.0f)};

      debug_draw.add_wire_box(box, inner, sbx::math::color{0.3f, 0.8f, 1.0f, 0.4f});
    }
  }
}

auto draw_animator_ik_gizmo(editor_state& state) -> void {
  auto& scene = sbx::core::engine::get_module<sbx::scenes::scenes_module>().active_scene();

  auto node = state.selected_node(scene);

  if (!node.is_valid() || !node.has_component<sbx::scenes::animator>() || !node.has_component<sbx::scenes::skeleton_pose>()) {
    return;
  }

  const auto& animator = node.get_component<sbx::scenes::animator>();
  const auto& pose = node.get_component<sbx::scenes::skeleton_pose>();
  const auto& world = node.world_matrix();

  auto& debug_draw = sbx::core::engine::get_module<sbx::scenes::scenes_module>().debug_draw();

  const auto joint_world = [&](std::int32_t joint) -> std::optional<sbx::math::vector3> {
    if (joint < 0 || static_cast<std::size_t>(joint) >= pose.joint_world_matrices.size()) {
      return std::nullopt;
    }

    return sbx::math::vector3{world * sbx::math::vector4{sbx::math::vector3{pose.joint_world_matrices[static_cast<std::size_t>(joint)][3]}, 1.0f}};
  };

  // Each chain's two bones, and its goal and hint while a script drives them.
  for (const auto& chain : animator.ik_chains) {
    const auto root = joint_world(chain.joints[0]);
    const auto middle = joint_world(chain.joints[1]);
    const auto end = joint_world(chain.joints[2]);

    if (!root || !middle || !end) {
      continue;
    }

    const auto bone_color = chain.foot_placement ? sbx::math::color{0.4f, 1.0f, 0.4f, 1.0f} : sbx::math::color{1.0f, 0.85f, 0.3f, 1.0f};

    debug_draw.add_line(*root, *middle, bone_color);
    debug_draw.add_line(*middle, *end, bone_color);

    if (chain.position_weight > 0.0f) {
      debug_draw.add_cross(chain.target_position, 0.1f, sbx::math::color{1.0f, 0.5f, 0.1f, 1.0f});
      debug_draw.add_line(*end, chain.target_position, sbx::math::color{1.0f, 0.5f, 0.1f, 0.5f});
    }

    if (chain.has_hint) {
      debug_draw.add_cross(chain.hint_position, 0.08f, sbx::math::color{0.3f, 0.8f, 1.0f, 1.0f});
    }
  }

  if (animator.look_at_weight > 0.0f) {
    if (const auto head = joint_world(animator.look_at_joint_index)) {
      debug_draw.add_line(*head, animator.look_at_target, sbx::math::color{0.3f, 1.0f, 0.6f, 0.8f});
      debug_draw.add_cross(animator.look_at_target, 0.1f, sbx::math::color{0.3f, 1.0f, 0.6f, 1.0f});
    }
  }
}

auto draw_character_controller_gizmo(editor_state& state) -> void {
  auto& scene = sbx::core::engine::get_module<sbx::scenes::scenes_module>().active_scene();

  auto node = state.selected_node(scene);

  if (!node.is_valid() || !node.has_component<sbx::physics::character_controller>()) {
    return;
  }

  const auto& controller = node.get_component<sbx::physics::character_controller>();
  const auto shape = sbx::physics::controller_capsule(controller);

  // Upright and unscaled, matching how the physics resolves it.
  const auto center = sbx::math::vector3{node.world_matrix()[3]} + controller.center;
  const auto matrix = sbx::math::matrix4x4::translated(sbx::math::matrix4x4::identity, center);

  auto& debug_draw = sbx::core::engine::get_module<sbx::scenes::scenes_module>().debug_draw();

  debug_draw.add_wire_capsule(matrix, shape.radius, shape.half_height, sbx::math::color::green(), 24u);
}

} // namespace editor
