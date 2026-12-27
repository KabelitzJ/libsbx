// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <editor/panels/inspector_component_sections.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include <fmt/format.h>

#include <imgui.h>

#include <libsbx/render/ui/fonts/material_design_icons.hpp>

#include <libsbx/core/engine.hpp>
#include <libsbx/core/project.hpp>

#include <libsbx/math/quaternion.hpp>
#include <libsbx/math/vector2.hpp>
#include <libsbx/math/vector3.hpp>
#include <libsbx/math/vector4.hpp>

#include <libsbx/scenes/components.hpp>
#include <libsbx/scenes/instance_populate.hpp>
#include <libsbx/scenes/scenes_module.hpp>

#include <libsbx/particles/components.hpp>

#include <libsbx/physics/terrain/heightmap.hpp>

#include <libsbx/physics/collider.hpp>
#include <libsbx/physics/rigidbody.hpp>
#include <libsbx/physics/nav/crowd.hpp>
#include <libsbx/physics/nav/nav_agent.hpp>
#include <libsbx/physics/nav/nav_area.hpp>
#include <libsbx/physics/nav/nav_area_volume.hpp>
#include <libsbx/physics/character_controller.hpp>

#include <libsbx/canvas/components.hpp>

#include <libsbx/render/scene_renderer_module.hpp>

#include <editor/commands/component_commands.hpp>
#include <editor/commands/scene_commands.hpp>

#include <editor/panels/inspector_asset_pickers.hpp>
#include <editor/panels/inspector_reflected.hpp>

#include <editor/editor_state.hpp>
#include <editor/probe_baking.hpp>

#include <editor/widgets/property_row.hpp>
#include <editor/widgets/vector_fields.hpp>
#include <editor/widgets/layer_fields.hpp>
#include <editor/widgets/text_field.hpp>
#include <editor/widgets/asset_path.hpp>

namespace editor {

auto draw_camera_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void {
  if (!draw_component_header<sbx::scenes::camera>(state, target, node, ICON_MDI_CAMERA_OUTLINE, "Camera")) {
    return;
  }

  auto& camera = node.get_component<sbx::scenes::camera>();
  static auto pending = std::optional<sbx::scenes::camera>{};

  static constexpr auto projection_labels = std::array<const char*, 2u>{"Perspective", "Orthographic"};

  auto projection_index = static_cast<int>(camera.projection);

  if (ImGui::Combo("Projection", &projection_index, projection_labels.data(), static_cast<int>(projection_labels.size()))) {
    camera.projection = static_cast<sbx::scenes::camera_projection>(projection_index);
  }

  bracket_edit(state, target, node, camera, pending, "Edit Camera");

  if (camera.projection == sbx::scenes::camera_projection::orthographic) {
    ImGui::DragFloat("Size", &camera.orthographic_size, 0.05f, 0.01f, 10000.0f);
    bracket_edit(state, target, node, camera, pending, "Edit Camera");

    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("Half the visible height, in world units.");
    }
  } else {
    ImGui::DragFloat("FOV (degrees)", &camera.fov_degrees, 0.5f, 1.0f, 179.0f);
    bracket_edit(state, target, node, camera, pending, "Edit Camera");
  }

  ImGui::DragFloat("Near Plane", &camera.near_plane, 0.01f, 0.001f, camera.far_plane);
  bracket_edit(state, target, node, camera, pending, "Edit Camera");
  ImGui::DragFloat("Far Plane", &camera.far_plane, 1.0f, camera.near_plane, 100000.0f);
  bracket_edit(state, target, node, camera, pending, "Edit Camera");

  {
    const auto before = camera;

    if (draw_layer_mask_field(state, "Culling Mask", camera.culling_mask)) {
      state.push_command(target, std::make_unique<modify_component_command<sbx::scenes::camera>>(node.id(), before, camera, "Edit Camera"));
    }
  }

  ImGui::Checkbox("Render Shadows", &camera.render_shadows);
  bracket_edit(state, target, node, camera, pending, "Edit Camera");

  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Whether this camera shows the sun's shadows. Point and spot light shadows always show.");
  }

  static constexpr auto clear_mode_labels = std::array<const char*, 3u>{"Environment", "Color", "Transparent"};

  auto clear_mode_index = static_cast<int>(camera.clear_mode);

  if (ImGui::Combo("Clear Mode", &clear_mode_index, clear_mode_labels.data(), static_cast<int>(clear_mode_labels.size()))) {
    camera.clear_mode = static_cast<sbx::scenes::camera_clear_mode>(clear_mode_index);
  }

  bracket_edit(state, target, node, camera, pending, "Edit Camera");

  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("What the camera shows where nothing is drawn. Environment shows the environment's sky or background color. Color shows the background color below, still lit by the environment. Transparent shows the cameras below it.");
  }

  ImGui::BeginDisabled(camera.clear_mode != sbx::scenes::camera_clear_mode::color);
  draw_color_field("Background", camera.background_color);
  bracket_edit(state, target, node, camera, pending, "Edit Camera");
  ImGui::EndDisabled();

  {
    auto current_label = std::string{"(Scene)"};

    if (camera.environment != sbx::math::uuid::nil()) {
      auto environment_node = target.find(camera.environment);

      current_label = environment_node.is_valid() ? environment_node.name().str() : std::string{"(Missing)"};
    }

    if (ImGui::BeginCombo("Environment", current_label.c_str())) {
      if (ImGui::Selectable("(Scene)", camera.environment == sbx::math::uuid::nil())) {
        const auto before = camera;
        camera.environment = sbx::math::uuid::nil();
        state.push_command(target, std::make_unique<modify_component_command<sbx::scenes::camera>>(node.id(), before, camera, "Edit Camera"));
      }

      for (auto&& [entity, environment] : target.query<sbx::scenes::world_environment>().each()) {
        auto environment_node = target.node_of(entity);
        const auto label = environment_node.name().str();

        if (ImGui::Selectable(label.c_str(), environment_node.id() == camera.environment)) {
          const auto before = camera;
          camera.environment = environment_node.id();
          state.push_command(target, std::make_unique<modify_component_command<sbx::scenes::camera>>(node.id(), before, camera, "Edit Camera"));
        }
      }

      ImGui::EndCombo();
    }

    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("The World Environment this camera uses instead of the scene's.");
    }
  }

  ImGui::DragInt("Priority", &camera.priority, 0.1f);
  bracket_edit(state, target, node, camera, pending, "Edit Camera");

  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Cameras draw to the screen in ascending priority, so a higher one lands on top.");
  }

  {
    const auto before = camera;

    if (draw_property_row("Target", [&] { return draw_texture_picker(state, "##camera_target_picker_popup", camera.target, sbx::graphics::format::r8g8b8a8_srgb, true); })) {
      state.push_command(target, std::make_unique<modify_component_command<sbx::scenes::camera>>(node.id(), before, camera, "Edit Camera"));
    }
  }

  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("A render texture the camera draws into instead of the screen, at the texture's size.");
  }

  ImGui::BeginDisabled(!camera.target.is_valid());

  static constexpr auto render_mode_labels = std::array<const char*, 2u>{"Every Frame", "On Demand"};

  auto render_mode_index = static_cast<int>(camera.render_mode);

  if (ImGui::Combo("Render Mode", &render_mode_index, render_mode_labels.data(), static_cast<int>(render_mode_labels.size()))) {
    camera.render_mode = static_cast<sbx::scenes::camera_render_mode>(render_mode_index);
  }

  bracket_edit(state, target, node, camera, pending, "Edit Camera");

  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
    ImGui::SetTooltip("On Demand draws the target only on frames a script calls Camera.Render().");
  }

  ImGui::EndDisabled();

  ImGui::BeginDisabled(camera.target.is_valid());

  auto viewport = std::array<std::float_t, 4u>{camera.viewport.x(), camera.viewport.y(), camera.viewport.z(), camera.viewport.w()};

  if (ImGui::DragFloat4("Viewport (X Y W H)", viewport.data(), 0.005f, 0.0f, 1.0f)) {
    camera.viewport = sbx::math::vector4{viewport[0], viewport[1], viewport[2], viewport[3]};
  }

  bracket_edit(state, target, node, camera, pending, "Edit Camera");

  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
    ImGui::SetTooltip("The part of the screen the camera draws to, as fractions of its width and height from the top left. A camera with a target fills the whole texture.");
  }

  ImGui::EndDisabled();

  // One group per effect, in the order the renderer applies them.
  auto& post = camera.post_process;

  ImGui::SeparatorText("Post Processing");
  ImGui::DragFloat("Exposure", &post.exposure, 0.05f, -8.0f, 8.0f);
  bracket_edit(state, target, node, camera, pending, "Edit Camera");

  static constexpr auto tonemapper_labels = std::array<const char*, 2u>{"ACES", "AgX"};

  auto tonemapper_index = static_cast<int>(post.tonemapper);

  if (ImGui::Combo("Tonemapper", &tonemapper_index, tonemapper_labels.data(), static_cast<int>(tonemapper_labels.size()))) {
    post.tonemapper = static_cast<sbx::scenes::post_tonemapper>(tonemapper_index);
  }

  bracket_edit(state, target, node, camera, pending, "Edit Camera");

  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("ACES is contrasty with deep blacks. AgX is flatter, keeps detail in the dark and mutes bright colors.");
  }

  static constexpr auto anti_aliasing_labels = std::array<const char*, 2u>{"None", "FXAA"};

  auto anti_aliasing_index = static_cast<int>(post.anti_aliasing);

  if (ImGui::Combo("Anti-aliasing", &anti_aliasing_index, anti_aliasing_labels.data(), static_cast<int>(anti_aliasing_labels.size()))) {
    post.anti_aliasing = static_cast<sbx::scenes::post_anti_aliasing>(anti_aliasing_index);
  }

  bracket_edit(state, target, node, camera, pending, "Edit Camera");

  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("FXAA also smooths shader and alpha-cutout edges that MSAA misses, but softens the image slightly. Combines with the project's MSAA (Project Settings > Rendering).");
  }
  ImGui::Checkbox("Bloom", &post.bloom.enabled);
  bracket_edit(state, target, node, camera, pending, "Edit Camera");

  ImGui::BeginDisabled(!post.bloom.enabled);
  ImGui::DragFloat("Bloom Intensity", &post.bloom.intensity, 0.005f, 0.0f, 2.0f);
  bracket_edit(state, target, node, camera, pending, "Edit Camera");
  ImGui::DragFloat("Bloom Threshold", &post.bloom.threshold, 0.02f, 0.0f, 10.0f);
  bracket_edit(state, target, node, camera, pending, "Edit Camera");
  ImGui::DragFloat("Bloom Knee", &post.bloom.knee, 0.01f, 0.0f, 2.0f);
  bracket_edit(state, target, node, camera, pending, "Edit Camera");
  ImGui::EndDisabled();

  auto& ao = post.ambient_occlusion;

  ImGui::Checkbox("Ambient Occlusion", &ao.enabled);
  bracket_edit(state, target, node, camera, pending, "Edit Camera");

  ImGui::BeginDisabled(!ao.enabled);
  ImGui::DragFloat("AO Radius", &ao.radius, 0.01f, 0.01f, 100.0f);
  bracket_edit(state, target, node, camera, pending, "Edit Camera");
  ImGui::DragFloat("AO Intensity", &ao.intensity, 0.01f, 0.0f, 4.0f);
  bracket_edit(state, target, node, camera, pending, "Edit Camera");

  auto ao_samples = static_cast<int>(ao.samples);

  if (ImGui::SliderInt("AO Samples", &ao_samples, 1, 32)) {
    ao.samples = static_cast<std::uint32_t>(ao_samples);
  }
  bracket_edit(state, target, node, camera, pending, "Edit Camera");
  ImGui::EndDisabled();

  using focus_mode = sbx::scenes::post_process_settings::depth_of_field_settings::focus_mode;
  auto& dof = post.depth_of_field;

  ImGui::Checkbox("Depth of Field", &dof.enabled);
  bracket_edit(state, target, node, camera, pending, "Edit Camera");

  ImGui::BeginDisabled(!dof.enabled);
  static constexpr auto focus_mode_labels = std::array<const char*, 2u>{"Distance", "Screen Band (Tilt-Shift)"};
  auto mode_index = static_cast<int>(dof.mode);

  if (ImGui::Combo("Focus Mode", &mode_index, focus_mode_labels.data(), static_cast<int>(focus_mode_labels.size()))) {
    dof.mode = static_cast<focus_mode>(mode_index);
  }
  bracket_edit(state, target, node, camera, pending, "Edit Camera");

  if (dof.mode == focus_mode::distance) {
    ImGui::DragFloat("Focus Distance", &dof.focus_distance, 0.1f, 0.0f, 100000.0f);
    bracket_edit(state, target, node, camera, pending, "Edit Camera");
    ImGui::DragFloat("Focus Range", &dof.focus_range, 0.1f, 0.001f, 100000.0f);
    bracket_edit(state, target, node, camera, pending, "Edit Camera");
  } else {
    ImGui::DragFloat("Band Center", &dof.band_center, 0.005f, 0.0f, 1.0f);
    bracket_edit(state, target, node, camera, pending, "Edit Camera");
    ImGui::DragFloat("Band Height", &dof.band_height, 0.005f, 0.001f, 1.0f);
    bracket_edit(state, target, node, camera, pending, "Edit Camera");
  }

  ImGui::DragFloat("Max Blur", &dof.max_blur, 0.0005f, 0.0f, 0.05f, "%.4f");
  bracket_edit(state, target, node, camera, pending, "Edit Camera");

  auto samples = static_cast<int>(dof.samples);

  if (ImGui::SliderInt("Blur Samples", &samples, 1, 64)) {
    dof.samples = static_cast<std::uint32_t>(samples);
  }
  bracket_edit(state, target, node, camera, pending, "Edit Camera");
  ImGui::EndDisabled();

  auto& grading = post.color_grading;
  ImGui::SeparatorText("Color Grading");

  {
    const auto before = camera;

    // A lookup table is data, so it's loaded unorm.
    if (draw_property_row("Lookup Table", [&] { return draw_texture_picker(state, "##camera_lut_picker_popup", grading.lut, sbx::graphics::format::r8g8b8a8_unorm); })) {
      state.push_command(target, std::make_unique<modify_component_command<sbx::scenes::camera>>(node.id(), before, camera, "Edit Camera"));
    }
  }

  ImGui::BeginDisabled(!grading.lut.is_valid());
  ImGui::DragFloat("Lookup Contribution", &grading.lut_contribution, 0.01f, 0.0f, 1.0f);
  bracket_edit(state, target, node, camera, pending, "Edit Camera");
  ImGui::EndDisabled();
  ImGui::DragFloat("Contrast", &grading.contrast, 0.01f, 0.0f, 3.0f);
  bracket_edit(state, target, node, camera, pending, "Edit Camera");
  ImGui::DragFloat("Saturation", &grading.saturation, 0.01f, 0.0f, 3.0f);
  bracket_edit(state, target, node, camera, pending, "Edit Camera");

  auto& scenes_module = sbx::core::engine::get_module<sbx::scenes::scenes_module>();
  auto& scene = scenes_module.active_scene();

  const auto is_active_camera = scene.has_active_camera() && scene.active_camera().id() == node.id();

  if (is_active_camera) {
    ImGui::BeginDisabled();
    ImGui::Button("Active Camera");
    ImGui::EndDisabled();
  } else if (ImGui::Button("Set as Active Camera")) {
    state.push_command(target, std::make_unique<set_active_camera_command>(target, node));
  }
}

// Large enough to tell meshes and materials apart at a glance, like Unity's object field previews.
inline constexpr auto mesh_renderer_preview_size = 64.0f;

