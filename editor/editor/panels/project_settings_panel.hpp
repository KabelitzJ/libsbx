// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef EDITOR_PANELS_PROJECT_SETTINGS_PANEL_HPP_
#define EDITOR_PANELS_PROJECT_SETTINGS_PANEL_HPP_

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <libsbx/input/input_map.hpp>

#include <libsbx/render/ui/fonts/material_design_icons.hpp>

#include <editor/panels/editor_panel.hpp>

namespace editor {

/** @brief Edit > Project Settings (General, Physics, Layers, Scenes, Audio, Rendering, Input Map) from project.sbxproj; every edit saves immediately, with no undo. Layer fields' "Edit Layers..." opens the Layers tab. */
class project_settings_panel final : public editor_panel {

public:

  inline static constexpr auto window_name = ICON_MDI_COG " Project Settings###project_settings_panel";

  auto draw(editor_state& state) -> void override;

  bool is_open{false};

private:

  auto _draw_general_tab(editor_state& state) -> void;

  auto _draw_physics_tab() -> void;

  auto _draw_layers_tab() -> void;

  auto _draw_audio_tab() -> void;

  auto _draw_rendering_tab() -> void;

  auto _draw_scenes_tab() -> void;

  auto _draw_input_map_tab(editor_state& state) -> void;

  auto _draw_binding_popup(editor_state& state) -> void;

  // The layer rows in display order, resynced when the tab appears and changed only by Add and each row's remove, so a layer being retyped through an empty name doesn't vanish.
  std::vector<std::uint8_t> _layer_rows{};
  bool _layers_tab_was_visible{false};

  // The binding being edited in the Bind Input popup: the action, the event it replaces (none adds one), and the event so far.
  struct binding_edit {
    std::uint64_t action{};
    std::optional<sbx::input::input_event> replaces{};
    std::optional<sbx::input::input_event> event{};
  }; // struct binding_edit

  std::array<char, 64u> _new_action_name{};
  std::array<char, 64u> _input_filter{};
  bool _show_builtin_actions{false};
  std::optional<std::uint64_t> _renaming_action{};
  std::array<char, 64u> _rename_text{};
  bool _open_binding_popup{false};
  binding_edit _binding{};

}; // class project_settings_panel

} // namespace editor

#endif // EDITOR_PANELS_PROJECT_SETTINGS_PANEL_HPP_
