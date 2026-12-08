// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <cstddef>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include <libsbx/cli/cli.hpp>

#include <libsbx/utility/logger.hpp>

#include <libsbx/async/async_module.hpp>

#include <libsbx/core/engine_config.hpp>
#include <libsbx/core/engine.hpp>
#include <libsbx/core/exit.hpp>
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
#include <libsbx/render/ui/ui_module.hpp>

#include <libsbx/ecs/registry.hpp>

#include <editor/application.hpp>
#include <editor/build_pipeline.hpp>
#include <editor/console_sink.hpp>
#include <editor/editor_module.hpp>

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
  sbx::render::scene_renderer_module,
  sbx::render::ui_module,
  editor::editor_module
>;

struct [[=sbx::cli::args]] cli_args {
  [[=sbx::cli::required]]
  [[=sbx::cli::help("path to the project to open")]]
  std::filesystem::path project;

  [[=sbx::cli::help("build the game for this runtime template (e.g. linux-x86_64) and exit, without the editor UI")]]
  std::optional<std::string> build;

  [[=sbx::cli::help("output folder for --build; defaults to <project>/Builds/<platform>")]]
  std::optional<std::filesystem::path> out;
}; // struct cli_args

auto main(int argc, const char** argv) -> int {
  using namespace sbx::units::literals;

  editor::install_console_sink();

  auto args = std::vector<std::string_view>{argv, argv + argc};

  const auto parsed = sbx::cli::parse_or_exit<cli_args>(args);

  try {
    const auto project_file = std::filesystem::path{parsed.project};
    const auto loaded = sbx::core::project::load(project_file);

    auto config = sbx::core::engine_config{
      .threading = sbx::core::threading_policy::single_threaded,
      .project = sbx::core::project_config{
        .root = project_file.parent_path(),
        .name = loaded.name()
      }
    };

    auto engine = sbx::core::basic_engine<module_list>{config};

    // Every module exists once the engine is constructed, so a headless build needs no frame loop, only the asset database the editor would import.
    if (parsed.build) {
      auto& project = sbx::core::engine::project();

      sbx::core::engine::get_module<sbx::assets::assets_module>().import_directory(project.assets_directory());

      const auto output = parsed.out.value_or(project.root() / "Builds" / *parsed.build);

      return editor::run_build(editor::build_settings{.platform = *parsed.build, .output_directory = output, .executable_name = project.product()}) ? sbx::core::exit::success : sbx::core::exit::failure;
    }

    engine.run<editor::application>();
  } catch (const std::exception& exception) {
    sbx::utility::logger<"core">::error("{}", exception.what());

    return sbx::core::exit::failure;
  }

  return sbx::core::exit::success;
}