auto draw_mesh_renderer_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void {
  if (!draw_component_header<sbx::scenes::mesh_renderer>(state, target, node, ICON_MDI_CUBE_OUTLINE, "Mesh Renderer")) {
    return;
  }

  auto& renderer = node.get_component<sbx::scenes::mesh_renderer>();

  // Pickers resolve within one frame, so snapshot once and push at most one command.
  const auto before = renderer;
  auto changed = false;

  const auto previous_mesh_id = renderer.mesh.is_valid() ? renderer.mesh->id() : sbx::math::uuid::nil();

  changed |= draw_property_row("Mesh", [&] { return draw_mesh_picker(state, "##mesh_picker_popup", renderer.mesh, mesh_renderer_preview_size); });

  const auto new_mesh_id = renderer.mesh.is_valid() ? renderer.mesh->id() : sbx::math::uuid::nil();

  if (new_mesh_id != previous_mesh_id) {
    // A new mesh's own submesh materials take over instead of sharing slots by index.
    renderer.materials.clear();
  }

  sbx::scenes::sync_materials_with_mesh(renderer);

  // skeleton_pose is managed automatically: present exactly when the mesh has a skeleton.
  if (renderer.mesh.is_valid() && renderer.mesh->skeleton().is_valid()) {
    node.get_or_add_component<sbx::scenes::skeleton_pose>().skeleton = renderer.mesh->skeleton();
  } else if (node.has_component<sbx::scenes::skeleton_pose>()) {
    node.remove_component<sbx::scenes::skeleton_pose>();
  }

  if (!renderer.mesh.is_valid()) {
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextDisabled("No mesh assigned. Pick one above, or drag one in from the Asset Browser.");
    ImGui::PopTextWrapPos();
  } else if (!renderer.materials.empty()) {
    ImGui::SeparatorText(fmt::format("Materials ({})", renderer.materials.size()).c_str());
  }

  for (auto index = std::size_t{0u}; index < renderer.materials.size(); ++index) {
    ImGui::PushID(static_cast<std::int32_t>(index));

    auto& slot = renderer.materials[index];
    const auto mesh_default = (renderer.mesh.is_valid() && index < renderer.mesh->submeshes().size())
      ? renderer.mesh->submeshes()[index].material
      : sbx::assets::material_handle{};

    const auto label = fmt::format("Material {}", index);

    auto extracted = false;

    // Duplicate sits in the picker's own button row, so every slot keeps the same width and the labels stay aligned.
    const auto extract_button = [&] {
      if (ImGui::Button(ICON_MDI_EXPORT_VARIANT)) {
        slot = extract_material_to_asset(slot, renderer.mesh.is_valid() ? renderer.mesh->id() : sbx::math::uuid::nil());
        extracted = true;
      }

      if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Duplicate: fork this slot's material into an independent copy, so editing it only affects this node.");
      }
    };

    changed |= draw_property_row(label.c_str(), [&] {
      return draw_material_picker(state, "##material_picker_popup", slot, mesh_default, false, mesh_renderer_preview_size, slot.is_valid() ? std::function<void()>{extract_button} : std::function<void()>{});
    });

    changed |= extracted;

    ImGui::PopID();
  }

  if (renderer.mesh.is_valid()) {
    changed |= draw_property_row("Material Overlay", [&] {
      return draw_material_picker(state, "##overlay_picker_popup", renderer.material_overlay, {}, true, mesh_renderer_preview_size);
    });

    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("Drawn again over every submesh, for highlights and hit flashes. Use a blended material.");
    }
  }

  if (changed) {
    state.push_command(target, std::make_unique<modify_component_command<sbx::scenes::mesh_renderer>>(node.id(), before, renderer, "Edit Mesh Renderer"));
  }

  if (renderer.mesh.is_valid()) {
    static auto pending = std::optional<sbx::scenes::mesh_renderer>{};

    ImGui::DragFloat("LOD Bias", &renderer.lod_bias, 0.01f, 0.01f, 10.0f, "%.2f", ImGuiSliderFlags_Logarithmic);
    bracket_edit(state, target, node, renderer, pending, "Edit Mesh Renderer");

    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("Above 1 keeps this object's detail longer, below 1 switches it to coarser levels sooner. Multiplies the mesh's and the project's LOD bias.");
    }
  }
}

// The target surface's triangles in the renderer node's local space (instances are placed relative to it), or none if the target has no usable surface.
auto populate_triangles_of(sbx::scenes::node renderer_node, sbx::scenes::node target_node) -> std::vector<sbx::scenes::populate_triangle> {
  auto& assets_module = sbx::core::engine::get_module<sbx::assets::assets_module>();

  auto triangles = std::vector<sbx::scenes::populate_triangle>{};

  const auto& renderer_world = renderer_node.get_component<sbx::scenes::world_transform>();

  // World to the renderer's space, and its normal matrix (inverse transpose of the inverse: the transpose of the world matrix).
  const auto& world_to_local = renderer_world.inverse;
  const auto world_to_local_normal = sbx::math::matrix4x4::transposed(renderer_world.matrix);

  const auto add = [&](const sbx::math::vector3& a, const sbx::math::vector3& b, const sbx::math::vector3& c, const sbx::math::vector3& world_normal) {
    const auto to_local = [&](const sbx::math::vector3& point) { return sbx::math::vector3{world_to_local * sbx::math::vector4{point, 1.0f}}; };
    const auto local_normal = sbx::math::vector3::normalized(sbx::math::vector3{world_to_local_normal * sbx::math::vector4{world_normal, 0.0f}});

    triangles.push_back(sbx::scenes::populate_triangle{to_local(a), to_local(b), to_local(c), local_normal});
  };

  if (const auto renderer = target_node.try_get_component<sbx::scenes::mesh_renderer>(); renderer && renderer->mesh.is_valid()) {
    const auto cooked = assets_module.resolve_mesh_collision_data(renderer->mesh->id());

    if (!cooked) {
      return triangles;
    }

    const auto& target_world = target_node.get_component<sbx::scenes::world_transform>();
    const auto target_normal = sbx::math::matrix4x4::transposed(target_world.inverse);

    const auto world_point = [&](std::uint32_t index) { return sbx::math::vector3{target_world.matrix * sbx::math::vector4{cooked->vertices[index].position, 1.0f}}; };
    const auto world_normal = [&](std::uint32_t index) { return sbx::math::vector3{target_normal * sbx::math::vector4{cooked->vertices[index].normal, 0.0f}}; };

    for (auto index = std::size_t{0u}; index + 2u < cooked->indices.size(); index += 3u) {
      const auto i0 = cooked->indices[index];
      const auto i1 = cooked->indices[index + 1u];
      const auto i2 = cooked->indices[index + 2u];

      // The vertex normals say which side is the surface's outside, whatever the winding.
      add(world_point(i0), world_point(i1), world_point(i2), world_normal(i0) + world_normal(i1) + world_normal(i2));
    }

    return triangles;
  }

  if (const auto collider = target_node.try_get_component<sbx::physics::heightfield_collider>(); collider && collider->data) {
    // Heightfields are world-axis-aligned and centred on the origin, like raycast_heightfield reads them.
    const auto& map = *collider->data;
    const auto extent = map.half_extent();
    const auto cell = map.cell_size();

    const auto point = [&](std::uint32_t x, std::uint32_t z) {
      return sbx::math::vector3{static_cast<std::float_t>(x) * cell - extent.x(), map.height_at(x, z), static_cast<std::float_t>(z) * cell - extent.y()};
    };

    const auto up_facing = [](const sbx::math::vector3& a, const sbx::math::vector3& b, const sbx::math::vector3& c) {
      const auto normal = sbx::math::vector3::cross(b - a, c - a);
      return normal.y() < 0.0f ? normal * -1.0f : normal;
    };

    for (auto z = std::uint32_t{0u}; z + 1u < map.depth(); ++z) {
      for (auto x = std::uint32_t{0u}; x + 1u < map.width(); ++x) {
        const auto p00 = point(x, z);
        const auto p10 = point(x + 1u, z);
        const auto p01 = point(x, z + 1u);
        const auto p11 = point(x + 1u, z + 1u);

        add(p00, p10, p11, up_facing(p00, p10, p11));
        add(p00, p11, p01, up_facing(p00, p11, p01));
      }
    }
  }

  return triangles;
}

// The Populate Surface window's settings, kept between openings.
struct populate_window_state {
  sbx::math::uuid renderer_node{sbx::math::uuid::nil()};
  sbx::math::uuid target_node{sbx::math::uuid::nil()};
  sbx::scenes::populate_options options{};
  std::string error{};
  bool is_open{false};
  bool needs_focus{false};
}; // struct populate_window_state

auto populate_window() -> populate_window_state& {
  static auto window = populate_window_state{};

  return window;
}

auto draw_populate_surface_window(editor_state& state) -> void {
  auto& window = populate_window();

  if (!window.is_open) {
    return;
  }

  auto& target = sbx::core::engine::get_module<sbx::scenes::scenes_module>().active_scene();

  // Closes itself when the node it fills is gone, e.g. deleted or its scene unloaded.
  if (auto renderer_node = target.find(window.renderer_node); !renderer_node.is_valid() || !renderer_node.has_component<sbx::scenes::instanced_mesh_renderer>()) {
    window.is_open = false;
    return;
  }

  if (window.needs_focus) {
    ImGui::SetNextWindowFocus();
    window.needs_focus = false;
  }

  // Not a modal: the target surface is dragged in from the Hierarchy, which a modal would block.
  if (!ImGui::Begin("Populate Surface", &window.is_open, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoDocking)) {
    ImGui::End();
    return;
  }

  auto target_node = window.target_node != sbx::math::uuid::nil() ? target.find(window.target_node) : sbx::scenes::node{};
  const auto target_label = target_node.is_valid() ? std::string{target_node.name().c_str()} : std::string{"(drop a node from the Hierarchy)"};

  draw_property_row("Target Surface", [&] {
    const auto slot_width = ImGui::CalcItemWidth() - ImGui::GetFrameHeight() - ImGui::GetStyle().ItemSpacing.x;
    ImGui::Button(target_label.c_str(), ImVec2{slot_width, 0.0f});

    if (ImGui::BeginDragDropTarget()) {
      if (const auto* payload = ImGui::AcceptDragDropPayload(node_drag_drop_payload_type)) {
        window.target_node = sbx::math::uuid::from_value(*static_cast<const std::uint64_t*>(payload->Data));
        window.error.clear();
      }

      ImGui::EndDragDropTarget();
    }

    ImGui::SameLine();

    if (ImGui::Button(ICON_MDI_CLOSE)) {
      window.target_node = sbx::math::uuid::nil();
    }

    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("Clear target");
    }

    return false;
  });

  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("A node with an imported mesh (Mesh Renderer) or a terrain heightfield, the surface the instances are placed on.");
  }

  static constexpr auto axis_names = std::array<const char*, 3u>{"X", "Y", "Z"};
  auto axis = static_cast<int>(window.options.mesh_up_axis);

  if (ImGui::Combo("Mesh Up Axis", &axis, axis_names.data(), static_cast<int>(axis_names.size()))) {
    window.options.mesh_up_axis = static_cast<sbx::scenes::populate_up_axis>(axis);
  }

  ImGui::DragFloat("Random Rotation", &window.options.random_rotation, 1.0f, 0.0f, 180.0f, "%.0f°");
  ImGui::DragFloat("Random Tilt", &window.options.random_tilt, 1.0f, 0.0f, 180.0f, "%.0f°");
  ImGui::DragFloat("Random Scale", &window.options.random_scale, 0.01f, 0.0f, 1.0f, "%.2f");
  ImGui::DragFloat("Scale", &window.options.scale, 0.01f, 0.001f, 1000.0f, "%.3f", ImGuiSliderFlags_Logarithmic);
  ImGui::DragScalar("Amount", ImGuiDataType_U32, &window.options.amount, 1.0f);
  ImGui::InputScalar("Seed", ImGuiDataType_U32, &window.options.seed);

  if (!window.error.empty()) {
    ImGui::TextColored(ImVec4{1.0f, 0.4f, 0.4f, 1.0f}, "%s", window.error.c_str());
  }

  if (ImGui::Button("Populate")) {
    auto renderer_node = target.find(window.renderer_node);

    if (!target_node.is_valid()) {
      window.error = "Pick a target surface first.";
    } else {
      const auto triangles = populate_triangles_of(renderer_node, target_node);

      if (triangles.empty()) {
        window.error = "The target has no surface: it needs a Mesh Renderer with an imported mesh, or a heightfield.";
      } else {
        auto& renderer = renderer_node.get_component<sbx::scenes::instanced_mesh_renderer>();
        const auto before = renderer;

        renderer.data = std::make_shared<const std::vector<sbx::scenes::instance_data>>(sbx::scenes::populate_surface(triangles, window.options));

        state.push_command(target, std::make_unique<modify_component_command<sbx::scenes::instanced_mesh_renderer>>(renderer_node.id(), before, renderer, "Populate Surface"));

        window.error.clear();
        window.is_open = false;
      }
    }
  }

  ImGui::SameLine();

  if (ImGui::Button("Cancel")) {
    window.error.clear();
    window.is_open = false;
  }

  ImGui::End();
}

auto draw_instanced_mesh_renderer_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void {
  if (!draw_component_header<sbx::scenes::instanced_mesh_renderer>(state, target, node, ICON_MDI_CUBE_SCAN, "Instanced Mesh Renderer")) {
    return;
  }

  auto& renderer = node.get_component<sbx::scenes::instanced_mesh_renderer>();

  // Pickers resolve within one frame, so snapshot once and push at most one command.
  const auto before = renderer;
  auto changed = false;

  if (draw_property_row("Mesh", [&] { return draw_mesh_picker(state, "##instanced_mesh_picker_popup", renderer.mesh, mesh_renderer_preview_size); })) {
    // A picked mesh is an asset; a script-built one stays alive for undo rather than being released here.
    renderer.owns_mesh = false;
    changed = true;
  }

  changed |= draw_property_row("Material", [&] { return draw_material_picker(state, "##instanced_material_picker_popup", renderer.material, {}, true, mesh_renderer_preview_size); });

  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Overrides every submesh's material. None draws each submesh with the mesh's own material.");
  }

  // Only a mesh with an impostor has atlases to replace; set ones stay visible so they can be cleared.
  if ((renderer.mesh.is_valid() && renderer.mesh->impostor_material().is_valid()) || renderer.impostor_color.is_valid() || renderer.impostor_normal.is_valid()) {
    changed |= draw_property_row("Impostor Color", [&] { return draw_texture_picker(state, "##instanced_impostor_color_popup", renderer.impostor_color, sbx::graphics::format::r8g8b8a8_srgb); });

    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("Color atlas distant instances are drawn with, in the layout of the mesh's own. None uses the mesh's own.");
    }

    if (draw_property_row("Impostor Normal", [&] { return draw_texture_picker(state, "##instanced_impostor_normal_popup", renderer.impostor_normal, sbx::graphics::format::r8g8b8a8_unorm); })) {
      changed = true;

      if (renderer.impostor_normal.is_valid()) {
        import_as_data(renderer.impostor_normal->id());
      }
    }

    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("Normal atlas distant instances are drawn with. None uses the mesh's own. Picking one sets its texture type to Data.");
    }
  }

  if (changed) {
    state.push_command(target, std::make_unique<modify_component_command<sbx::scenes::instanced_mesh_renderer>>(node.id(), before, renderer, "Edit Instanced Mesh Renderer"));
  }

  if (!renderer.mesh.is_valid()) {
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextDisabled("No mesh assigned. Pick one above, or drag one in from the Asset Browser.");
    ImGui::PopTextWrapPos();
  } else {
    static auto pending = std::optional<sbx::scenes::instanced_mesh_renderer>{};

    ImGui::DragFloat("LOD Bias", &renderer.lod_bias, 0.01f, 0.01f, 10.0f, "%.2f", ImGuiSliderFlags_Logarithmic);
    bracket_edit(state, target, node, renderer, pending, "Edit Instanced Mesh Renderer");

    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("Above 1 keeps every instance's detail longer, below 1 switches them to coarser levels sooner. Multiplies the mesh's and the project's LOD bias.");
    }
  }

  const auto count = renderer.data ? renderer.data->size() : std::size_t{0u};

  ImGui::TextDisabled("%zu instances", count);

  ImGui::SameLine();

  if (ImGui::SmallButton("Populate...")) {
    auto& window = populate_window();
    window.renderer_node = node.id();
    window.error.clear();
    window.is_open = true;
    window.needs_focus = true;
  }

  if (count > 0u) {
    ImGui::SameLine();

    if (ImGui::SmallButton("Clear Instances")) {
      const auto cleared_before = renderer;
      renderer.data.reset();
      state.push_command(target, std::make_unique<modify_component_command<sbx::scenes::instanced_mesh_renderer>>(node.id(), cleared_before, renderer, "Clear Instances"));
    }
  }
}

