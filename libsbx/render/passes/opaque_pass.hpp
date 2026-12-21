// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_RENDER_OPAQUE_PASS_HPP_
#define LIBSBX_RENDER_OPAQUE_PASS_HPP_

#include <array>
#include <optional>
#include <string>
#include <string_view>

#include <libsbx/memory/observer_ptr.hpp>

#include <libsbx/graphics/pipeline/graphics_pipeline.hpp>
#include <libsbx/graphics/pipeline/shader.hpp>

#include <libsbx/assets/shader_graph.hpp>

#include <libsbx/render/render_pass.hpp>
#include <libsbx/render/render_graph.hpp>

namespace sbx::render {

/** @brief Opaque forward color pass: clears color, loads depth from depth_pre_pass and draws the culled opaque commands. */
class opaque_pass final : public graphics_pass {

public:

  explicit opaque_pass(graphics::samples samples);

  [[nodiscard]] auto name() const -> std::string_view override {
    return "Opaque";
  }

  auto declare(graphics_pass_builder& builder, const graph_resources& resources) -> void override;

  auto execute(render_context& context, std::uint32_t group) -> void override;

private:

  /**
   * @brief Creates one of this pass's built-in pipelines.
   *
   * @param shader The shader.
   * @param cull The cull mode.
   * @param name The pipeline's debug name.
   * @param polygon_mode Fill, or line for the wireframe overlay.
   * @param depth_bias An optional depth bias.
   * @param depth_equal Whether to depth test for equal, which rejects the fragments the depth pre-pass discarded before they are shaded.
   *
   * @return The pipeline.
   */
  auto _make_pipeline(memory::observer_ptr<const graphics::shader> shader, graphics::cull_mode cull, const std::string& name, graphics::polygon_mode polygon_mode = graphics::polygon_mode::fill, std::optional<graphics::depth_bias> depth_bias = std::nullopt, bool depth_equal = false) -> memory::observer_ptr<graphics::graphics_pipeline>;

  /**
   * @brief This pass's custom-shader pipeline resolver for submit_draw_commands_indirect.
   *
   * @param source The custom shader.
   * @param is_double_sided Whether to disable culling.
   *
   * @return The pipeline, or null if the shader isn't usable.
   */
  auto _resolve_custom_pipeline(const material_shader_source& source, bool is_double_sided) -> memory::observer_ptr<graphics::graphics_pipeline>;

  std::array<memory::observer_ptr<graphics::graphics_pipeline>, 4u> _pipelines{};

  // The same variants for alpha masked built-in materials, with a depth test of equal: the fragments the depth pre-pass discarded are rejected before they are shaded.
  std::array<memory::observer_ptr<graphics::graphics_pipeline>, 4u> _masked_pipelines{};

  // Whether this frame draws masked materials that way (the project's masked_depth_equal), read once per execute.
  bool _masked_depth_equal{false};

  // The 4 pipeline variants with line polygon mode and a small depth bias, drawn as an overlay when context.wireframe is set. Custom-shader materials have no wireframe variant.
  std::array<memory::observer_ptr<graphics::graphics_pipeline>, 4u> _wireframe_pipelines{};

  graphics::samples _samples;

}; // class opaque_pass

} // namespace sbx::render

#endif // LIBSBX_RENDER_OPAQUE_PASS_HPP_
