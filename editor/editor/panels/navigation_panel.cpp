// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <editor/panels/navigation_panel.hpp>

#include <algorithm>
#include <string>

#include <libsbx/utility/profiler.hpp>

#include <imgui.h>

#include <libsbx/core/engine.hpp>

#include <libsbx/scenes/scenes_module.hpp>

#include <libsbx/physics/physics_module.hpp>
#include <libsbx/physics/nav/navmesh_io.hpp>

namespace editor {

auto navigation_panel::draw(editor_state& state) -> void {
  SBX_PROFILE_SCOPE("navigation_panel::draw");

  static_cast<void>(state);

  if (!is_open) {
    return;
  }

  if (!ImGui::Begin(window_name, &is_open)) {
    ImGui::End();

    return;
  }

  auto& physics_module = sbx::core::engine::get_module<sbx::physics::physics_module>();

  if (!_synced_with_module && !physics_module.nav_profiles().empty()) {
    const auto loaded_profiles = physics_module.nav_profiles();

    _profiles.assign(loaded_profiles.begin(), loaded_profiles.end());
    _selected_profile = 0;
    _synced_with_module = true;
  }

  ImGui::SeparatorText("Profiles");

  for (auto i = std::int32_t{0}; i < static_cast<std::int32_t>(_profiles.size()); ++i) {
    if (i > 0) {
      ImGui::SameLine();
    }

    const auto label = std::string{"Profile "} + std::to_string(i) + "##navpanel_profile_" + std::to_string(i);

    if (ImGui::Selectable(label.c_str(), _selected_profile == i, 0, ImVec2{70.0f, 0.0f})) {
      _selected_profile = i;
      physics_module.set_debug_navmesh_profile(static_cast<std::size_t>(i));
    }
  }

  if (_profiles.size() < 16u) {
    ImGui::SameLine();

    if (ImGui::SmallButton("+##navpanel_add_profile")) {
      _profiles.push_back(_profiles[static_cast<std::size_t>(_selected_profile)]);
      _selected_profile = static_cast<std::int32_t>(_profiles.size()) - 1;
      physics_module.set_debug_navmesh_profile(static_cast<std::size_t>(_selected_profile));
    }
  }

  if (_profiles.size() > 1u) {
    ImGui::SameLine();

    if (ImGui::SmallButton("-##navpanel_remove_profile")) {
      _profiles.erase(_profiles.begin() + _selected_profile);
      _selected_profile = std::min(_selected_profile, static_cast<std::int32_t>(_profiles.size()) - 1);
      physics_module.set_debug_navmesh_profile(static_cast<std::size_t>(_selected_profile));
    }
  }

  auto& profile = _profiles[static_cast<std::size_t>(_selected_profile)];

  ImGui::SeparatorText("Agent");
  ImGui::DragFloat("Radius##navpanel_agent_radius", &profile.agent_radius, 0.01f, 0.01f, 5.0f);
  ImGui::DragFloat("Height", &profile.agent_height, 0.01f, 0.01f, 5.0f);
  ImGui::DragFloat("Max Slope (deg)", &profile.agent_max_slope, 0.5f, 0.0f, 89.0f);
  ImGui::DragFloat("Max Climb", &profile.agent_max_climb, 0.01f, 0.0f, 5.0f);

  ImGui::SeparatorText("Voxelization");
  ImGui::DragFloat("Cell Size", &profile.cell_size, 0.01f, 0.01f, 2.0f);
  ImGui::DragFloat("Cell Height", &profile.cell_height, 0.01f, 0.01f, 2.0f);

  ImGui::DragFloat("Tile Size", &profile.tile_size, 1.0f, 0.0f, 200.0f, "%.0f m");

  auto runtime_obstacles = profile.runtime_obstacles != 0;

  if (ImGui::Checkbox("Runtime Obstacles", &runtime_obstacles)) {
    profile.runtime_obstacles = runtime_obstacles ? 1 : 0;
  }

  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Keeps the level's walkable triangles with the navmesh so obstacles can block this profile at runtime. Uses memory in proportion to the triangle count.");
  }

  ImGui::SeparatorText("Regions & Contours");
  ImGui::DragFloat("Min Region Size", &profile.region_min_size, 0.5f, 0.0f, 200.0f);
  ImGui::DragFloat("Merge Region Size", &profile.region_merge_size, 0.5f, 0.0f, 200.0f);
  ImGui::DragFloat("Max Edge Length", &profile.edge_max_length, 0.5f, 0.0f, 100.0f);
  ImGui::DragFloat("Max Edge Error", &profile.edge_max_error, 0.1f, 0.1f, 10.0f);
  ImGui::InputInt("Verts Per Poly", &profile.verts_per_poly);

  ImGui::Separator();

  if (ImGui::Button(ICON_MDI_MAP_MARKER_PATH " Bake Navmesh")) {
    auto& scenes_module = sbx::core::engine::get_module<sbx::scenes::scenes_module>();
    auto& scene = scenes_module.active_scene();

    _saved_file.clear();

    physics_module.bake_navmesh(scene, _profiles);
    _synced_with_module = true;

    if (physics_module.has_navmesh()) {
      const auto loaded = scenes_module.find_loaded_scene(scenes_module.active_scene_handle());

      if (loaded && physics_module.save_navmesh_for_scene(loaded->path)) {
        _saved_file = sbx::physics::navmesh_path_for_scene(loaded->path).generic_string();
      }
    }
  }

  ImGui::SameLine();

  if (physics_module.has_navmesh()) {
    const auto& stats = physics_module.navmesh_stats(static_cast<std::size_t>(_selected_profile));

    if (stats.polys == 0u) {
      ImGui::TextColored(ImVec4{0.9f, 0.6f, 0.2f, 1.0f}, "No polygons for this profile: the agent may be too large for the level");
    } else {
      ImGui::TextColored(ImVec4{0.4f, 0.9f, 0.4f, 1.0f}, "%zu polygons", stats.polys);
    }

    ImGui::Text("%zu tiles, %zu links, %.2f MiB", stats.tiles, stats.links, static_cast<double>(stats.bytes) / (1024.0 * 1024.0));
    ImGui::Text("%s in %.0f ms", physics_module.navmesh_is_from_file() ? "Loaded" : "Baked", physics_module.navmesh_build_milliseconds());

    if (!_saved_file.empty()) {
      ImGui::TextDisabled("Saved to %s", _saved_file.c_str());
    } else {
      ImGui::TextDisabled("Not saved: save the scene first, then bake");
    }
  } else {
    ImGui::TextColored(ImVec4{0.9f, 0.6f, 0.2f, 1.0f}, "No navmesh baked");
  }

  auto flags = physics_module.debug_draw_flags();

  if (ImGui::Checkbox("Show Navmesh", &flags.navmesh)) {
    physics_module.set_debug_draw_flags(flags);
  }

  if (ImGui::Checkbox("Show Nav Agents", &flags.nav_agents)) {
    physics_module.set_debug_draw_flags(flags);
  }

  ImGui::End();
}

} // namespace editor
