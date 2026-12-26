// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <editor/panels/project_settings_panel.hpp>

#include <libsbx/utility/overload.hpp>
#include <libsbx/utility/profiler.hpp>
#include <libsbx/utility/title_case.hpp>

#include <algorithm>
#include <array>
#include <cfloat>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <fmt/format.h>

#include <imgui.h>

#include <libsbx/core/engine.hpp>
#include <libsbx/core/project.hpp>

#include <libsbx/graphics/graphics_module.hpp>

#include <libsbx/input/input_module.hpp>

#include <libsbx/platform/input.hpp>

#include <libsbx/reflection/enum.hpp>

#include <libsbx/math/uuid.hpp>
#include <libsbx/math/vector3.hpp>

#include <libsbx/render/ui/fonts/material_design_icons.hpp>
#include <libsbx/render/ui/widgets/asset_tile.hpp>

#include <libsbx/scenes/scenes_module.hpp>

#include <editor/widgets/vector_fields.hpp>

namespace editor {

auto project_settings_panel::draw(editor_state& state) -> void {
  SBX_PROFILE_SCOPE("project_settings_panel::draw");

  auto open_layers_tab = false;

  if (state.open_layer_settings_request) {
    state.open_layer_settings_request = false;
    is_open = true;
    open_layers_tab = true;
    ImGui::SetNextWindowFocus();
  }

  if (!is_open) {
    return;
  }

  ImGui::SetNextWindowSize(ImVec2{760.0f, 520.0f}, ImGuiCond_FirstUseEver);

  if (ImGui::Begin(window_name, &is_open) && ImGui::BeginTabBar("##project_settings_tabs")) {
    if (ImGui::BeginTabItem("General")) {
      _draw_general_tab(state);
      ImGui::EndTabItem();
    }

    if (ImGui::BeginTabItem("Physics")) {
      _draw_physics_tab();
      ImGui::EndTabItem();
    }

    const auto layers_visible = ImGui::BeginTabItem("Layers", nullptr, open_layers_tab ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None);

    if (layers_visible) {
      _draw_layers_tab();
      ImGui::EndTabItem();
    }

    _layers_tab_was_visible = layers_visible;

    if (ImGui::BeginTabItem("Scenes")) {
      _draw_scenes_tab();
      ImGui::EndTabItem();
    }

    if (ImGui::BeginTabItem("Audio")) {
      _draw_audio_tab();
      ImGui::EndTabItem();
    }

    if (ImGui::BeginTabItem("Rendering")) {
      _draw_rendering_tab();
      ImGui::EndTabItem();
    }

    if (ImGui::BeginTabItem("Input Map")) {
      _draw_input_map_tab(state);
      ImGui::EndTabItem();
    }

    ImGui::EndTabBar();
  } else {
    _layers_tab_was_visible = false;
  }

  ImGui::End();
}

auto project_settings_panel::_draw_general_tab(editor_state& state) -> void {
  auto& project = sbx::core::engine::project();

  auto name = std::array<char, 128u>{};
  std::strncpy(name.data(), project.name().c_str(), name.size() - 1u);

  if (ImGui::InputText("Project Name", name.data(), name.size())) {
    project.set_name(std::string{name.data()});
  }

  if (ImGui::IsItemDeactivatedAfterEdit()) {
    project.save();
  }

  auto company = std::array<char, 128u>{};
  std::strncpy(company.data(), project.company().c_str(), company.size() - 1u);

  if (ImGui::InputText("Company Name", company.data(), company.size())) {
    project.set_company(std::string{company.data()});
  }

  if (ImGui::IsItemDeactivatedAfterEdit()) {
    project.save();
  }

  auto product = std::array<char, 128u>{};
  std::strncpy(product.data(), project.product().c_str(), product.size() - 1u);

  if (ImGui::InputText("Product Name", product.data(), product.size())) {
    project.set_product(std::string{product.data()});
  }

  if (ImGui::IsItemDeactivatedAfterEdit()) {
    project.save();
  }

  ImGui::TextDisabled("Name the shipped game's executable and its per-user data folder (logs, caches, saves).");

  const auto startup_scene = project.startup_scene();

  ImGui::LabelText("Startup Scene", "%s", startup_scene ? startup_scene->generic_string().c_str() : "(None)");
  ImGui::TextDisabled("The first enabled scene in the Scenes tab; loaded when the runtime (and the editor) starts.");

  const auto build_type = project.script_build_type();

  if (ImGui::BeginCombo("Script Build Type", sbx::utility::title_case(sbx::reflection::to_string(build_type)).c_str())) {
    constexpr auto build_types = sbx::reflection::enum_values<sbx::core::script_build_type>();

    for (const auto entry : build_types) {
      if (ImGui::Selectable(sbx::utility::title_case(sbx::reflection::to_string(entry)).c_str(), entry == build_type) && entry != build_type) {
        project.set_script_build_type(entry);
        project.save();
        state.scripts_changed = true;
      }
    }

    ImGui::EndCombo();
  }

  ImGui::TextDisabled("Release runs scripts optimized. Debug is slower, defines DEBUG and adds symbols: line numbers in errors, and what a debugger needs. Built games always use Release.");
}

auto project_settings_panel::_draw_physics_tab() -> void {
  auto& project = sbx::core::engine::project();

  const auto& gravity = project.gravity();
  auto gravity_values = std::array<std::float_t, 3u>{gravity.x(), gravity.y(), gravity.z()};

  const auto gravity_result = draw_vector3_control("Gravity", gravity_values, {0.0f, -9.81f, 0.0f}, 0.05f);

  if (gravity_result.changed) {
    project.set_gravity(sbx::math::vector3{gravity_values[0], gravity_values[1], gravity_values[2]});
  }

  if (gravity_result.committed) {
    project.save();
  }

  auto iterations = static_cast<std::int32_t>(project.velocity_iterations());

  if (ImGui::DragInt("Solver Iterations", &iterations, 0.1f, 1, 64)) {
    project.set_velocity_iterations(static_cast<std::uint32_t>(iterations));
  }

  if (ImGui::IsItemDeactivatedAfterEdit()) {
    project.save();
  }

  auto fixed_timestep = project.fixed_timestep();

  if (ImGui::DragFloat("Fixed Timestep", &fixed_timestep, 0.0005f, 0.001f, 0.1f, "%.4f s")) {
    project.set_fixed_timestep(fixed_timestep);
  }

  if (ImGui::IsItemDeactivatedAfterEdit()) {
    project.save();
  }

  ImGui::TextDisabled("%.1f physics/FixedUpdate steps per second.", 1.0f / project.fixed_timestep());
}

auto project_settings_panel::_draw_rendering_tab() -> void {
  static constexpr auto msaa_options = std::array<std::pair<std::uint32_t, const char*>, 4u>{{{1u, "Off"}, {2u, "2x"}, {4u, "4x"}, {8u, "8x"}}};

  auto& project = sbx::core::engine::project();

  auto& graphics_module = sbx::core::engine::get_module<sbx::graphics::graphics_module>();

  const auto& physical_device = graphics_module.physical_device();

  const auto& limits = physical_device.properties().limits;
  const auto supported = limits.framebufferColorSampleCounts & limits.framebufferDepthSampleCounts;

  const auto current = std::ranges::find(msaa_options, project.msaa_samples(), &std::pair<std::uint32_t, const char*>::first);

  if (ImGui::BeginCombo("MSAA", current != msaa_options.end() ? current->second : "Custom")) {
    for (const auto& [samples, label] : msaa_options) {
      if ((supported & samples) == 0u) {
        continue;
      }

      if (ImGui::Selectable(label, samples == project.msaa_samples())) {
        project.set_msaa_samples(samples);
        project.save();
      }
    }

    ImGui::EndCombo();
  }

  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Smooths geometry edges by rendering several samples per pixel; each step up costs GPU memory and fill rate.\nFor shader and alpha-cutout edges, enable FXAA on the camera; both can be combined.");
  }

