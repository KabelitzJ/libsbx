// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <editor/panels/import_settings_editor.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include <fmt/format.h>

#include <imgui.h>

#include <libsbx/core/engine.hpp>
#include <libsbx/core/project.hpp>

#include <libsbx/assets/assets_module.hpp>
#include <libsbx/assets/impostor_hull.hpp>

#include <libsbx/render/ui/widgets/asset_picker.hpp>

#include <editor/panels/inspector_asset_pickers.hpp>

namespace editor {

// The indices of checked boxes, or empty when all are checked ("empty means everything").
auto all_checked_indices(const std::vector<bool>& checks) -> std::vector<std::size_t> {
  if (std::ranges::all_of(checks, [](bool checked) { return checked; })) {
    return {};
  }

  auto indices = std::vector<std::size_t>{};

  for (auto index = std::size_t{0u}; index < checks.size(); ++index) {
    if (checks[index]) {
      indices.push_back(index);
    }
  }

  return indices;
}

auto checks_from_indices(const std::vector<std::size_t>& indices, std::size_t count) -> std::vector<bool> {
  auto checks = std::vector<bool>(count, indices.empty());

  for (const auto index : indices) {
    if (index < count) {
      checks[index] = true;
    }
  }

  return checks;
}

// One checkbox per entry; returns true if any toggled.
template<typename Label>
auto draw_checklist(std::vector<bool>& checks, Label&& label_of) -> bool {
  auto changed = false;

  for (auto index = std::size_t{0u}; index < checks.size(); ++index) {
    ImGui::PushID(static_cast<int>(index));

    auto checked = static_cast<bool>(checks[index]);

    if (ImGui::Checkbox(label_of(index).c_str(), &checked)) {
      checks[index] = checked;
      changed = true;
    }

    ImGui::PopID();
  }

  return changed;
}

import_settings_editor::import_settings_editor(std::filesystem::path relative_path)
: _relative_path{std::move(relative_path)},
  _type{sbx::assets::asset_type_of(_relative_path)} {
  auto& project = sbx::core::engine::project();
  auto& assets_module = sbx::core::engine::get_module<sbx::assets::assets_module>();

  const auto absolute_path = project.assets_directory() / _relative_path;

  auto meta_path = absolute_path;
  meta_path += ".meta";

  // A file without a .meta isn't imported yet; apply() imports it, so Skip leaves nothing behind.
  if (std::filesystem::exists(meta_path)) {
    _id = assets_module.import(absolute_path);
    _settings = assets_module.import_settings_of(_id);
  } else {
    _settings = sbx::assets::default_import_settings(_type, absolute_path);
  }

  _applied = _settings;

  if (_type == sbx::assets::asset_type::mesh) {
    _mesh_summary = sbx::assets::asset_cooker::inspect_mesh_source(absolute_path);
  }

  _sync_checks_from_settings();
}

auto import_settings_editor::draw() -> bool {
  if (auto* texture = std::get_if<sbx::assets::texture_import_settings>(&_settings)) {
    return _draw_texture(*texture);
  }

  if (auto* mesh = std::get_if<sbx::assets::mesh_import_options>(&_settings)) {
    return _draw_mesh(*mesh);
  }

  if (auto* font = std::get_if<sbx::assets::font_import_settings>(&_settings)) {
    return _draw_font(*font);
  }

  if (auto* audio = std::get_if<sbx::assets::audio_clip_import_settings>(&_settings)) {
    return _draw_audio_clip(*audio);
  }

  ImGui::TextDisabled("This asset type has no import settings.");

  return false;
}

auto import_settings_editor::apply() -> sbx::math::uuid {
  auto& project = sbx::core::engine::project();
  auto& assets_module = sbx::core::engine::get_module<sbx::assets::assets_module>();

  if (_id == sbx::math::uuid::nil()) {
    _id = assets_module.import(project.assets_directory() / _relative_path);
  }

  assets_module.set_import_settings(_id, _settings);
  assets_module.reimport(_id);

  // Cooking a mesh is what extracts its .material files, so a fresh import cooks right away instead of on first use.
  if (_type == sbx::assets::asset_type::mesh) {
    assets_module.load_mesh(_id);
  }

  _applied = _settings;

  return _id;
}

auto import_settings_editor::adopt(const sbx::assets::import_settings& settings) -> void {
  if (settings.index() != _settings.index()) {
    return;
  }

  _settings = settings;

  if (auto* mesh = std::get_if<sbx::assets::mesh_import_options>(&_settings)) {
    mesh->included_primitives.clear();
    mesh->included_animations.clear();
  }

  _sync_checks_from_settings();
}

auto import_settings_editor::_sync_checks_from_settings() -> void {
  const auto* mesh = std::get_if<sbx::assets::mesh_import_options>(&_settings);

  if (mesh == nullptr || !_mesh_summary.has_value()) {
    return;
  }

  _primitive_checks = checks_from_indices(mesh->included_primitives, _mesh_summary->primitives.size());
  _animation_checks = checks_from_indices(mesh->included_animations, _mesh_summary->animation_names.size());
}

auto import_settings_editor::_draw_texture(sbx::assets::texture_import_settings& settings) -> bool {
  static constexpr auto max_size_values = std::array<std::uint32_t, 7u>{0u, 256u, 512u, 1024u, 2048u, 4096u, 8192u};
  static constexpr auto max_size_names = std::array<const char*, 7u>{"Source Size", "256", "512", "1024", "2048", "4096", "8192"};

  auto changed = ImGui::Checkbox("Generate Mipmaps", &settings.generate_mipmaps);

  auto max_size_index = static_cast<std::int32_t>(std::ranges::find(max_size_values, settings.max_size) - max_size_values.begin());

  // A hand-edited .meta value that isn't in the list shows as Source Size until changed.
  if (max_size_index >= static_cast<std::int32_t>(max_size_values.size())) {
    max_size_index = 0;
  }

  if (ImGui::Combo("Max Size", &max_size_index, max_size_names.data(), static_cast<std::int32_t>(max_size_names.size()))) {
    settings.max_size = max_size_values[static_cast<std::size_t>(max_size_index)];
    changed = true;
  }

  changed |= ImGui::Checkbox("Flip Vertically", &settings.flip_y);

  const auto combo = [&changed](const char* label, auto& value, const auto& choices, const char* tooltip) {
    const auto current = std::ranges::find(choices, value, &std::decay_t<decltype(choices[0])>::first);

    if (ImGui::BeginCombo(label, current->second)) {
      for (const auto& [choice, name] : choices) {
        if (ImGui::Selectable(name, choice == value)) {
          value = choice;
          changed = true;
        }
      }

      ImGui::EndCombo();
    }

    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("%s", tooltip);
    }
  };

