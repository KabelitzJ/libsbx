// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_RENDER_SCREEN_COMPOSITE_PASS_HPP_
#define LIBSBX_RENDER_SCREEN_COMPOSITE_PASS_HPP_

#include <string_view>

#include <libsbx/memory/observer_ptr.hpp>

#include <libsbx/graphics/pipeline/graphics_pipeline.hpp>

#include <libsbx/render/render_pass.hpp>
#include <libsbx/render/render_graph.hpp>

namespace sbx::render {

/**
 * @brief Clears the screen output and draws every screen camera's image into its viewport rectangle, in priority order.
 *
 * A camera that clears to transparent is blended over the cameras below it; any other camera replaces what's under its rectangle.
 */
class screen_composite_pass final : public graphics_pass {

public:

  screen_composite_pass();

  [[nodiscard]] auto name() const -> std::string_view override {
    return "Screen Composite";
  }

  auto declare(graphics_pass_builder& builder, const graph_resources& resources) -> void override;

  auto execute(render_context& context, std::uint32_t group) -> void override;

private:

  memory::observer_ptr<graphics::graphics_pipeline> _pipeline{nullptr};

}; // class screen_composite_pass

} // namespace sbx::render

#endif // LIBSBX_RENDER_SCREEN_COMPOSITE_PASS_HPP_