  ImGui::TextDisabled("Applies immediately; counts the GPU doesn't support aren't listed.");

  ImGui::Spacing();

  auto lod_bias = project.lod_bias();

  if (ImGui::SliderFloat("LOD Bias", &lod_bias, 0.25f, 4.0f, "%.2f", ImGuiSliderFlags_Logarithmic)) {
    project.set_lod_bias(lod_bias);
  }

  if (ImGui::IsItemDeactivatedAfterEdit()) {
    project.save();
  }

  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("How much a mesh's simplified detail levels may differ from the full mesh on screen before they're used.\nHigher keeps detail longer; lower switches to coarser levels sooner (faster, more visible).");
  }

  auto occlusion_culling = project.occlusion_culling();

  if (ImGui::Checkbox("Occlusion Culling", &occlusion_culling)) {
    project.set_occlusion_culling(occlusion_culling);
    project.save();
  }

  ImGui::TextDisabled("Skips meshes hidden behind what the camera drew last frame.");

  auto masked_depth_equal = project.masked_depth_equal();

  if (ImGui::Checkbox("Masked Depth Equal", &masked_depth_equal)) {
    project.set_masked_depth_equal(masked_depth_equal);
    project.save();
  }

  ImGui::TextDisabled("Rejects the fragments the depth pre-pass discarded before shading alpha masked materials. Turn off if masked geometry shows holes or flicker.");

  ImGui::SeparatorText("Volumetric Fog");

  constexpr auto min_volume_size = static_cast<std::int32_t>(sbx::core::project::min_volumetric_fog_volume_size);
  constexpr auto max_volume_size = static_cast<std::int32_t>(sbx::core::project::max_volumetric_fog_volume_size);

  auto volume_size = static_cast<std::int32_t>(project.volumetric_fog_volume_size());

  if (ImGui::SliderInt("Volume Size", &volume_size, min_volume_size, max_volume_size)) {
    project.set_volumetric_fog_volume_size(static_cast<std::uint32_t>(volume_size));
  }

  if (ImGui::IsItemDeactivatedAfterEdit()) {
    project.save();
  }

  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Froxels across the screen, horizontally and vertically.\nMore is sharper and slower.");
  }

  auto volume_depth = static_cast<std::int32_t>(project.volumetric_fog_volume_depth());

  if (ImGui::SliderInt("Volume Depth", &volume_depth, min_volume_size, max_volume_size)) {
    project.set_volumetric_fog_volume_depth(static_cast<std::uint32_t>(volume_depth));
  }

  if (ImGui::IsItemDeactivatedAfterEdit()) {
    project.save();
  }

  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Froxel slices along the view, out to the fog's length.\nMore is sharper and slower.");
  }

  auto use_filter = project.volumetric_fog_use_filter();

  if (ImGui::Checkbox("Use Filter", &use_filter)) {
    project.set_volumetric_fog_use_filter(use_filter);
    project.save();
  }

  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Blurs the lit fog over neighboring froxels, smoothing blocky edges at some cost.");
  }
}

