// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_RENDER_PASSES_VOLUMETRIC_FOG_PASS_HPP_
#define LIBSBX_RENDER_PASSES_VOLUMETRIC_FOG_PASS_HPP_

#include <string_view>

#include <libsbx/memory/observer_ptr.hpp>

#include <libsbx/graphics/pipeline/compute_pipeline.hpp>

#include <libsbx/render/render_pass.hpp>
#include <libsbx/render/render_graph.hpp>

namespace sbx::render {

/**
 * @brief Lights, optionally blurs and integrates the view's volumetric fog over a froxel grid, for the forward shaders and the skybox to sample.
 *
 * Runs after the shadow passes and light culling, before opaque_pass, only when the view's world environment has volumetric fog and the view isn't a probe capture.
 * The volumes are transitioned by hand; the integrated one is left shader-readable.
 */
class volumetric_fog_pass final : public compute_pass {

public:

  volumetric_fog_pass();

  ~volumetric_fog_pass() override = default;

  [[nodiscard]] auto name() const -> std::string_view override {
    return "Volumetric Fog";
  }

  auto declare(compute_pass_builder& builder, const graph_resources& resources) -> void override;

  [[nodiscard]] auto should_execute(const render_context& context) const -> bool override;

  auto execute(render_context& context) -> void override;

private:

  memory::observer_ptr<graphics::compute_pipeline> _light_pipeline{};
  memory::observer_ptr<graphics::compute_pipeline> _filter_pipeline{};
  memory::observer_ptr<graphics::compute_pipeline> _integrate_pipeline{};

}; // class volumetric_fog_pass

} // namespace sbx::render

#endif // LIBSBX_RENDER_PASSES_VOLUMETRIC_FOG_PASS_HPP_
