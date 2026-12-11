// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_CORE_ENGINE_HPP_
#define LIBSBX_CORE_ENGINE_HPP_

#include <cmath>
#include <deque>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include <libsbx/utility/assert.hpp>
#include <libsbx/utility/noncopyable.hpp>
#include <libsbx/utility/concepts.hpp>
#include <libsbx/utility/logger.hpp>

#include <libsbx/units/units.hpp>

#include <libsbx/core/application.hpp>
#include <libsbx/core/engine_config.hpp>
#include <libsbx/core/module.hpp>
#include <libsbx/core/project.hpp>

namespace sbx::core {

/**
 * @brief The engine core: timing state, cli args, application ownership and the static access surface. 
 * Driven by @ref basic_engine, which inherits from this class and provides the module composition.
 */
class engine : public utility::noncopyable {

public:

  /** @brief Real seconds since the last frame, capped and unaffected by time_scale(); the clock for the editor, UI and other non-game work. */
  [[nodiscard]] static auto delta_time() -> units::seconds;

  /** @brief Seconds per fixed_update tick; constant, time_scale() changes how many ticks run per real second instead. */
  [[nodiscard]] static auto fixed_delta_time() -> units::seconds;

  /** @brief How fast game time runs relative to real time, like Unity's Time.timeScale: 1 is normal, 0 freezes the game. */
  [[nodiscard]] static auto time_scale() -> std::float_t;

  /**
   * @brief Sets how fast game time runs: scales the fixed_update rate and scenes_module::simulation_delta_time(), not delta_time().
   *
   * @param value The new scale, clamped to [0, max_time_scale]; a non-finite value is ignored.
   */
  static auto set_time_scale(std::float_t value) -> void;

  /** @brief The largest time_scale() accepted, as in Unity, which bounds the fixed steps one frame can owe. */
  static constexpr auto max_time_scale = 100.0f;

  [[nodiscard]] static auto time() -> units::seconds;

  /** @brief Engine-wide settings, set once at construction. See @ref engine_config. */
  [[nodiscard]] static auto config() -> const engine_config&;

  static auto quit() -> void;

  static auto set_project(const core::project& project) -> core::project& {
    utility::assert_that(_instance != nullptr, "Engine instance does not exist");

    auto& projects = _instance->_projects;

    const auto root = std::filesystem::weakly_canonical(project.root());

    const auto existing = std::ranges::find_if(projects, [&](const auto& known) {
      return std::filesystem::weakly_canonical(known.root()) == root;
    });

    if (existing != projects.end()) {
      *existing = project;
      _instance->_active_project = static_cast<std::size_t>(std::distance(projects.begin(), existing));
    } else {
      projects.push_back(project);
      _instance->_active_project = projects.size() - 1u;
    }

    auto& active = projects[*_instance->_active_project];

    utility::set_log_directory(_instance->_config.is_game ? persistent_data_directory() / "logs" : active.logs_directory());

    utility::logger<"core">::info("Active project '{}' at '{}'", active.name(), active.root().string());

    return active;
  }

  [[nodiscard]] static auto projects() -> const std::deque<core::project>&;

  [[nodiscard]] static auto has_project() -> bool;

  /** @brief The active project. Asserts one has been set — a project is required. */
  [[nodiscard]] static auto project() -> core::project&;

  /**
   * @brief Whether this executable is a packaged game, one with `data/build.yaml` next to it.
   *
   * @return True for a packaged game, false for a dev runtime, the editor or the launcher.
   */
  [[nodiscard]] static auto is_packaged() -> bool;

  /**
   * @brief Where this process keeps its per-user logs and caches, like Unity's persistentDataPath.
   *
   * A game (engine_config::is_game) with a project uses `game_data_directory(company, product)`; everything else uses `user_data_directory()`.
   *
   * @return The per-user data directory, not necessarily created yet.
   *
   * @throws std::runtime_error If the platform's base directory can't be determined.
   */
  [[nodiscard]] static auto persistent_data_directory() -> std::filesystem::path;

  /**
   * @brief Access to a module owned by the running engine.
   *
   * Valid from the moment the module is constructed until it is destroyed,
   * which means a module may access all modules listed before it already in
   * its constructor.
   *
   * @tparam Module The module type to access. Must be part of the running engine's module composition.
   *
   * @return A reference to the module instance.
   */
  template<module Module>
  [[nodiscard]] static auto get_module() -> Module&;

  /**
   * @brief Access to the application owned by the running engine.
   *
   * @tparam Application The application type to cast to. Must be the same as or derived from the base @ref core::application type.
   *
   * @return A reference to the application instance.
   */
  template<typename Application = core::application>
  requires (std::is_same_v<core::application, Application> || std::is_base_of_v<core::application, Application>)
  [[nodiscard]] static auto get_application() -> Application&;

protected:

  explicit engine(const engine_config& config = {});

  ~engine();

  static engine* _instance;

  units::seconds _delta_time{};
  units::seconds _time{};

  std::float_t _time_scale{1.0f};

  bool _is_running{};

  engine_config _config{};

  std::unique_ptr<core::application> _application{};

  // deque, not vector: project() hands out references, and a later set_project() call must not invalidate references callers still hold.
  std::deque<core::project> _projects{};
  std::optional<std::size_t> _active_project{};

}; // class engine

template<module... Modules>
using module_list = utility::type_list<Modules...>;

template<typename ModuleList>
requires (utility::is_type_list_v<ModuleList>)
class basic_engine;

/**
 * @brief The composed engine: an explicit, ordered list of modules driving
 * the @ref engine core.
 *
 * The list order is the construction order and the update order within each
 * stage; destruction runs in reverse. Every module's `dependencies` must
 * appear before the module itself.
 */
template<module... Modules>
requires (utility::are_unique_v<Modules...> && detail::dependencies_ordered_v<Modules...>)
class basic_engine<module_list<Modules...>> final : public engine {

public:

  explicit basic_engine(const engine_config& config = {});

  ~basic_engine() = default;

  template<typename Application, typename... Args>
  requires (std::is_base_of_v<core::application, Application> && std::is_constructible_v<Application, Args...>)
  auto run(Args&&... args) -> void;

private:

  template<stage Stage>
  auto _dispatch() -> void;

  auto _loop() -> void;

  module_storage<Modules...> _modules;

}; // class basic_engine

} // namespace sbx::core

#include <libsbx/core/engine.ipp>

#endif // LIBSBX_CORE_ENGINE_HPP_
