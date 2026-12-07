// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <editor/panels/build_settings_panel.hpp>

#include <algorithm>
#include <cstring>
#include <filesystem>

#include <imgui.h>

#include <libsbx/utility/profiler.hpp>

#include <libsbx/core/engine.hpp>
#include <libsbx/core/project.hpp>

#include <libsbx/platform/process.hpp>

namespace editor {

auto build_settings_panel::draw([[maybe_unused]] editor_state& state) -> void {
  SBX_PROFILE_SCOPE("build_settings_panel::draw");

  // Steps even with the window closed, so a build started from the menu runs to the end.
  if (_pipeline.is_running()) {
    _pipeline.step();

    if (_pipeline.succeeded() && _run_after) {
      sbx::platform::spawn(_pipeline.executable_path());
    }

    if (!_pipeline.is_running()) {
      _run_after = false;
    }
  }

  if (!is_open) {
    return;
  }

  _ensure_defaults();

  ImGui::SetNextWindowSize(ImVec2{560.0f, 260.0f}, ImGuiCond_FirstUseEver);

  if (ImGui::Begin(window_name, &is_open)) {
    ImGui::BeginDisabled(_pipeline.is_running());

    if (ImGui::BeginCombo("Platform", _platform.empty() ? "(no runtime templates)" : _platform.c_str())) {
      _platforms = build_pipeline::available_platforms();

      for (const auto& platform : _platforms) {
        if (ImGui::Selectable(platform.c_str(), platform == _platform)) {
          _platform = platform;
        }
      }

      ImGui::EndCombo();
    }

    ImGui::InputText("Output Folder", _output.data(), _output.size());
    ImGui::InputText("Executable Name", _name.data(), _name.size());

    ImGui::TextDisabled("Every asset under assets/ ships; the startup scene is the first enabled scene in Project Settings > Scenes.");
    ImGui::TextDisabled("The output folder is replaced only if it's empty or a previous build.");

    ImGui::Spacing();

    if (ImGui::Button(ICON_MDI_HAMMER " Build")) {
      build(false);
    }

    ImGui::SameLine();

    ImGui::BeginDisabled(_platform != build_pipeline::host_platform());

    if (ImGui::Button(ICON_MDI_PLAY_BOX " Build And Run")) {
      build(true);
    }

    ImGui::EndDisabled();
    ImGui::EndDisabled();

    if (_pipeline.is_running() || _pipeline.succeeded() || _pipeline.error()) {
      ImGui::Spacing();
      ImGui::ProgressBar(_pipeline.progress(), ImVec2{-1.0f, 0.0f});

      if (_pipeline.error()) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4{1.0f, 0.4f, 0.4f, 1.0f});
        ImGui::TextWrapped("%s", _pipeline.status().c_str());
        ImGui::PopStyleColor();
      } else {
        ImGui::TextWrapped("%s", _pipeline.status().c_str());
      }
    }
  }

  ImGui::End();
}

auto build_settings_panel::build(bool run_after) -> void {
  if (_pipeline.is_running()) {
    return;
  }

  _ensure_defaults();

  is_open = true;
  _run_after = run_after && _platform == build_pipeline::host_platform();

  _pipeline.start(build_settings{.platform = _platform, .output_directory = std::filesystem::path{_output.data()}, .executable_name = std::string{_name.data()}});
}

auto build_settings_panel::_ensure_defaults() -> void {
  if (_has_defaults) {
    return;
  }

  _has_defaults = true;

  _platforms = build_pipeline::available_platforms();

  if (std::ranges::contains(_platforms, build_pipeline::host_platform())) {
    _platform = build_pipeline::host_platform();
  } else if (!_platforms.empty()) {
    _platform = _platforms.front();
  }

  const auto& project = sbx::core::engine::project();

  const auto output = (project.root() / "Builds" / (_platform.empty() ? build_pipeline::host_platform() : _platform)).string();
  std::strncpy(_output.data(), output.c_str(), _output.size() - 1u);

  std::strncpy(_name.data(), project.product().c_str(), _name.size() - 1u);
}

} // namespace editor