auto draw_bone_attachment_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void {
  if (!draw_component_header<sbx::scenes::bone_attachment>(state, target, node, ICON_MDI_BONE, "Bone Attachment")) {
    return;
  }

  auto& attachment = node.get_component<sbx::scenes::bone_attachment>();
  auto parent = target.node_of(node.get_component<sbx::scenes::relationship>().parent);

  const auto renderer = parent.is_valid() ? parent.try_get_component<sbx::scenes::mesh_renderer>() : nullptr;

  if (renderer == nullptr || !renderer->mesh.is_valid() || !renderer->mesh->skeleton().is_valid()) {
    ImGui::TextDisabled("Parent this node to a node with a skinned mesh.");
    return;
  }

  const auto& joints = renderer->mesh->skeleton()->joints();

  if (ImGui::BeginCombo("Joint", attachment.joint.empty() ? "(none)" : attachment.joint.c_str(), ImGuiComboFlags_HeightLarge)) {
    static auto filter = ImGuiTextFilter{};

    if (ImGui::IsWindowAppearing()) {
      filter.Clear();
      ImGui::SetKeyboardFocusHere();
    }

    filter.Draw("##joint_filter", ImGui::GetFontSize() * 12.0f);

    for (const auto& joint : joints) {
      if (!filter.PassFilter(joint.name.c_str())) {
        continue;
      }

      if (ImGui::Selectable(joint.name.c_str(), joint.name == attachment.joint) && joint.name != attachment.joint) {
        const auto before = attachment;
        attachment.joint = joint.name;
        state.push_command(target, std::make_unique<modify_component_command<sbx::scenes::bone_attachment>>(node.id(), before, attachment, "Edit Bone Attachment"));
      }
    }

    ImGui::EndCombo();
  }

  if (!attachment.joint.empty() && std::ranges::find(joints, attachment.joint, &sbx::assets::skeleton::joint::name) == joints.end()) {
    ImGui::TextColored(ImVec4{1.0f, 0.6f, 0.2f, 1.0f}, ICON_MDI_ALERT " The parent's skeleton has no joint '%s'.", attachment.joint.c_str());
  }
}

auto draw_animator_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void {
  if (!draw_component_header<sbx::scenes::animator>(state, target, node, ICON_MDI_ANIMATION_PLAY, "Animator")) {
    return;
  }

  auto& anim = node.get_component<sbx::scenes::animator>();
  static auto pending = std::optional<sbx::scenes::animator>{};

  const auto* mesh = (node.has_component<sbx::scenes::mesh_renderer>() && node.get_component<sbx::scenes::mesh_renderer>().mesh.is_valid())
    ? node.get_component<sbx::scenes::mesh_renderer>().mesh.get()
    : nullptr;

  const auto is_node_animator = anim.clip_model != sbx::math::uuid::nil();

  if (!is_node_animator && (mesh == nullptr || !mesh->skeleton().is_valid())) {
    ImGui::TextDisabled("Assign a skinned mesh (Mesh Renderer) to this node first.");
    return;
  }

  auto graph_handle = anim.graph;

  // A node animator previews its graph against its model's clips.
  const auto preview_id = is_node_animator ? anim.clip_model : mesh->id();

  if (draw_property_row("Graph", [&] { return draw_animation_graph_picker(state, "##animation_graph_picker_popup", graph_handle, preview_id); })) {
    const auto before = anim;
    anim.set_graph(graph_handle); // reseeds parameters and the current state from the new graph
    state.push_command(target, std::make_unique<modify_component_command<sbx::scenes::animator>>(node.id(), before, anim, "Edit Animator"));
  }

  // A skinned mesh's graph also plays the clips of an animation library; a clip name the mesh has itself resolves to the mesh's own clip.
  if (!is_node_animator) {
    const auto current = anim.clip_library != sbx::math::uuid::nil() ? to_picker_item(anim.clip_library) : sbx::render::asset_picker_item{};

    const auto options = sbx::render::asset_picker_options{
      .kind = sbx::assets::asset_type::mesh,
      .allow_none = true,
      .width = ImGui::CalcItemWidth(),
      .accepts = [](const sbx::math::uuid& id) { return sbx::core::engine::get_module<sbx::assets::assets_module>().is_animation_library(id); }
    };

    auto picked = std::optional<sbx::math::uuid>{};

    const auto changed = draw_property_row("Clip Library", [&] {
      const auto result = sbx::render::draw_asset_picker("##animator_clip_library", current, {}, options);

      if (result.cleared) {
        picked = sbx::math::uuid::nil();
      } else if (result.changed) {
        picked = result.picked.id;
      }

      return picked.has_value();
    });

    if (changed && picked.has_value()) {
      const auto before = anim;
      anim.set_clip_library(*picked);
      state.push_command(target, std::make_unique<modify_component_command<sbx::scenes::animator>>(node.id(), before, anim, "Edit Animator"));
    }

    if (anim.library_failed) {
      ImGui::TextColored(ImVec4{1.0f, 0.6f, 0.2f, 1.0f}, ICON_MDI_ALERT " The library does not fit this mesh's skeleton, or has no clips. See the log.");
    }
  }

  if (!anim.graph.is_valid()) {
    ImGui::TextDisabled("Assign an Animation Graph asset to drive this mesh.");
    return;
  }

  {
    const auto before = anim;

    if (ImGui::Checkbox("Playing", &anim.playing)) {
      state.push_command(target, std::make_unique<modify_component_command<sbx::scenes::animator>>(node.id(), before, anim, "Edit Animator"));
    }
  }

  if (is_node_animator) {
    const auto clips = sbx::core::engine::get_module<sbx::assets::assets_module>().model_clips_of(anim.clip_model);

    ImGui::TextDisabled("Plays the clips of its model on this node's children:");

    if (clips.empty()) {
      ImGui::TextDisabled("(none cooked yet)");
    }

    for (const auto& clip : clips) {
      ImGui::BulletText("%s", clip.name.c_str());
    }

    ImGui::TextDisabled("Runs while the game plays; the scene stays at rest in the editor.");
    return;
  }

  ImGui::SliderFloat("Cycle Offset", &anim.cycle_offset, 0.0f, 1.0f, "%.2f");
  bracket_edit(state, target, node, anim, pending, "Edit Animator");

  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Where in its cycle each layer's first state starts, so identical animators do not play in step.");
  }

  {
    static constexpr auto culling_labels = std::array<const char*, 3u>{"Always Animate", "Cull Update Transforms", "Cull Completely"};

    const auto before = anim;
    auto culling_index = static_cast<int>(anim.culling_mode);

    if (ImGui::Combo("Culling Mode", &culling_index, culling_labels.data(), static_cast<int>(culling_labels.size()))) {
      anim.culling_mode = static_cast<sbx::scenes::animator_culling_mode>(culling_index);
      state.push_command(target, std::make_unique<modify_component_command<sbx::scenes::animator>>(node.id(), before, anim, "Edit Animator"));
    }

    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("What to skip while no camera sees the mesh. Cull Update Transforms keeps the state machine, events and root motion running but skips posing the skeleton. Cull Completely freezes the animation until the mesh is seen again.");
    }

    ImGui::SliderFloat("Reduced Rate Below", &anim.reduced_rate_screen_size, 0.0f, 0.5f, "%.3f");
    bracket_edit(state, target, node, anim, pending, "Edit Animator");

    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("Below this share of the view's height the pose only refreshes every few frames and looks choppy. 0 turns it off.");
    }

    auto interval = static_cast<int>(anim.reduced_rate_interval);

    if (ImGui::SliderInt("Reduced Rate Interval", &interval, 2, 10)) {
      anim.reduced_rate_interval = static_cast<std::uint32_t>(interval);
    }

    bracket_edit(state, target, node, anim, pending, "Edit Animator");

    ImGui::SliderFloat("Cull Below", &anim.culled_screen_size, 0.0f, 0.5f, "%.3f");
    bracket_edit(state, target, node, anim, pending, "Edit Animator");

    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("Below this share of the view's height the mesh counts as unseen, so the culling mode applies. 0 turns it off.");
    }
  }

  {
    const auto before = anim;

    if (ImGui::Checkbox("Apply Root Motion", &anim.apply_root_motion)) {
      anim.root_motion_joint_index = -1;
      state.push_command(target, std::make_unique<modify_component_command<sbx::scenes::animator>>(node.id(), before, anim, "Edit Animator"));
    }
  }

  if (anim.apply_root_motion) {
    const auto& joints = mesh->skeleton()->joints();

    // Picked from the skeleton; empty lets the animator find the joint the clips move.
    if (ImGui::BeginCombo("Root Joint", anim.root_motion_joint.empty() ? "(automatic)" : anim.root_motion_joint.c_str())) {
      const auto pick = [&](const std::string& name) {
        const auto before = anim;
        anim.root_motion_joint = name;
        anim.root_motion_joint_index = -1;
        state.push_command(target, std::make_unique<modify_component_command<sbx::scenes::animator>>(node.id(), before, anim, "Edit Animator"));
      };

      if (ImGui::Selectable("(automatic)", anim.root_motion_joint.empty()) && !anim.root_motion_joint.empty()) {
        pick(std::string{});
      }

      for (const auto& joint : joints) {
        if (ImGui::Selectable(joint.name.c_str(), joint.name == anim.root_motion_joint) && joint.name != anim.root_motion_joint) {
          pick(joint.name);
        }
      }

      ImGui::EndCombo();
    }

    if (anim.root_motion_joint_index >= 0 && static_cast<std::size_t>(anim.root_motion_joint_index) < joints.size()) {
      ImGui::TextDisabled("Moving by: %s", joints[static_cast<std::size_t>(anim.root_motion_joint_index)].name.c_str());
    } else if (anim.root_motion_joint_index == -2) {
      ImGui::TextColored(ImVec4{1.0f, 0.6f, 0.2f, 1.0f}, ICON_MDI_ALERT " No joint carries root motion; pick one.");
    }

    const auto before = anim;

    auto toggled = ImGui::Checkbox("Bake Vertical Into Pose", &anim.bake_vertical_root_motion);
    toggled |= ImGui::Checkbox("Bake Rotation Into Pose", &anim.bake_root_rotation);

    if (toggled) {
      state.push_command(target, std::make_unique<modify_component_command<sbx::scenes::animator>>(node.id(), before, anim, "Edit Animator"));
    }
  }

  if (ImGui::TreeNodeEx("IK", ImGuiTreeNodeFlags_None)) {
    const auto& joints = mesh->skeleton()->joints();

    const auto push_edit = [&](const sbx::scenes::animator& before) {
      state.push_command(target, std::make_unique<modify_component_command<sbx::scenes::animator>>(node.id(), before, anim, "Edit Animator"));
    };

    // A joint picker over the skeleton; picking re-resolves on the next evaluation.
    const auto joint_combo = [&](const char* label, std::string& name, const char* none_label) -> bool {
      auto changed = false;

      if (ImGui::BeginCombo(label, name.empty() ? none_label : name.c_str())) {
        if (ImGui::Selectable(none_label, name.empty()) && !name.empty()) {
          name.clear();
          changed = true;
        }

        for (const auto& joint : joints) {
          if (ImGui::Selectable(joint.name.c_str(), joint.name == name) && joint.name != name) {
            name = joint.name;
            changed = true;
          }
        }

        ImGui::EndCombo();
      }

      return changed;
    };

    auto removed = std::optional<std::size_t>{};

    for (auto index = std::size_t{0u}; index < anim.ik_chains.size(); ++index) {
      auto& chain = anim.ik_chains[index];

      ImGui::PushID(static_cast<int>(index));
      ImGui::SeparatorText(chain.name.empty() ? "(unnamed chain)" : chain.name.c_str());

      draw_text_field("Name", chain.name);
      bracket_edit(state, target, node, anim, pending, "Edit Animator");

      {
        const auto before = anim;

        if (joint_combo("End Joint", chain.end_joint, "(none)")) {
          chain.joints = {-1, -1, -1};
          push_edit(before);
        }
      }

      if (chain.joints[0] >= 0 && chain.joints[2] >= 0 && static_cast<std::size_t>(chain.joints[2]) < joints.size()) {
        ImGui::TextDisabled("%s > %s > %s", joints[static_cast<std::size_t>(chain.joints[0])].name.c_str(), joints[static_cast<std::size_t>(chain.joints[1])].name.c_str(), joints[static_cast<std::size_t>(chain.joints[2])].name.c_str());
      } else if (chain.joints[0] == -2) {
        ImGui::TextColored(ImVec4{1.0f, 0.6f, 0.2f, 1.0f}, ICON_MDI_ALERT " Needs an end joint with a parent and grandparent.");
      }

      {
        const auto before = anim;

        if (ImGui::Checkbox("Foot Placement", &chain.foot_placement)) {
          push_edit(before);
        }
      }

      if (ImGui::Button(ICON_MDI_TRASH_CAN " Remove Chain")) {
        removed = index;
      }

      ImGui::PopID();
    }

    if (removed) {
      const auto before = anim;
      anim.ik_chains.erase(anim.ik_chains.begin() + static_cast<std::ptrdiff_t>(*removed));
      push_edit(before);
    }

    if (ImGui::Button(ICON_MDI_PLUS " IK Chain")) {
      const auto before = anim;
      anim.ik_chains.push_back(sbx::scenes::animator_ik_chain{.name = fmt::format("Chain {}", anim.ik_chains.size())});
      push_edit(before);
    }

    if (std::ranges::any_of(anim.ik_chains, &sbx::scenes::animator_ik_chain::foot_placement)) {
      ImGui::SeparatorText("Foot Placement");

      ImGui::DragFloat("Ground Search", &anim.foot_reach, 0.01f, 0.05f, 5.0f, "%.2f m");
      bracket_edit(state, target, node, anim, pending, "Edit Animator");

      {
        const auto before = anim;

        if (draw_layer_mask_field(state, "Ground Layers", anim.foot_ground_layers)) {
          push_edit(before);
        }
      }

      ImGui::TextDisabled("Feet follow the ground's height relative to the node, and the hips drop so the lower foot reaches.");
    }

    ImGui::SeparatorText("Look At");

    {
      const auto before = anim;

      if (joint_combo("Head Joint", anim.look_at_joint, "(none)")) {
        anim.look_at_joint_index = -1;
        push_edit(before);
      }
    }

    if (!anim.look_at_joint.empty()) {
      auto spine = static_cast<int>(anim.look_at_spine_joints);

      if (ImGui::SliderInt("Spine Joints", &spine, 0, 6)) {
        anim.look_at_spine_joints = static_cast<std::uint32_t>(spine);
      }

      bracket_edit(state, target, node, anim, pending, "Edit Animator");

      ImGui::SliderAngle("Max Turn", &anim.look_at_clamp, 0.0f, 180.0f);
      bracket_edit(state, target, node, anim, pending, "Edit Animator");

      ImGui::TextDisabled("Scripts aim it with Animator.SetLookAt; the head's forward is the model's +Z.");
    }

    ImGui::TreePop();
  }

  // Live playback per layer; layers appear once the animator has evaluated.
  const auto& layers = anim.graph->layers();

  for (auto index = std::size_t{0u}; index < std::min(layers.size(), anim.layers.size()); ++index) {
    const auto& states = layers[index].states;
    const auto& runtime = anim.layers[index];

    ImGui::PushID(static_cast<int>(index));

    const auto current_state_it = std::ranges::find(states, runtime.current_state_id, &sbx::assets::animation_state::id);
    ImGui::Text("%s: %s", layers[index].name.c_str(), current_state_it != states.end() ? current_state_it->name.c_str() : "(none)");

    if (index > 0u) {
      ImGui::SameLine();
      ImGui::TextDisabled("(weight %.2f)", runtime.weight);
    }

    // Always drawn so the row height doesn't change as transitions start and stop.
    auto overlay = std::string{"Not transitioning"};
    auto alpha = 0.0f;

    if (runtime.transition_target_state_id.has_value()) {
      const auto target_state_it = std::ranges::find(states, *runtime.transition_target_state_id, &sbx::assets::animation_state::id);
      alpha = (runtime.transition_duration > 0.0f) ? std::clamp(runtime.transition_time / runtime.transition_duration, 0.0f, 1.0f) : 1.0f;
      overlay = fmt::format("-> {} ({:.0f}%)", target_state_it != states.end() ? target_state_it->name.c_str() : "(none)", alpha * 100.0f);
    }

    ImGui::ProgressBar(alpha, ImVec2{-1.0f, 0.0f}, overlay.c_str());

    ImGui::PopID();
  }

  // For testing: set parameter values live, like gameplay code would. States and transitions are edited in the graph editor.
  if (!anim.parameters.empty() && ImGui::TreeNodeEx("Parameters", ImGuiTreeNodeFlags_DefaultOpen)) {
    for (auto& [name, value] : anim.parameters) {
      ImGui::PushID(name.c_str());

      std::visit([&](auto& current) {
        using value_type = std::decay_t<decltype(current)>;

        if constexpr (std::is_same_v<value_type, std::float_t>) {
          ImGui::DragFloat(name.c_str(), &current, 0.05f);
          bracket_edit(state, target, node, anim, pending, "Edit Animator");
        } else if constexpr (std::is_same_v<value_type, bool>) {
          const auto before = anim;

          if (ImGui::Checkbox(name.c_str(), &current)) {
            state.push_command(target, std::make_unique<modify_component_command<sbx::scenes::animator>>(node.id(), before, anim, "Edit Animator"));
          }
        } else if constexpr (std::is_same_v<value_type, std::int32_t>) {
          ImGui::DragInt(name.c_str(), &current);
          bracket_edit(state, target, node, anim, pending, "Edit Animator");
        } else {
          ImGui::AlignTextToFramePadding();
          ImGui::TextUnformatted(name.c_str());
          ImGui::SameLine();

          if (ImGui::Button("Fire")) {
            const auto before = anim;
            current.set = true;
            state.push_command(target, std::make_unique<modify_component_command<sbx::scenes::animator>>(node.id(), before, anim, "Edit Animator"));
          }
        }
      }, value);

      ImGui::PopID();
    }

    ImGui::TreePop();
  }
}

