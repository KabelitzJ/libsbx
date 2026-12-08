// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/canvas/component_registration.hpp>

#include <libsbx/canvas/components.hpp>

namespace sbx::canvas {

auto register_components(scenes::component_registry& registry) -> void {
  registry.add<canvas>("canvas");
  registry.add<canvas_scaler>("canvas_scaler");
  registry.add<rect_transform>("rect_transform");
  registry.add<canvas_group>("canvas_group");
  registry.add<ui_image>("ui_image");
  registry.add<ui_text>("ui_text");
  registry.add<ui_button>("ui_button");
  registry.add<ui_toggle>("ui_toggle");
  registry.add<ui_slider>("ui_slider");
  registry.add<ui_scrollbar>("ui_scrollbar");
  registry.add<ui_scroll_rect>("ui_scroll_rect");
  registry.add<layout_element>("layout_element");
  registry.add<content_size_fitter>("content_size_fitter");
  registry.add<horizontal_layout_group>("horizontal_layout_group");
  registry.add<vertical_layout_group>("vertical_layout_group");
  registry.add<grid_layout_group>("grid_layout_group");
  registry.add<ui_mask>("ui_mask");
  registry.add<ui_input_field>("ui_input_field");
  registry.add<ui_dropdown>("ui_dropdown");
}

} // namespace sbx::canvas
