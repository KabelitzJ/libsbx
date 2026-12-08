// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <editor/panels/asset_browser_panel.hpp>

#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

#include <fmt/format.h>

#include <imgui.h>

#include <libsbx/render/ui/fonts/material_design_icons.hpp>

#include <libsbx/core/engine.hpp>
#include <libsbx/core/project.hpp>

#include <libsbx/assets/assets_module.hpp>
#include <libsbx/assets/material.hpp>
#include <libsbx/assets/particle_effect.hpp>
#include <libsbx/assets/animation_graph.hpp>
#include <libsbx/assets/shader_graph.hpp>
#include <libsbx/assets/render_texture.hpp>

#include <libsbx/scenes/components.hpp>
#include <libsbx/scenes/scene_serializer.hpp>

namespace editor {

auto asset_browser_panel::_create_material(editor_state& state, const std::filesystem::path& target_directory) -> void {
  auto& project = sbx::core::engine::project();
  auto& assets_module = sbx::core::engine::get_module<sbx::assets::assets_module>();

  const auto absolute_directory = project.assets_directory() / target_directory;
  std::filesystem::create_directories(absolute_directory);

  const auto relative_path = target_directory / unique_name(absolute_directory, "New Material", ".material");

  auto handle = assets_module.create_material(sbx::assets::material::create_info{.name = "New Material"});
  const auto id = assets_module.save_material(handle, relative_path);

  _navigate_to(target_directory);
  state.select_asset(id, relative_path, sbx::assets::asset_type::material);
}

auto asset_browser_panel::_create_particle_effect(editor_state& state, const std::filesystem::path& target_directory) -> void {
  auto& project = sbx::core::engine::project();
  auto& assets_module = sbx::core::engine::get_module<sbx::assets::assets_module>();

  const auto absolute_directory = project.assets_directory() / target_directory;
  std::filesystem::create_directories(absolute_directory);

  const auto relative_path = target_directory / unique_name(absolute_directory, "New Particle Effect", ".particle_effect");

  auto handle = assets_module.create_particle_effect(sbx::assets::particle_effect::create_info{.name = "New Particle Effect"});
  const auto id = assets_module.save_particle_effect(handle, relative_path);

  _navigate_to(target_directory);
  state.select_asset(id, relative_path, sbx::assets::asset_type::particle_effect);
}

auto asset_browser_panel::_create_animation_graph(editor_state& state, const std::filesystem::path& target_directory) -> void {
  auto& project = sbx::core::engine::project();
  auto& assets_module = sbx::core::engine::get_module<sbx::assets::assets_module>();

  const auto absolute_directory = project.assets_directory() / target_directory;
  std::filesystem::create_directories(absolute_directory);

  const auto relative_path = target_directory / unique_name(absolute_directory, "New Animation Graph", ".animation_graph");

  // One entry state so the graph is valid immediately; the rest is built in the graph editor.
  auto create_info = sbx::assets::animation_graph::create_info{.name = "New Animation Graph"};
  auto& base_layer = create_info.layers.emplace_back();
  base_layer.states.push_back(sbx::assets::animation_state{.id = 0u, .name = "Idle"});
  base_layer.entry_state_id = 0u;

  auto handle = assets_module.create_animation_graph(create_info);
  const auto id = assets_module.save_animation_graph(handle, relative_path);

  _navigate_to(target_directory);
  state.select_asset(id, relative_path, sbx::assets::asset_type::animation_graph);
}

auto asset_browser_panel::_create_shader_graph(editor_state& state, const std::filesystem::path& target_directory, bool is_lit) -> void {
  auto& project = sbx::core::engine::project();
  auto& assets_module = sbx::core::engine::get_module<sbx::assets::assets_module>();

  const auto absolute_directory = project.assets_directory() / target_directory;
  std::filesystem::create_directories(absolute_directory);

  const auto name = is_lit ? "New Lit Shader Graph" : "New Unlit Shader Graph";
  const auto relative_path = target_directory / unique_name(absolute_directory, name, ".shadergraph");

  // A flat mid-gray into the Fragment output, so the graph cooks and is valid immediately.
  auto create_info = sbx::assets::shader_graph::create_info{.name = name};

  auto color_node = sbx::assets::shader_graph_node{};
  color_node.id = 0u;
  color_node.type = sbx::assets::shader_node_type::constant_color;
  color_node.editor_position = sbx::math::vector2{0.0f, 0.0f};
  color_node.value = sbx::math::color{0.5f, 0.5f, 0.5f, 1.0f};

  auto output_node = sbx::assets::shader_graph_node{};
  output_node.id = 1u;
  output_node.type = is_lit ? sbx::assets::shader_node_type::output_fragment_lit : sbx::assets::shader_node_type::output_fragment_unlit;
  output_node.editor_position = sbx::math::vector2{300.0f, 0.0f};

  create_info.nodes = {color_node, output_node};
  // Constant Color (float4) -> Albedo (float3): the one implicit narrowing allowed, dropping alpha.
  create_info.edges = {sbx::assets::shader_graph_edge{.from_node = 0u, .from_pin = 0u, .to_node = 1u, .to_pin = 0u}};

  auto handle = assets_module.create_shader_graph(create_info);
  const auto id = assets_module.save_shader_graph(handle, relative_path);

  _navigate_to(target_directory);
  state.select_asset(id, relative_path, sbx::assets::asset_type::shader_graph);
}

auto asset_browser_panel::_create_scene(editor_state& state, const std::filesystem::path& target_directory) -> void {
  auto& project = sbx::core::engine::project();
  auto& assets_module = sbx::core::engine::get_module<sbx::assets::assets_module>();

  const auto absolute_directory = project.assets_directory() / target_directory;
  std::filesystem::create_directories(absolute_directory);

  const auto relative_path = target_directory / unique_name(absolute_directory, "New Scene", ".scene");

  // The same default content as the editor's startup fallback; a scene without a camera can't be played.
  auto blank = sbx::scenes::scene{};
  auto camera = blank.create_node("Camera");
  camera.add_component<sbx::scenes::camera>();
  blank.set_active_camera(camera);

  auto handle = assets_module.create_scene(sbx::scenes::scene_serializer::build(blank, blank.active_membership()), "Scene");
  const auto id = assets_module.save_scene(handle, relative_path);

  // Only creates the file; opening the scene is a separate action.
  _navigate_to(target_directory);
  state.select_asset(id, relative_path, sbx::assets::asset_type::scene);
}

auto asset_browser_panel::_create_render_texture(editor_state& state, const std::filesystem::path& target_directory) -> void {
  auto& project = sbx::core::engine::project();
  auto& assets_module = sbx::core::engine::get_module<sbx::assets::assets_module>();

  const auto absolute_directory = project.assets_directory() / target_directory;
  std::filesystem::create_directories(absolute_directory);

  const auto relative_path = target_directory / unique_name(absolute_directory, "New Render Texture", ".rendertexture");

  sbx::assets::save_render_texture_settings(project.assets_directory() / relative_path, sbx::assets::render_texture_settings{});

  const auto id = assets_module.import(project.assets_directory() / relative_path);

  _navigate_to(target_directory);
  state.select_asset(id, relative_path, sbx::assets::asset_type::render_texture);
}

auto asset_browser_panel::_create_script(editor_state& state, const std::filesystem::path& target_directory) -> void {
  auto& project = sbx::core::engine::project();

  const auto absolute_directory = project.assets_directory() / target_directory;
  std::filesystem::create_directories(absolute_directory);

  const auto file_name = unique_name(absolute_directory, "NewScript", ".cs");
  const auto relative_path = target_directory / file_name;
  const auto class_name = std::filesystem::path{file_name}.stem().string();

  auto out = std::ofstream{absolute_directory / file_name};
  out << fmt::format(
    "using Sbx.Core;\n\n"
    "public class {} : Behavior\n"
    "{{\n"
    "    public override void OnCreate()\n"
    "    {{\n"
    "    }}\n\n"
    "    public override void OnUpdate()\n"
    "    {{\n"
    "    }}\n\n"
    "    public override void OnDestroy()\n"
    "    {{\n"
    "    }}\n"
    "}}\n",
    class_name
  );

  _navigate_to(target_directory);
  state.select_asset(sbx::math::uuid::nil(), relative_path, sbx::assets::asset_type::script);
  _begin_rename(relative_path, false); // the name typed now becomes the class name too, like Unity
}

auto asset_browser_panel::_create_folder(const std::filesystem::path& target_directory) -> void {
  auto& project = sbx::core::engine::project();

  const auto absolute_directory = project.assets_directory() / target_directory;
  std::filesystem::create_directories(absolute_directory);

  const auto relative_path = target_directory / unique_name(absolute_directory, "New Folder", "");
  std::filesystem::create_directory(project.assets_directory() / relative_path);

  _navigate_to(target_directory);
  _begin_rename(relative_path, true); // start renaming right away, like Explorer and Unity
}

auto asset_browser_panel::_draw_create_menu(editor_state& state, const std::filesystem::path& target_directory) -> void {
  if (ImGui::MenuItem(ICON_MDI_PALETTE_SWATCH " Material")) {
    _create_material(state, target_directory);
  }

  if (ImGui::MenuItem(ICON_MDI_FIREWORK " Particle Effect")) {
    _create_particle_effect(state, target_directory);
  }

  if (ImGui::MenuItem(ICON_MDI_STATE_MACHINE " Animation Graph")) {
    _create_animation_graph(state, target_directory);
  }

  if (ImGui::BeginMenu(ICON_MDI_VECTOR_POLYLINE " Shader Graph")) {
    if (ImGui::MenuItem("Lit")) {
      _create_shader_graph(state, target_directory, true);
    }

    if (ImGui::MenuItem("Unlit")) {
      _create_shader_graph(state, target_directory, false);
    }

    ImGui::EndMenu();
  }

  if (ImGui::MenuItem(ICON_MDI_MONITOR_SCREENSHOT " Render Texture")) {
    _create_render_texture(state, target_directory);
  }

  if (ImGui::MenuItem(ICON_MDI_FILE_TREE " Scene")) {
    _create_scene(state, target_directory);
  }

  if (ImGui::MenuItem(ICON_MDI_FILE_CODE_OUTLINE " C# Script")) {
    _create_script(state, target_directory);
  }

  ImGui::Separator();

  if (ImGui::MenuItem(ICON_MDI_FOLDER_PLUS " New Folder")) {
    _create_folder(target_directory);
  }

  ImGui::Separator();

  if (ImGui::MenuItem(ICON_MDI_FILE_IMPORT " Import from Disk...")) {
    auto& project = sbx::core::engine::project();
    _import_destination_directory = target_directory;
    _import_dialog.open({
      .title = "Import Asset",
      .mode = sbx::render::file_dialog_mode::open_files,
      .start_dir = project.assets_directory() / target_directory,
      .extensions = importable_extensions(),
      .shortcuts = {{.label = "Assets", .path = project.assets_directory()}},
      .confirm_label = "Import",
    });
  }

  if (ImGui::MenuItem(ICON_MDI_REFRESH " Reimport All in This Folder")) {
    _reimport(target_directory);
  }
}

auto asset_browser_panel::_reimport(const std::filesystem::path& relative_path) -> void {
  auto& project = sbx::core::engine::project();
  auto& assets_module = sbx::core::engine::get_module<sbx::assets::assets_module>();

  const auto absolute_path = project.assets_directory() / relative_path;

  const auto reimport_file = [&](const std::filesystem::path& file) {
    if (sbx::assets::is_manifested(sbx::assets::asset_type_of(file))) {
      assets_module.reimport(assets_module.import(file));
    }
  };

  if (std::filesystem::is_directory(absolute_path)) {
    for (const auto& entry : std::filesystem::recursive_directory_iterator{absolute_path}) {
      if (entry.is_regular_file()) {
        reimport_file(entry.path());
      }
    }
  } else {
    reimport_file(absolute_path);
  }

  _needs_refresh = true;
}

auto asset_browser_panel::_duplicate(editor_state& state, const std::filesystem::path& relative_path, bool is_directory) -> void {
  auto& project = sbx::core::engine::project();
  auto& assets_module = sbx::core::engine::get_module<sbx::assets::assets_module>();

  const auto absolute_directory = project.assets_directory() / relative_path.parent_path();
  const auto stem = is_directory ? relative_path.filename().string() : relative_path.stem().string();
  const auto extension = is_directory ? std::string{} : relative_path.extension().string();

  const auto new_name = unique_name(absolute_directory, stem + " Copy", extension);
  const auto source_absolute = project.assets_directory() / relative_path;
  const auto destination_absolute = absolute_directory / new_name;

  auto ec = std::error_code{};

  if (is_directory) {
    // .meta files are copied, then stripped below, so the duplicates get fresh uuids.
    std::filesystem::copy(source_absolute, destination_absolute, std::filesystem::copy_options::recursive, ec);

    if (!ec) {
      for (const auto& sub_entry : std::filesystem::recursive_directory_iterator{destination_absolute}) {
        if (sub_entry.path().extension() == ".meta") {
          std::filesystem::remove(sub_entry.path());
        }
      }
    }
  } else {
    std::filesystem::copy_file(source_absolute, destination_absolute, ec);
  }

  if (ec) {
    return;
  }

  _needs_refresh = true;

  const auto new_relative = relative_path.parent_path() / new_name;

  if (!is_directory) {
    if (const auto kind = sbx::assets::asset_type_of(destination_absolute); sbx::assets::is_manifested(kind)) {
      const auto id = assets_module.import(destination_absolute);
      state.select_asset(id, new_relative, kind);
    }
  }
}

auto asset_browser_panel::_request_delete(const std::filesystem::path& relative_path, bool is_directory) -> void {
  _pending_delete_path = relative_path;
  _pending_delete_is_directory = is_directory;
  _show_delete_confirm_dialog = true;
}

auto asset_browser_panel::_try_move(editor_state& state, const std::filesystem::path& source_relative, const std::filesystem::path& destination_directory_relative) -> void {
  if (source_relative.empty() || source_relative.parent_path() == destination_directory_relative) {
    return;
  }

  // Catches both moving a folder onto itself and into its own subtree.
  if (is_ancestor_or_self(source_relative, destination_directory_relative)) {
    return;
  }

  auto& project = sbx::core::engine::project();
  auto& assets_module = sbx::core::engine::get_module<sbx::assets::assets_module>();

  const auto source_absolute = project.assets_directory() / source_relative;
  const auto new_relative = destination_directory_relative / source_relative.filename();
  const auto destination_absolute = project.assets_directory() / new_relative;

  if (std::filesystem::exists(destination_absolute)) {
    return; // name clash: refuse, like rename
  }

  if (!assets_module.move_asset(source_absolute, destination_absolute)) {
    return;
  }

  _needs_refresh = true;

  if (const auto* selected = std::get_if<asset_selection>(&state.current_selection); selected != nullptr && selected->path == source_relative) {
    state.select_asset(selected->id, new_relative, selected->kind);
  }
}

} // namespace editor
