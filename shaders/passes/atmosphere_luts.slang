// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz

#include <common.slang>
#include <descriptors.slang>
#include <frame_data.slang>
#include <atmosphere.slang>

// atmosphere_pass's three LUTs:
//   transmittance_main:   how much light gets through from a height toward the top of the atmosphere.
//   multiscattering_main: light scattered twice or more, per unit of scattering, by height and sun angle (Hillaire's isotropic approximation).
//   sky_view_main:        the sky seen from the camera with sun illuminance 1, by view angle above the horizon and around from the sun.

// Mirrors atmosphere_pass.cpp's atmosphere_push.
struct push_data {
  frame_data* frame;
  uint output_index;
  uint sampler_index;
}; // struct push_data

[[vk::push_constant]] ConstantBuffer<push_data> push;

struct compute_input {
  uint3 id : SV_DispatchThreadID;
}; // struct compute_input

static const uint transmittance_steps = 40u;
static const uint multiscattering_steps = 20u;
static const uint multiscattering_directions = 8u; // per axis, so 64 directions
static const uint sky_view_steps = 30u;

[shader("compute")]
[numthreads(8, 8, 1)]
void transmittance_main(compute_input input) {
  if (any(input.id.xy >= transmittance_lut_size)) {
    return;
  }

  const atmosphere_data atmosphere = push.frame->atmosphere;
  const float2 uv = (float2(input.id.xy) + 0.5) / float2(transmittance_lut_size);

  float height;
  float cos_zenith;
  transmittance_parameters(atmosphere, uv, height, cos_zenith);

  const float3 origin = float3(0.0, height, 0.0);
  const float3 direction = zenith_direction(cos_zenith);
  const float ray_length = max(ray_sphere(origin, direction, atmosphere.top_radius), 0.0);
  const float step = ray_length / float(transmittance_steps);

  float3 optical_depth = float3(0.0, 0.0, 0.0);

  for (uint i = 0u; i < transmittance_steps; ++i) {
    const float3 position = origin + direction * ((float(i) + 0.5) * step);

    optical_depth += sample_medium(atmosphere, length(position)).extinction * step;
  }

  storage_images[push.output_index][input.id.xy] = float4(exp(-optical_depth), 1.0);
}

struct scattering_result {
  float3 luminance;        // single scattering toward the origin, isotropic phase, sun illuminance 1
  float3 multiscatter_as_1; // the fraction of light scattered once more along the ray
}; // struct scattering_result

scattering_result integrate_isotropic(atmosphere_data atmosphere, float3 origin, float3 direction, float3 to_sun) {
  scattering_result result;
  result.luminance = float3(0.0, 0.0, 0.0);
  result.multiscatter_as_1 = float3(0.0, 0.0, 0.0);

  const float ground = ray_sphere(origin, direction, atmosphere.planet_radius);
  const float step = atmosphere_ray_length(atmosphere, origin, direction) / float(multiscattering_steps);
  const float isotropic_phase = 1.0 / (4.0 * pi);

  float3 throughput = float3(1.0, 1.0, 1.0);

  for (uint i = 0u; i < multiscattering_steps; ++i) {
    const float3 position = origin + direction * ((float(i) + 0.5) * step);
    const float height = length(position);
    const atmosphere_medium medium = sample_medium(atmosphere, height);
    const float3 step_transmittance = exp(-medium.extinction * step);
    const float3 sun = planet_shadow(atmosphere, position, to_sun) * atmosphere_transmittance(atmosphere, push.sampler_index, height, dot(position / height, to_sun));
    const float3 extinction = max(medium.extinction, 1e-6);

    // The step's in-scattering, integrated analytically over its own extinction.
    const float3 luminance = sun * medium.scattering * isotropic_phase;
    result.luminance += throughput * (luminance - luminance * step_transmittance) / extinction;
    result.multiscatter_as_1 += throughput * (medium.scattering - medium.scattering * step_transmittance) / extinction;

    throughput *= step_transmittance;
  }

  if (ground > 0.0) {
    const float3 position = origin + direction * ground;
    const float3 normal = normalize(position);
    const float3 sun = atmosphere_transmittance(atmosphere, push.sampler_index, length(position), dot(normal, to_sun));

    result.luminance += throughput * sun * saturate(dot(normal, to_sun)) * atmosphere.ground_albedo.rgb / pi;
  }

  return result;
}

