// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz

#include <common.slang>
#include <descriptors.slang>
#include <frame_data.slang>
#include <atmosphere.slang>
#include <fog.slang>

static const uint sky_background = 0u;
static const uint sky_panorama = 1u;
static const uint sky_physical = 2u;

struct vertex_output {
  [[vk::location(0)]] float2 clip : TEXCOORD;
  float4 sv_position : SV_Position;
}; // struct vertex_output

struct fragment_input {
  [[vk::location(0)]] float2 clip : TEXCOORD;
  float4 sv_position : SV_Position;
}; // struct fragment_input

struct fragment_output {
  float4 color : SV_Target0;
}; // struct fragment_output

struct push_data {
  float4x4 inverse_view_projection;
  uint environment_index;
  uint sampler_index;
  float environment_intensity;
  uint sky;          // sky_background, sky_panorama or sky_physical
  float4 background;
  frame_data* frame;
  uint clamp_sampler_index;
}; // struct push_data

[[vk::push_constant]] ConstantBuffer<push_data> push;

[shader("vertex")]
vertex_output vertex_main(uint vertex_id : SV_VertexID) {
  const float2 uv = float2((vertex_id << 1) & 2, vertex_id & 2);
  const float2 clip = uv * 2.0 - 1.0;

  vertex_output output;

  output.clip = clip;
  // z = 1 -> far plane, so geometry always wins the depth test
  output.sv_position = float4(clip, 1.0, 1.0);

  return output;
}

// The sky behind the whole fog volume, covered by it as much as sky_affect says.
float3 apply_sky_fog(float3 color, float2 pixel) {
  const volumetric_fog_data fog = push.frame->volumetric_fog;

  if (fog.integrated_index == 0xFFFFFFFFu) {
    return color;
  }

  const float4 fogged = sample_volumetric_fog(*push.frame, pixel / push.frame->render_target_size, fog.length);

  return lerp(color, color * fogged.a + fogged.rgb, fog.sky_affect);
}

// Equirectangular lookup.
float2 panorama_uv(float3 direction) {
  return float2(atan2(direction.z, direction.x) / two_pi + 0.5, acos(clamp(direction.y, -1.0, 1.0)) / pi);
}

float3 physical_sky(float3 direction, float2 pixel) {
  const atmosphere_data atmosphere = push.frame->atmosphere;
  SamplerState lut_sampler = samplers[push.clamp_sampler_index];

  const float view_height = atmosphere_view_height(atmosphere, push.frame->camera_position.y);
  const float3 origin = float3(0.0, view_height, 0.0);
  const float3 to_sun = atmosphere.sun_direction.xyz;
  const float ground = ray_sphere(origin, direction, atmosphere.planet_radius);
  const bool hits_ground = ground > 0.0;

  // The angle to the sun around the horizon; straight up or down it is undefined, and any value works.
  const float2 horizontal = direction.xz;
  const float2 sun_horizontal = to_sun.xz;
  const bool has_azimuth = dot(horizontal, horizontal) > 1e-10 && dot(sun_horizontal, sun_horizontal) > 1e-10;
  const float cos_light_view = has_azimuth ? dot(normalize(horizontal), normalize(sun_horizontal)) : 1.0;

  const float2 uv = sky_view_uv(atmosphere, view_height, direction.y, cos_light_view, hits_ground);
  const float3 sun_illuminance = atmosphere.sun_illuminance.rgb;

  float3 color = textures[atmosphere.sky_view_index].SampleLevel(lut_sampler, uv, 0.0).rgb * sun_illuminance;

  if (hits_ground) {
    const float3 normal = normalize(origin + direction * ground);
    const float3 sun = atmosphere_transmittance(atmosphere, push.clamp_sampler_index, atmosphere.planet_radius, dot(normal, to_sun));

    color += atmosphere.ground_albedo.rgb / pi * sun_illuminance * sun * saturate(dot(normal, to_sun));
  } else {
    const float3 transmittance = atmosphere_transmittance(atmosphere, push.clamp_sampler_index, view_height, direction.y);
    const float cos_disk = atmosphere.sun_illuminance.w;
    const float cos_sun = dot(direction, to_sun);

    if (cos_sun > cos_disk) {
      // Radiance is illuminance over the disk's solid angle; the edge darkens as the sun's limb does.
      const float solid_angle = two_pi * (1.0 - cos_disk);
      const float radius = sqrt(max(1.0 - cos_sun * cos_sun, 0.0)) / sqrt(max(1.0 - cos_disk * cos_disk, 1e-12));
      const float limb = 1.0 - 0.6 * (1.0 - sqrt(saturate(1.0 - radius * radius)));

      color += transmittance * sun_illuminance / solid_angle * limb;
    }

    if (atmosphere.night_sky_index != 0xFFFFFFFFu) {
      color += transmittance * textures[atmosphere.night_sky_index].SampleLevel(samplers[push.sampler_index], panorama_uv(direction), 0.0).rgb;
    }
  }

  color *= push.environment_intensity;

  if ((atmosphere.flags & atmosphere_debanding) != 0u) {
    const float noise = frac(52.9829189 * frac(dot(pixel, float2(0.06711056, 0.00583715))));

    color *= 1.0 + (noise - 0.5) * (2.0 / 255.0);
  }

  return color;
}

[shader("fragment")]
fragment_output fragment_main(fragment_input input) {
  fragment_output output;

  if (push.sky == sky_background) {
    // A transparent background stays empty, for whatever is composited behind the camera.
    output.color = push.background.a > 0.0 ? float4(apply_sky_fog(push.background.rgb, input.sv_position.xy), push.background.a) : push.background;

    return output;
  }

  // Reconstruct the world-space view ray for this pixel from the far-plane clip position.
  float4 world = mul(push.inverse_view_projection, float4(input.clip, 1.0, 1.0));
  world /= world.w;

  const float3 direction = normalize(world.xyz - push.frame->camera_position.xyz);

  float3 color;

  if (push.sky == sky_physical) {
    color = physical_sky(direction, input.sv_position.xy);
  } else {
    color = textures[push.environment_index].SampleLevel(samplers[push.sampler_index], panorama_uv(direction), 0.0).rgb * push.environment_intensity;
  }

  output.color = float4(apply_sky_fog(color, input.sv_position.xy), 1.0);

  return output;
}