auto draw_directional_light_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void {
  if (!draw_component_header<sbx::scenes::directional_light>(state, target, node, ICON_MDI_WHITE_BALANCE_SUNNY, "Directional Light")) {
    return;
  }

  auto& light = node.get_component<sbx::scenes::directional_light>();
  static auto pending = std::optional<sbx::scenes::directional_light>{};

  draw_color_field("Color", light.color);
  bracket_edit(state, target, node, light, pending, "Edit Directional Light");
  ImGui::DragFloat("Intensity", &light.intensity, 0.05f, 0.0f, 1000.0f);
  bracket_edit(state, target, node, light, pending, "Edit Directional Light");

  {
    const auto before = light;
    if (ImGui::Checkbox("Casts Shadows", &light.casts_shadows)) {
      state.push_command(target, std::make_unique<modify_component_command<sbx::scenes::directional_light>>(node.id(), before, light, "Edit Directional Light"));
    }
  }

  ImGui::DragFloat("Shadow Distance", &light.shadow_distance, 0.5f, 1.0f, 1000.0f);
  bracket_edit(state, target, node, light, pending, "Edit Directional Light");
  ImGui::DragFloat("Shadow Depth Bias", &light.shadow_depth_bias, 0.05f, 0.0f, 10.0f);
  bracket_edit(state, target, node, light, pending, "Edit Directional Light");
  ImGui::DragFloat("Shadow Normal Bias", &light.shadow_normal_bias, 0.05f, 0.0f, 3.0f);
  bracket_edit(state, target, node, light, pending, "Edit Directional Light");
  ImGui::DragFloat("Sun Angular Diameter", &light.shadow_angular_diameter, 0.01f, 0.0f, 10.0f, "%.2f deg");
  bracket_edit(state, target, node, light, pending, "Edit Directional Light");
  ImGui::DragFloat("Contact Shadow Length", &light.contact_shadow_length, 0.005f, 0.0f, 2.0f, "%.3f m");
  bracket_edit(state, target, node, light, pending, "Edit Directional Light");
}

// The shadow rows spot and point lights share: Casts Shadows, the tile resolution, both biases and the shadow casters.
template<typename Light>
auto draw_local_light_shadow_rows(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node, Light& light, std::optional<Light>& pending, const char* command_name) -> void {
  {
    const auto before = light;

    if (ImGui::Checkbox("Casts Shadows", &light.casts_shadows)) {
      state.push_command(target, std::make_unique<modify_component_command<Light>>(node.id(), before, light, command_name));
    }
  }

  ImGui::BeginDisabled(!light.casts_shadows);

  {
    static constexpr auto resolutions = std::array<std::uint32_t, 4u>{256u, 512u, 1024u, 2048u};
    static constexpr auto labels = std::array<const char*, 4u>{"256", "512", "1024", "2048"};

    const auto current = std::ranges::find(resolutions, light.shadow_resolution);
    auto index = current != resolutions.end() ? static_cast<int>(current - resolutions.begin()) : 1;

    if (ImGui::Combo("Shadow Resolution", &index, labels.data(), static_cast<int>(labels.size()))) {
      const auto before = light;
      light.shadow_resolution = resolutions[static_cast<std::size_t>(index)];
      state.push_command(target, std::make_unique<modify_component_command<Light>>(node.id(), before, light, command_name));
    }
  }

  ImGui::DragFloat("Shadow Depth Bias", &light.shadow_depth_bias, 0.05f, 0.0f, 10.0f);
  bracket_edit(state, target, node, light, pending, command_name);
  ImGui::DragFloat("Shadow Normal Bias", &light.shadow_normal_bias, 0.05f, 0.0f, 3.0f);
  bracket_edit(state, target, node, light, pending, command_name);

  {
    const auto before = light;

    if (draw_layer_mask_field(state, "Shadow Casters", light.shadow_caster_mask)) {
      state.push_command(target, std::make_unique<modify_component_command<Light>>(node.id(), before, light, command_name));
    }

    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("The layers whose objects cast this light's shadows. Leave out the carrier's layer for a lamp on a character.");
    }
  }

  ImGui::EndDisabled();
}

auto draw_point_light_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void {
  if (!draw_component_header<sbx::scenes::point_light>(state, target, node, ICON_MDI_LIGHTBULB_OUTLINE, "Point Light")) {
    return;
  }

  auto& light = node.get_component<sbx::scenes::point_light>();
  static auto pending = std::optional<sbx::scenes::point_light>{};

  draw_color_field("Color", light.color);
  bracket_edit(state, target, node, light, pending, "Edit Point Light");
  ImGui::DragFloat("Intensity", &light.intensity, 0.05f, 0.0f, 1000.0f);
  bracket_edit(state, target, node, light, pending, "Edit Point Light");
  ImGui::DragFloat("Range", &light.range, 0.05f, 0.0f, 10000.0f);
  bracket_edit(state, target, node, light, pending, "Edit Point Light");

  draw_local_light_shadow_rows(state, target, node, light, pending, "Edit Point Light");
}

auto draw_spot_light_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void {
  if (!draw_component_header<sbx::scenes::spot_light>(state, target, node, ICON_MDI_FLASHLIGHT, "Spot Light")) {
    return;
  }

  auto& light = node.get_component<sbx::scenes::spot_light>();
  static auto pending = std::optional<sbx::scenes::spot_light>{};

  draw_color_field("Color", light.color);
  bracket_edit(state, target, node, light, pending, "Edit Spot Light");
  ImGui::DragFloat("Intensity", &light.intensity, 0.05f, 0.0f, 1000.0f);
  bracket_edit(state, target, node, light, pending, "Edit Spot Light");
  ImGui::DragFloat("Range", &light.range, 0.05f, 0.0f, 10000.0f);
  bracket_edit(state, target, node, light, pending, "Edit Spot Light");

  // Angles are stored in radians; SliderAngle edits a radians value in degrees.
  ImGui::SliderAngle("Inner Angle", &light.inner_angle, 0.0f, 90.0f);
  bracket_edit(state, target, node, light, pending, "Edit Spot Light");
  ImGui::SliderAngle("Outer Angle", &light.outer_angle, 0.0f, 90.0f);
  bracket_edit(state, target, node, light, pending, "Edit Spot Light");

  draw_local_light_shadow_rows(state, target, node, light, pending, "Edit Spot Light");
}

// "Master/SFX/Weapons"; an unknown or nil id is Master, matching how audio_module routes it.
auto mixer_group_path(const std::vector<sbx::core::mixer_group>& groups, const sbx::math::uuid& id) -> std::string {
  auto path = std::string{};
  auto current = std::ranges::find(groups, id, &sbx::core::mixer_group::id);

  if (current == groups.end()) {
    current = groups.begin();
  }

  for (auto steps = std::size_t{0u}; steps <= groups.size() && current != groups.end(); ++steps) {
    path = path.empty() ? current->name : fmt::format("{}/{}", current->name, path);
    current = std::ranges::find(groups, current->parent, &sbx::core::mixer_group::id);
  }

  return path;
}

auto draw_audio_source_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void {
  if (!draw_component_header<sbx::scenes::audio_source>(state, target, node, ICON_MDI_VOLUME_HIGH, "Audio Source")) {
    return;
  }

  auto& source = node.get_component<sbx::scenes::audio_source>();
  static auto pending = std::optional<sbx::scenes::audio_source>{};

  const auto push_edit = [&](const sbx::scenes::audio_source& before) {
    state.push_command(target, std::make_unique<modify_component_command<sbx::scenes::audio_source>>(node.id(), before, source, "Edit Audio Source"));
  };

  {
    const auto before = source;

    if (draw_property_row("Clip", [&] { return draw_audio_clip_picker(state, "##audio_source_clip_picker_popup", source.clip); })) {
      push_edit(before);
    }
  }

  if (source.clip.is_loaded()) {
    ImGui::TextDisabled("%.2f s, %u Hz, %s", source.clip->duration(), source.clip->sample_rate(), source.clip->channels() == 1u ? "mono" : "stereo");
  }

  {
    const auto before = source;
    const auto& groups = sbx::core::engine::project().mixer_groups();

    if (ImGui::BeginCombo("Output", mixer_group_path(groups, source.mixer_group).c_str())) {
      for (const auto& group : groups) {
        const auto is_selected = group.id == source.mixer_group || (group.id == sbx::core::master_mixer_group_id && source.mixer_group == sbx::math::uuid::nil());

        if (ImGui::Selectable(mixer_group_path(groups, group.id).c_str(), is_selected) && !is_selected) {
          source.mixer_group = group.id;
          push_edit(before);
        }
      }

      ImGui::EndCombo();
    }
  }

  ImGui::SliderFloat("Volume", &source.volume, 0.0f, 1.0f);
  bracket_edit(state, target, node, source, pending, "Edit Audio Source");
  ImGui::DragFloat("Pitch", &source.pitch, 0.01f, 0.01f, 3.0f);
  bracket_edit(state, target, node, source, pending, "Edit Audio Source");

  {
    const auto before = source;

    auto toggled = ImGui::Checkbox("Loop", &source.loop);
    toggled |= ImGui::Checkbox("Play On Awake", &source.play_on_awake);
    toggled |= ImGui::Checkbox("Spatial", &source.spatial);

    if (toggled) {
      push_edit(before);
    }
  }

  auto priority = static_cast<int>(source.priority);

  if (ImGui::SliderInt("Priority", &priority, 0, 255)) {
    source.priority = static_cast<std::uint8_t>(priority);
  }

  bracket_edit(state, target, node, source, pending, "Edit Audio Source");

  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("0 is most important. When too many sounds play at once, the highest values go silent first.");
  }

  ImGui::BeginDisabled(!source.spatial);
  ImGui::SeparatorText("3D Sound");

  ImGui::DragFloat("Min Distance", &source.min_distance, 0.1f, 0.01f, source.max_distance);
  bracket_edit(state, target, node, source, pending, "Edit Audio Source");
  ImGui::DragFloat("Max Distance", &source.max_distance, 0.1f, source.min_distance, 100000.0f);
  bracket_edit(state, target, node, source, pending, "Edit Audio Source");

  {
    const auto before = source;
    static constexpr auto rolloff_labels = std::array<const char*, 2u>{"Inverse", "Linear"};
    auto rolloff_index = static_cast<int>(source.rolloff);

    if (ImGui::Combo("Rolloff", &rolloff_index, rolloff_labels.data(), static_cast<int>(rolloff_labels.size()))) {
      source.rolloff = static_cast<sbx::scenes::audio_rolloff>(rolloff_index);
      push_edit(before);
    }
  }

  ImGui::DragFloat("Doppler Level", &source.doppler_level, 0.01f, 0.0f, 5.0f);
  bracket_edit(state, target, node, source, pending, "Edit Audio Source");

  ImGui::EndDisabled();

  // Transport controls drive runtime state only, like Particle Effect's, so they aren't undoable.
  if (!sbx::core::engine::get_module<sbx::scenes::scenes_module>().is_simulating()) {
    return;
  }

  ImGui::SeparatorText("Playback");

  const auto is_playing = source.playback == sbx::scenes::audio_playback_state::playing;

  ImGui::BeginDisabled(!source.clip.is_valid());

  if (is_playing) {
    if (ImGui::Button(ICON_MDI_PAUSE " Pause")) {
      source.playback = sbx::scenes::audio_playback_state::paused;
    }
  } else if (ImGui::Button(ICON_MDI_PLAY " Play")) {
    source.restart = source.playback == sbx::scenes::audio_playback_state::stopped;
    source.playback = sbx::scenes::audio_playback_state::playing;
  }

  ImGui::EndDisabled();
  ImGui::SameLine();
  ImGui::BeginDisabled(source.playback == sbx::scenes::audio_playback_state::stopped);

  if (ImGui::Button(ICON_MDI_STOP " Stop")) {
    source.playback = sbx::scenes::audio_playback_state::stopped;
  }

  ImGui::EndDisabled();

  const auto duration = source.clip.is_loaded() ? source.clip->duration() : 0.0f;

  ImGui::ProgressBar(duration > 0.0f ? source.time / duration : 0.0f, ImVec2{-1.0f, 0.0f}, fmt::format("{:.2f} / {:.2f} s", source.time, duration).c_str());
}

auto draw_audio_listener_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void {
  if (!draw_component_header<sbx::scenes::audio_listener>(state, target, node, ICON_MDI_EAR_HEARING, "Audio Listener")) {
    return;
  }

  auto& listener = node.get_component<sbx::scenes::audio_listener>();
  static auto pending = std::optional<sbx::scenes::audio_listener>{};

  ImGui::SliderFloat("Volume", &listener.volume, 0.0f, 1.0f);
  bracket_edit(state, target, node, listener, pending, "Edit Audio Listener");

  auto active_listeners = std::size_t{0u};

  for ([[maybe_unused]] const auto entity : target.query<sbx::scenes::audio_listener>(sbx::ecs::exclude<sbx::scenes::inactive>)) {
    ++active_listeners;
  }

  if (active_listeners > 1u) {
    ImGui::TextColored(ImVec4{1.0f, 0.75f, 0.2f, 1.0f}, ICON_MDI_ALERT " More than one active listener; only one is used.");
  }
}

