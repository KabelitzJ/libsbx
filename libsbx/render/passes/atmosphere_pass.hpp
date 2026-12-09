// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_RENDER_PASSES_ATMOSPHERE_PASS_HPP_
#define LIBSBX_RENDER_PASSES_ATMOSPHERE_PASS_HPP_

#include <array>
#include <optional>
#include <string_view>

#include <libsbx/memory/observer_ptr.hpp>

#include <libsbx/graphics/pipeline/compute_pipeline.hpp>

#include <libsbx/render/render_pass.hpp>
#include <libsbx/render/render_graph.hpp>

namespace sbx::render {

/**
 * @brief Builds the physical sky's lookup tables when the view's world environment uses one.
 *
 * The transmittance and multiple scattering tables only change with the atmosphere's settings, so they are rebuilt when those change.
 * The sky view table also depends on the camera's height, the sun's elevation and the haze's eccentricity, and is rebuilt when any of them changes.
 * The tables are transitioned by hand and left shader-readable for opaque_pass and skybox_pass.
 */
class atmosphere_pass final : public compute_pass {

public:

  atmosphere_pass();

  ~atmosphere_pass() override = default;

  [[nodiscard]] auto name() const -> std::string_view override {
    return "Atmosphere";
  }

  auto declare(compute_pass_builder& builder, const graph_resources& resources) -> void override;

  [[nodiscard]] auto should_execute(const render_context& context) const -> bool override;

  auto execute(render_context& context) -> void override;

private:

  using settings_key = std::array<std::float_t, 15u>;
  using sky_view_key = std::array<std::float_t, 18u>;

  memory::observer_ptr<graphics::compute_pipeline> _transmittance_pipeline{};
  memory::observer_ptr<graphics::compute_pipeline> _multiscattering_pipeline{};
  memory::observer_ptr<graphics::compute_pipeline> _sky_view_pipeline{};

  std::optional<settings_key> _built_settings{};
  std::optional<sky_view_key> _built_sky_view{};

}; // class atmosphere_pass

} // namespace sbx::render

#endif // LIBSBX_RENDER_PASSES_ATMOSPHERE_PASS_HPP_
