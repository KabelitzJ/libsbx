// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz

#include <common.slang>
#include <descriptors.slang>
#include <frame_data.slang>
#include <lighting.slang>
#include <fog.slang>

// volumetric_fog_pass, over a froxel grid covering the view out to the fog's length:
//   light_main:     each froxel's density (the environment's plus every fog volume reaching it, culled per workgroup) and in-scattered light (sun with its cascades, clustered point and spot lights with their shadows, ambient) and extinction, blended with last frame's reprojected result.
//   filter_main:    a 3x3x3 blur of that.
//   integrate_main: front to back along each column, the light the fog adds and the share that gets through, up to each slice's far edge.

// Mirrors volumetric_fog_pass.cpp's volumetric_fog_push.
struct push_data {
  float4x4 previous_view_projection;
  float4 jitter;     // xyz: where in each froxel this frame samples, in [0, 1); w: how much of last frame's result to keep, 0 without one
  frame_data* frame;
  uint input_index;  // volumes[]: light_main's history, the volume filter_main and integrate_main read
  uint output_index; // storage_volumes[]
}; // struct push_data

[[vk::push_constant]] ConstantBuffer<push_data> push;

struct compute_input {
  uint3 id : SV_DispatchThreadID;
  uint3 group_id : SV_GroupID;
  uint group_index : SV_GroupIndex;
}; // struct compute_input

// The fog volumes that can reach one light_main workgroup's froxels, gathered by the whole group before any froxel is lit.
groupshared uint group_volumes[max_fog_volumes];
groupshared uint group_volume_count;
// The world-space bounds of the workgroup's froxels, from thread 0.
groupshared float3 group_block_min;
groupshared float3 group_block_max;

// Henyey-Greenstein: g above 0 scatters forward, along the light's travel.
float henyey_greenstein(float cos_theta, float g) {
  const float g2 = g * g;

  return (1.0 - g2) / (4.0 * pi * pow(max(1.0 + g2 - 2.0 * g * cos_theta, 1e-4), 1.5));
}

uint3 volume_size() {
  uint width, height, depth;
  storage_volumes[push.output_index].GetDimensions(width, height, depth);

  return uint3(width, height, depth);
}

// Half the diagonal of froxel id, in world units: across and down from the projection at the froxel's depth, along the view from its slice's thickness.
float froxel_radius(frame_data frame, uint3 id, uint3 size) {
  const volumetric_fog_data fog = frame.volumetric_fog;
  const float near_depth = fog_slice_depth(fog, float(id.z) / float(size.z));
  const float far_depth = fog_slice_depth(fog, float(id.z + 1u) / float(size.z));
  const float depth_scale = is_orthographic(frame) ? 1.0 : 0.5 * (near_depth + far_depth);
  const float width = 2.0 * depth_scale / (abs(frame.projection[0][0]) * float(size.x));
  const float height = 2.0 * depth_scale / (abs(frame.projection[1][1]) * float(size.y));

  return 0.5 * length(float3(width, height, far_depth - near_depth));
}

// The world position at a point of the grid, uvw in [0, 1]^3.
float3 froxel_world_position(frame_data frame, float3 uvw, out float view_z) {
  const float3 view_position = view_position_at(frame, uvw.xy * 2.0 - 1.0, fog_slice_depth(frame.volumetric_fog, uvw.z));

  view_z = view_position.z;

  return frame.camera_position.xyz + mul(transpose((float3x3)frame.view), view_position);
}

// The world-space bounds of the froxels from first up to last (exclusive): the frustum piece they cover is convex, so its eight corners bound it.
void froxel_block_bounds(frame_data frame, uint3 first, uint3 last, uint3 size, out float3 bounds_min, out float3 bounds_max) {
  bounds_min = float3(1e30, 1e30, 1e30);
  bounds_max = float3(-1e30, -1e30, -1e30);

  for (uint corner = 0u; corner < 8u; ++corner) {
    const uint3 index = uint3((corner & 1u) != 0u ? last.x : first.x, (corner & 2u) != 0u ? last.y : first.y, (corner & 4u) != 0u ? last.z : first.z);

    float view_z;
    const float3 position = froxel_world_position(frame, float3(index) / float3(size), view_z);

    bounds_min = min(bounds_min, position);
    bounds_max = max(bounds_max, position);
  }
}