auto draw_decal_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void {
  if (!draw_component_header<sbx::scenes::decal>(state, target, node, ICON_MDI_STICKER_OUTLINE, "Decal")) {
    return;
  }

  auto& projector = node.get_component<sbx::scenes::decal>();
  static auto pending = std::optional<sbx::scenes::decal>{};

  {
    const auto before = projector;

    auto changed = draw_property_row("Albedo", [&] { return draw_texture_picker(state, "##decal_albedo_picker", projector.albedo, sbx::graphics::format::r8g8b8a8_srgb); });
    changed |= draw_property_row("Normal", [&] { return draw_texture_picker(state, "##decal_normal_picker", projector.normal, sbx::graphics::format::r8g8b8a8_unorm); });

    if (changed) {
      state.push_command(target, std::make_unique<modify_component_command<sbx::scenes::decal>>(node.id(), before, projector, "Edit Decal"));
    }
  }

  draw_color_field("Color", projector.color);
  bracket_edit(state, target, node, projector, pending, "Edit Decal");
  ImGui::SliderFloat("Opacity", &projector.opacity, 0.0f, 1.0f);
  bracket_edit(state, target, node, projector, pending, "Edit Decal");
  ImGui::SliderFloat("Normal Strength", &projector.normal_strength, 0.0f, 2.0f);
  bracket_edit(state, target, node, projector, pending, "Edit Decal");

  // Angles are stored in radians; SliderAngle edits a radians value in degrees.
  ImGui::SliderAngle("Angle Fade Start", &projector.angle_fade_start, 0.0f, 180.0f);
  bracket_edit(state, target, node, projector, pending, "Edit Decal");
  ImGui::SliderAngle("Angle Fade End", &projector.angle_fade_end, 0.0f, 180.0f);
  bracket_edit(state, target, node, projector, pending, "Edit Decal");
  ImGui::SliderFloat("Edge Fade", &projector.edge_fade, 0.0f, 1.0f);
  bracket_edit(state, target, node, projector, pending, "Edit Decal");
  ImGui::DragInt("Sort Order", &projector.sort_order, 0.1f);
  bracket_edit(state, target, node, projector, pending, "Edit Decal");

  ImGui::TextDisabled("Projects along the node's -Z; scale the node to size the box.");
}

auto draw_reflection_probe_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void {
  if (!draw_component_header<sbx::scenes::reflection_probe>(state, target, node, ICON_MDI_MIRROR, "Reflection Probe")) {
    return;
  }

  auto& probe = node.get_component<sbx::scenes::reflection_probe>();
  static auto pending = std::optional<sbx::scenes::reflection_probe>{};

  auto extents = std::array<std::float_t, 3u>{probe.box_extents.x(), probe.box_extents.y(), probe.box_extents.z()};

  if (draw_vector3_control("Box Extents", extents, 5.0f, 0.05f, 0.01f, 10000.0f).changed) {
    probe.box_extents = sbx::math::vector3{extents[0], extents[1], extents[2]};
  }

  bracket_edit(state, target, node, probe, pending, "Edit Reflection Probe");
  ImGui::DragFloat("Blend Distance", &probe.blend_distance, 0.05f, 0.0f, 100.0f);
  bracket_edit(state, target, node, probe, pending, "Edit Reflection Probe");
  ImGui::DragFloat("Intensity", &probe.intensity, 0.01f, 0.0f, 10.0f);
  bracket_edit(state, target, node, probe, pending, "Edit Reflection Probe");
  ImGui::DragInt("Importance", &probe.importance, 0.1f);
  bracket_edit(state, target, node, probe, pending, "Edit Reflection Probe");

  {
    const auto before = probe;

    if (ImGui::Checkbox("Box Projection", &probe.box_projection)) {
      state.push_command(target, std::make_unique<modify_component_command<sbx::scenes::reflection_probe>>(node.id(), before, probe, "Edit Reflection Probe"));
    }
  }

  {
    static constexpr auto resolutions = std::array<std::uint32_t, 3u>{128u, 256u, 512u};
    static constexpr auto labels = std::array<const char*, 3u>{"128", "256", "512"};

    const auto current = std::ranges::find(resolutions, probe.resolution);
    auto index = current != resolutions.end() ? static_cast<int>(current - resolutions.begin()) : 0;

    if (ImGui::Combo("Resolution", &index, labels.data(), static_cast<int>(labels.size()))) {
      const auto before = probe;
      probe.resolution = resolutions[static_cast<std::size_t>(index)];
      state.push_command(target, std::make_unique<modify_component_command<sbx::scenes::reflection_probe>>(node.id(), before, probe, "Edit Reflection Probe"));
    }
  }

  ImGui::DragFloat("Near Plane", &probe.near_plane, 0.01f, 0.01f, 100.0f);
  bracket_edit(state, target, node, probe, pending, "Edit Reflection Probe");
  ImGui::DragFloat("Far Plane", &probe.far_plane, 1.0f, 1.0f, 100000.0f);
  bracket_edit(state, target, node, probe, pending, "Edit Reflection Probe");

  {
    const auto before = probe;

    if (draw_property_row("Baked", [&] { return draw_environment_map_picker(state, "##reflection_probe_baked_picker", probe.baked); })) {
      state.push_command(target, std::make_unique<modify_component_command<sbx::scenes::reflection_probe>>(node.id(), before, probe, "Edit Reflection Probe"));
    }
  }

  const auto is_capturing = sbx::core::engine::get_module<sbx::render::scene_renderer_module>().is_capturing();

  ImGui::BeginDisabled(is_capturing);

  if (ImGui::Button(ICON_MDI_CAMERA_IRIS " Bake")) {
    bake_reflection_probe(state, target, node);
  }

  ImGui::EndDisabled();

  if (is_capturing) {
    ImGui::SameLine();
    ImGui::TextDisabled("Capturing...");
  }
}

auto draw_world_environment_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void {
  draw_reflected_section<sbx::scenes::world_environment>(state, target, node, ICON_MDI_EARTH, "World Environment");

  auto active_count = 0;

  for (auto&& [entity, environment] : target.query<sbx::scenes::world_environment>(sbx::ecs::exclude<sbx::scenes::inactive>).each()) {
    ++active_count;
  }

  if (active_count > 1) {
    ImGui::TextColored(ImVec4{1.0f, 0.6f, 0.2f, 1.0f}, ICON_MDI_ALERT " %d active World Environments: the scene uses the first. A camera can pick one with its Environment field.", active_count);
  }
}

auto draw_particle_effect_instance_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void {
  if (!draw_component_header<sbx::particles::particle_effect>(state, target, node, ICON_MDI_FIREWORK, "Particle Effect")) {
    return;
  }

  auto& instance = node.get_component<sbx::particles::particle_effect>();

  {
    const auto before = instance;

    if (draw_property_row("Effect", [&] { return draw_particle_effect_picker(state, "##particle_effect_picker_popup", instance.effect); })) {
      state.push_command(target, std::make_unique<modify_component_command<sbx::particles::particle_effect>>(node.id(), before, instance, "Edit Particle Effect"));
    }
  }

  if (instance.effect.is_valid()) {
    ImGui::Text("Emitters: %zu", instance.effect->emitters().size());
  } else {
    ImGui::TextDisabled("No effect assigned.");
  }

  {
    const auto before = instance;

    if (ImGui::Checkbox("Loop", &instance.loop)) {
      state.push_command(target, std::make_unique<modify_component_command<sbx::particles::particle_effect>>(node.id(), before, instance, "Edit Particle Effect"));
    }

    ImGui::BeginDisabled(instance.loop);

    if (ImGui::DragFloat("Duration", &instance.duration, 0.05f, 0.01f, 3600.0f)) {
      state.push_command(target, std::make_unique<modify_component_command<sbx::particles::particle_effect>>(node.id(), before, instance, "Edit Particle Effect"));
    }

    ImGui::EndDisabled();
  }

  ImGui::SeparatorText("Playback");

  // Transport controls aren't authored data, so only Loop is undoable.

  const auto is_playing = instance.playback == sbx::particles::particle_playback_state::playing;
  const auto is_stopped = instance.playback == sbx::particles::particle_playback_state::stopped;

  ImGui::BeginDisabled(!instance.effect.is_valid());

  if (is_playing) {
    if (ImGui::Button(ICON_MDI_PAUSE " Pause")) {
      instance.playback = sbx::particles::particle_playback_state::paused;
    }
  } else if (ImGui::Button(ICON_MDI_PLAY " Play")) {
    instance.playback = sbx::particles::particle_playback_state::playing;
  }

  ImGui::EndDisabled();

  ImGui::SameLine();

  ImGui::BeginDisabled(is_stopped);

  if (ImGui::Button(ICON_MDI_STOP " Stop")) {
    // particles_module clears the emitters next frame.
    instance.playback = sbx::particles::particle_playback_state::stopped;
    instance.elapsed = 0.0f;
  }

  ImGui::EndDisabled();

  ImGui::SameLine();
  ImGui::TextDisabled("(%s)", is_playing ? "Playing" : is_stopped ? "Stopped" : "Paused");
}

auto draw_rigidbody_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void {
  if (!draw_component_header<sbx::physics::rigidbody>(state, target, node, ICON_MDI_SOCCER, "Rigidbody")) {
    return;
  }

  auto& body = node.get_component<sbx::physics::rigidbody>();
  static auto pending = std::optional<sbx::physics::rigidbody>{};

  static constexpr auto body_type_names = std::array<const char*, 3u>{"Dynamic", "Kinematic", "Static"};
  const auto current_index = static_cast<std::size_t>(body.type);

  if (ImGui::BeginCombo("Body Type", body_type_names[current_index])) {
    for (auto index = std::size_t{0u}; index < body_type_names.size(); ++index) {
      const auto is_selected = (index == current_index);

      if (ImGui::Selectable(body_type_names[index], is_selected) && index != current_index) {
        const auto before = body;
        body.type = static_cast<sbx::physics::body_type>(index);
        state.push_command(target, std::make_unique<modify_component_command<sbx::physics::rigidbody>>(node.id(), before, body, "Edit Rigidbody"));
      }

      if (is_selected) {
        ImGui::SetItemDefaultFocus();
      }
    }

    ImGui::EndCombo();
  }

  {
    ImGui::BeginDisabled(body.type != sbx::physics::body_type::dynamic_body);

    const auto before = body;
    static constexpr auto collision_detection_names = std::array<const char*, 2u>{"Discrete", "Continuous"};
    auto mode_index = static_cast<int>(body.collision_detection);

    if (ImGui::Combo("Collision Detection", &mode_index, collision_detection_names.data(), static_cast<int>(collision_detection_names.size()))) {
      body.collision_detection = static_cast<sbx::physics::collision_detection_mode>(mode_index);
      state.push_command(target, std::make_unique<modify_component_command<sbx::physics::rigidbody>>(node.id(), before, body, "Edit Rigidbody"));
    }

    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
      ImGui::SetTooltip("Continuous stops fast dynamic bodies at static geometry they'd otherwise pass through in one step (bullets, thrown objects). Costs a sweep per fast body per step.");
    }

    ImGui::EndDisabled();
  }

  // inverse_mass is the stored value; this edits its reciprocal.
  auto mass = (body.inverse_mass > 0.0f) ? (1.0f / body.inverse_mass) : 0.0f;

  if (ImGui::DragFloat("Mass (kg)", &mass, 0.05f, 0.0f, 100000.0f)) {
    body.inverse_mass = (mass > 0.0f) ? (1.0f / mass) : 0.0f;
  }

  bracket_edit(state, target, node, body, pending, "Edit Rigidbody");

  ImGui::DragFloat("Linear Damping", &body.linear_damping, 0.005f, 0.0f, 10.0f);
  bracket_edit(state, target, node, body, pending, "Edit Rigidbody");
  ImGui::DragFloat("Angular Damping", &body.angular_damping, 0.005f, 0.0f, 10.0f);
  bracket_edit(state, target, node, body, pending, "Edit Rigidbody");
  ImGui::DragFloat("Gravity Scale", &body.gravity_scale, 0.05f, -10.0f, 10.0f);
  bracket_edit(state, target, node, body, pending, "Edit Rigidbody");

  auto linear_velocity = std::array<std::float_t, 3u>{body.linear_velocity.x(), body.linear_velocity.y(), body.linear_velocity.z()};

  if (draw_vector3_control("Linear Velocity", linear_velocity, 0.0f, 0.05f).changed) {
    body.linear_velocity = sbx::math::vector3{linear_velocity[0], linear_velocity[1], linear_velocity[2]};
  }

  bracket_edit(state, target, node, body, pending, "Edit Rigidbody");

  auto angular_velocity = std::array<std::float_t, 3u>{body.angular_velocity.x(), body.angular_velocity.y(), body.angular_velocity.z()};

  if (draw_vector3_control("Angular Velocity", angular_velocity, 0.0f, 0.05f).changed) {
    body.angular_velocity = sbx::math::vector3{angular_velocity[0], angular_velocity[1], angular_velocity[2]};
  }

  bracket_edit(state, target, node, body, pending, "Edit Rigidbody");
}

auto draw_character_controller_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void {
  if (!draw_component_header<sbx::physics::character_controller>(state, target, node, ICON_MDI_HUMAN_HANDSDOWN, "Character Controller")) {
    return;
  }

  auto& controller = node.get_component<sbx::physics::character_controller>();
  static auto pending = std::optional<sbx::physics::character_controller>{};

  if (node.has_component<sbx::physics::rigidbody>()) {
    ImGui::TextColored(ImVec4{1.0f, 0.7f, 0.2f, 1.0f}, ICON_MDI_ALERT_OUTLINE " Also has a Rigidbody -- the controller is ignored.");
  }

  ImGui::DragFloat("Height##controller_height", &controller.height, 0.01f, 0.02f, 20.0f);
  bracket_edit(state, target, node, controller, pending, "Edit Character Controller");
  ImGui::DragFloat("Radius##controller_radius", &controller.radius, 0.01f, 0.01f, 10.0f);
  bracket_edit(state, target, node, controller, pending, "Edit Character Controller");

  auto center = std::array<std::float_t, 3u>{controller.center.x(), controller.center.y(), controller.center.z()};

  if (draw_vector3_control("Center", center, 0.0f, 0.05f).changed) {
    controller.center = sbx::math::vector3{center[0], center[1], center[2]};
  }

  bracket_edit(state, target, node, controller, pending, "Edit Character Controller");

  ImGui::DragFloat("Slope Limit", &controller.slope_limit, 0.5f, 0.0f, 90.0f, "%.1f deg");
  bracket_edit(state, target, node, controller, pending, "Edit Character Controller");
  ImGui::DragFloat("Step Offset", &controller.step_offset, 0.01f, 0.0f, 5.0f);
  bracket_edit(state, target, node, controller, pending, "Edit Character Controller");
  ImGui::DragFloat("Skin Width", &controller.skin_width, 0.001f, 0.001f, 0.5f, "%.3f");
  bracket_edit(state, target, node, controller, pending, "Edit Character Controller");
  ImGui::DragFloat("Min Move Distance", &controller.min_move_distance, 0.0005f, 0.0f, 0.5f, "%.4f");
  bracket_edit(state, target, node, controller, pending, "Edit Character Controller");

  if (controller.step_offset > controller.height) {
    ImGui::TextColored(ImVec4{1.0f, 0.7f, 0.2f, 1.0f}, ICON_MDI_ALERT_OUTLINE " Step Offset is taller than the controller.");
  }

  if (!sbx::core::engine::get_module<sbx::scenes::scenes_module>().is_simulating()) {
    return;
  }

  ImGui::SeparatorText("State");
  ImGui::Text("Grounded: %s", controller.is_grounded ? "yes" : "no");
  ImGui::Text("Velocity: %.2f, %.2f, %.2f", controller.velocity.x(), controller.velocity.y(), controller.velocity.z());
}