// Whether @p ancestor is @p candidate or one of its parents, so a drop can't create a cycle.
auto is_mixer_group_within(const std::vector<sbx::core::mixer_group>& groups, sbx::math::uuid candidate, const sbx::math::uuid& ancestor) -> bool {
  for (auto steps = std::size_t{0u}; steps <= groups.size() && candidate != sbx::math::uuid::nil(); ++steps) {
    if (candidate == ancestor) {
      return true;
    }

    const auto entry = std::ranges::find(groups, candidate, &sbx::core::mixer_group::id);
    candidate = entry != groups.end() ? entry->parent : sbx::math::uuid::nil();
  }

  return false;
}

auto project_settings_panel::_draw_audio_tab() -> void {
  static constexpr auto drag_drop_payload_mixer_group = "SBX_MIXER_GROUP";

  auto& project = sbx::core::engine::project();

  auto max_voices = static_cast<std::int32_t>(project.max_voices());

  if (ImGui::DragInt("Max Voices", &max_voices, 0.25f, 1, 255)) {
    project.set_max_voices(static_cast<std::uint32_t>(std::clamp(max_voices, 1, 255)));
  }

  if (ImGui::IsItemDeactivatedAfterEdit()) {
    project.save();
  }

  ImGui::TextDisabled("How many sounds can be audible at once. Takes effect on the next start.");

  ImGui::SeparatorText("Mixer Groups");
  ImGui::TextDisabled("A sound's volume is multiplied by every group above it. Drag a group onto another to move it.");

  // Edited as a copy; structural changes are deferred until the table is drawn.
  auto groups = project.mixer_groups();

  auto changed = false;
  auto commit = false;
  auto add_child_of = std::optional<sbx::math::uuid>{};
  auto remove_group = std::optional<sbx::math::uuid>{};
  auto reparent = std::optional<std::pair<sbx::math::uuid, sbx::math::uuid>>{}; // (group, new parent)

  const auto draw_row = [&](this auto&& self, std::size_t index) -> void {
    auto& group = groups[index];
    const auto id = group.id;
    const auto is_master = index == 0u;
    const auto has_children = std::ranges::any_of(groups, [&](const sbx::core::mixer_group& other) { return other.parent == id; });

    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::PushID(static_cast<int>(id.value() ^ (id.value() >> 32u)));

    const auto flags = ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_AllowOverlap | (has_children ? ImGuiTreeNodeFlags_None : ImGuiTreeNodeFlags_Leaf);
    const auto is_open = ImGui::TreeNodeEx("##group", flags);

    if (!is_master && ImGui::BeginDragDropSource()) {
      ImGui::SetDragDropPayload(drag_drop_payload_mixer_group, &id, sizeof(id));
      ImGui::TextUnformatted(group.name.c_str());
      ImGui::EndDragDropSource();
    }

    if (ImGui::BeginDragDropTarget()) {
      if (const auto* payload = ImGui::AcceptDragDropPayload(drag_drop_payload_mixer_group)) {
        const auto dragged = *static_cast<const sbx::math::uuid*>(payload->Data);

        if (!is_mixer_group_within(groups, id, dragged)) {
          reparent = std::pair{dragged, id};
        }
      }

      ImGui::EndDragDropTarget();
    }

    ImGui::SameLine();

    auto name = std::array<char, 64u>{};
    std::strncpy(name.data(), group.name.c_str(), name.size() - 1u);

    ImGui::SetNextItemWidth(-FLT_MIN);

    if (ImGui::InputText("##name", name.data(), name.size())) {
      group.name = name.data();
      changed = true;
    }

    commit |= ImGui::IsItemDeactivatedAfterEdit();

    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-FLT_MIN);

    changed |= ImGui::SliderFloat("##volume", &group.volume, 0.0f, 1.0f);
    commit |= ImGui::IsItemDeactivatedAfterEdit();

    ImGui::TableNextColumn();

    if (ImGui::Checkbox("##mute", &group.muted)) {
      changed = true;
      commit = true;
    }

    ImGui::TableNextColumn();

    if (ImGui::SmallButton(ICON_MDI_PLUS)) {
      add_child_of = id;
    }

    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("Add a child group");
    }

    if (!is_master) {
      ImGui::SameLine();

      if (ImGui::SmallButton(ICON_MDI_DELETE)) {
        remove_group = id;
      }

      if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Delete; its children move up a level");
      }
    }

    if (is_open) {
      for (auto child = std::size_t{0u}; child < groups.size(); ++child) {
        if (groups[child].parent == id) {
          self(child);
        }
      }

      ImGui::TreePop();
    }

    ImGui::PopID();
  };

  if (ImGui::BeginTable("##mixer_groups", 4, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_RowBg)) {
    ImGui::TableSetupColumn("Group", ImGuiTableColumnFlags_WidthStretch, 2.0f);
    ImGui::TableSetupColumn("Volume", ImGuiTableColumnFlags_WidthStretch, 1.5f);
    ImGui::TableSetupColumn("Mute", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableSetupColumn("##actions", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableHeadersRow();

    draw_row(0u);

    ImGui::EndTable();
  }

  if (add_child_of) {
    groups.push_back(sbx::core::mixer_group{sbx::math::uuid::create(), "New Group", *add_child_of});
    changed = commit = true;
  }

  if (remove_group) {
    const auto removed = std::ranges::find(groups, *remove_group, &sbx::core::mixer_group::id);
    const auto new_parent = removed->parent;

    for (auto& group : groups) {
      if (group.parent == *remove_group) {
        group.parent = new_parent;
      }
    }

    groups.erase(removed);
    changed = commit = true;
  }

  if (reparent) {
    std::ranges::find(groups, reparent->first, &sbx::core::mixer_group::id)->parent = reparent->second;
    changed = commit = true;
  }

  if (changed) {
    project.set_mixer_groups(std::move(groups));
  }

  if (commit) {
    project.save();
  }
}

auto project_settings_panel::_draw_scenes_tab() -> void {
  static constexpr auto drag_drop_payload_scene_row = "SBX_SCENE_LIST_ROW";

  auto& project = sbx::core::engine::project();
  auto& scenes_module = sbx::core::engine::get_module<sbx::scenes::scenes_module>();

  auto list = project.scene_list();
  auto changed = false;
  auto move = std::optional<std::pair<std::size_t, std::size_t>>{}; // (from, to)
  auto remove_index = std::optional<std::size_t>{};

  const auto contains = [&](const std::filesystem::path& path) {
    return std::ranges::any_of(list, [&](const sbx::core::scene_list_entry& entry) { return entry.path.lexically_normal() == path.lexically_normal(); });
  };

  ImGui::TextDisabled("The game's scenes in build order. The first enabled one opens on start; a built game can only load scenes listed here.");

  if (ImGui::BeginTable("##scene_list", 4, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_RowBg)) {
    ImGui::TableSetupColumn("Index", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableSetupColumn("##enabled", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableSetupColumn("Scene", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("##remove", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableHeadersRow();

    auto build_index = 0;

    for (auto index = std::size_t{0u}; index < list.size(); ++index) {
      auto& entry = list[index];

      ImGui::PushID(static_cast<int>(index));
      ImGui::TableNextRow();

      ImGui::TableNextColumn();

      if (entry.enabled) {
        ImGui::Text("%d", build_index++);
      } else {
        ImGui::TextDisabled("-");
      }

      ImGui::TableNextColumn();
      changed |= ImGui::Checkbox("##enabled", &entry.enabled);

      ImGui::TableNextColumn();

      const auto exists = std::filesystem::exists(project.assets_directory() / entry.path);
      const auto label = exists ? entry.path.generic_string() : fmt::format(ICON_MDI_ALERT_OUTLINE " {} (missing)", entry.path.generic_string());

      ImGui::Selectable(label.c_str(), false, ImGuiSelectableFlags_AllowOverlap);

      if (ImGui::BeginDragDropSource()) {
        ImGui::SetDragDropPayload(drag_drop_payload_scene_row, &index, sizeof(index));
        ImGui::TextUnformatted(entry.path.generic_string().c_str());
        ImGui::EndDragDropSource();
      }

      if (ImGui::BeginDragDropTarget()) {
        if (const auto* payload = ImGui::AcceptDragDropPayload(drag_drop_payload_scene_row)) {
          move = std::pair{*static_cast<const std::size_t*>(payload->Data), index};
        }

        ImGui::EndDragDropTarget();
      }

      ImGui::TableNextColumn();

      if (ImGui::SmallButton(ICON_MDI_DELETE)) {
        remove_index = index;
      }

      if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Remove from the scene list");
      }

      ImGui::PopID();
    }

    ImGui::EndTable();
  }

  if (move && move->first != move->second && move->first < list.size()) {
    const auto entry = list[move->first];
    list.erase(list.begin() + static_cast<std::ptrdiff_t>(move->first));
    list.insert(list.begin() + static_cast<std::ptrdiff_t>(std::min(move->second, list.size())), entry);
    changed = true;
  }

  if (remove_index) {
    list.erase(list.begin() + static_cast<std::ptrdiff_t>(*remove_index));
    changed = true;
  }

  const auto active = scenes_module.find_loaded_scene(scenes_module.active_scene_handle());
  const auto can_add_open = active && !active->path.empty() && !contains(active->path);

  ImGui::BeginDisabled(!can_add_open);

  if (ImGui::Button(ICON_MDI_PLUS " Add Open Scene")) {
    list.push_back(sbx::core::scene_list_entry{active->path, true});
    changed = true;
  }

  ImGui::EndDisabled();
  ImGui::SameLine();

  if (ImGui::BeginCombo("##add_scene", "Add Scene...")) {
    const auto assets_directory = project.assets_directory();

    for (const auto& file : std::filesystem::recursive_directory_iterator{assets_directory}) {
      if (!file.is_regular_file() || file.path().extension() != ".scene") {
        continue;
      }

      const auto relative = std::filesystem::relative(file.path(), assets_directory);

      if (!contains(relative) && ImGui::Selectable(relative.generic_string().c_str())) {
        list.push_back(sbx::core::scene_list_entry{relative, true});
        changed = true;
      }
    }

    ImGui::EndCombo();
  }

  // Scene tiles dragged from the asset browser.
  if (ImGui::BeginDragDropTarget()) {
    if (const auto* payload = ImGui::AcceptDragDropPayload(sbx::render::drag_drop_payload_scene)) {
      const auto path = std::filesystem::path{static_cast<const sbx::render::asset_drag_payload*>(payload->Data)->path};

      if (!contains(path)) {
        list.push_back(sbx::core::scene_list_entry{path, true});
        changed = true;
      }
    }

    ImGui::EndDragDropTarget();
  }

  if (changed) {
    project.set_scene_list(std::move(list));
    project.save();
  }
}

auto project_settings_panel::_draw_layers_tab() -> void {
  auto& project = sbx::core::engine::project();

  if (!_layers_tab_was_visible) {
    _layer_rows.clear();

    for (auto index = std::size_t{0u}; index < sbx::core::layer_count; ++index) {
      if (!project.layers()[index].empty()) {
        _layer_rows.push_back(static_cast<std::uint8_t>(index));
      }
    }
  }

  const auto content_region = ImGui::GetContentRegionAvail();
  const auto list_width = content_region.x * 0.25f;

  if (ImGui::BeginChild("##layer_list", ImVec2{list_width, 0.0f}, true)) {
    ImGui::TextUnformatted("Layers");
    ImGui::Separator();

    auto pending_remove = std::optional<std::uint8_t>{};

    for (const auto index : _layer_rows) {
      ImGui::PushID(static_cast<int>(index));

      auto buffer = std::array<char, 64u>{};
      std::strncpy(buffer.data(), project.layers()[index].c_str(), buffer.size() - 1u);

      ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - ImGui::GetFrameHeight() - ImGui::GetStyle().ItemSpacing.x);

      // Deliberately not gated on non-empty: an in-progress rename (select-all, retype) passes through an empty string, and
      // that must not delete the row out from under the user -- only the "x" button does that.
      if (ImGui::InputText("##name", buffer.data(), buffer.size())) {
        project.set_layer_name(index, std::string{buffer.data()});
        project.save();
      }

      ImGui::SameLine();

      if (ImGui::Button(ICON_MDI_CLOSE)) {
        pending_remove = index;
      }

      if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Remove layer");
      }

      ImGui::PopID();
    }

    if (pending_remove) {
      project.set_layer_name(*pending_remove, std::string{});
      project.save();
      std::erase(_layer_rows, *pending_remove);
    }

    ImGui::Spacing();

    ImGui::BeginDisabled(_layer_rows.size() >= sbx::core::layer_count);

    if (ImGui::Button(ICON_MDI_PLUS " Add Layer", ImVec2{-1.0f, 0.0f})) {
      for (auto index = std::size_t{0u}; index < sbx::core::layer_count; ++index) {
        if (project.layers()[index].empty()) {
          project.set_layer_name(static_cast<std::uint8_t>(index), "New Layer");
          project.save();
          _layer_rows.push_back(static_cast<std::uint8_t>(index)); // always the bottom row, whichever numeric slot it reused
          break;
        }
      }
    }

    ImGui::EndDisabled();
  }

  ImGui::EndChild();

  ImGui::SameLine();

  if (ImGui::BeginChild("##layer_matrix_pane", ImVec2{0.0f, 0.0f}, true)) {
    ImGui::TextUnformatted("Layer Collision Matrix");
    ImGui::TextDisabled("Unchecking a cell stops those two layers from physically colliding.");
    ImGui::Separator();

    auto named_indices = std::vector<std::uint8_t>{};

    for (auto index = std::size_t{0u}; index < sbx::core::layer_count; ++index) {
      if (!project.layers()[index].empty()) {
        named_indices.push_back(static_cast<std::uint8_t>(index));
      }
    }

    if (named_indices.empty()) {
      ImGui::TextDisabled("No named layers yet -- add one on the left.");
    } else {
      const auto column_count = static_cast<int>(named_indices.size()) + 1;
      const auto table_flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY;

      if (ImGui::BeginTable("##layer_matrix", column_count, table_flags, ImGui::GetContentRegionAvail())) {
        ImGui::TableSetupScrollFreeze(1, 1);
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 110.0f);

        for (const auto column_layer : named_indices) {
          ImGui::TableSetupColumn(project.layer_name(column_layer).c_str(), ImGuiTableColumnFlags_WidthFixed, 70.0f);
        }

        ImGui::TableHeadersRow();

        for (const auto row_layer : named_indices) {
          ImGui::TableNextRow();
          ImGui::TableSetColumnIndex(0);
          ImGui::TextUnformatted(project.layer_name(row_layer).c_str());

          auto column_slot = 1;

          for (const auto column_layer : named_indices) {
            ImGui::TableSetColumnIndex(column_slot);
            ++column_slot;

            ImGui::PushID(static_cast<int>(row_layer) * static_cast<int>(sbx::core::layer_count) + static_cast<int>(column_layer));

            auto collide = project.layers_collide(row_layer, column_layer);

            if (ImGui::Checkbox("##cell", &collide)) {
              project.set_layers_collide(row_layer, column_layer, collide);
              project.save();
            }

            ImGui::PopID();
          }
        }

        ImGui::EndTable();
      }
    }
  }

  ImGui::EndChild();
}

auto contains_ignoring_case(std::string_view text, std::string_view part) -> bool {
  const auto lower = [](char character) { return static_cast<char>(std::tolower(static_cast<unsigned char>(character))); };

  return std::ranges::search(text, part, {}, lower, lower).begin() != text.end() || part.empty();
}

auto is_builtin_action(std::string_view name) -> bool {
  return name.starts_with("ui_");
}

// A combo over a named enum's values; aliases (mouse_button::one and left) are listed once, under the name to_string gives.
template<sbx::reflection::named_enum Enum>
auto enum_combo(const char* label, Enum& value) -> bool {
  auto changed = false;

  if (ImGui::BeginCombo(label, sbx::utility::title_case(sbx::reflection::to_string(value)).c_str())) {
    auto listed = std::vector<Enum>{};

    sbx::reflection::for_each<Enum>([&](std::string_view, Enum entry) {
      if (std::ranges::contains(listed, entry)) {
        return;
      }

      listed.push_back(entry);

      if (ImGui::Selectable(sbx::utility::title_case(sbx::reflection::to_string(entry)).c_str(), entry == value)) {
        value = entry;
        changed = true;
      }
    });

    ImGui::EndCombo();
  }

  return changed;
}

auto modifier_checkboxes(sbx::platform::input_mod& modifiers) -> void {
  struct entry {
    const char* label;
    sbx::platform::input_mod modifier;
  }; // struct entry

  static constexpr auto entries = std::array<entry, 4u>{
    entry{"Ctrl", sbx::platform::input_mod::control},
    entry{"Shift", sbx::platform::input_mod::shift},
    entry{"Alt", sbx::platform::input_mod::alt},
    entry{"Super", sbx::platform::input_mod::super}
  };

  for (const auto& [label, modifier] : entries) {
    auto bits = std::to_underlying(modifiers);
    auto is_set = (bits & std::to_underlying(modifier)) != 0;

    if (ImGui::Checkbox(label, &is_set)) {
      bits = is_set ? bits | std::to_underlying(modifier) : bits & ~std::to_underlying(modifier);
      modifiers = static_cast<sbx::platform::input_mod>(bits);
    }

    ImGui::SameLine();
  }

  ImGui::NewLine();
}

auto device_combo(std::int32_t& device) -> void {
  const auto label = [](std::int32_t value) {
    return value == sbx::input::any_device ? std::string{"All Devices"} : fmt::format("Device {}", value);
  };

  if (ImGui::BeginCombo("Device", label(device).c_str())) {
    for (auto value = sbx::input::any_device; value < sbx::platform::input::gamepad_count; ++value) {
      if (ImGui::Selectable(label(value).c_str(), value == device)) {
        device = value;
      }
    }

    ImGui::EndCombo();
  }
}

auto project_settings_panel::_draw_input_map_tab(editor_state& state) -> void {
  auto& project = sbx::core::engine::project();
  auto map = project.input_map();

  auto changed = false;
  auto commit = false;
  auto erase_action = std::optional<std::uint64_t>{};
  auto erase_event = std::optional<std::pair<std::uint64_t, sbx::input::input_event>>{};

  ImGui::TextDisabled("Scripts query actions by name (Input.IsActionPressed). Players can rebind them at runtime through InputMap.");

  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14.0f);
  const auto add_by_enter = ImGui::InputTextWithHint("##new_action", "New action name", _new_action_name.data(), _new_action_name.size(), ImGuiInputTextFlags_EnterReturnsTrue);

  ImGui::SameLine();

  ImGui::BeginDisabled(_new_action_name[0] == '\0' || map.has_action(std::string_view{_new_action_name.data()}));

  if (ImGui::Button(ICON_MDI_PLUS " Add") || (add_by_enter && _new_action_name[0] != '\0')) {
    if (map.add_action(_new_action_name.data())) {
      _new_action_name.fill('\0');
      changed = commit = true;
    }
  }

  ImGui::EndDisabled();

  ImGui::SameLine();
  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12.0f);
  ImGui::InputTextWithHint("##filter", ICON_MDI_MAGNIFY " Filter", _input_filter.data(), _input_filter.size());

  ImGui::SameLine();
  ImGui::Checkbox("Show Built-in Actions", &_show_builtin_actions);

  if (ImGui::BeginTable("##input_map", 3, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY)) {
    ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("Deadzone", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 8.0f);
    ImGui::TableSetupColumn("##buttons", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableHeadersRow();

    for (const auto& action : map.actions()) {
      const auto is_builtin = is_builtin_action(action.name);

      if ((is_builtin && !_show_builtin_actions) || !contains_ignoring_case(action.name, _input_filter.data())) {
        continue;
      }

      ImGui::PushID(static_cast<int>(action.hash ^ (action.hash >> 32u)));
      ImGui::TableNextRow();
      ImGui::TableNextColumn();

      const auto is_open = ImGui::TreeNodeEx("##action", ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_AllowOverlap | (action.events.empty() ? ImGuiTreeNodeFlags_Leaf : ImGuiTreeNodeFlags_None));

      ImGui::SameLine();

      if (_renaming_action == action.hash) {
        ImGui::SetNextItemWidth(-FLT_MIN);

        if (ImGui::IsWindowAppearing() || !ImGui::IsAnyItemActive()) {
          ImGui::SetKeyboardFocusHere();
        }

        ImGui::InputText("##rename", _rename_text.data(), _rename_text.size(), ImGuiInputTextFlags_AutoSelectAll);

        if (ImGui::IsItemDeactivated()) {
          if (_rename_text[0] != '\0' && map.rename_action(sbx::input::action_id::from_hash(action.hash), _rename_text.data())) {
            changed = commit = true;
          }

          _renaming_action.reset();
        }
      } else {
        ImGui::TextUnformatted(action.name.c_str());

        if (!is_builtin && ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
          _renaming_action = action.hash;
          _rename_text.fill('\0');
          std::strncpy(_rename_text.data(), action.name.c_str(), _rename_text.size() - 1u);
        }

        if (!is_builtin && ImGui::IsItemHovered()) {
          ImGui::SetTooltip("Double-click to rename");
        }
      }

      ImGui::TableNextColumn();
      ImGui::SetNextItemWidth(-FLT_MIN);

      auto deadzone = action.deadzone;

      if (ImGui::SliderFloat("##deadzone", &deadzone, 0.0f, 1.0f, "%.2f")) {
        map.set_deadzone(sbx::input::action_id::from_hash(action.hash), deadzone);
        changed = true;
      }

      commit |= ImGui::IsItemDeactivatedAfterEdit();

      ImGui::TableNextColumn();

      if (ImGui::SmallButton(ICON_MDI_PLUS)) {
        _binding = binding_edit{action.hash, std::nullopt, std::nullopt};
        _open_binding_popup = true;
      }

      if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Add an input");
      }

      if (!is_builtin) {
        ImGui::SameLine();

        if (ImGui::SmallButton(ICON_MDI_DELETE)) {
          erase_action = action.hash;
        }

        if (ImGui::IsItemHovered()) {
          ImGui::SetTooltip("Delete the action");
        }
      }

      if (is_open) {
        for (auto index = std::size_t{0u}; index < action.events.size(); ++index) {
          const auto& event = action.events[index];

          ImGui::PushID(static_cast<int>(index));
          ImGui::TableNextRow();
          ImGui::TableNextColumn();
          ImGui::Indent();
          ImGui::TextUnformatted(sbx::input::to_display_string(event).c_str());
          ImGui::Unindent();
          ImGui::TableNextColumn();
          ImGui::TableNextColumn();

          if (ImGui::SmallButton(ICON_MDI_PENCIL)) {
            _binding = binding_edit{action.hash, event, event};
            _open_binding_popup = true;
          }

          if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Change this input");
          }

          ImGui::SameLine();

          if (ImGui::SmallButton(ICON_MDI_DELETE)) {
            erase_event = std::pair{action.hash, event};
          }

          if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Remove this input");
          }

          ImGui::PopID();
        }

        ImGui::TreePop();
      }

      ImGui::PopID();
    }

    ImGui::EndTable();
  }

  if (erase_action) {
    map.erase_action(sbx::input::action_id::from_hash(*erase_action));
    changed = commit = true;
  }

  if (erase_event) {
    map.erase_event(sbx::input::action_id::from_hash(erase_event->first), erase_event->second);
    changed = commit = true;
  }

  if (changed) {
    project.set_input_map(std::move(map));
  }

  if (commit) {
    project.save();
  }

  _draw_binding_popup(state);
}

