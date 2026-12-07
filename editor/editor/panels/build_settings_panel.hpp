// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef EDITOR_PANELS_BUILD_SETTINGS_PANEL_HPP_
#define EDITOR_PANELS_BUILD_SETTINGS_PANEL_HPP_

#include <array>
#include <string>
#include <vector>

#include <libsbx/render/ui/fonts/material_design_icons.hpp>

#include <editor/build_pipeline.hpp>
#include <editor/panels/editor_panel.hpp>

namespace editor {

/** @brief Project > Build Settings: picks a runtime template, output folder and executable name, and runs the build with a progress bar. */
class build_settings_panel final : public editor_panel {

public:

  inline static constexpr auto window_name = ICON_MDI_PACKAGE_VARIANT " Build Settings###build_settings_panel";

  auto draw(editor_state& state) -> void override;

  /**
   * @brief Starts a build with the window's settings and shows the window for its progress.
   *
   * @param run_after Whether to start the game once it's built; only for the editor's own platform.
   */
  auto build(bool run_after) -> void;

  /**
   * @brief Whether a build is in progress.
   *
   * @return True until the build finishes or fails.
   */
  [[nodiscard]] auto is_building() const noexcept -> bool {
    return _pipeline.is_running();
  }

  bool is_open{false};

private:

  /** @brief Fills the fields from the project the first time they're needed: the editor's platform, `<project>/Builds/<platform>` and the product name. */
  auto _ensure_defaults() -> void;

  build_pipeline _pipeline{};
  std::vector<std::string> _platforms{};
  std::string _platform{};
  std::array<char, 1024u> _output{};
  std::array<char, 256u> _name{};
  bool _has_defaults{false};
  bool _run_after{false};

}; // class build_settings_panel

} // namespace editor

#endif // EDITOR_PANELS_BUILD_SETTINGS_PANEL_HPP_