auto draw_nav_agent_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void {
  if (!draw_component_header<sbx::physics::nav_agent>(state, target, node, ICON_MDI_WALK, "Nav Agent")) {
    return;
  }

  auto& agent = node.get_component<sbx::physics::nav_agent>();
  static auto pending = std::optional<sbx::physics::nav_agent>{};

  ImGui::DragFloat("Radius##agent_radius", &agent.radius, 0.01f, 0.01f, 5.0f);
  bracket_edit(state, target, node, agent, pending, "Edit Nav Agent");
  ImGui::DragFloat("Height", &agent.height, 0.01f, 0.01f, 5.0f);
  bracket_edit(state, target, node, agent, pending, "Edit Nav Agent");
  ImGui::DragFloat("Base Offset", &agent.base_offset, 0.01f, -5.0f, 5.0f);
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("How far above the navmesh surface this node's pivot sits: half the height for a capsule centered on its own origin, 0 for a foot-pivoted model.");
  }
  bracket_edit(state, target, node, agent, pending, "Edit Nav Agent");
  ImGui::DragFloat("Max Speed", &agent.max_speed, 0.05f, 0.0f, 50.0f);
  bracket_edit(state, target, node, agent, pending, "Edit Nav Agent");
  ImGui::DragFloat("Max Acceleration", &agent.max_acceleration, 0.05f, 0.0f, 100.0f);
  bracket_edit(state, target, node, agent, pending, "Edit Nav Agent");
  ImGui::DragFloat("Collision Query Range", &agent.collision_query_range, 0.05f, 0.0f, 50.0f);
  bracket_edit(state, target, node, agent, pending, "Edit Nav Agent");
  ImGui::DragFloat("Path Optimization Range", &agent.path_optimization_range, 0.05f, 0.0f, 50.0f);
  bracket_edit(state, target, node, agent, pending, "Edit Nav Agent");
  ImGui::DragFloat("Separation Weight", &agent.separation_weight, 0.05f, 0.0f, 20.0f);
  bracket_edit(state, target, node, agent, pending, "Edit Nav Agent");
  ImGui::DragInt("Group", &agent.group, 0.1f, 0, 1000000);
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Agents with the same nonzero group never push each other apart. 0 means no group.");
  }
  bracket_edit(state, target, node, agent, pending, "Edit Nav Agent");
  ImGui::DragInt("Priority", &agent.priority, 0.1f, -1000, 1000);
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("An agent is only pushed aside by agents of equal or higher priority.");
  }
  bracket_edit(state, target, node, agent, pending, "Edit Nav Agent");
  ImGui::DragFloat("Speed Cap", &agent.speed_cap, 0.05f, 0.0f, 100.0f, "%.2f m/s");
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Upper bound on the speed, 0 for none. Scripts may change it every frame.");
  }
  bracket_edit(state, target, node, agent, pending, "Edit Nav Agent");
  ImGui::SliderFloat("Cohesion", &agent.cohesion, 0.0f, 1.0f, "%.2f");
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("How strongly the agent stays with its group. Needs a nonzero Group. Members slow down when they get too far ahead of the center of the group.");
  }
  bracket_edit(state, target, node, agent, pending, "Edit Nav Agent");
  ImGui::DragFloat("Cohesion Radius", &agent.cohesion_radius, 0.1f, 0.0f, 100.0f, "%.1f m");
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Distance from the center of the group up to which cohesion has no effect.");
  }
  bracket_edit(state, target, node, agent, pending, "Edit Nav Agent");
  ImGui::Checkbox("Following", &agent.following);
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Follows the goal a script sets every frame instead of a one time target.");
  }
  bracket_edit(state, target, node, agent, pending, "Edit Nav Agent");
  ImGui::DragInt("Profile", &agent.profile, 0.1f, 0, 15);
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Which agent profile, and so which baked navmesh, the agent walks on. Profiles are set up in the Navigation panel.");
  }
  bracket_edit(state, target, node, agent, pending, "Edit Nav Agent");
  ImGui::DragFloat("Max Turn Rate", &agent.max_turn_rate, 1.0f, 0.0f, 720.0f, "%.0f deg/s");
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Largest heading change per second, 0 for no limit. Set it for vehicles.");
  }
  bracket_edit(state, target, node, agent, pending, "Edit Nav Agent");
  ImGui::DragFloat("Min Turn Radius", &agent.min_turn_radius, 0.1f, 0.0f, 100.0f, "%.1f m");
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Tightest turn at speed, 0 for no limit. The heading changes by at most speed divided by this per second, so a fast wheeled vehicle swings wide.");
  }
  bracket_edit(state, target, node, agent, pending, "Edit Nav Agent");
  ImGui::DragFloat("Corner Smoothing", &agent.corner_smoothing, 0.1f, 0.0f, 20.0f, "%.1f m");
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Distance before a path corner at which the agent starts rounding it, 0 to steer straight at corners.");
  }
  bracket_edit(state, target, node, agent, pending, "Edit Nav Agent");
  ImGui::DragInt("Filter", &agent.filter_index, 0.1f, 0, static_cast<int>(sbx::physics::crowd::filter_count) - 1);
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Which path cost filter the agent plans with. Slot 0 allows every area at cost 1.");
  }
  bracket_edit(state, target, node, agent, pending, "Edit Nav Agent");

  {
    const auto before = agent;

    if (ImGui::Checkbox("Obstacle Avoidance", &agent.obstacle_avoidance_enabled)) {
      state.push_command(target, std::make_unique<modify_component_command<sbx::physics::nav_agent>>(node.id(), before, agent, "Edit Nav Agent"));
    }
  }

  ImGui::SameLine();

  {
    const auto before = agent;

    if (ImGui::Checkbox("Separation", &agent.separation_enabled)) {
      state.push_command(target, std::make_unique<modify_component_command<sbx::physics::nav_agent>>(node.id(), before, agent, "Edit Nav Agent"));
    }
  }

  ImGui::Separator();

  static constexpr auto state_names = std::array<const char*, 3u>{"Idle", "Moving", "Target Unreachable"};

  ImGui::TextDisabled("State: %s", state_names[static_cast<std::size_t>(agent.state)]);
  ImGui::TextDisabled("Velocity: %.2f, %.2f, %.2f", agent.velocity.x(), agent.velocity.y(), agent.velocity.z());
  ImGui::TextDisabled("Target: %.2f, %.2f, %.2f", agent.target.x(), agent.target.y(), agent.target.z());
}

auto draw_nav_area_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void {
  if (!draw_component_header<sbx::physics::nav_area>(state, target, node, ICON_MDI_ROAD, "Nav Area")) {
    return;
  }

  auto& area = node.get_component<sbx::physics::nav_area>();
  static auto pending = std::optional<sbx::physics::nav_area>{};

  ImGui::DragInt("Area", &area.area, 0.1f, 0, 63);
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("0 is blocked and 63 is the default. Every other id means what the game makes it mean through a path cost filter. Colliders on this node and its children take this area at the next navmesh bake.");
  }
  bracket_edit(state, target, node, area, pending, "Edit Nav Area");

  ImGui::TextDisabled("Applies to this node's colliders and its children's.");
}

auto draw_nav_area_volume_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void {
  if (!draw_component_header<sbx::physics::nav_area_volume>(state, target, node, ICON_MDI_ROAD, "Nav Area Volume")) {
    return;
  }

  auto& volume = node.get_component<sbx::physics::nav_area_volume>();
  static auto pending = std::optional<sbx::physics::nav_area_volume>{};

  static constexpr auto shape_labels = std::array<const char*, 2u>{"Box", "Cylinder"};

  auto shape_index = static_cast<int>(volume.shape);

  if (ImGui::Combo("Shape", &shape_index, shape_labels.data(), static_cast<int>(shape_labels.size()))) {
    volume.shape = static_cast<sbx::physics::nav_volume_shape>(shape_index);
  }
  bracket_edit(state, target, node, volume, pending, "Edit Nav Area Volume");

  auto size = std::array<std::float_t, 3u>{volume.size.x(), volume.size.y(), volume.size.z()};

  if (draw_vector3_control("Size", size, 1.0f, 0.05f).changed) {
    volume.size = sbx::math::vector3{size[0], size[1], size[2]};
  }
  bracket_edit(state, target, node, volume, pending, "Edit Nav Area Volume");

  ImGui::DragInt("Area", &volume.area, 0.1f, 0, 63);
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("0 is blocked and 63 is the default. The walkable surface inside the volume takes this area at the next navmesh bake, whatever collider it is made of.");
  }
  bracket_edit(state, target, node, volume, pending, "Edit Nav Area Volume");

  ImGui::DragInt("Priority", &volume.priority, 0.1f);
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Where volumes overlap, the higher priority wins.");
  }
  bracket_edit(state, target, node, volume, pending, "Edit Nav Area Volume");

  ImGui::TextDisabled("Placed by this node's position, yaw and scale.");
}

// Shared offset/rotation fields of shape_collider and mesh_collider.
template<typename Collider>
auto draw_collider_offset_rotation_friction(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node, Collider& collider, std::optional<Collider>& pending, const char* label) -> void {
  auto offset = std::array<std::float_t, 3u>{collider.offset.x(), collider.offset.y(), collider.offset.z()};

  if (draw_vector3_control("Offset", offset, 0.0f, 0.05f).changed) {
    collider.offset = sbx::math::vector3{offset[0], offset[1], offset[2]};
  }

  bracket_edit(state, target, node, collider, pending, label);

  const auto euler = sbx::math::quaternion::euler_angles(collider.rotation);
  auto rotation_degrees = std::array<std::float_t, 3u>{euler.x(), euler.y(), euler.z()};

  if (draw_vector3_control("Rotation", rotation_degrees, 0.0f, 0.5f).changed) {
    collider.rotation = sbx::math::quaternion{sbx::math::vector3{rotation_degrees[0], rotation_degrees[1], rotation_degrees[2]}};
  }

  bracket_edit(state, target, node, collider, pending, label);

  ImGui::DragFloat("Friction", &collider.friction, 0.01f, 0.0f, 10.0f);
  bracket_edit(state, target, node, collider, pending, label);
  ImGui::DragFloat("Restitution", &collider.restitution, 0.01f, 0.0f, 1.0f);
  bracket_edit(state, target, node, collider, pending, label);

  {
    const auto before = collider;

    if (ImGui::Checkbox("Is Trigger", &collider.is_trigger)) {
      state.push_command(target, std::make_unique<modify_component_command<Collider>>(node.id(), before, collider, label));
    }
  }

  if (collider.is_trigger) {
    ImGui::TextDisabled("Detected (physics_module::on_contact_began/on_contact_ended) but never physically pushes anything.");
  }
}

auto draw_shape_collider_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void {
  if (!draw_component_header<sbx::physics::shape_collider>(state, target, node, ICON_MDI_SHAPE_OUTLINE, "Shape Collider")) {
    return;
  }

  auto& collider = node.get_component<sbx::physics::shape_collider>();
  static auto pending = std::optional<sbx::physics::shape_collider>{};

  if (node.has_component<sbx::physics::mesh_collider>()) {
    // Only one collider per node is used, and shape_collider wins.
    ImGui::TextColored(ImVec4{1.0f, 0.7f, 0.2f, 1.0f}, ICON_MDI_ALERT_OUTLINE " Also has a Mesh Collider -- it will be ignored.");
  }

  static constexpr auto shape_names = std::array<const char*, 4u>{"Sphere", "Cylinder", "Capsule", "Box"};
  const auto current_index = std::min(collider.shape.index(), std::size_t{3u}); // triangles never appear here

  if (ImGui::BeginCombo("Shape", shape_names[current_index])) {
    for (auto index = std::size_t{0u}; index < shape_names.size(); ++index) {
      const auto is_selected = (index == current_index);

      if (ImGui::Selectable(shape_names[index], is_selected) && index != current_index) {
        const auto before = collider;

        switch (index) {
          case 0u: collider.shape = sbx::physics::sphere{}; break;
          case 1u: collider.shape = sbx::physics::cylinder{}; break;
          case 2u: collider.shape = sbx::physics::capsule{}; break;
          case 3u: collider.shape = sbx::physics::box{}; break;
          default: break;
        }

        state.push_command(target, std::make_unique<modify_component_command<sbx::physics::shape_collider>>(node.id(), before, collider, "Change Collider Shape"));
      }

      if (is_selected) {
        ImGui::SetItemDefaultFocus();
      }
    }

    ImGui::EndCombo();
  }

  if (auto* sphere = std::get_if<sbx::physics::sphere>(&collider.shape)) {
    ImGui::DragFloat("Radius##shape_sphere_radius", &sphere->radius, 0.05f, 0.001f, 1000.0f);
    bracket_edit(state, target, node, collider, pending, "Edit Shape Collider");
  } else if (auto* cylinder = std::get_if<sbx::physics::cylinder>(&collider.shape)) {
    ImGui::DragFloat("Radius##shape_cylinder_radius", &cylinder->radius, 0.05f, 0.001f, 1000.0f);
    bracket_edit(state, target, node, collider, pending, "Edit Shape Collider");
    ImGui::DragFloat("Half Height", &cylinder->half_height, 0.05f, 0.001f, 1000.0f);
    bracket_edit(state, target, node, collider, pending, "Edit Shape Collider");
  } else if (auto* capsule = std::get_if<sbx::physics::capsule>(&collider.shape)) {
    ImGui::DragFloat("Radius##shape_capsule_radius", &capsule->radius, 0.05f, 0.001f, 1000.0f);
    bracket_edit(state, target, node, collider, pending, "Edit Shape Collider");
    ImGui::DragFloat("Half Height", &capsule->half_height, 0.05f, 0.001f, 1000.0f);
    bracket_edit(state, target, node, collider, pending, "Edit Shape Collider");
  } else if (auto* box = std::get_if<sbx::physics::box>(&collider.shape)) {
    auto half_extents = std::array<std::float_t, 3u>{box->half_extents.x(), box->half_extents.y(), box->half_extents.z()};

    if (draw_vector3_control("Half Extents", half_extents, 0.5f, 0.05f, 0.001f, 1000.0f).changed) {
      box->half_extents = sbx::math::vector3{half_extents[0], half_extents[1], half_extents[2]};
    }

    bracket_edit(state, target, node, collider, pending, "Edit Shape Collider");
  }

  draw_collider_offset_rotation_friction(state, target, node, collider, pending, "Edit Shape Collider");
}

auto draw_mesh_collider_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void {
  if (!draw_component_header<sbx::physics::mesh_collider>(state, target, node, ICON_MDI_TERRAIN, "Mesh Collider")) {
    return;
  }

  auto& collider = node.get_component<sbx::physics::mesh_collider>();
  static auto pending = std::optional<sbx::physics::mesh_collider>{};

  if (node.has_component<sbx::physics::shape_collider>()) {
    // Only one collider per node is used, and shape_collider wins.
    ImGui::TextColored(ImVec4{1.0f, 0.7f, 0.2f, 1.0f}, ICON_MDI_ALERT_OUTLINE " Also has a Shape Collider -- this one will be ignored.");
  }

  {
    const auto before = collider;

    if (draw_property_row("Mesh", [&] { return draw_mesh_picker(state, "##mesh_collider_picker_popup", collider.mesh); })) {
      state.push_command(target, std::make_unique<modify_component_command<sbx::physics::mesh_collider>>(node.id(), before, collider, "Edit Mesh Collider"));
    }
  }

  ImGui::Checkbox("Convex", &collider.is_convex);
  bracket_edit(state, target, node, collider, pending, "Edit Mesh Collider");

  if (!collider.is_convex) {
    ImGui::TextDisabled("Non-convex: only valid on a static or kinematic rigidbody.");
  }

  draw_collider_offset_rotation_friction(state, target, node, collider, pending, "Edit Mesh Collider");
}

