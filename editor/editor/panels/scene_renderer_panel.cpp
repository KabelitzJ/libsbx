// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <editor/panels/scene_renderer_panel.hpp>

#include <libsbx/utility/profiler.hpp>

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

#include <fmt/format.h>

#include <imgui.h>

#include <libsbx/core/engine.hpp>

#include <libsbx/graphics/graphics_module.hpp>
#include <libsbx/graphics/devices/swapchain.hpp>

#include <libsbx/render/scene_renderer_module.hpp>
#include <libsbx/render/ui/ui_module.hpp>

namespace editor {

// Duplicated from statistics_panel.cpp; extract a shared widget if a third panel needs it.
static auto _table_row(std::initializer_list<std::string> columns) -> void {
  ImGui::TableNextRow();

  auto column_index = int{0};

  for (const auto& text : columns) {
    ImGui::TableSetColumnIndex(column_index++);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(text.c_str());
  }
}

inline constexpr auto table_flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp;

static auto _setup_label_value_columns() -> void {
  ImGui::TableSetupColumn("##label", ImGuiTableColumnFlags_WidthFixed, 160.0f);
  ImGui::TableSetupColumn("##value", ImGuiTableColumnFlags_WidthStretch);
}

auto scene_renderer_panel::draw(editor_state& state) -> void {
  SBX_PROFILE_SCOPE("scene_renderer_panel::draw");

  static_cast<void>(state);

  if (!is_open) {
    return;
  }

  if (!ImGui::Begin(window_name, &is_open)) {
    ImGui::End();

    return;
  }

  auto& graphics_module = sbx::core::engine::get_module<sbx::graphics::graphics_module>();
  auto& scene_renderer_module = sbx::core::engine::get_module<sbx::render::scene_renderer_module>();
  auto& frame_context = graphics_module.frame_context();

  const auto extent = sbx::core::engine::get_module<sbx::scenes::scenes_module>().view().target_extent;

  if (ImGui::BeginTable("##scene_renderer_header_table", 2, table_flags)) {
    _setup_label_value_columns();

    _table_row({"Viewport size", fmt::format("{}x{}", extent.x(), extent.y())});

    if (frame_context.is_initialized()) {
      const auto present_mode = frame_context.swapchain().present_mode();
      _table_row({"Present mode", present_mode == VK_PRESENT_MODE_MAILBOX_KHR ? "Mailbox" : "FIFO"});
    } else {
      _table_row({"Present mode", "not initialized yet"});
    }

    _table_row({"Total GPU time", fmt::format("{:.3f} ms", scene_renderer_module.total_gpu_time_ms())});
    _table_row({"Volumetric fog memory", fmt::format("{:.1f} MiB", static_cast<double>(scene_renderer_module.volumetric_fog_memory()) / (1024.0 * 1024.0))});

    ImGui::EndTable();
  }

  ImGui::SeparatorText("Per-pass GPU time");
  ImGui::TextDisabled("Always max_frames_in_flight frames stale (query-pool readback).");

  // Copied before sorting: the live buffer must keep declaration order for the readback.
  const auto pass_timings_span = scene_renderer_module.pass_timings();
  auto timings = std::vector<sbx::render::pass_gpu_timing>{pass_timings_span.begin(), pass_timings_span.end()};

  if (ImGui::BeginTable("##pass_timings_table", 2, table_flags | ImGuiTableFlags_Sortable)) {
    ImGui::TableSetupColumn("Pass", ImGuiTableColumnFlags_DefaultSort);
    ImGui::TableSetupColumn("Time");
    ImGui::TableHeadersRow();

    if (auto* sort_specs = ImGui::TableGetSortSpecs(); sort_specs && sort_specs->SpecsCount > 0) {
      const auto& spec = sort_specs->Specs[0];
      const auto ascending = spec.SortDirection == ImGuiSortDirection_Ascending;

      if (spec.ColumnIndex == 0) {
        std::ranges::sort(timings, [ascending](const auto& lhs, const auto& rhs) { return ascending ? lhs.name < rhs.name : lhs.name > rhs.name; });
      } else {
        std::ranges::sort(timings, [ascending](const auto& lhs, const auto& rhs) { return ascending ? lhs.milliseconds < rhs.milliseconds : lhs.milliseconds > rhs.milliseconds; });
      }
    }

    for (const auto& timing : timings) {
      _table_row({std::string{timing.name}, fmt::format("{:.3f} ms", timing.milliseconds)});
    }

    ImGui::EndTable();
  }

  ImGui::SeparatorText("Pipeline statistics");

  const auto& stats = scene_renderer_module.pipeline_stats();

  if (ImGui::BeginTable("##pipeline_stats_table", 2, table_flags)) {
    _setup_label_value_columns();

    _table_row({"Input assembly vertices", fmt::format("{}", stats.input_assembly_vertices)});
    _table_row({"Input assembly primitives", fmt::format("{}", stats.input_assembly_primitives)});
    _table_row({"Vertex shader invocations", fmt::format("{}", stats.vertex_shader_invocations)});
    _table_row({"Clipping invocations", fmt::format("{}", stats.clipping_invocations)});
    _table_row({"Clipping primitives", fmt::format("{}", stats.clipping_primitives)});
    _table_row({"Fragment shader invocations", fmt::format("{}", stats.fragment_shader_invocations)});

    ImGui::EndTable();
  }

  ImGui::SeparatorText("Mesh LOD");

  {
    const auto triangles = scene_renderer_module.last_lod_triangles();

    auto total = std::uint64_t{0u};

    for (const auto count : triangles) {
      total += count;
    }

    ImGui::TextDisabled("Camera-view triangles by detail level (crossfading instances count in both).");

    for (auto level = std::size_t{0u}; level < triangles.size(); ++level) {
      const auto share = total > 0u ? static_cast<float>(triangles[level]) / static_cast<float>(total) : 0.0f;

      ImGui::Text("LOD %zu", level);
      ImGui::SameLine(80.0f);
      ImGui::ProgressBar(share, ImVec2{-1.0f, 0.0f}, fmt::format("{} ({:.0f}%)", triangles[level], share * 100.0f).c_str());
    }
  }

  ImGui::SeparatorText("Occlusion culling");

  if (sbx::core::engine::has_project() && !sbx::core::engine::project().occlusion_culling()) {
    ImGui::TextDisabled("Off in Project Settings > Rendering.");
  } else {
    ImGui::Text("Hidden instances: %u", scene_renderer_module.last_occlusion_culled());
  }

  ImGui::SeparatorText("Shadow maps");

  if (!scene_renderer_module.has_rendered_shadows()) {
    ImGui::TextDisabled("No shadow-casting directional light rendered this frame.");
  } else {
    ImGui::TextDisabled("Light-space depth per cascade: dark = closer to the light.");

    auto& ui_module = sbx::core::engine::get_module<sbx::render::ui_module>();

    const auto spacing = ImGui::GetStyle().ItemSpacing.x;
    const auto size = std::max((ImGui::GetContentRegionAvail().x - spacing) * 0.5f, 32.0f);

    for (auto cascade = std::uint32_t{0u}; cascade < sbx::render::shadow_cascade_count; ++cascade) {
      if (cascade % 2u != 0u) {
        ImGui::SameLine();
      }

      ImGui::BeginGroup();
      ImGui::Text("Cascade %u", cascade);
      ImGui::Image(ui_module.texture_id(scene_renderer_module.shadow_map_preview_view(cascade), ui_module.thumbnail_sampler()), ImVec2{size, size});
      ImGui::EndGroup();
    }
  }

  ImGui::SeparatorText("Local shadow atlas");

  const auto& local_stats = scene_renderer_module.last_local_shadow_stats();

  ImGui::Text("Tiles: %u (%u redrawn, %u cached)", local_stats.tile_count, local_stats.rendered_count, local_stats.tile_count - local_stats.rendered_count);

  if (local_stats.tile_count == 0u) {
    ImGui::TextDisabled("No shadow-casting spot or point light in view.");
  } else {
    auto& ui_module = sbx::core::engine::get_module<sbx::render::ui_module>();

    const auto size = std::max(ImGui::GetContentRegionAvail().x, 32.0f);

    ImGui::TextDisabled("Spot tiles and point light cube faces, %ux%u: dark = closer to the light.", sbx::render::local_shadow_atlas_resolution, sbx::render::local_shadow_atlas_resolution);
    ImGui::Image(ui_module.texture_id(scene_renderer_module.local_shadow_atlas_preview_view(), ui_module.thumbnail_sampler()), ImVec2{size, size});
  }

  ImGui::End();
}

} // namespace editor
