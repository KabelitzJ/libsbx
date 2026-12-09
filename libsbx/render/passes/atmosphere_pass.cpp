// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/render/passes/atmosphere_pass.hpp>

#include <libsbx/utility/profiler.hpp>
#include <libsbx/utility/stats_registry.hpp>
#include <libsbx/graphics/profiler.hpp>

#include <algorithm>
#include <array>

namespace sbx::render {

// Mirrors shaders/passes/atmosphere_luts.slang's push_data.
struct atmosphere_push {
  graphics::buffer::address_type frame_address;
  std::uint32_t output_index;
  std::uint32_t sampler_index;
}; // struct atmosphere_push

// Everything the transmittance and multiple scattering tables depend on; the sun and the phase function only affect the sky view table.
auto lut_settings(const scenes::world_environment::sky_settings::atmosphere_settings& atmosphere) -> std::array<std::float_t, 15u> {
  return {
    atmosphere.ground_color.r(), atmosphere.ground_color.g(), atmosphere.ground_color.b(),
    atmosphere.planet_radius, atmosphere.atmosphere_height,
    atmosphere.rayleigh_scattering.x(), atmosphere.rayleigh_scattering.y(), atmosphere.rayleigh_scattering.z(), atmosphere.rayleigh_scale_height,
    atmosphere.mie_scattering, atmosphere.mie_absorption, atmosphere.mie_scale_height,
    atmosphere.ozone_absorption.x(), atmosphere.ozone_absorption.y(), atmosphere.ozone_absorption.z()
  };
}

// One table's dispatch: 8x8 workgroups over its size.
auto build_lut(render_context& context, graphics::compute_pipeline& pipeline, const storage_target& lut, const math::vector2u& size) -> void {
  dispatch_to_image(context, pipeline, lut.image, atmosphere_push{context.frame_address, lut.storage_index, context.clamp_sampler_index}, math::vector3u{(size.x() + 7u) / 8u, (size.y() + 7u) / 8u, 1u});
}

atmosphere_pass::atmosphere_pass()
: _transmittance_pipeline{load_compute_pipeline("engine://shaders/passes/atmosphere_luts.slang", "transmittance_main", "Atmosphere Transmittance")},
  _multiscattering_pipeline{load_compute_pipeline("engine://shaders/passes/atmosphere_luts.slang", "multiscattering_main", "Atmosphere Multiple Scattering")},
  _sky_view_pipeline{load_compute_pipeline("engine://shaders/passes/atmosphere_luts.slang", "sky_view_main", "Atmosphere Sky View")} { }

auto atmosphere_pass::declare(compute_pass_builder&, const graph_resources&) -> void {
  // The tables never leave this pass's hands: it transitions them itself.
}

auto atmosphere_pass::should_execute(const render_context& context) const -> bool {
  return context.view->camera.is_active && context.view->environment.sky.mode == scenes::sky_mode::physical;
}

auto atmosphere_pass::execute(render_context& context) -> void {
  SBX_PROFILE_SCOPE("atmosphere_pass::execute");
  SBX_STATS_SCOPE("atmosphere_pass::execute");
  SBX_PROFILE_GPU_SCOPE((*context.command_buffer), "atmosphere_pass::execute");

  bind_compute_globals(context);

  const auto& atmosphere = context.view->environment.sky.atmosphere;
  const auto& luts = context.atmosphere_luts;
  const auto settings = lut_settings(atmosphere);

  if (_built_settings != settings) {
    build_lut(context, *_transmittance_pipeline, luts[0u], transmittance_lut_size);
    build_lut(context, *_multiscattering_pipeline, luts[1u], multiscattering_lut_size);

    _built_settings = settings;
  }

  auto sky_view = sky_view_key{};
  std::ranges::copy(settings, sky_view.begin());
  sky_view[15u] = context.view->camera.position.y();
  sky_view[16u] = context.sun_direction.y();
  sky_view[17u] = atmosphere.mie_eccentricity;

  if (_built_sky_view != sky_view) {
    build_lut(context, *_sky_view_pipeline, luts[2u], sky_view_lut_size);

    _built_sky_view = sky_view;
  }
}

} // namespace sbx::render