auto draw_canvas_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void {
  if (!draw_component_header<sbx::canvas::canvas>(state, target, node, ICON_MDI_MONITOR, "Canvas")) {
    return;
  }

  auto& canvas_component = node.get_component<sbx::canvas::canvas>();
  static auto pending = std::optional<sbx::canvas::canvas>{};

  static constexpr auto mode_labels = std::array<const char*, 3u>{"Screen Space - Overlay", "Screen Space - Camera", "World Space"};
  auto mode_index = static_cast<int>(canvas_component.mode);

  if (ImGui::Combo("Render Mode", &mode_index, mode_labels.data(), static_cast<int>(mode_labels.size()))) {
    canvas_component.mode = static_cast<sbx::canvas::render_mode>(mode_index);
  }
  bracket_edit(state, target, node, canvas_component, pending, "Edit Canvas");

  if (canvas_component.mode == sbx::canvas::render_mode::screen_space_camera) {
    auto& scenes_module = sbx::core::engine::get_module<sbx::scenes::scenes_module>();
    auto& scene = scenes_module.active_scene();

    auto current_label = std::string{"(None)"};

    if (canvas_component.camera != sbx::math::uuid::nil()) {
      if (auto camera_node = scene.find(canvas_component.camera); camera_node.is_valid()) {
        current_label = camera_node.name().str();
      }
    }

    if (ImGui::BeginCombo("Camera", current_label.c_str())) {
      if (ImGui::Selectable("(None)", canvas_component.camera == sbx::math::uuid::nil())) {
        const auto before = canvas_component;
        canvas_component.camera = sbx::math::uuid::nil();
        state.push_command(target, std::make_unique<modify_component_command<sbx::canvas::canvas>>(node.id(), before, canvas_component, "Edit Canvas"));
      }

      for (auto&& [entity, camera_component] : scene.query<sbx::scenes::camera>().each()) {
        auto camera_node = scene.node_of(entity);
        const auto label = camera_node.name().str();
        const auto is_selected = camera_node.id() == canvas_component.camera;

        if (ImGui::Selectable(label.c_str(), is_selected)) {
          const auto before = canvas_component;
          canvas_component.camera = camera_node.id();
          state.push_command(target, std::make_unique<modify_component_command<sbx::canvas::canvas>>(node.id(), before, canvas_component, "Edit Canvas"));
        }
      }

      ImGui::EndCombo();
    }

    ImGui::DragFloat("Plane Distance", &canvas_component.plane_distance, 0.1f, 0.01f, 10000.0f);
    bracket_edit(state, target, node, canvas_component, pending, "Edit Canvas");
  } else if (canvas_component.mode == sbx::canvas::render_mode::world_space) {
    ImGui::TextDisabled("Projected through whichever camera is actually rendering");

    ImGui::DragFloat("World Scale", &canvas_component.world_scale, 0.0001f, 0.00001f, 10.0f, "%.5f");
    bracket_edit(state, target, node, canvas_component, pending, "Edit Canvas");

    ImGui::Checkbox("Billboard", &canvas_component.billboard);
    bracket_edit(state, target, node, canvas_component, pending, "Edit Canvas");
  }

  ImGui::DragInt("Sort Order", &canvas_component.sort_order);
  bracket_edit(state, target, node, canvas_component, pending, "Edit Canvas");
}

auto draw_canvas_scaler_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void {
  if (!draw_component_header<sbx::canvas::canvas_scaler>(state, target, node, ICON_MDI_FIT_TO_SCREEN, "Canvas Scaler")) {
    return;
  }

  auto& scaler = node.get_component<sbx::canvas::canvas_scaler>();
  static auto pending = std::optional<sbx::canvas::canvas_scaler>{};

  static constexpr auto mode_labels = std::array<const char*, 3u>{"Constant Pixel Size", "Scale With Screen Size", "Constant Physical Size"};
  auto mode_index = static_cast<int>(scaler.mode);

  if (ImGui::Combo("Scale Mode", &mode_index, mode_labels.data(), static_cast<int>(mode_labels.size()))) {
    scaler.mode = static_cast<sbx::canvas::canvas_scale_mode>(mode_index);
  }
  bracket_edit(state, target, node, scaler, pending, "Edit Canvas Scaler");

  if (scaler.mode == sbx::canvas::canvas_scale_mode::constant_physical_size) {
    ImGui::TextColored(ImVec4{1.0f, 0.7f, 0.2f, 1.0f}, ICON_MDI_ALERT_OUTLINE " Not implemented -- behaves like Constant Pixel Size.");
  }

  if (scaler.mode == sbx::canvas::canvas_scale_mode::scale_with_screen_size) {
    auto reference_resolution = std::array<std::float_t, 2u>{scaler.reference_resolution.x(), scaler.reference_resolution.y()};

    if (draw_vector2_control("Reference Resolution", reference_resolution, {1920.0f, 1080.0f}, 1.0f, 1.0f, 16384.0f).changed) {
      scaler.reference_resolution = sbx::math::vector2{reference_resolution[0], reference_resolution[1]};
    }
    bracket_edit(state, target, node, scaler, pending, "Edit Canvas Scaler");

    ImGui::SliderFloat("Match Width Or Height", &scaler.match_width_or_height, 0.0f, 1.0f);
    bracket_edit(state, target, node, scaler, pending, "Edit Canvas Scaler");
  }
}

auto draw_rect_transform_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void {
  if (!draw_component_header<sbx::canvas::rect_transform>(state, target, node, ICON_MDI_ASPECT_RATIO, "Rect Transform")) {
    return;
  }

  auto& rect = node.get_component<sbx::canvas::rect_transform>();
  static auto pending_before = std::optional<sbx::canvas::rect_transform>{};

  const auto capture_before = [&](const vector2_edit_result& result) {
    if (result.started && !pending_before) {
      pending_before = rect;
    }
  };

  const auto commit_after = [&](const vector2_edit_result& result) {
    if (result.committed && pending_before) {
      state.push_command(target, std::make_unique<modify_component_command<sbx::canvas::rect_transform>>(node.id(), *pending_before, rect, "Edit Rect Transform"));
    }

    if (result.ended) {
      pending_before.reset();
    }
  };

  auto anchor_min = std::array<std::float_t, 2u>{rect.anchor_min.x(), rect.anchor_min.y()};
  const auto anchor_min_result = draw_vector2_control("Anchor Min", anchor_min, 0.0f, 0.005f);
  capture_before(anchor_min_result);
  if (anchor_min_result.changed) {
    rect.anchor_min = sbx::math::vector2{anchor_min[0], anchor_min[1]};
  }
  commit_after(anchor_min_result);

  auto anchor_max = std::array<std::float_t, 2u>{rect.anchor_max.x(), rect.anchor_max.y()};
  const auto anchor_max_result = draw_vector2_control("Anchor Max", anchor_max, 1.0f, 0.005f);
  capture_before(anchor_max_result);
  if (anchor_max_result.changed) {
    rect.anchor_max = sbx::math::vector2{anchor_max[0], anchor_max[1]};
  }
  commit_after(anchor_max_result);

  auto anchored_position = std::array<std::float_t, 2u>{rect.anchored_position.x(), rect.anchored_position.y()};
  const auto anchored_position_result = draw_vector2_control("Anchored Position", anchored_position, 0.0f, 0.5f);
  capture_before(anchored_position_result);
  if (anchored_position_result.changed) {
    rect.anchored_position = sbx::math::vector2{anchored_position[0], anchored_position[1]};
  }
  commit_after(anchored_position_result);

  auto size_delta = std::array<std::float_t, 2u>{rect.size_delta.x(), rect.size_delta.y()};
  const auto size_delta_result = draw_vector2_control("Size Delta", size_delta, 100.0f, 0.5f);
  capture_before(size_delta_result);
  if (size_delta_result.changed) {
    rect.size_delta = sbx::math::vector2{size_delta[0], size_delta[1]};
  }
  commit_after(size_delta_result);

  auto pivot = std::array<std::float_t, 2u>{rect.pivot.x(), rect.pivot.y()};
  const auto pivot_result = draw_vector2_control("Pivot", pivot, 0.5f, 0.005f);
  capture_before(pivot_result);
  if (pivot_result.changed) {
    rect.pivot = sbx::math::vector2{pivot[0], pivot[1]};
  }
  commit_after(pivot_result);
}

auto draw_ui_image_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void {
  if (!draw_component_header<sbx::canvas::ui_image>(state, target, node, ICON_MDI_IMAGE, "UI Image")) {
    return;
  }

  auto& image = node.get_component<sbx::canvas::ui_image>();
  static auto pending = std::optional<sbx::canvas::ui_image>{};

  {
    const auto before = image;

    if (draw_property_row("Sprite", [&] { return draw_texture_picker(state, "##ui_image_sprite_picker_popup", image.sprite, sbx::graphics::format::r8g8b8a8_srgb); })) {
      state.push_command(target, std::make_unique<modify_component_command<sbx::canvas::ui_image>>(node.id(), before, image, "Edit UI Image"));
    }
  }

  draw_color_field("Tint", image.tint);
  bracket_edit(state, target, node, image, pending, "Edit UI Image");

  auto uv_min = std::array<std::float_t, 2u>{image.uv_rect.x(), image.uv_rect.y()};

  if (draw_vector2_control("UV Min", uv_min, 0.0f, 0.01f).changed) {
    image.uv_rect = sbx::math::vector4{uv_min[0], uv_min[1], image.uv_rect.z(), image.uv_rect.w()};
  }
  bracket_edit(state, target, node, image, pending, "Edit UI Image");

  auto uv_max = std::array<std::float_t, 2u>{image.uv_rect.z(), image.uv_rect.w()};

  if (draw_vector2_control("UV Max", uv_max, 1.0f, 0.01f).changed) {
    image.uv_rect = sbx::math::vector4{image.uv_rect.x(), image.uv_rect.y(), uv_max[0], uv_max[1]};
  }
  bracket_edit(state, target, node, image, pending, "Edit UI Image");

  static constexpr auto type_labels = std::array<const char*, 5u>{"Simple", "Filled Horizontal", "Filled Vertical", "Filled Radial", "Sliced"};

  auto type_index = static_cast<int>(image.type);

  if (ImGui::Combo("Type", &type_index, type_labels.data(), static_cast<int>(type_labels.size()))) {
    image.type = static_cast<sbx::canvas::image_type>(type_index);
  }
  bracket_edit(state, target, node, image, pending, "Edit UI Image");

  if (image.type == sbx::canvas::image_type::sliced) {
    auto border = std::array<std::float_t, 4u>{image.border.x(), image.border.y(), image.border.z(), image.border.w()};

    if (ImGui::DragFloat4("Border (L T R B)", border.data(), 0.5f, 0.0f, 4096.0f, "%.1f")) {
      image.border = sbx::math::vector4{border[0], border[1], border[2], border[3]};
    }
    bracket_edit(state, target, node, image, pending, "Edit UI Image");

    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("Width of each border on the canvas. The corners keep this size.");
    }

    auto border_uv = std::array<std::float_t, 4u>{image.border_uv.x(), image.border_uv.y(), image.border_uv.z(), image.border_uv.w()};

    if (ImGui::DragFloat4("Border UV (L T R B)", border_uv.data(), 0.002f, 0.0f, 1.0f, "%.3f")) {
      image.border_uv = sbx::math::vector4{border_uv[0], border_uv[1], border_uv[2], border_uv[3]};
    }
    bracket_edit(state, target, node, image, pending, "Edit UI Image");

    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("Width of each border in the sprite, as a share of it.");
    }
  } else if (image.type != sbx::canvas::image_type::simple) {
    ImGui::SliderFloat("Fill Amount", &image.fill_amount, 0.0f, 1.0f, "%.2f");
    bracket_edit(state, target, node, image, pending, "Edit UI Image");

    ImGui::Checkbox("Fill Reverse", &image.fill_reverse);
    bracket_edit(state, target, node, image, pending, "Edit UI Image");

    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("Fills from the right, from the top, or counter clockwise instead.");
    }
  }

  ImGui::Checkbox("Raycast Target", &image.raycast_target);
  bracket_edit(state, target, node, image, pending, "Edit UI Image");
}

auto draw_ui_text_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void {
  if (!draw_component_header<sbx::canvas::ui_text>(state, target, node, ICON_MDI_FORMAT_TEXT, "UI Text")) {
    return;
  }

  auto& text = node.get_component<sbx::canvas::ui_text>();
  static auto pending = std::optional<sbx::canvas::ui_text>{};

  auto buffer = std::array<char, 4096u>{};
  std::strncpy(buffer.data(), text.text.c_str(), buffer.size() - 1u);
  buffer[buffer.size() - 1u] = '\0';

  if (ImGui::InputTextMultiline("Text", buffer.data(), buffer.size(), ImVec2{0.0f, ImGui::GetTextLineHeight() * 3.0f})) {
    text.text = std::string{buffer.data()};
  }
  bracket_edit(state, target, node, text, pending, "Edit UI Text");

  {
    const auto before = text;

    if (draw_property_row("Font", [&] { return draw_font_picker(state, "##ui_text_font_picker_popup", text.font); })) {
      state.push_command(target, std::make_unique<modify_component_command<sbx::canvas::ui_text>>(node.id(), before, text, "Edit UI Text"));
    }
  }

  ImGui::DragFloat("Font Size", &text.font_size, 0.25f, 1.0f, 500.0f);
  bracket_edit(state, target, node, text, pending, "Edit UI Text");

  draw_color_field("Color", text.color);
  bracket_edit(state, target, node, text, pending, "Edit UI Text");

  static constexpr auto align_labels = std::array<const char*, 3u>{"Start", "Center", "End"};

  auto horizontal_index = static_cast<int>(text.horizontal_align);
  if (ImGui::Combo("Horizontal Align", &horizontal_index, align_labels.data(), static_cast<int>(align_labels.size()))) {
    text.horizontal_align = static_cast<sbx::canvas::text_align>(horizontal_index);
  }
  bracket_edit(state, target, node, text, pending, "Edit UI Text");

  auto vertical_index = static_cast<int>(text.vertical_align);
  if (ImGui::Combo("Vertical Align", &vertical_index, align_labels.data(), static_cast<int>(align_labels.size()))) {
    text.vertical_align = static_cast<sbx::canvas::text_align>(vertical_index);
  }
  bracket_edit(state, target, node, text, pending, "Edit UI Text");

  ImGui::DragFloat("Line Spacing", &text.line_spacing, 0.01f, 0.1f, 5.0f);
  bracket_edit(state, target, node, text, pending, "Edit UI Text");

  ImGui::Checkbox("Rich Text", &text.rich_text);
  bracket_edit(state, target, node, text, pending, "Edit UI Text");

  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("[b] [i] [color=red] [color=#ff8000] [size=24] [img]icons/coin.png[/img] [img=32x16]...[/img], [lb] and [rb] for brackets");
  }

  ImGui::Checkbox("Wrap", &text.wrap);
  bracket_edit(state, target, node, text, pending, "Edit UI Text");

  static constexpr auto overflow_labels = std::array<const char*, 2u>{"Overflow", "Ellipsis"};

  auto overflow_index = static_cast<int>(text.overflow);
  if (ImGui::Combo("Overflow", &overflow_index, overflow_labels.data(), static_cast<int>(overflow_labels.size()))) {
    text.overflow = static_cast<sbx::canvas::text_overflow>(overflow_index);
  }
  bracket_edit(state, target, node, text, pending, "Edit UI Text");

  ImGui::Checkbox("Raycast Target", &text.raycast_target);
  bracket_edit(state, target, node, text, pending, "Edit UI Text");
}