auto project_settings_panel::_draw_binding_popup(editor_state& state) -> void {
  static constexpr auto popup_name = "Bind Input";

  if (_open_binding_popup) {
    _open_binding_popup = false;
    ImGui::OpenPopup(popup_name);
  }

  if (!ImGui::BeginPopupModal(popup_name, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoNav)) {
    return;
  }

  state.actions.capture_this_frame();

  ImGui::TextUnformatted("Press a key or a gamepad button, or move a stick.");
  ImGui::TextDisabled("For mouse buttons and the wheel, click or scroll inside the box.");

  const auto box_size = ImVec2{ImGui::GetFontSize() * 24.0f, ImGui::GetFontSize() * 3.0f};
  const auto box_origin = ImGui::GetCursorScreenPos();

  ImGui::InvisibleButton("##listen", box_size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);

  const auto is_box_hovered = ImGui::IsItemHovered();

  const auto label = _binding.event ? sbx::input::to_display_string(*_binding.event) : std::string{"Waiting for input..."};
  auto* draw_list = ImGui::GetWindowDrawList();

  draw_list->AddRect(box_origin, ImVec2{box_origin.x + box_size.x, box_origin.y + box_size.y}, ImGui::GetColorU32(is_box_hovered ? ImGuiCol_ButtonHovered : ImGuiCol_Border), ImGui::GetStyle().FrameRounding, 0, 2.0f);

  const auto text_size = ImGui::CalcTextSize(label.c_str());

  draw_list->AddText(ImVec2{box_origin.x + (box_size.x - text_size.x) * 0.5f, box_origin.y + (box_size.y - text_size.y) * 0.5f}, ImGui::GetColorU32(_binding.event ? ImGuiCol_Text : ImGuiCol_TextDisabled), label.c_str());

  if (const auto& pressed = sbx::core::engine::get_module<sbx::input::input_module>().pressed_event()) {
    const auto is_mouse = std::holds_alternative<sbx::input::mouse_button_event>(*pressed) || std::holds_alternative<sbx::input::mouse_wheel_event>(*pressed);

    if (!is_mouse || is_box_hovered) {
      _binding.event = *pressed;
    }
  }

  ImGui::SeparatorText("Or pick it");

  constexpr auto kinds = std::array<const char*, 5u>{"Key", "Mouse Button", "Mouse Wheel", "Gamepad Button", "Gamepad Axis"};

  auto kind = _binding.event ? static_cast<int>(_binding.event->index()) : -1;

  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12.0f);

  if (ImGui::BeginCombo("Type", kind >= 0 ? kinds[static_cast<std::size_t>(kind)] : "None")) {
    for (auto index = std::size_t{0u}; index < kinds.size(); ++index) {
      if (ImGui::Selectable(kinds[index], static_cast<int>(index) == kind)) {
        switch (index) {
          case 0u: _binding.event = sbx::input::key_event{sbx::platform::key::space}; break;
          case 1u: _binding.event = sbx::input::mouse_button_event{}; break;
          case 2u: _binding.event = sbx::input::mouse_wheel_event{}; break;
          case 3u: _binding.event = sbx::input::gamepad_button_event{}; break;
          default: _binding.event = sbx::input::gamepad_axis_event{}; break;
        }
      }
    }

    ImGui::EndCombo();
  }

  if (_binding.event) {
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12.0f);

    std::visit(sbx::utility::overload(
      [](sbx::input::key_event& key) {
        enum_combo("Key", key.key);
        modifier_checkboxes(key.modifiers);
      },
      [](sbx::input::mouse_button_event& button) {
        enum_combo("Button", button.button);
        modifier_checkboxes(button.modifiers);
      },
      [](sbx::input::mouse_wheel_event& wheel) {
        enum_combo("Direction", wheel.direction);
        modifier_checkboxes(wheel.modifiers);
      },
      [](sbx::input::gamepad_button_event& button) {
        enum_combo("Button", button.button);
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12.0f);
        device_combo(button.device);
      },
      [](sbx::input::gamepad_axis_event& axis) {
        enum_combo("Axis", axis.axis);

        auto is_negative = axis.direction < 0.0f;

        if (ImGui::RadioButton("Negative", is_negative)) {
          axis.direction = -1.0f;
        }

        ImGui::SameLine();

        if (ImGui::RadioButton("Positive", !is_negative)) {
          axis.direction = 1.0f;
        }

        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12.0f);
        device_combo(axis.device);
      }
    ), *_binding.event);
  }

  ImGui::Separator();

  ImGui::BeginDisabled(!_binding.event);

  if (ImGui::Button("OK", ImVec2{ImGui::GetFontSize() * 6.0f, 0.0f})) {
    auto& project = sbx::core::engine::project();
    auto map = project.input_map();
    const auto action = sbx::input::action_id::from_hash(_binding.action);

    if (_binding.replaces) {
      map.erase_event(action, *_binding.replaces);
    }

    map.add_event(action, *_binding.event);

    project.set_input_map(std::move(map));
    project.save();

    ImGui::CloseCurrentPopup();
  }

  ImGui::EndDisabled();

  ImGui::SameLine();

  if (ImGui::Button("Cancel", ImVec2{ImGui::GetFontSize() * 6.0f, 0.0f})) {
    ImGui::CloseCurrentPopup();
  }

  ImGui::EndPopup();
}

} // namespace editor