[shader("compute")]
[numthreads(8, 8, 1)]
void multiscattering_main(compute_input input) {
  if (any(input.id.xy >= multiscattering_lut_size)) {
    return;
  }

  const atmosphere_data atmosphere = push.frame->atmosphere;
  const float2 uv = (float2(input.id.xy) + 0.5) / float2(multiscattering_lut_size);
  const float cos_sun_zenith = texture_to_unit(uv.x, multiscattering_lut_size.x) * 2.0 - 1.0;
  // 10 m above the ground, so the lowest row's downward rays still hit it.
  const float height = max(lerp(atmosphere.planet_radius, atmosphere.top_radius, texture_to_unit(uv.y, multiscattering_lut_size.y)), atmosphere.planet_radius + 0.01);

  const float3 origin = float3(0.0, height, 0.0);
  const float3 to_sun = zenith_direction(cos_sun_zenith);

  float3 luminance = float3(0.0, 0.0, 0.0);
  float3 multiscatter_as_1 = float3(0.0, 0.0, 0.0);

  // Directions spread evenly over the sphere.
  for (uint i = 0u; i < multiscattering_directions; ++i) {
    for (uint j = 0u; j < multiscattering_directions; ++j) {
      const float theta = two_pi * (float(i) + 0.5) / float(multiscattering_directions);
      const float cos_phi = 1.0 - 2.0 * (float(j) + 0.5) / float(multiscattering_directions);
      const float sin_phi = sqrt(max(1.0 - cos_phi * cos_phi, 0.0));
      const float3 direction = float3(cos(theta) * sin_phi, cos_phi, sin(theta) * sin_phi);

      const scattering_result result = integrate_isotropic(atmosphere, origin, direction, to_sun);

      luminance += result.luminance;
      multiscatter_as_1 += result.multiscatter_as_1;
    }
  }

  const float count = float(multiscattering_directions * multiscattering_directions);

  // Averaging over the sphere already applies the isotropic phase's 1 / (4 pi) times the sphere's 4 pi.
  luminance /= count;
  multiscatter_as_1 /= count;

  // Every further order scatters the previous one by the same fraction: a geometric series.
  const float3 multiscattering = luminance / max(1.0 - multiscatter_as_1, 1e-4);

  storage_images[push.output_index][input.id.xy] = float4(multiscattering, 1.0);
}

[shader("compute")]
[numthreads(8, 8, 1)]
void sky_view_main(compute_input input) {
  if (any(input.id.xy >= sky_view_lut_size)) {
    return;
  }

  const atmosphere_data atmosphere = push.frame->atmosphere;
  const float2 uv = (float2(input.id.xy) + 0.5) / float2(sky_view_lut_size);
  const float view_height = atmosphere_view_height(atmosphere, push.frame->camera_position.y);

  float cos_view_zenith;
  float cos_light_view;
  sky_view_parameters(atmosphere, view_height, uv, cos_view_zenith, cos_light_view);

  // A frame around the camera with the sun's azimuth along +X.
  const float3 to_sun = zenith_direction(atmosphere.sun_direction.y);
  const float sin_view_zenith = sqrt(max(1.0 - cos_view_zenith * cos_view_zenith, 0.0));
  const float sin_light_view = sqrt(max(1.0 - cos_light_view * cos_light_view, 0.0));
  const float3 direction = float3(cos_light_view * sin_view_zenith, cos_view_zenith, sin_light_view * sin_view_zenith);

  const float3 origin = float3(0.0, view_height, 0.0);
  const float step = atmosphere_ray_length(atmosphere, origin, direction) / float(sky_view_steps);

  const float cos_theta = dot(direction, to_sun);
  const float phase_rayleigh = rayleigh_phase(cos_theta);
  const float phase_mie = mie_phase(cos_theta, atmosphere.mie.w);

  float3 luminance = float3(0.0, 0.0, 0.0);
  float3 throughput = float3(1.0, 1.0, 1.0);

  for (uint i = 0u; i < sky_view_steps; ++i) {
    const float3 position = origin + direction * ((float(i) + 0.5) * step);
    const float height = length(position);
    const float3 up = position / height;
    const float cos_sun = dot(up, to_sun);
    const atmosphere_medium medium = sample_medium(atmosphere, height);
    const float3 step_transmittance = exp(-medium.extinction * step);
    const float3 sun = atmosphere_transmittance(atmosphere, push.sampler_index, height, cos_sun);
    const float3 multiscattering = atmosphere_multiscattering(atmosphere, push.sampler_index, height, cos_sun);

    const float3 single = sun * planet_shadow(atmosphere, position, to_sun) * (medium.rayleigh_scattering * phase_rayleigh + medium.mie_scattering * phase_mie);
    const float3 scattered = single + multiscattering * medium.scattering;

    luminance += throughput * (scattered - scattered * step_transmittance) / max(medium.extinction, 1e-6);
    throughput *= step_transmittance;
  }

  storage_images[push.output_index][input.id.xy] = float4(luminance, 1.0);
}