  using sbx::assets::texture_compression;
  using sbx::assets::texture_quality;
  using sbx::assets::texture_type;

  static constexpr auto types = std::array<std::pair<texture_type, const char*>, 3u>{{{texture_type::color, "Color"}, {texture_type::data, "Data"}, {texture_type::normal_map, "Normal Map"}}};
  static constexpr auto compressions = std::array<std::pair<texture_compression, const char*>, 5u>{{{texture_compression::automatic, "Automatic"}, {texture_compression::none, "None (RGBA8)"}, {texture_compression::bc1, "BC1"}, {texture_compression::bc5, "BC5"}, {texture_compression::bc7, "BC7"}}};
  static constexpr auto qualities = std::array<std::pair<texture_quality, const char*>, 3u>{{{texture_quality::fast, "Fast"}, {texture_quality::normal, "Normal"}, {texture_quality::high, "High"}}};

  combo("Texture Type", settings.type, types, "Color is averaged in linear light when mips are built. Data (roughness, metallic, occlusion) is stored as is. Normal Map renormalizes its mips. A new file starts from its name suffix (_Normal, _ORM, ...).");
  combo("Compression", settings.compression, compressions, "Automatic uses BC5 for normal maps and BC7 for everything else. BC1 is half the size with lower quality and 1-bit alpha. None keeps RGBA8, for sharp UI sprites.");
  combo("Quality", settings.quality, qualities, "Encoder effort. Higher is slower to import and looks slightly better.");

