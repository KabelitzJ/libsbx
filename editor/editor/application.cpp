// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <editor/application.hpp>

#include <optional>

#include <libsbx/utility/logger.hpp>

#include <libsbx/math/matrix4x4.hpp>

#include <libsbx/core/engine.hpp>
#include <libsbx/core/project.hpp>

#include <libsbx/platform/platform_module.hpp>
#include <libsbx/platform/input.hpp>

#include <libsbx/graphics/graphics_module.hpp>
#include <libsbx/graphics/types.hpp>

#include <libsbx/assets/assets_module.hpp>

#include <libsbx/scenes/scenes_module.hpp>
#include <libsbx/scenes/components.hpp>

#include <libsbx/render/scene_renderer_module.hpp>

#include <editor/editor_module.hpp>

namespace editor {

application::application()
: sbx::core::application{},
  _is_paused{false}, 
  _time{0}, 
  _fps{0} {
  auto& platform_module = sbx::core::engine::get_module<sbx::platform::platform_module>();

  auto& window = platform_module.window();

  window.on_window_closed() += []([[maybe_unused]] const auto& event) {
    sbx::core::engine::get_module<editor::editor_module>().request_quit();
  };

  auto& project = sbx::core::engine::project();

  auto& assets_module = sbx::core::engine::get_module<sbx::assets::assets_module>();
  assets_module.import_directory(project.assets_directory());

  auto& scenes_module = sbx::core::engine::get_module<sbx::scenes::scenes_module>();
  auto& scene = scenes_module.active_scene();

  // A new project may have no startup scene; keep scenes_module's empty scene then.
  if (const auto startup_scene = project.startup_scene()) {
    scenes_module.load_scene(*startup_scene);
    scenes_module.apply_pending_operations();
  }

  // A default play camera for scenes without one; the editor itself renders through editor_camera.
  auto play_camera = scene.active_camera();

  if (!play_camera.is_valid()) {
    play_camera = scene.create_node("Camera");
    play_camera.add_component<sbx::scenes::camera>();
    scene.set_active_camera(play_camera);
  }

  // A default sky for scenes without an environment.
  auto environments = scene.query<sbx::scenes::world_environment>();

  if (environments.begin() == environments.end()) {
    auto environment_node = scene.create_node("World Environment");
    auto& environment = environment_node.add_component<sbx::scenes::world_environment>();
    environment.sky.environment = assets_module.load_environment_map("environments/sky.hdr");
  }
}

application::~application() {

}

auto application::update() -> void {
  using namespace sbx::units::literals;

  _rotation += sbx::math::degree{90.0f} * sbx::core::engine::delta_time().value();

  auto& editor_module = sbx::core::engine::get_module<editor::editor_module>();

  auto& scene = sbx::core::engine::get_module<sbx::scenes::scenes_module>().active_scene();

  // Flying is off while previewing a camera: the view belongs to that camera.
  const auto is_previewing = editor_module.preview_camera_node(scene).is_valid();

  // A previewed camera that was deleted (or lost its camera) ends the preview.
  if (!is_previewing && editor_module.preview_camera() != sbx::math::uuid::nil()) {
    editor_module.set_preview_camera(sbx::math::uuid::nil());
  }

  if (sbx::platform::input::is_mouse_button_pressed(sbx::platform::mouse_button::right) && editor_module.is_viewport_hovered() && editor_module.play_state() == editor::play_state::edit && !is_previewing) {
    _camera_is_engaged = true;
  }

  if (!sbx::platform::input::is_mouse_button_down(sbx::platform::mouse_button::right)) {
    _camera_is_engaged = false;
  }

  if (_camera_is_engaged) {
    editor_module.editor_camera().update();
  }

  // The editor camera while editing, otherwise the scene's own camera.
  auto& view = sbx::core::engine::get_module<sbx::scenes::scenes_module>().view();

  if (editor_module.play_state() == editor::play_state::edit) {
    view.camera_override = editor_module.edit_camera_data(scene);
  } else {
    view.camera_override = std::nullopt;
  }
}

auto application::fixed_update() -> void {

}

auto application::is_paused() const -> bool {
  return _is_paused;
}

} // namespace editor
