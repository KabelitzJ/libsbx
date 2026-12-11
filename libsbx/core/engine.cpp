// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/core/engine.hpp>

#include <algorithm>
#include <cmath>

#include <libsbx/core/executable_directory.hpp>
#include <libsbx/core/user_data_directory.hpp>

#include <libsbx/utility/logger.hpp>
#include <libsbx/utility/target.hpp>
#include <libsbx/utility/assert.hpp>

namespace sbx::core {

engine* engine::_instance{nullptr};

engine::engine(const engine_config& config)
: _config{config} {
  utility::assert_that(_instance == nullptr, "Engine instance already exists");

  _instance = this;

  // Resolved before any module constructs, since some modules (e.g. graphics_module) build project-relative state in their own constructor.
  // A packaged game's project is its build.yaml, whatever the config asked for.
  if (const auto& packaged = packaged_data_directory()) {
    _config.is_game = true;

    set_project(core::project::load(*packaged / packaged_build_file_name));
  } else if (_config.project.has_value()) {
    const auto& initial = *_config.project;

    set_project(core::project::open_or_create(initial.root, initial.name));
  }
}

engine::~engine() {
  _instance = nullptr;
}

auto engine::delta_time() -> units::seconds {
  utility::assert_that(_instance != nullptr, "Engine instance does not exist");

  return _instance->_delta_time;
}

auto engine::fixed_delta_time() -> units::seconds {
  // No project in the launcher, which still runs the fixed_update loop.
  return units::seconds{has_project() ? project().fixed_timestep() : core::project::default_fixed_timestep};
}

auto engine::time_scale() -> std::float_t {
  utility::assert_that(_instance != nullptr, "Engine instance does not exist");

  return _instance->_time_scale;
}

auto engine::set_time_scale(std::float_t value) -> void {
  utility::assert_that(_instance != nullptr, "Engine instance does not exist");

  if (!std::isfinite(value)) {
    utility::logger<"core">::warn("Ignoring non-finite time scale {}", value);

    return;
  }

  _instance->_time_scale = std::clamp(value, 0.0f, max_time_scale);
}

auto engine::time() -> units::seconds {
  utility::assert_that(_instance != nullptr, "Engine instance does not exist");

  return _instance->_time;
}

auto engine::config() -> const engine_config& {
  utility::assert_that(_instance != nullptr, "Engine instance does not exist");

  return _instance->_config;
}

auto engine::quit() -> void {
  utility::assert_that(_instance != nullptr, "Engine instance does not exist");

  _instance->_is_running = false;
}

auto engine::projects() -> const std::deque<core::project>& {
  utility::assert_that(_instance != nullptr, "Engine instance does not exist");

  return _instance->_projects;
}

auto engine::has_project() -> bool {
  utility::assert_that(_instance != nullptr, "Engine instance does not exist");

  return _instance->_active_project.has_value();
}

auto engine::project() -> core::project& {
  utility::assert_that(_instance != nullptr, "Engine instance does not exist");
  utility::assert_that(_instance->_active_project.has_value(), "No active project — a project is required");

  return _instance->_projects[*_instance->_active_project];
}

auto engine::is_packaged() -> bool {
  return packaged_data_directory().has_value();
}

auto engine::persistent_data_directory() -> std::filesystem::path {
  utility::assert_that(_instance != nullptr, "Engine instance does not exist");

  if (_instance->_config.is_game && has_project()) {
    const auto& active = project();

    return game_data_directory(active.company(), active.product());
  }

  return user_data_directory();
}

} // namespace sbx::core
