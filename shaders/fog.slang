// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef FOG_SLANG_
#define FOG_SLANG_

#include <frame_data.slang>

// The volumetric fog grid's slices: slice t in [0, 1] lies length * t^detail_spread in front of the camera.
float fog_slice_depth(volumetric_fog_data fog, float t) {
  return fog.length * pow(t, fog.detail_spread);
}

float fog_slice_coordinate(volumetric_fog_data fog, float depth) {
  return pow(saturate(depth / fog.length), 1.0 / fog.detail_spread);
}

// The fog between the camera and a point, from the integrated volume: rgb is the light it adds, a how much of the point's own light gets through.
// Texel z holds the fog up to its slice's far edge; in front of the first edge the fog thins out to nothing at the camera.
float4 sample_volumetric_fog(frame_data frame, float2 screen_uv, float depth) {
  const volumetric_fog_data fog = frame.volumetric_fog;
  const float slices = fog_slice_coordinate(fog, depth) * float(fog.volume_depth);
  const float w = (slices - 0.5) / float(fog.volume_depth);
  const float4 integrated = volumes[fog.integrated_index].SampleLevel(samplers[fog.sampler_index], float3(screen_uv, w), 0.0);

  return lerp(float4(0.0, 0.0, 0.0, 1.0), integrated, saturate(slices));
}

// The fog in front of a rasterized fragment, from its SV_Position; no fog when the view has none.
float4 volumetric_fog_at(frame_data frame, float4 sv_position) {
  if (frame.volumetric_fog.integrated_index == 0xFFFFFFFFu) {
    return float4(0.0, 0.0, 0.0, 1.0);
  }

  const float2 screen_uv = sv_position.xy / frame.render_target_size;

  return sample_volumetric_fog(frame, screen_uv, linear_view_depth(frame, sv_position.z));
}

// Fogs a fragment that blends over what is behind it, or covers it.
float3 apply_fog(frame_data frame, float3 color, float4 sv_position) {
  const float4 fog = volumetric_fog_at(frame, sv_position);

  return color * fog.a + fog.rgb;
}

// Fogs a fragment added onto what is behind it: the fog in front already lit the pixel once, so it only dims the added light.
float3 apply_fog_additive(frame_data frame, float3 color, float4 sv_position) {
  return color * volumetric_fog_at(frame, sv_position).a;
}

#endif // FOG_SLANG_