// How much of a fog volume's density reaches position: 0 outside its shape, rising to 1 over the edge fade inward from its surface.
float fog_volume_amount(fog_volume_data volume, float3 position) {
  if (volume.shape == fog_shape_world) {
    return 1.0;
  }

  const float3 local = mul(volume.world_to_volume, float4(position, 1.0)).xyz;

  // 1 at the shape's core, 0 on its surface, below 0 outside.
  float inside;

  if (volume.shape == fog_shape_ellipsoid) {
    inside = 1.0 - length(local);
  } else if (volume.shape == fog_shape_cone) {
    inside = min(1.0 - abs(local.y), 0.5 * (1.0 - local.y) - length(local.xz));
  } else if (volume.shape == fog_shape_cylinder) {
    inside = min(1.0 - abs(local.y), 1.0 - length(local.xz));
  } else {
    inside = 1.0 - max(abs(local.x), max(abs(local.y), abs(local.z)));
  }

  if (inside <= 0.0) {
    return 0.0;
  }

  const float edge_fade = volume.albedo.w;

  return edge_fade > 0.0 ? smoothstep(0.0, edge_fade, inside) : 1.0;
}

// A froxel is far wider than a shadow texel, so one bilinear comparison replaces the surface PCSS filter and cascade blend.
float fog_sun_shadow(frame_data frame, float3 world_position) {
  const cascade_select info = select_cascade(frame, world_position);

  if (!info.valid) {
    return 1.0;
  }

  const shadow_receiver receiver = project_shadow_receiver(frame, info.cascade, world_position, float3(0.0, 0.0, 0.0), 0.0, 0.0);

  if (!receiver.valid) {
    return 1.0;
  }

  Texture2D shadow_map = textures[NonUniformResourceIndex(frame.shadow_map_indices[info.cascade])];

  const float depth_bias = frame.cascade_depth_bias_per_texel[info.cascade] * frame.shadow_depth_bias;
  const float shadow = shadow_map.SampleCmpLevelZero(comparison_samplers[frame.shadow_sampler_index], receiver.uv, receiver.depth - depth_bias);

  return lerp(shadow, 1.0, shadow_distance_fade(frame, world_position));
}

