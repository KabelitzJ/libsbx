// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <cstddef>
#include <filesystem>
#include <optional>
#include <span>
#include <vector>
#include <print>
#include <meta>

#include <libsbx/cli/cli.hpp>

#include <libsbx/utility/logger.hpp>

#include <libsbx/async/async_module.hpp>

#include <libsbx/core/command_queue.hpp>
#include <libsbx/core/engine_config.hpp>
#include <libsbx/core/engine.hpp>
#include <libsbx/core/exit.hpp>
#include <libsbx/core/executable_directory.hpp>
#include <libsbx/core/project.hpp>
#include <libsbx/core/projects_module.hpp>
#include <libsbx/core/threading_policy.hpp>
#include <libsbx/core/user_data_directory.hpp>

#include <libsbx/platform/platform_module.hpp>

#include <libsbx/input/input_module.hpp>

#include <libsbx/filesystem/filesystem_module.hpp>

#include <libsbx/graphics/graphics_module.hpp>

#include <libsbx/assets/assets_module.hpp>

#include <libsbx/scenes/scenes_module.hpp>

#include <libsbx/physics/physics_module.hpp>

#include <libsbx/terrain/terrain_module.hpp>

#include <libsbx/canvas/canvas_module.hpp>

#include <libsbx/particles/particles_module.hpp>
#include <libsbx/animation/animation_module.hpp>

#include <libsbx/audio/audio_module.hpp>

#include <libsbx/scripting/scripting_module.hpp>

#include <libsbx/render/presentation_module.hpp>
#include <libsbx/render/scene_renderer_module.hpp>

#include <libsbx/ecs/registry.hpp>

#include <libsbx/memory/memory.hpp>

#include <runtime/application.hpp>

using module_list = sbx::core::module_list<
  sbx::async::async_module,
  sbx::core::projects_module,
  sbx::platform::platform_module,
  sbx::filesystem::filesystem_module,
  sbx::input::input_module,
  sbx::graphics::graphics_module,
  sbx::render::presentation_module,
  sbx::assets::assets_module,
  sbx::scenes::scenes_module,
  sbx::physics::physics_module,
  sbx::terrain::terrain_module,
  sbx::canvas::canvas_module,
  sbx::particles::particles_module,
  sbx::animation::animation_module,
  sbx::audio::audio_module,
  sbx::scripting::scripting_module,
  sbx::render::scene_renderer_module
>;

struct [[=sbx::cli::args]] cli_args {
  [[=sbx::cli::help("path to the project to open; a packaged game ignores it and uses data/build.yaml")]]
  std::optional<std::filesystem::path> project;
}; // struct cli_args

auto main(int argc, const char** argv) -> int {
  using namespace sbx::units::literals;

  auto args = std::vector<std::string_view>{argv, argv + argc};

  const auto parsed = sbx::cli::parse_or_exit<cli_args>(args);

  try {
    auto config = sbx::core::engine_config{
      .threading = sbx::core::threading_policy::multi_threaded,
      .is_game = true
    };

    if (!sbx::core::packaged_data_directory()) {
      if (!parsed.project) {
        sbx::utility::logger<"core">::error("No project given: pass --project <project.sbxproj>, or run a packaged build with data/build.yaml next to the executable");

        return sbx::core::exit::failure;
      }

      const auto loaded = sbx::core::project::load(*parsed.project);

      config.project = sbx::core::project_config{
        .root = parsed.project->parent_path(),
        .name = loaded.name()
      };
    }

    auto engine = sbx::core::basic_engine<module_list>{config};

    engine.run<runtime::application>();
  } catch (const std::exception& exception) {
    sbx::utility::logger<"core">::error("{}", exception.what());

    return sbx::core::exit::failure;
  }

  return sbx::core::exit::success;
}