  changed |= ImGui::Checkbox("Preserve Alpha Coverage", &settings.preserve_alpha_coverage);

  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Keeps the share of texels with alpha above 0.5 the same in every mip, so cutout foliage does not thin out with distance.");
  }

  const auto compression = sbx::assets::resolved_compression(settings);

  ImGui::TextDisabled("Cooks to %s", compression == texture_compression::none ? "RGBA8" : compression == texture_compression::bc1 ? "BC1" : compression == texture_compression::bc5 ? "BC5" : "BC7");

  return changed;
}

auto import_settings_editor::_draw_mesh(sbx::assets::mesh_import_options& settings) -> bool {
  auto changed = false;

  {
    static constexpr auto roles = std::array<std::pair<sbx::assets::model_role, const char*>, 4u>{{
      {sbx::assets::model_role::automatic, "Automatic"},
      {sbx::assets::model_role::mesh, "Mesh"},
      {sbx::assets::model_role::animation_library, "Animation Library"},
      {sbx::assets::model_role::lod_source, "LOD Source"}
    }};

    const auto current = std::ranges::find(roles, settings.role, &std::pair<sbx::assets::model_role, const char*>::first);

    if (ImGui::BeginCombo("Import As", current->second)) {
      for (const auto& [role, label] : roles) {
        if (ImGui::Selectable(label, role == settings.role)) {
          settings.role = role;
          changed = true;
        }
      }

      ImGui::EndCombo();
    }

    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("Automatic imports a file with a skin and clips but nothing to draw as an animation library. A library cooks only its skeleton and clips, which animators of other skinned meshes with the same skeleton play through their Clip Library. Use the same Scale Factor and Rotation Y as those meshes. A LOD Source is a coarser level of another model: no prefab is generated for it, and a file named X_LOD1 or higher is one by default.");
    }
  }

  if (ImGui::DragFloat("Scale Factor", &settings.scale_factor, 0.01f, 0.0001f, 10000.0f, "%.4g", ImGuiSliderFlags_Logarithmic)) {
    settings.scale_factor = std::max(settings.scale_factor, 0.0001f);
    changed = true;
  }

  changed |= ImGui::DragFloat("Rotation Y", &settings.rotation_y, 1.0f, -180.0f, 180.0f, "%.0f deg");

  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Turns the model about the up axis at import. 180 makes a model that faces +Z face forward.");
  }

  changed |= ImGui::Checkbox("Flatten Into One Mesh", &settings.flatten);

  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Off keeps every glTF mesh as its own part and generates a prefab with the node hierarchy, so sockets, doors and wheels stay separate nodes. On merges the model into one mesh. Skinned models and models with a primitive selection are always one mesh.");
  }

  {
    // The graph the generated prefab's animator plays, for models whose clips animate their nodes.
    const auto current = settings.animation_graph != sbx::math::uuid::nil() ? to_picker_item(settings.animation_graph) : sbx::render::asset_picker_item{};

    const auto options = sbx::render::asset_picker_options{
      .kind = sbx::assets::asset_type::animation_graph,
      .allow_none = true,
      .width = ImGui::CalcItemWidth(),
    };

    ImGui::TextUnformatted("Animation Graph");
    ImGui::SameLine();

    const auto result = sbx::render::draw_asset_picker("##import_animation_graph", current, {}, options);

    if (result.cleared) {
      settings.animation_graph = sbx::math::uuid::nil();
      changed = true;
    } else if (result.changed) {
      settings.animation_graph = result.picked.id;
      changed = true;
    }

    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("Played by the animator on the generated prefab when the model has clips that animate its nodes, such as turning wheels.");
    }
  }

  {
    static constexpr auto modes = std::array<std::pair<sbx::assets::lod_mode, const char*>, 2u>{{
      {sbx::assets::lod_mode::automatic, "Automatic"},
      {sbx::assets::lod_mode::manual, "Authored Files"}
    }};

    const auto current = std::ranges::find(modes, settings.lods, &std::pair<sbx::assets::lod_mode, const char*>::first);

    if (ImGui::BeginCombo("LODs", current->second)) {
      for (const auto& [mode, label] : modes) {
        if (ImGui::Selectable(label, mode == settings.lods)) {
          settings.lods = mode;

          if (mode == sbx::assets::lod_mode::manual && settings.authored_lods.empty()) {
            for (auto& name : sbx::assets::asset_cooker::find_authored_lods(sbx::core::engine::project().assets_directory() / _relative_path)) {
              settings.authored_lods.push_back(sbx::assets::authored_lod{std::move(name), 0.0f});
            }
          }

          changed = true;
        }
      }

      ImGui::EndCombo();
    }

    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("Automatic uses the meshes named X_LOD1, X_LOD2, ... in this file as the coarser levels of X_LOD0 or X, and simplifies meshes that have none. Authored Files takes them from files beside the model (X_LOD1, X_LOD2, ...) and generates nothing; a mesh a level lacks, such as a hatch or door, keeps the previous level's detail. Skinned models always generate.");
    }
  }

  if (settings.lods == sbx::assets::lod_mode::manual) {
    if (ImGui::Button("Find LODs By Name")) {
      settings.authored_lods.clear();

      for (auto& name : sbx::assets::asset_cooker::find_authored_lods(sbx::core::engine::project().assets_directory() / _relative_path)) {
        settings.authored_lods.push_back(sbx::assets::authored_lod{std::move(name), 0.0f});
      }

      changed = true;
    }

    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("Replaces the list with the files named X_LOD1, X_LOD2, ... beside this model (X or X_LOD0), up to 4.");
    }

    auto removed = std::optional<std::size_t>{};

    for (auto index = std::size_t{0u}; index < settings.authored_lods.size(); ++index) {
      auto& level = settings.authored_lods[index];

      ImGui::PushID(static_cast<int>(index));

      auto buffer = std::array<char, 256u>{};
      level.file.copy(buffer.data(), buffer.size() - 1u);

      ImGui::SetNextItemWidth(ImGui::CalcItemWidth() * 0.6f);

      if (ImGui::InputText("##file", buffer.data(), buffer.size())) {
        level.file = buffer.data();
        changed = true;
      }

      ImGui::SameLine();
      ImGui::SetNextItemWidth(ImGui::CalcItemWidth() * 0.3f);

      if (ImGui::DragFloat("##error", &level.error, 0.0005f, 0.0f, 1.0f, level.error > 0.0f ? "%.4f" : "measured")) {
        level.error = std::max(level.error, 0.0f);
        changed = true;
      }

      if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("The error this level reports, as a fraction of the mesh's size; the renderer switches to the level once that error is small enough on screen. Measured (0) uses the largest distance between this level and the full detail mesh.");
      }

      ImGui::SameLine();

      if (ImGui::SmallButton("Remove")) {
        removed = index;
      }

      ImGui::SameLine();
      ImGui::Text("LOD %zu", index + 1u);

      ImGui::PopID();
    }

    if (removed.has_value()) {
      settings.authored_lods.erase(settings.authored_lods.begin() + static_cast<std::ptrdiff_t>(*removed));
      changed = true;
    }

    if (settings.authored_lods.size() < 4u && ImGui::Button("Add Level")) {
      settings.authored_lods.emplace_back();
      changed = true;
    }

    if (settings.authored_lods.empty()) {
      ImGui::TextColored(ImVec4{1.0f, 0.6f, 0.2f, 1.0f}, "No levels listed: the mesh is cooked with full detail only.");
    }
  }

  ImGui::BeginDisabled(settings.lods == sbx::assets::lod_mode::manual);

  changed |= ImGui::Checkbox("Generate LODs", &settings.generate_lods);

  ImGui::BeginDisabled(!settings.generate_lods);

  {
    auto count = static_cast<int>(settings.lod_count);

    if (ImGui::SliderInt("LOD Levels", &count, 1, 4)) {
      settings.lod_count = static_cast<std::uint32_t>(count);
      changed = true;
    }

    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("The most simplified levels below full detail; fewer are made when simplifying stops paying off.");
    }
  }

  if (ImGui::SliderFloat("Reduction Per Level", &settings.lod_reduction, 0.1f, 0.9f, "%.2f")) {
    changed = true;
  }

  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Each level's triangle count as a fraction of the level above it: 0.5 halves it every level.");
  }

  if (ImGui::SliderFloat("Max Error", &settings.lod_max_error, 0.001f, 0.2f, "%.3f", ImGuiSliderFlags_Logarithmic)) {
    changed = true;
  }

  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("How far one simplification step may move the surface, as a fraction of the mesh's size. Larger lets coarse levels go further but changes the silhouette more.");
  }

  ImGui::EndDisabled();
  ImGui::EndDisabled();

  if (ImGui::DragFloat("LOD Bias", &settings.lod_bias, 0.01f, 0.01f, 10.0f, "%.2f", ImGuiSliderFlags_Logarithmic)) {
    settings.lod_bias = std::max(settings.lod_bias, 0.01f);
    changed = true;
  }

  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("When this mesh switches to coarser levels at runtime: above 1 keeps detail longer, below 1 switches sooner. Multiplies the project's LOD Bias and each Mesh Renderer's. Applies without a recook.");
  }

  if (ImGui::TreeNodeEx("Level Distances")) {
    auto distances = settings.lod_distances;
    distances.resize(4u, 0.0f);

    auto is_edited = false;

    for (auto index = std::size_t{0u}; index < distances.size(); ++index) {
      const auto label = fmt::format("Level {}", index + 1u);

      is_edited |= ImGui::DragFloat(label.c_str(), &distances[index], 0.5f, 0.0f, 10000.0f, distances[index] > 0.0f ? "%.1f m" : "By error", ImGuiSliderFlags_AlwaysClamp);

      if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Where this level replaces the one before it, for a 60 degree vertical field of view on a 1080 pixel tall view. 0 leaves it to the level's measured error, which switches foliage much too late. Applies without a recook.");
      }
    }

    if (is_edited) {
      while (!distances.empty() && distances.back() <= 0.0f) {
        distances.pop_back();
      }

      settings.lod_distances = std::move(distances);
      changed = true;
    }

    ImGui::TreePop();
  }

  if (ImGui::TreeNodeEx("Impostor", ImGuiTreeNodeFlags_DefaultOpen)) {
    auto& assets_module = sbx::core::engine::get_module<sbx::assets::assets_module>();

    const auto atlas_picker = [&](const char* label, const char* popup_id, sbx::math::uuid& slot, const char* tooltip) {
      const auto options = sbx::render::asset_picker_options{
        .kind = sbx::assets::asset_type::texture,
        .allow_none = true,
        .width = ImGui::CalcItemWidth(),
      };

      ImGui::TextUnformatted(label);
      ImGui::SameLine();

      const auto result = sbx::render::draw_asset_picker(popup_id, slot != sbx::math::uuid::nil() ? to_picker_item(slot) : sbx::render::asset_picker_item{}, {}, options);

      if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("%s", tooltip);
      }

      if (result.cleared) {
        slot = sbx::math::uuid::nil();
        return true;
      }

      if (result.changed) {
        slot = result.picked.id;
        return true;
      }

      return false;
    };

    // The outline of what the views show, so the billboard does not shade the empty texels around it.
    const auto fit_hull = [&]() {
      const auto path = settings.impostor_color_atlas != sbx::math::uuid::nil() ? assets_module.path_of(settings.impostor_color_atlas) : std::filesystem::path{};

      // The manifest keeps the path an asset was imported from, which already leads from the working directory; a bare path is under the assets directory.
      const auto source = path.empty() || std::filesystem::exists(path) ? path : sbx::core::engine::project().assets_directory() / path;

      settings.impostor_hull = path.empty() ? std::vector<sbx::math::vector2>{} : sbx::assets::fit_impostor_hull(source);
    };

    if (atlas_picker("Color Atlas", "##impostor_color", settings.impostor_color_atlas, "8 x 8 views of the mesh over its upper hemisphere in a hemi-octahedral layout, albedo in rgb and coverage in alpha. Empty means no impostor.")) {
      changed = true;

      fit_hull();
    }

    if (atlas_picker("Normal Atlas", "##impostor_normal", settings.impostor_normal_atlas, "The same views with the object space normal, octahedral in rg, and a leaf mask in b.")) {
      changed = true;

      // The atlas holds data: as a normal map its mips would be renormalized, and its blue channel dropped by the two channel compression.
      if (settings.impostor_normal_atlas != sbx::math::uuid::nil()) {
        import_as_data(settings.impostor_normal_atlas);
      }
    }

    ImGui::BeginDisabled(settings.impostor_color_atlas == sbx::math::uuid::nil());

    if (ImGui::Button("Fit Hull")) {
      fit_hull();
      changed = true;
    }

    ImGui::EndDisabled();

    ImGui::SameLine();
    ImGui::Text("%zu points", settings.impostor_hull.size());

    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("The outline the billboard is drawn with, fitted around every view of the colour atlas. Fewer than 3 points draws the full square. Refit after changing the atlas.");
    }

    changed |= ImGui::DragFloat("Centre Height", &settings.impostor_centre_height, 0.01f, 0.0f, 1000.0f, "%.3f m");

    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("Height above the mesh origin, at scale 1, of the centre of the ball the views were baked around.");
    }

    changed |= ImGui::DragFloat("Radius", &settings.impostor_radius, 0.01f, 0.001f, 1000.0f, "%.3f m");

    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("Radius, at scale 1, of that ball.");
    }

    changed |= ImGui::DragFloat("Switch Distance", &settings.impostor_distance, 0.5f, 1.0f, 10000.0f, "%.1f m");

    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("Where the impostor replaces the mesh, for a 60 degree vertical field of view on a 1080 pixel tall view. Scales with the real field of view, the resolution and the LOD Bias. Mesh levels that would switch farther are dropped. Applies without a recook.");
    }

    changed |= ImGui::SliderFloat("Roughness", &settings.impostor_roughness, 0.0f, 1.0f, "%.2f");

    changed |= ImGui::DragFloat("Albedo Scale", &settings.impostor_albedo_scale, 0.01f, 0.0f, 4.0f, "%.2f");

    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("A factor on the atlas colour, for atlases that bake in occlusion the mesh's material does not apply.");
    }

    ImGui::TreePop();
  }

  changed |= ImGui::Checkbox("Extract Materials", &settings.extract_materials);

  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Extracts embedded materials into editable .material assets. When off, they're cooked read-only and won't appear in the Asset Browser.");
  }

  if (!_mesh_summary.has_value()) {
    ImGui::TextColored(ImVec4{1.0f, 0.6f, 0.2f, 1.0f}, "Could not read this file's contents.");
    return changed;
  }

  const auto& summary = *_mesh_summary;

  if (ImGui::TreeNodeEx("Primitives", ImGuiTreeNodeFlags_DefaultOpen)) {
    if (draw_checklist(_primitive_checks, [&](std::size_t index) { return std::string{summary.primitives[index].mesh_name} + " [" + std::to_string(summary.primitives[index].primitive_index) + "]"; })) {
      settings.included_primitives = all_checked_indices(_primitive_checks);
      changed = true;
    }

    ImGui::TreePop();
  }

  ImGui::BeginDisabled(!summary.has_skeleton);
  changed |= ImGui::Checkbox("Import Skeleton", &settings.import_skeleton);
  ImGui::EndDisabled();

  if (!summary.has_skeleton) {
    ImGui::TextDisabled("This file has no skeleton.");
  } else if (!summary.animation_names.empty()) {
    ImGui::BeginDisabled(!settings.import_skeleton);

    if (ImGui::TreeNodeEx("Animation Clips", ImGuiTreeNodeFlags_DefaultOpen)) {
      if (draw_checklist(_animation_checks, [&](std::size_t index) { return summary.animation_names[index]; })) {
        settings.included_animations = all_checked_indices(_animation_checks);
        changed = true;
      }

      ImGui::TreePop();
    }

    ImGui::EndDisabled();
  }

  return changed;
}