[shader("compute")]
[numthreads(4, 4, 4)]
void light_main(compute_input input) {
  const uint3 size = volume_size();
  const frame_data frame = *push.frame;
  const volumetric_fog_data fog = frame.volumetric_fog;

  // Every thread takes part in gathering the group's volumes, so none may return before the second barrier.
  if (input.group_index == 0u) {
    group_volume_count = 0u;

    if (fog.volume_count > 0u) {
      const uint3 first = input.group_id * 4u;

      float3 block_min, block_max;
      froxel_block_bounds(frame, first, min(first + 4u, size), size, block_min, block_max);

      group_block_min = block_min;
      group_block_max = block_max;
    }
  }

  GroupMemoryBarrierWithGroupSync();

  for (uint v = input.group_index; v < fog.volume_count; v += 64u) {
    const fog_volume_data volume = fog.volumes[v];

    if (is_layer_visible(frame, volume.layer) && all(volume.bounds_min.xyz <= group_block_max) && all(volume.bounds_max.xyz >= group_block_min)) {
      uint slot;
      InterlockedAdd(group_volume_count, 1u, slot);
      group_volumes[slot] = v;
    }
  }

  GroupMemoryBarrierWithGroupSync();

  if (any(input.id >= size)) {
    return;
  }

  // With history, each froxel offsets the frame's jitter by its own amount, so neighbors sample different points and the volume doesn't shift in lockstep.
  float3 jitter = push.jitter.xyz;

  if (push.jitter.w > 0.0) {
    const float2 cell = float2(input.id.xy) + float(input.id.z) * float2(5.588238, 3.247511);
    jitter = frac(jitter + float3(interleaved_gradient_noise(cell), interleaved_gradient_noise(cell + 17.0), interleaved_gradient_noise(cell + 41.0)));
  }

  const float3 uvw = (float3(input.id) + jitter) / float3(size);

  float view_z;
  const float3 position = froxel_world_position(frame, uvw, view_z);

  // From the projection, not from position - camera: a sample in the first slice can lie closer to the camera than float precision resolves, and normalizing that difference gives NaN.
  const float3 view_ray = is_orthographic(frame) ? float3(0.0, 0.0, -1.0) : view_position_at(frame, uvw.xy * 2.0 - 1.0, 1.0);
  const float3 view_direction = normalize(mul(transpose((float3x3)frame.view), view_ray));
  const float noise = interleaved_gradient_noise(float2(input.id.xy) + float(input.id.z) * float2(7.0, 13.0));

  float density = fog.scattering.a;
  float3 scattering = fog.scattering.rgb;
  float3 emission = fog.emission.rgb;

  for (uint g = 0u; g < group_volume_count; ++g) {
    const fog_volume_data volume = fog.volumes[group_volumes[g]];
    const float amount = fog_volume_amount(volume, position);

    if (amount <= 0.0) {
      continue;
    }

    const float height_fade = exp(-volume.bounds_max.w * max(position.y - volume.emission.w, 0.0));
    const float volume_density = volume.bounds_min.w * amount * height_fade;

    density += volume_density;
    scattering += volume.albedo.rgb * volume_density;
    emission += volume.emission.rgb * volume_density;
  }

  // Negative volumes carve fog out, down to none.
  density = max(density, 0.0);
  scattering = max(scattering, 0.0);
  emission = max(emission, 0.0);

  float3 light = float3(0.0, 0.0, 0.0);

  // Without anything to scatter it, light can be skipped.
  if (any(scattering > 0.0)) {
    for (uint i = 0u; i < frame.directional_light_count; ++i) {
      const light_data directional = frame.lights[i];
      const float3 l = normalize(-directional.direction.xyz);

      float3 radiance = directional.color.rgb * directional.color.a;

      if (i == 0u) {
        radiance *= sun_transmittance(frame.atmosphere, fog.sampler_index, position, l);

        if (frame.shadow_enabled != 0u) {
          radiance *= fog_sun_shadow(frame, position);
        }
      }

      light += radiance * henyey_greenstein(dot(view_direction, l), fog.anisotropy);
    }

    const float2 pixel = (float2(input.id.xy) + 0.5) / float2(size.xy) * frame.render_target_size;

    // A froxel can't resolve a light closer than its own size: past that, inverse-square falloff would make one sample point's distance to the light decide the whole froxel.
    const float radius = froxel_radius(frame, input.id, size);
    const cluster_range cluster = cluster_at(frame, pixel, view_z);

    for (uint c = 0u; c < cluster.light_count; ++c) {
      const light_data nearby = frame.lights[frame.cluster_indices[cluster.offset + c]];

      const float3 to_light = nearby.position.xyz - position;
      const float distance = length(to_light);
      const float3 l = to_light / max(distance, 0.0001);

      const float falloff = saturate(1.0 - pow(distance / max(nearby.position.w, 0.0001), 4.0));
      float attenuation = (falloff * falloff) / max(distance * distance, radius * radius);

      if (nearby.type == light_type::spot) {
        const float cos_angle = dot(-l, normalize(nearby.direction.xyz));

        attenuation *= saturate((cos_angle - nearby.outer_cos) / max(nearby.inner_cos - nearby.outer_cos, 0.0001));
      }

      if (nearby.shadow_index != 0xFFFFFFFFu && attenuation > 0.0) {
        attenuation *= calculate_local_shadow(frame, nearby, position, l, noise);
      }

      light += nearby.color.rgb * nearby.color.a * attenuation * henyey_greenstein(dot(view_direction, l), fog.anisotropy);
    }

    // Ambient light arrives from every direction, so the phase function integrates to 1; irradiance over pi is the average radiance.
    if (fog.ambient_inject > 0.0) {
      float3 irradiance = frame.ambient_color.rgb;

      if (frame.irradiance_index != 0xFFFFFFFFu) {
        SamplerState sampler = samplers[fog.sampler_index];

        irradiance = 0.5 * (cubes[frame.irradiance_index].SampleLevel(sampler, float3(0.0, 1.0, 0.0), 0.0).rgb + cubes[frame.irradiance_index].SampleLevel(sampler, float3(0.0, -1.0, 0.0), 0.0).rgb);
      }

      light += irradiance / pi * frame.ambient_intensity * fog.ambient_inject;
    }
  }

  float4 result = float4(scattering * light + emission, density);

  // Last frame's result where this froxel's center was then, if it was inside the grid.
  if (push.jitter.w > 0.0) {
    float center_view_z;
    const float3 center = froxel_world_position(frame, (float3(input.id) + 0.5) / float3(size), center_view_z);
    const float4 clip = mul(push.previous_view_projection, float4(center, 1.0));

    if (clip.w > 0.0) {
      const float3 ndc = clip.xyz / clip.w;
      const float depth = is_orthographic(frame) ? lerp(frame.near_plane, frame.far_plane, ndc.z) : clip.w;
      const float3 uvw = float3(ndc.xy * 0.5 + 0.5, fog_slice_coordinate(fog, depth));

      if (all(uvw.xy >= 0.0) && all(uvw.xy <= 1.0) && depth <= fog.length) {
        const float4 history = volumes[push.input_index].SampleLevel(samplers[fog.sampler_index], uvw, 0.0);

        result = lerp(result, history, push.jitter.w);
      }
    }
  }

  // A NaN or infinity would live on in the history and spread through reprojection and the filter.
  if (any(isnan(result)) || any(isinf(result))) {
    result = float4(0.0, 0.0, 0.0, density);
  }

  storage_volumes[push.output_index][input.id] = result;
}