auto draw_layout_element_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void {
  if (!draw_component_header<sbx::canvas::layout_element>(state, target, node, ICON_MDI_RULER, "Layout Element")) {
    return;
  }

  auto& element = node.get_component<sbx::canvas::layout_element>();
  static auto pending = std::optional<sbx::canvas::layout_element>{};

  ImGui::TextDisabled("-1 = unspecified (fall back to Rect Transform / group default)");

  ImGui::DragFloat("Min Width", &element.min_width, 0.5f, -1.0f, 10000.0f);
  bracket_edit(state, target, node, element, pending, "Edit Layout Element");
  ImGui::DragFloat("Min Height", &element.min_height, 0.5f, -1.0f, 10000.0f);
  bracket_edit(state, target, node, element, pending, "Edit Layout Element");
  ImGui::DragFloat("Preferred Width", &element.preferred_width, 0.5f, -1.0f, 10000.0f);
  bracket_edit(state, target, node, element, pending, "Edit Layout Element");
  ImGui::DragFloat("Preferred Height", &element.preferred_height, 0.5f, -1.0f, 10000.0f);
  bracket_edit(state, target, node, element, pending, "Edit Layout Element");
  ImGui::DragFloat("Flexible Width", &element.flexible_width, 0.05f, -1.0f, 100.0f);
  bracket_edit(state, target, node, element, pending, "Edit Layout Element");
  ImGui::DragFloat("Flexible Height", &element.flexible_height, 0.05f, -1.0f, 100.0f);
  bracket_edit(state, target, node, element, pending, "Edit Layout Element");

  ImGui::Checkbox("Ignore Layout", &element.ignore_layout);
  bracket_edit(state, target, node, element, pending, "Edit Layout Element");
}

static constexpr auto layout_alignment_labels = std::array<const char*, 9u>{
  "Upper Left", "Upper Center", "Upper Right",
  "Middle Left", "Middle Center", "Middle Right",
  "Lower Left", "Lower Center", "Lower Right",
};

template<typename Group>
auto draw_padding_fields(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node, Group& group, std::optional<Group>& pending, const char* label) -> void {
  static constexpr auto sides = std::array<std::pair<const char*, std::size_t>, 4u>{{{"Left", 0u}, {"Right", 2u}, {"Top", 1u}, {"Bottom", 3u}}};

  if (!ImGui::TreeNodeEx("Padding", ImGuiTreeNodeFlags_DefaultOpen)) {
    return;
  }

  for (const auto& [name, index] : sides) {
    ImGui::DragFloat(name, &group.padding[index], 0.5f, 0.0f, 1000.0f);
    bracket_edit(state, target, node, group, pending, label);
  }

  ImGui::TreePop();
}

auto draw_horizontal_layout_group_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void {
  if (!draw_component_header<sbx::canvas::horizontal_layout_group>(state, target, node, ICON_MDI_VIEW_COLUMN, "Horizontal Layout Group")) {
    return;
  }

  auto& group = node.get_component<sbx::canvas::horizontal_layout_group>();
  static auto pending = std::optional<sbx::canvas::horizontal_layout_group>{};

  ImGui::DragFloat("Spacing", &group.spacing, 0.5f, 0.0f, 1000.0f);
  bracket_edit(state, target, node, group, pending, "Edit Horizontal Layout Group");

  draw_padding_fields(state, target, node, group, pending, "Edit Horizontal Layout Group");

  auto alignment_index = static_cast<int>(group.child_alignment);
  if (ImGui::Combo("Child Alignment", &alignment_index, layout_alignment_labels.data(), static_cast<int>(layout_alignment_labels.size()))) {
    group.child_alignment = static_cast<sbx::canvas::layout_alignment>(alignment_index);
  }
  bracket_edit(state, target, node, group, pending, "Edit Horizontal Layout Group");

  ImGui::Checkbox("Control Child Width", &group.control_child_width);
  bracket_edit(state, target, node, group, pending, "Edit Horizontal Layout Group");
  ImGui::Checkbox("Control Child Height", &group.control_child_height);
  bracket_edit(state, target, node, group, pending, "Edit Horizontal Layout Group");
  ImGui::Checkbox("Child Force Expand Width", &group.child_force_expand_width);
  bracket_edit(state, target, node, group, pending, "Edit Horizontal Layout Group");
  ImGui::Checkbox("Child Force Expand Height", &group.child_force_expand_height);
  bracket_edit(state, target, node, group, pending, "Edit Horizontal Layout Group");
}

auto draw_vertical_layout_group_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void {
  if (!draw_component_header<sbx::canvas::vertical_layout_group>(state, target, node, ICON_MDI_VIEW_STREAM, "Vertical Layout Group")) {
    return;
  }

  auto& group = node.get_component<sbx::canvas::vertical_layout_group>();
  static auto pending = std::optional<sbx::canvas::vertical_layout_group>{};

  ImGui::DragFloat("Spacing", &group.spacing, 0.5f, 0.0f, 1000.0f);
  bracket_edit(state, target, node, group, pending, "Edit Vertical Layout Group");

  draw_padding_fields(state, target, node, group, pending, "Edit Vertical Layout Group");

  auto alignment_index = static_cast<int>(group.child_alignment);
  if (ImGui::Combo("Child Alignment", &alignment_index, layout_alignment_labels.data(), static_cast<int>(layout_alignment_labels.size()))) {
    group.child_alignment = static_cast<sbx::canvas::layout_alignment>(alignment_index);
  }
  bracket_edit(state, target, node, group, pending, "Edit Vertical Layout Group");

  ImGui::Checkbox("Control Child Width", &group.control_child_width);
  bracket_edit(state, target, node, group, pending, "Edit Vertical Layout Group");
  ImGui::Checkbox("Control Child Height", &group.control_child_height);
  bracket_edit(state, target, node, group, pending, "Edit Vertical Layout Group");
  ImGui::Checkbox("Child Force Expand Width", &group.child_force_expand_width);
  bracket_edit(state, target, node, group, pending, "Edit Vertical Layout Group");
  ImGui::Checkbox("Child Force Expand Height", &group.child_force_expand_height);
  bracket_edit(state, target, node, group, pending, "Edit Vertical Layout Group");
}

auto draw_grid_layout_group_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void {
  if (!draw_component_header<sbx::canvas::grid_layout_group>(state, target, node, ICON_MDI_VIEW_GRID, "Grid Layout Group")) {
    return;
  }

  auto& group = node.get_component<sbx::canvas::grid_layout_group>();
  static auto pending = std::optional<sbx::canvas::grid_layout_group>{};

  auto cell_size = std::array<std::float_t, 2u>{group.cell_size.x(), group.cell_size.y()};
  if (draw_vector2_control("Cell Size", cell_size, 100.0f, 0.5f, 1.0f, 10000.0f).changed) {
    group.cell_size = sbx::math::vector2{cell_size[0], cell_size[1]};
  }
  bracket_edit(state, target, node, group, pending, "Edit Grid Layout Group");

  auto spacing = std::array<std::float_t, 2u>{group.spacing.x(), group.spacing.y()};
  if (draw_vector2_control("Spacing", spacing, 0.0f, 0.5f, 0.0f, 1000.0f).changed) {
    group.spacing = sbx::math::vector2{spacing[0], spacing[1]};
  }
  bracket_edit(state, target, node, group, pending, "Edit Grid Layout Group");

  draw_padding_fields(state, target, node, group, pending, "Edit Grid Layout Group");

  auto alignment_index = static_cast<int>(group.child_alignment);
  if (ImGui::Combo("Child Alignment", &alignment_index, layout_alignment_labels.data(), static_cast<int>(layout_alignment_labels.size()))) {
    group.child_alignment = static_cast<sbx::canvas::layout_alignment>(alignment_index);
  }
  bracket_edit(state, target, node, group, pending, "Edit Grid Layout Group");

  static constexpr auto corner_labels = std::array<const char*, 4u>{"Upper Left", "Upper Right", "Lower Left", "Lower Right"};
  auto corner_index = static_cast<int>(group.start_corner);
  if (ImGui::Combo("Start Corner", &corner_index, corner_labels.data(), static_cast<int>(corner_labels.size()))) {
    group.start_corner = static_cast<sbx::canvas::grid_start_corner>(corner_index);
  }
  bracket_edit(state, target, node, group, pending, "Edit Grid Layout Group");

  static constexpr auto axis_labels = std::array<const char*, 2u>{"Horizontal", "Vertical"};
  auto axis_index = static_cast<int>(group.start_axis);
  if (ImGui::Combo("Start Axis", &axis_index, axis_labels.data(), static_cast<int>(axis_labels.size()))) {
    group.start_axis = static_cast<sbx::canvas::grid_start_axis>(axis_index);
  }
  bracket_edit(state, target, node, group, pending, "Edit Grid Layout Group");

  static constexpr auto constraint_labels = std::array<const char*, 3u>{"Flexible", "Fixed Column Count", "Fixed Row Count"};
  auto constraint_index = static_cast<int>(group.constraint);
  if (ImGui::Combo("Constraint", &constraint_index, constraint_labels.data(), static_cast<int>(constraint_labels.size()))) {
    group.constraint = static_cast<sbx::canvas::grid_constraint>(constraint_index);
  }
  bracket_edit(state, target, node, group, pending, "Edit Grid Layout Group");

  if (group.constraint != sbx::canvas::grid_constraint::flexible) {
    ImGui::DragInt("Constraint Count", &group.constraint_count, 1.0f, 1, 1000);
    bracket_edit(state, target, node, group, pending, "Edit Grid Layout Group");
  }
}

auto draw_ui_toggle_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void {
  if (!draw_component_header<sbx::canvas::ui_toggle>(state, target, node, ICON_MDI_TOGGLE_SWITCH, "UI Toggle")) {
    return;
  }

  auto& toggle = node.get_component<sbx::canvas::ui_toggle>();
  static auto pending = std::optional<sbx::canvas::ui_toggle>{};

  ImGui::Checkbox("Is On", &toggle.is_on);
  bracket_edit(state, target, node, toggle, pending, "Edit UI Toggle");

  ImGui::Checkbox("Interactable", &toggle.interactable);
  bracket_edit(state, target, node, toggle, pending, "Edit UI Toggle");

  draw_color_field("On Color", toggle.on_color);
  bracket_edit(state, target, node, toggle, pending, "Edit UI Toggle");

  draw_color_field("Off Color", toggle.off_color);
  bracket_edit(state, target, node, toggle, pending, "Edit UI Toggle");

  ImGui::Text("Group: %llu", static_cast<unsigned long long>(toggle.group.value()));
  ImGui::SameLine();

  if (ImGui::SmallButton("New##ToggleGroup")) {
    const auto before = toggle;
    toggle.group = sbx::math::uuid::create();
    state.push_command(target, std::make_unique<modify_component_command<sbx::canvas::ui_toggle>>(node.id(), before, toggle, "Edit UI Toggle"));
  }

  ImGui::SameLine();

  if (ImGui::SmallButton("Clear##ToggleGroup")) {
    const auto before = toggle;
    toggle.group = sbx::math::uuid::nil();
    state.push_command(target, std::make_unique<modify_component_command<sbx::canvas::ui_toggle>>(node.id(), before, toggle, "Edit UI Toggle"));
  }
}

static constexpr auto slider_direction_labels = std::array<const char*, 2u>{"Horizontal", "Vertical"};

auto draw_ui_slider_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void {
  if (!draw_component_header<sbx::canvas::ui_slider>(state, target, node, ICON_MDI_TUNE, "UI Slider")) {
    return;
  }

  auto& slider = node.get_component<sbx::canvas::ui_slider>();
  static auto pending = std::optional<sbx::canvas::ui_slider>{};

  ImGui::DragFloat("Value", &slider.value, 0.01f, slider.min_value, slider.max_value);
  bracket_edit(state, target, node, slider, pending, "Edit UI Slider");

  ImGui::DragFloat("Min Value", &slider.min_value, 0.1f);
  bracket_edit(state, target, node, slider, pending, "Edit UI Slider");

  ImGui::DragFloat("Max Value", &slider.max_value, 0.1f);
  bracket_edit(state, target, node, slider, pending, "Edit UI Slider");

  ImGui::Checkbox("Whole Numbers", &slider.whole_numbers);
  bracket_edit(state, target, node, slider, pending, "Edit UI Slider");

  ImGui::Checkbox("Interactable", &slider.interactable);
  bracket_edit(state, target, node, slider, pending, "Edit UI Slider");

  auto direction_index = static_cast<int>(slider.direction);
  if (ImGui::Combo("Direction", &direction_index, slider_direction_labels.data(), static_cast<int>(slider_direction_labels.size()))) {
    slider.direction = static_cast<sbx::canvas::slider_direction>(direction_index);
  }
  bracket_edit(state, target, node, slider, pending, "Edit UI Slider");

  draw_color_field("Track Color", slider.track_color);
  bracket_edit(state, target, node, slider, pending, "Edit UI Slider");

  draw_color_field("Fill Color", slider.fill_color);
  bracket_edit(state, target, node, slider, pending, "Edit UI Slider");
}

auto draw_ui_scroll_rect_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node) -> void {
  if (!draw_component_header<sbx::canvas::ui_scroll_rect>(state, target, node, ICON_MDI_ARROW_ALL, "UI Scroll Rect")) {
    return;
  }

  auto& scroll = node.get_component<sbx::canvas::ui_scroll_rect>();
  static auto pending = std::optional<sbx::canvas::ui_scroll_rect>{};

  auto current_label = std::string{"(None)"};

  if (scroll.content != sbx::math::uuid::nil()) {
    auto& scenes_module = sbx::core::engine::get_module<sbx::scenes::scenes_module>();
    auto& scene = scenes_module.active_scene();

    if (auto content_node = scene.find(scroll.content); content_node.is_valid()) {
      current_label = content_node.name().str();
    }
  }

  if (ImGui::BeginCombo("Content", current_label.c_str())) {
    if (ImGui::Selectable("(None)", scroll.content == sbx::math::uuid::nil())) {
      const auto before = scroll;
      scroll.content = sbx::math::uuid::nil();
      state.push_command(target, std::make_unique<modify_component_command<sbx::canvas::ui_scroll_rect>>(node.id(), before, scroll, "Edit UI Scroll Rect"));
    }

    if (node.has_component<sbx::scenes::relationship>()) {
      for (const auto child_entity : node.get_component<sbx::scenes::relationship>().children) {
        auto& scenes_module = sbx::core::engine::get_module<sbx::scenes::scenes_module>();
        auto child_node = scenes_module.active_scene().node_of(child_entity);

        if (!child_node.has_component<sbx::canvas::rect_transform>()) {
          continue;
        }

        const auto label = child_node.name().str();
        const auto is_selected = child_node.id() == scroll.content;

        if (ImGui::Selectable(label.c_str(), is_selected)) {
          const auto before = scroll;
          scroll.content = child_node.id();
          state.push_command(target, std::make_unique<modify_component_command<sbx::canvas::ui_scroll_rect>>(node.id(), before, scroll, "Edit UI Scroll Rect"));
        }
      }
    }

    ImGui::EndCombo();
  }

  ImGui::Checkbox("Horizontal", &scroll.horizontal);
  bracket_edit(state, target, node, scroll, pending, "Edit UI Scroll Rect");

  ImGui::Checkbox("Vertical", &scroll.vertical);
  bracket_edit(state, target, node, scroll, pending, "Edit UI Scroll Rect");

  auto normalized_position = std::array<std::float_t, 2u>{scroll.normalized_position.x(), scroll.normalized_position.y()};
  if (draw_vector2_control("Normalized Position", normalized_position, 0.0f, 0.01f, 0.0f, 1.0f).changed) {
    scroll.normalized_position = sbx::math::vector2{normalized_position[0], normalized_position[1]};
  }
  bracket_edit(state, target, node, scroll, pending, "Edit UI Scroll Rect");
}

} // namespace editor