auto import_settings_editor::_draw_font(sbx::assets::font_import_settings& settings) -> bool {
  auto changed = ImGui::DragFloat("Atlas Glyph Size", &settings.reference_size, 0.5f, 8.0f, 256.0f, "%.0f px");

  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("The raster height glyphs are baked at. Larger stays sharper at big sizes but costs atlas memory.");
  }

  auto first = static_cast<std::int32_t>(settings.first_codepoint);
  auto count = static_cast<std::int32_t>(settings.codepoint_count);

  if (ImGui::InputInt("First Codepoint", &first)) {
    settings.first_codepoint = static_cast<std::uint32_t>(std::clamp(first, 0, 0x10FFFF));
    changed = true;
  }

  if (ImGui::InputInt("Codepoint Count", &count)) {
    settings.codepoint_count = static_cast<std::uint32_t>(std::clamp(count, 1, 0xFFFF));
    changed = true;
  }

  ImGui::TextDisabled("U+%04X to U+%04X", settings.first_codepoint, settings.first_codepoint + settings.codepoint_count - 1u);

  ImGui::SeparatorText("Fallback Fonts");

  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Asked in order for characters this font lacks, such as another script's.");
  }

  auto& assets_module = sbx::core::engine::get_module<sbx::assets::assets_module>();

  auto removed = std::optional<std::size_t>{};

  for (auto index = std::size_t{0u}; index < settings.fallbacks.size(); ++index) {
    ImGui::PushID(static_cast<int>(index));

    const auto options = sbx::render::asset_picker_options{
      .kind = sbx::assets::asset_type::font,
      .width = ImGui::GetContentRegionAvail().x - ImGui::GetFrameHeight() - ImGui::GetStyle().ItemSpacing.x,
    };

    const auto result = sbx::render::draw_asset_picker("##fallback", to_picker_item(settings.fallbacks[index]), {}, options);

    if (result.changed) {
      if (auto picked = assets_module.load_font(result.picked.path); picked.is_valid()) {
        settings.fallbacks[index] = picked->id();
        changed = true;
      }
    }

    ImGui::SameLine();

    if (ImGui::Button("-", ImVec2{ImGui::GetFrameHeight(), 0.0f})) {
      removed = index;
    }

    ImGui::PopID();
  }

  if (removed) {
    settings.fallbacks.erase(settings.fallbacks.begin() + static_cast<std::ptrdiff_t>(*removed));
    changed = true;
  }

  if (ImGui::Button("Add Fallback")) {
    settings.fallbacks.push_back(sbx::math::uuid::nil());
    changed = true;
  }

  return changed;
}

auto import_settings_editor::_draw_audio_clip(sbx::assets::audio_clip_import_settings& settings) -> bool {
  auto changed = false;

  auto extension = _relative_path.extension().string();
  std::ranges::transform(extension, extension.begin(), [](unsigned char character) { return static_cast<char>(std::tolower(character)); });

  const auto is_vorbis = extension == ".ogg";

  ImGui::BeginDisabled(!is_vorbis);

  auto compressed = settings.load_type == sbx::assets::audio_load_type::compressed_in_memory;

  if (ImGui::Checkbox("Compressed In Memory", &compressed)) {
    settings.load_type = compressed ? sbx::assets::audio_load_type::compressed_in_memory : sbx::assets::audio_load_type::decompress_on_load;
    changed = true;
  }

  ImGui::EndDisabled();

  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
    ImGui::SetTooltip(is_vorbis ? "Keeps the Ogg Vorbis data and decodes it while playing. Use for music and long ambience." : "Only Ogg Vorbis clips can stay compressed; other formats always decompress on load.");
  }

  changed |= ImGui::Checkbox("Force To Mono", &settings.force_mono);

  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Downmixes to one channel. Needed for 3D (spatial) playback of stereo files.");
  }

  return changed;
}

} // namespace editor
