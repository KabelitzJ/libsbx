// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_RENDER_SCENE_BLIT_COMPOSITOR_HPP_
#define LIBSBX_RENDER_SCENE_BLIT_COMPOSITOR_HPP_

#include <libsbx/memory/observer_ptr.hpp>

#include <libsbx/graphics/pipeline/graphics_pipeline.hpp>

#include <libsbx/render/compositor.hpp>

namespace sbx::render {

/** @brief Default compositor: blits final_image() to the swapchain, or clears it when nothing rendered. Registered by scene_renderer_module. */
class scene_blit_compositor final : public compositor {

public:

  scene_blit_compositor();

  auto execute(compositor_context& context) -> void override;

private:

  memory::observer_ptr<graphics::graphics_pipeline> _pipeline{nullptr};

}; // class scene_blit_compositor

} // namespace sbx::render

#endif // LIBSBX_RENDER_SCENE_BLIT_COMPOSITOR_HPP_
