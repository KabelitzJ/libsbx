// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz

#include <common.slang>
#include <descriptors.slang>

struct vertex_output {
  [[vk::location(0)]] float2 clip : TEXCOORD;
  float4 sv_position : SV_Position;
}; // struct vertex_output

struct fragment_input {
  [[vk::location(0)]] float2 clip : TEXCOORD;
}; // struct fragment_input

struct fragment_output {
  float4 color : SV_Target0;
}; // struct fragment_output

struct push_data {
  float4x4 inverse_view_projection;
  float4 camera_position;
  uint environment_index;
  uint sampler_index;
  float environment_intensity;
  uint uses_environment;
  float4 background;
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

[shader("fragment")]
fragment_output fragment_main(fragment_input input) {
  fragment_output output;

  if (push.uses_environment == 0u) {
    output.color = push.background;

    return output;
  }

  // Reconstruct the world-space view ray for this pixel from the far-plane clip position.
  float4 world = mul(push.inverse_view_projection, float4(input.clip, 1.0, 1.0));
  world /= world.w;

  float3 direction = normalize(world.xyz - push.camera_position.xyz);

  // Equirectangular lookup.
  const float u = atan2(direction.z, direction.x) / (two_pi) + 0.5;
  const float v = acos(clamp(direction.y, -1.0, 1.0)) / pi;

  float3 color = textures[push.environment_index].SampleLevel(samplers[push.sampler_index], float2(u, v), 0.0).rgb * push.environment_intensity;

  output.color = float4(color, 1.0);

  return output;
}
