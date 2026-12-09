// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <editor/panels/statistics_panel.hpp>

#include <libsbx/utility/profiler.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include <fmt/format.h>

#include <imgui.h>
#include <implot.h>

#include <vk_mem_alloc.h>

#include <libsbx/core/engine.hpp>

#include <libsbx/graphics/graphics_module.hpp>
#include <libsbx/graphics/devices/physical_device.hpp>
#include <libsbx/graphics/devices/swapchain.hpp>
#include <libsbx/graphics/resources/resource_registry.hpp>
#include <libsbx/graphics/resources/buffer.hpp>
#include <libsbx/graphics/resources/image.hpp>

#include <libsbx/assets/assets_module.hpp>

#include <libsbx/scenes/scenes_module.hpp>

#include <libsbx/render/scene_renderer_module.hpp>

#include <libsbx/utility/stats_registry.hpp>

#include <editor/memory_stats.hpp>

namespace editor {

static auto _format_bytes(std::uint64_t bytes) -> std::string {
  constexpr auto units = std::array<const char*, 4u>{"B", "KiB", "MiB", "GiB"};

  auto value = static_cast<std::double_t>(bytes);
  auto unit_index = std::size_t{0u};

  while (value >= 1024.0 && unit_index + 1u < units.size()) {
    value /= 1024.0;
    ++unit_index;
  }

  return fmt::format("{:.2f} {}", value, units[unit_index]);
}

// Signed, since freeing more than was allocated in a frame is common and worth seeing.
static auto _format_bytes_delta(std::int64_t bytes) -> std::string {
  const auto sign = bytes < 0 ? "-" : "+";

  return fmt::format("{}{}", sign, _format_bytes(static_cast<std::uint64_t>(bytes < 0 ? -bytes : bytes)));
}

// One row of formatted cells in the open table.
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

// Pins the label column to a readable width; SizingStretchProp would split 50/50.
static auto _setup_label_value_columns() -> void {
  ImGui::TableSetupColumn("##label", ImGuiTableColumnFlags_WidthFixed, 160.0f);
  ImGui::TableSetupColumn("##value", ImGuiTableColumnFlags_WidthStretch);
}

auto statistics_panel::draw(editor_state& state) -> void {
  SBX_PROFILE_SCOPE("statistics_panel::draw");

  static_cast<void>(state);

  _sample_memory();
  _sample_frame();

  ImGui::Begin(window_name);

  if (ImGui::BeginTabBar("##statistics_tabs")) {
    if (ImGui::BeginTabItem("Renderer")) {
      _draw_renderer_tab();
      ImGui::EndTabItem();
    }

    if (ImGui::BeginTabItem("Performance")) {
      _draw_performance_tab();
      ImGui::EndTabItem();
    }

    if (ImGui::BeginTabItem("Memory")) {
      _draw_memory_tab();
      ImGui::EndTabItem();
    }

    ImGui::EndTabBar();
  }

  ImGui::End();
}

auto statistics_panel::_draw_renderer_tab() -> void {
  auto& graphics_module = sbx::core::engine::get_module<sbx::graphics::graphics_module>();
  auto& physical_device = graphics_module.physical_device();
  const auto& properties = physical_device.properties();
  auto& frame_context = graphics_module.frame_context();

  ImGui::SeparatorText("Device");

  if (ImGui::BeginTable("##device_table", 2, table_flags)) {
    _setup_label_value_columns();

    _table_row({"Vendor", std::string{sbx::graphics::vendor_name(properties.vendorID)}});
    _table_row({"Renderer", fmt::format("{} ({})", properties.deviceName, sbx::graphics::device_type_name(properties.deviceType))});
    _table_row({"Api version", fmt::format("{}.{}.{}", VK_API_VERSION_MAJOR(properties.apiVersion), VK_API_VERSION_MINOR(properties.apiVersion), VK_API_VERSION_PATCH(properties.apiVersion))});

    if (frame_context.is_initialized()) {
      const auto present_mode = frame_context.swapchain().present_mode();
      _table_row({"Present mode", present_mode == VK_PRESENT_MODE_MAILBOX_KHR ? "Mailbox" : "FIFO"});
    } else {
      _table_row({"Present mode", "not initialized yet"});
    }

    ImGui::EndTable();
  }

  ImGui::SeparatorText("Memory (VRAM)");

  const auto& memory_properties = physical_device.memory_properties();

  auto budgets = std::array<VmaBudget, VK_MAX_MEMORY_HEAPS>{};
  vmaGetHeapBudgets(graphics_module.allocator(), budgets.data());

  auto used = VkDeviceSize{0u};
  auto budget = VkDeviceSize{0u};

  for (auto index = std::uint32_t{0u}; index < memory_properties.memoryHeapCount; ++index) {
    if (memory_properties.memoryHeaps[index].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) {
      used += budgets[index].usage;
      budget += budgets[index].budget;
    }
  }

  if (ImGui::BeginTable("##vram_table", 2, table_flags)) {
    _setup_label_value_columns();

    _table_row({"Used", _format_bytes(used)});
    _table_row({"Total", _format_bytes(physical_device.device_local_memory())});
    _table_row({"Budget (OS-reported)", _format_bytes(budget)});

    ImGui::EndTable();
  }

  ImGui::SeparatorText("Draw calls (last frame)");

  auto& scene_renderer_module = sbx::core::engine::get_module<sbx::render::scene_renderer_module>();
  const auto& draw_stats = scene_renderer_module.last_draw_stats();

  if (ImGui::BeginTable("##draw_calls_table", 3, table_flags)) {
    ImGui::TableSetupColumn("Category");
    ImGui::TableSetupColumn("Draw calls");
    ImGui::TableSetupColumn("Instances");
    ImGui::TableHeadersRow();

    _table_row({"Opaque", fmt::format("{}", draw_stats.opaque.draw_calls), fmt::format("{}", draw_stats.opaque.instance_count)});
    _table_row({"Transparent", fmt::format("{}", draw_stats.transparent.draw_calls), fmt::format("{}", draw_stats.transparent.instance_count)});
    _table_row({"Shadow casters", fmt::format("{}", draw_stats.shadow.draw_calls), fmt::format("{}", draw_stats.shadow.instance_count)});

    ImGui::EndTable();
  }

  ImGui::SeparatorText("Resources");

  auto& resource_registry = graphics_module.resource_registry();
  const auto& buffer_pool = resource_registry.pool<sbx::graphics::buffer>();
  const auto& image_pool = resource_registry.pool<sbx::graphics::image>();

  if (ImGui::BeginTable("##resources_table", 4, table_flags)) {
    ImGui::TableSetupColumn("Type");
    ImGui::TableSetupColumn("Live");
    ImGui::TableSetupColumn("Slots");
    ImGui::TableSetupColumn("Pending");
    ImGui::TableHeadersRow();

    _table_row({"Buffers", fmt::format("{}", buffer_pool.size()), fmt::format("{}", buffer_pool.slot_count()), fmt::format("{}", buffer_pool.pending_count())});
    _table_row({"Images", fmt::format("{}", image_pool.size()), fmt::format("{}", image_pool.slot_count()), fmt::format("{}", image_pool.pending_count())});

    ImGui::EndTable();
  }

  ImGui::SeparatorText("Bindless table");

  auto& bindless_table = graphics_module.bindless_table();

  if (ImGui::BeginTable("##bindless_table", 2, table_flags)) {
    _setup_label_value_columns();

    _table_row({"Sampled images", fmt::format("{}", bindless_table.sampled_image_count())});
    _table_row({"Samplers (live)", fmt::format("{}", bindless_table.sampler_count())});
    _table_row({"Samplers (cached)", fmt::format("{}", bindless_table.cached_sampler_count())});
    _table_row({"Storage images", fmt::format("{}", bindless_table.storage_image_count())});
    _table_row({"Sampled cubes", fmt::format("{}", bindless_table.sampled_cube_count())});
    _table_row({"Storage cubes", fmt::format("{}", bindless_table.storage_cube_count())});

    ImGui::EndTable();
  }
}

auto statistics_panel::_draw_performance_tab() -> void {
  const auto delta_time = sbx::core::engine::delta_time();
  const auto frame_time_ms = sbx::units::milliseconds{delta_time}.value();

  _smoothed_frame_time_ms = frame_time_ms;
  _smoothed_frame_time_ms.update(delta_time, 10.0f);

  const auto smoothed_ms = _smoothed_frame_time_ms.value();
  const auto fps = smoothed_ms > 0.0f ? 1000.0f / smoothed_ms : 0.0f;

  ImGui::SeparatorText("Frame");

  if (ImGui::BeginTable("##frame_table", 2, table_flags)) {
    _setup_label_value_columns();

    _table_row({"FPS", fmt::format("{:.1f}", fps)});
    _table_row({"Frame time", fmt::format("{:.3f} ms", smoothed_ms)});

    ImGui::EndTable();
  }

  ImGui::SeparatorText("Views");

  auto& scene_renderer_module = sbx::core::engine::get_module<sbx::render::scene_renderer_module>();
  auto& scene = sbx::core::engine::get_module<sbx::scenes::scenes_module>().active_scene();

  if (ImGui::BeginTable("##views_table", 4, table_flags)) {
    ImGui::TableSetupColumn("Camera");
    ImGui::TableSetupColumn("Size");
    ImGui::TableSetupColumn("GPU time");
    ImGui::TableSetupColumn("Triangles");
    ImGui::TableHeadersRow();

    for (const auto& view : scene_renderer_module.per_view_statistics()) {
      auto node = scene.find(view.camera);

      auto name = view.camera == sbx::math::uuid::nil() ? std::string{"Editor"} : node.is_valid() ? std::string{node.name().c_str()} : std::string{"(removed)"};

      if (view.has_target) {
        name += " (texture)";
      }

      _table_row({name, fmt::format("{}x{}", view.extent.x(), view.extent.y()), fmt::format("{:.3f} ms", view.gpu_time_ms), fmt::format("{}", view.pipeline.clipping_primitives)});
    }

    ImGui::EndTable();
  }

  ImGui::SeparatorText("Frame history");

  _draw_frame_graph();
  _draw_frame_breakdown();

  ImGui::SeparatorText("Resident assets");

  auto& assets_module = sbx::core::engine::get_module<sbx::assets::assets_module>();
  const auto counts = assets_module.resident_asset_counts();

  if (ImGui::BeginTable("##resident_assets_table", 2, table_flags)) {
    _setup_label_value_columns();

    _table_row({"Textures", fmt::format("{}", counts.textures)});
    _table_row({"Meshes", fmt::format("{}", counts.meshes)});
    _table_row({"Fonts", fmt::format("{}", counts.fonts)});
    _table_row({"Materials", fmt::format("{}", counts.materials)});
    _table_row({"Environment maps", fmt::format("{}", counts.environment_maps)});
    _table_row({"Particle effects", fmt::format("{}", counts.particle_effects)});
    _table_row({"Animation graphs", fmt::format("{}", counts.animation_graphs)});
    _table_row({"Shader graphs", fmt::format("{}", counts.shader_graphs)});
    _table_row({"Shaders", fmt::format("{}", counts.shaders)});
    _table_row({"Skeletons", fmt::format("{}", counts.skeletons)});
    _table_row({"Animation clips", fmt::format("{}", counts.animation_clips)});

    ImGui::EndTable();
  }
}

auto statistics_panel::_sample_memory() -> void {
  const auto now = static_cast<float>(ImGui::GetTime());

  if (_memory_count > 0u && now - _memory_samples[(_memory_first + _memory_count - 1u) % memory_sample_capacity].time < memory_sample_interval) {
    return;
  }

  constexpr auto bytes_per_mb = 1024.0f * 1024.0f;

  const auto sample = memory_sample{
    .time = now,
    .process_mb = static_cast<float>(memory_stats::process_memory_usage()) / bytes_per_mb,
    .tracked_mb = static_cast<float>(memory_stats::current_usage()) / bytes_per_mb
  };

  _memory_samples[(_memory_first + _memory_count) % memory_sample_capacity] = sample;

  if (_memory_count < memory_sample_capacity) {
    ++_memory_count;
  } else {
    _memory_first = (_memory_first + 1u) % memory_sample_capacity;
  }

  while (_memory_count > 0u && _memory_samples[_memory_first].time < now - memory_history_seconds) {
    _memory_first = (_memory_first + 1u) % memory_sample_capacity;
    --_memory_count;
  }
}

auto statistics_panel::_draw_memory_graph() -> void {
  if (_memory_count == 0u) {
    return;
  }

  const auto is_tracking = memory_stats::is_tracking_enabled();
  const auto count = static_cast<int>(_memory_count);

  // ImPlot wants contiguous arrays, so the ring is unrolled oldest-first; x is seconds before now, so the axis reads -60 s to 0 s.
  auto seconds_ago = std::vector<float>(_memory_count);
  auto process_mb = std::vector<float>(_memory_count);
  auto tracked_mb = std::vector<float>(_memory_count);

  const auto now = _memory_samples[(_memory_first + _memory_count - 1u) % memory_sample_capacity].time;

  for (auto index = std::size_t{0u}; index < _memory_count; ++index) {
    const auto& sample = _memory_samples[(_memory_first + index) % memory_sample_capacity];

    seconds_ago[index] = sample.time - now;
    process_mb[index] = sample.process_mb;
    tracked_mb[index] = sample.tracked_mb;
  }

  const auto span = -seconds_ago.front();
  const auto growth = (span > 0.0f) ? (process_mb.back() - process_mb.front()) / span : 0.0f;

  ImGui::Text("Process: %.1f MB", process_mb.back());

  if (is_tracking) {
    ImGui::SameLine(0.0f, 24.0f);
    ImGui::Text("Tracked: %.1f MB", tracked_mb.back());
  }

  ImGui::SameLine(0.0f, 24.0f);
  ImGui::TextDisabled("%+.3f MB/s over the last %.0f s", growth, span);

  if (!ImPlot::BeginPlot("##memory_history", ImVec2{-1.0f, 180.0f}, ImPlotFlags_NoMenus | ImPlotFlags_NoBoxSelect)) {
    return;
  }

  // 15% headroom above the peak.
  auto peak = std::ranges::max(process_mb);

  if (is_tracking) {
    peak = std::max(peak, std::ranges::max(tracked_mb));
  }

  ImPlot::SetupAxes(nullptr, "MB");
  ImPlot::SetupAxisLimits(ImAxis_X1, -memory_history_seconds, 0.0, ImPlotCond_Always);
  ImPlot::SetupAxisLimits(ImAxis_Y1, 0.0, std::max(peak, 1.0f) * 1.15, ImPlotCond_Always);
  ImPlot::SetupAxisFormat(ImAxis_X1, "%.0f s");
  ImPlot::SetupLegend(ImPlotLocation_NorthWest);

  ImPlot::SetNextFillStyle(IMPLOT_AUTO_COL, 0.25f);
  ImPlot::PlotShaded("Process", seconds_ago.data(), process_mb.data(), count);
  ImPlot::PlotLine("Process", seconds_ago.data(), process_mb.data(), count);

  if (is_tracking) {
    ImPlot::SetNextFillStyle(IMPLOT_AUTO_COL, 0.25f);
    ImPlot::PlotShaded("Tracked (operator new)", seconds_ago.data(), tracked_mb.data(), count);
    ImPlot::PlotLine("Tracked (operator new)", seconds_ago.data(), tracked_mb.data(), count);
  }

  ImPlot::EndPlot();
}

auto statistics_panel::_sample_frame() -> void {
  if (_selected_frame) {
    return;
  }

  auto& scene_renderer_module = sbx::core::engine::get_module<sbx::render::scene_renderer_module>();

  auto& record = _frames[(_frame_first + _frame_count) % frame_history_size];

  if (_frame_count < frame_history_size) {
    ++_frame_count;
  } else {
    _frame_first = (_frame_first + 1u) % frame_history_size;
  }

  const auto scopes = sbx::utility::scope_stats();
  const auto passes = scene_renderer_module.pass_timings();

  record.number = _next_frame_number++;
  record.cpu_milliseconds = sbx::units::milliseconds{sbx::core::engine::delta_time()}.value();
  record.gpu_milliseconds = scene_renderer_module.total_gpu_time_ms();

  // Resized and assigned in place, so a reused record keeps its strings' storage.
  record.entries.resize(scopes.size() + passes.size());

  auto entry = record.entries.begin();

  for (const auto& [name, stat] : scopes) {
    entry->name = name;
    entry->is_gpu = false;
    entry->milliseconds = stat.last_milliseconds;
    entry->sample_count = stat.sample_count;
    ++entry;
  }

  for (const auto& timing : passes) {
    entry->name = timing.name;
    entry->is_gpu = true;
    entry->milliseconds = timing.milliseconds;
    entry->sample_count = 1u;
    ++entry;
  }
}

auto statistics_panel::_draw_frame_graph() -> void {
  if (_frame_count == 0u) {
    return;
  }

  const auto count = static_cast<int>(_frame_count);
  const auto first_number = _frames[_frame_first].number;

  if (_selected_frame) {
    ImGui::Text("Paused at frame %llu", static_cast<unsigned long long>(*_selected_frame));
    ImGui::SameLine();

    if (ImGui::SmallButton("Resume")) {
      _selected_frame.reset();
    }
  } else {
    ImGui::TextDisabled("Click a frame to pause and inspect it. GPU times lag by the frames in flight.");
  }

  // ImPlot wants contiguous arrays, so the ring is unrolled oldest-first; x is frames before the newest.
  auto frames_ago = std::vector<float>(_frame_count);
  auto cpu_milliseconds = std::vector<float>(_frame_count);
  auto gpu_milliseconds = std::vector<float>(_frame_count);

  for (auto index = std::size_t{0u}; index < _frame_count; ++index) {
    const auto& record = _frames[(_frame_first + index) % frame_history_size];

    frames_ago[index] = static_cast<float>(index) - static_cast<float>(_frame_count - 1u);
    cpu_milliseconds[index] = record.cpu_milliseconds;
    gpu_milliseconds[index] = record.gpu_milliseconds;
  }

  if (!ImPlot::BeginPlot("##frame_history", ImVec2{-1.0f, 180.0f}, ImPlotFlags_NoMenus | ImPlotFlags_NoBoxSelect)) {
    return;
  }

  // 15% headroom above the peak, and never less than the 60 fps budget.
  const auto peak = std::max(std::ranges::max(cpu_milliseconds), std::ranges::max(gpu_milliseconds));

  ImPlot::SetupAxes(nullptr, "ms");
  ImPlot::SetupAxisLimits(ImAxis_X1, -static_cast<double>(frame_history_size - 1u), 0.0, ImPlotCond_Always);
  ImPlot::SetupAxisLimits(ImAxis_Y1, 0.0, std::max(peak, 1000.0f / 60.0f) * 1.15, ImPlotCond_Always);
  ImPlot::SetupLegend(ImPlotLocation_NorthWest);

  // The 60 and 30 fps budgets.
  constexpr auto budgets = std::array{1000.0 / 60.0, 1000.0 / 30.0};

  ImPlot::SetNextLineStyle(ImVec4{1.0f, 1.0f, 1.0f, 0.25f});
  ImPlot::PlotInfLines("##budgets", budgets.data(), static_cast<int>(budgets.size()), ImPlotInfLinesFlags_Horizontal);

  ImPlot::PlotLine("CPU frame", frames_ago.data(), cpu_milliseconds.data(), count);
  ImPlot::PlotLine("GPU", frames_ago.data(), gpu_milliseconds.data(), count);

  if (ImPlot::IsPlotHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
    const auto mouse = ImPlot::GetPlotMousePos();
    const auto index = std::clamp(std::lround(mouse.x) + static_cast<long>(count - 1), 0l, static_cast<long>(count - 1));

    _selected_frame = first_number + static_cast<std::uint64_t>(index);
  }

  if (_selected_frame) {
    const auto selected = std::array{static_cast<double>(*_selected_frame - first_number) - static_cast<double>(count - 1)};

    ImPlot::SetNextLineStyle(ImVec4{1.0f, 0.8f, 0.2f, 1.0f});
    ImPlot::PlotInfLines("##selected", selected.data(), 1);
  }

  ImPlot::EndPlot();
}

auto statistics_panel::_draw_frame_breakdown() -> void {
  if (_frame_count == 0u) {
    return;
  }

  const auto newest = (_frame_first + _frame_count - 1u) % frame_history_size;
  const auto index = _selected_frame ? (_frame_first + static_cast<std::size_t>(*_selected_frame - _frames[_frame_first].number)) % frame_history_size : newest;
  const auto& record = _frames[index];

  auto entries = record.entries;

  if (ImGui::BeginTable("##frame_breakdown_table", 4, table_flags | ImGuiTableFlags_Sortable)) {
    ImGui::TableSetupColumn("Scope", ImGuiTableColumnFlags_DefaultSort);
    ImGui::TableSetupColumn("Where");
    ImGui::TableSetupColumn("Time");
    ImGui::TableSetupColumn("Samples");
    ImGui::TableHeadersRow();

    if (auto* sort_specs = ImGui::TableGetSortSpecs(); sort_specs && sort_specs->SpecsCount > 0) {
      const auto& spec = sort_specs->Specs[0];
      const auto ascending = spec.SortDirection == ImGuiSortDirection_Ascending;

      const auto sort_by = [&](auto key) {
        std::ranges::sort(entries, [&](const frame_entry& lhs, const frame_entry& rhs) { return ascending ? key(lhs) < key(rhs) : key(rhs) < key(lhs); });
      };

      switch (spec.ColumnIndex) {
        case 0: {
          sort_by([](const frame_entry& entry) -> const std::string& { return entry.name; });
          break;
        }
        case 1: {
          sort_by([](const frame_entry& entry) { return entry.is_gpu; });
          break;
        }
        case 2: {
          sort_by([](const frame_entry& entry) { return entry.milliseconds; });
          break;
        }
        case 3: {
          sort_by([](const frame_entry& entry) { return entry.sample_count; });
          break;
        }
        default: {
          break;
        }
      }
    }

    for (const auto& entry : entries) {
      _table_row({entry.name, entry.is_gpu ? "GPU" : "CPU", fmt::format("{:.3f} ms", entry.milliseconds), fmt::format("{}", entry.sample_count)});
    }

    ImGui::EndTable();
  }
}

auto statistics_panel::_draw_memory_tab() -> void {
  _draw_memory_graph();

  if (!memory_stats::is_tracking_enabled()) {
    ImGui::TextDisabled("Rebuild with -DSBX_TRACK_MEMORY=ON to also see operator new allocation stats.");
    return;
  }

  const auto total_allocated = memory_stats::total_allocated();
  const auto total_freed = memory_stats::total_freed();
  const auto alloc_count = memory_stats::alloc_count();
  const auto dealloc_count = memory_stats::dealloc_count();

  const auto alloc_delta = static_cast<std::int64_t>(total_allocated - _prev_total_allocated);
  const auto free_delta = static_cast<std::int64_t>(total_freed - _prev_total_freed);
  const auto alloc_count_delta = static_cast<std::int64_t>(alloc_count - _prev_alloc_count);
  const auto dealloc_count_delta = static_cast<std::int64_t>(dealloc_count - _prev_dealloc_count);

  _prev_total_allocated = total_allocated;
  _prev_total_freed = total_freed;
  _prev_alloc_count = alloc_count;
  _prev_dealloc_count = dealloc_count;

  ImGui::SeparatorText("Usage");

  if (ImGui::BeginTable("##memory_usage_table", 2, table_flags)) {
    _setup_label_value_columns();

    _table_row({"Current usage", _format_bytes(memory_stats::current_usage())});
    _table_row({"Peak usage", _format_bytes(memory_stats::peak_usage())});

    ImGui::EndTable();
  }

  ImGui::SeparatorText("Delta (since last frame)");

  if (ImGui::BeginTable("##memory_delta_table", 2, table_flags)) {
    _setup_label_value_columns();

    _table_row({"Allocated", _format_bytes_delta(alloc_delta)});
    _table_row({"Freed", _format_bytes_delta(-free_delta)});
    _table_row({"Net", _format_bytes_delta(alloc_delta - free_delta)});
    _table_row({"Allocations", fmt::format("{:+}", alloc_count_delta)});
    _table_row({"Deallocations", fmt::format("{:+}", dealloc_count_delta)});

    ImGui::EndTable();
  }
}

} // namespace editor
