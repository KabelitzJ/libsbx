// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef EDITOR_PANELS_STATISTICS_PANEL_HPP_
#define EDITOR_PANELS_STATISTICS_PANEL_HPP_

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <libsbx/math/smooth_value.hpp>

#include <libsbx/render/ui/fonts/material_design_icons.hpp>

#include <editor/panels/editor_panel.hpp>

namespace editor {

/** @brief Renderer, Performance and Memory stats, independent of Tracy and read fresh each draw from their owning modules. */
class statistics_panel final : public editor_panel {

public:

  inline static constexpr auto window_name = ICON_MDI_CHART_BAR " Statistics###statistics_panel";

  auto draw(editor_state& state) -> void override;

private:

  auto _draw_renderer_tab() -> void;

  auto _draw_performance_tab() -> void;

  auto _draw_memory_tab() -> void;

  /** @brief Samples memory every memory_sample_interval and drops samples older than memory_history_seconds; runs every draw so the graph has no gaps. */
  auto _sample_memory() -> void;

  auto _draw_memory_graph() -> void;

  /** @brief Records this frame's CPU scopes and GPU passes into the frame history; runs every draw so the history has no gaps, and does nothing while a frame is selected. */
  auto _sample_frame() -> void;

  /** @brief Draws the frame history graph; clicking a frame selects it, which pauses recording. */
  auto _draw_frame_graph() -> void;

  /** @brief Draws the sortable CPU scope and GPU pass table of the selected frame, or of the newest one. */
  auto _draw_frame_breakdown() -> void;

  inline static constexpr auto memory_sample_interval = 0.1f; // seconds
  inline static constexpr auto memory_history_seconds = 60.0f;

  sbx::math::proportional_smooth_value _smoothed_frame_time_ms{0.0f};

  // The previous draw's totals, so the Memory tab shows this frame's activity instead of ever-growing lifetime totals.
  std::size_t _prev_total_allocated{0u};
  std::size_t _prev_total_freed{0u};
  std::size_t _prev_alloc_count{0u};
  std::size_t _prev_dealloc_count{0u};

  struct memory_sample {
    float time{0.0f};
    float process_mb{0.0f};
    float tracked_mb{0.0f};
  }; // struct memory_sample

  // A full window of samples plus slack; the oldest is overwritten once it's full.
  inline static constexpr auto memory_sample_capacity = static_cast<std::size_t>(memory_history_seconds / memory_sample_interval) + 2u;

  // Ring buffer of the last memory_history_seconds of samples, oldest at _memory_first.
  std::array<memory_sample, memory_sample_capacity> _memory_samples{};
  std::size_t _memory_first{0u};
  std::size_t _memory_count{0u};

  inline static constexpr auto frame_history_size = std::size_t{300u};

  struct frame_entry {
    std::string name;
    bool is_gpu{false};
    std::float_t milliseconds{0.0f};
    std::uint32_t sample_count{0u};
  }; // struct frame_entry

  struct frame_record {
    std::uint64_t number{0u};
    std::float_t cpu_milliseconds{0.0f};
    std::float_t gpu_milliseconds{0.0f};
    std::vector<frame_entry> entries{};
  }; // struct frame_record

  // Ring buffer of the last frame_history_size frames, oldest at _frame_first; their numbers are consecutive.
  std::array<frame_record, frame_history_size> _frames{};
  std::size_t _frame_first{0u};
  std::size_t _frame_count{0u};
  std::uint64_t _next_frame_number{0u};

  // The frame the breakdown shows; recording pauses while one is selected.
  std::optional<std::uint64_t> _selected_frame{};

}; // class statistics_panel

} // namespace editor

#endif // EDITOR_PANELS_STATISTICS_PANEL_HPP_