[shader("compute")]
[numthreads(4, 4, 4)]
void filter_main(compute_input input) {
  const uint3 size = volume_size();

  if (any(input.id >= size)) {
    return;
  }

  float4 sum = float4(0.0, 0.0, 0.0, 0.0);
  float total = 0.0;

  // Weights 1, 2, 1 along each axis.
  for (int z = -1; z <= 1; ++z) {
    for (int y = -1; y <= 1; ++y) {
      for (int x = -1; x <= 1; ++x) {
        const int3 coordinate = clamp(int3(input.id) + int3(x, y, z), int3(0, 0, 0), int3(size) - 1);
        const float weight = float((2 - abs(x)) * (2 - abs(y)) * (2 - abs(z)));

        sum += volumes[push.input_index].Load(int4(coordinate, 0)) * weight;
        total += weight;
      }
    }
  }

  storage_volumes[push.output_index][input.id] = sum / total;
}

[shader("compute")]
[numthreads(8, 8, 1)]
void integrate_main(compute_input input) {
  const uint3 size = volume_size();

  if (any(input.id.xy >= size.xy)) {
    return;
  }

  const frame_data frame = *push.frame;
  const volumetric_fog_data fog = frame.volumetric_fog;

  // World units along this column's ray per unit of view depth.
  const float2 ndc = (float2(input.id.xy) + 0.5) / float2(size.xy) * 2.0 - 1.0;
  const float ray_scale = is_orthographic(frame) ? 1.0 : length(view_position_at(frame, ndc, 1.0));

  float3 scattered = float3(0.0, 0.0, 0.0);
  float transmittance = 1.0;
  float near_depth = 0.0;

  for (uint z = 0u; z < size.z; ++z) {
    const float far_depth = fog_slice_depth(fog, float(z + 1u) / float(size.z));
    const float thickness = (far_depth - near_depth) * ray_scale;
    const float4 froxel = volumes[push.input_index].Load(int4(int3(input.id.xy, z), 0));
    const float extinction = froxel.a;
    const float step_transmittance = exp(-extinction * thickness);

    // The slice's in-scattering, integrated over its own extinction.
    const float3 slice = extinction > 1e-6 ? (froxel.rgb - froxel.rgb * step_transmittance) / extinction : froxel.rgb * thickness;

    scattered += transmittance * slice;
    transmittance *= step_transmittance;

    storage_volumes[push.output_index][uint3(input.id.xy, z)] = float4(scattered, transmittance);

    near_depth = far_depth;
  }
}
