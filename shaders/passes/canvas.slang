// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz

#include <descriptors.slang>
#include <frame_data.slang>
#include <fog.slang>

struct canvas_vertex {
  float4 position;
  float4 color;
  float2 uv;
  uint texture_index;
  uint filter; // world quads: a layer index, or camera_filter_bit with the key of the only camera that draws it; billboard_filter_bit marks a quad facing each view's camera
  float4 clip_rect; // a billboard's pivot instead, since world quads are never clipped
}; // struct canvas_vertex

static const uint camera_filter_bit = 0x80000000u;
static const uint billboard_filter_bit = 0x40000000u;
static const uint bold_glyph_bit = 0x80000000u; // in a glyph's texture_index: thicken by moving the distance field's edge outward
static const float bold_edge_shift = 0.1;
static const uint all_cameras_key = 0xFFFFFFFFu;

// frame is only set for world quads.
struct push_data {
  canvas_vertex* vertices;
  uint sampler_index;
  frame_data* frame;
}; // struct push_data

[[vk::push_constant]] ConstantBuffer<push_data> push;

struct vertex_input {
  uint vertex_id : SV_VertexID;
}; // struct vertex_input

struct vertex_output {
  [[vk::location(0)]] float4 color : TEXCOORD0;
  [[vk::location(1)]] float2 uv : TEXCOORD1;
  [[vk::location(2)]] nointerpolation uint texture_index : TEXTURE_INDEX;
  [[vk::location(3)]] nointerpolation float4 clip_rect : TEXCOORD2;
  float4 sv_position : SV_Position;
}; // struct vertex_output

struct fragment_input {
  [[vk::location(0)]] float4 color : TEXCOORD0;
  [[vk::location(1)]] float2 uv : TEXCOORD1;
  [[vk::location(2)]] nointerpolation uint texture_index : TEXTURE_INDEX;
  [[vk::location(3)]] nointerpolation float4 clip_rect : TEXCOORD2;
  float4 sv_position : SV_Position;
}; // struct fragment_input

struct fragment_output {
  float4 color : SV_Target0;
}; // struct fragment_output

[shader("vertex")]
vertex_output vertex_main(vertex_input input) {
  canvas_vertex vertex = push.vertices[input.vertex_id];

  vertex_output output;

  output.color = vertex.color;
  output.uv = vertex.uv;
  output.texture_index = vertex.texture_index;
  output.clip_rect = vertex.clip_rect;
  output.sv_position = vertex.position;

  return output;
}

bool is_drawn_in_view(frame_data frame, uint filter) {
  if ((filter & camera_filter_bit) == 0u) {
    return is_layer_visible(frame, filter & ~billboard_filter_bit);
  }

  return frame.camera_key == all_cameras_key || (filter & ~camera_filter_bit) == frame.camera_key;
}

// World quads hold world positions, projected through each view's own camera; a billboard holds its offset from the pivot along the camera's right, up and back axes.
[shader("vertex")]
vertex_output vertex_main_world(vertex_input input) {
  canvas_vertex vertex = push.vertices[input.vertex_id];
  frame_data frame = *push.frame;

  float4 position = vertex.position;

  // Only layer-filtered quads can be billboards: a camera key may have the billboard bit set.
  if ((vertex.filter & camera_filter_bit) == 0u && (vertex.filter & billboard_filter_bit) != 0u) {
    const float3 right = frame.view[0].xyz;
    const float3 up = frame.view[1].xyz;
    const float3 back = frame.view[2].xyz;

    position = float4(vertex.clip_rect.xyz + right * position.x + up * position.y + back * position.z, 1.0);
  }

  vertex_output output;

  output.color = vertex.color;
  output.uv = vertex.uv;
  output.texture_index = vertex.texture_index;
  output.clip_rect = float4(-1e30, -1e30, 1e30, 1e30);
  output.sv_position = is_drawn_in_view(frame, vertex.filter) ? mul(frame.projection, mul(frame.view, position)) : float4(2.0, 2.0, 2.0, 1.0);

  return output;
}

bool clipped(fragment_input input) {
  return input.sv_position.x < input.clip_rect.x || input.sv_position.x > input.clip_rect.z ||
         input.sv_position.y < input.clip_rect.y || input.sv_position.y > input.clip_rect.w;
}

float4 image_color(fragment_input input) {
  if (clipped(input)) {
    discard;
  }

  return input.color * textures[input.texture_index].Sample(samplers[push.sampler_index], input.uv);
}

float4 text_color(fragment_input input) {
  if (clipped(input)) {
    discard;
  }

  // Always mip 0 (font atlases are uploaded without mips anyway -- asset_residency's
  // pending_texture_upload::mipmapped): a distance field can't be averaged -- a thin stem's (l, i)
  // peak distance, averaged with the background around it, drops under the 0.5 edge and the stroke
  // vanishes.
  //
  // Instead, 2x2 samples across the pixel's footprint in the atlas, coverage averaged: small text
  // shrinks the atlas several times over, so one sample per pixel either hits a thin stem or misses
  // it depending on where the glyph falls -- strokes flickered in and out. Averaged, a stem thinner
  // than a pixel still gives it partial coverage. Each sample covers half a pixel, so its edge
  // softening is half the pixel's distance change.
  float2 dx = ddx(input.uv) * 0.25;
  float2 dy = ddy(input.uv) * 0.25;

  uint texture_index = input.texture_index & ~bold_glyph_bit;
  float edge = (input.texture_index & bold_glyph_bit) != 0u ? 0.5 - bold_edge_shift : 0.5;

  float center = textures[texture_index].SampleLevel(samplers[push.sampler_index], input.uv, 0.0).r;
  float width = fwidth(center) * 0.5;

  float alpha = 0.0;

  [unroll]
  for (int i = 0; i < 4; ++i) {
    float2 offset = ((i & 1) != 0 ? dx : -dx) + ((i & 2) != 0 ? dy : -dy);
    float distance = textures[texture_index].SampleLevel(samplers[push.sampler_index], input.uv + offset, 0.0).r;

    alpha += smoothstep(edge - width, edge + width, distance) * 0.25;
  }

  return float4(input.color.rgb, input.color.a * alpha);
}

[shader("fragment")]
fragment_output fragment_main(fragment_input input) {
  fragment_output output;
  output.color = image_color(input);

  return output;
}

[shader("fragment")]
fragment_output fragment_main_text(fragment_input input) {
  fragment_output output;
  output.color = text_color(input);

  return output;
}

// World quads sit in the scene, behind its fog.
fragment_output fogged_output(float4 color, float4 sv_position) {
  fragment_output output;
  output.color = float4(apply_fog(*push.frame, color.rgb, sv_position), color.a);

  return output;
}

[shader("fragment")]
fragment_output fragment_main_world(fragment_input input) {
  return fogged_output(image_color(input), input.sv_position);
}

[shader("fragment")]
fragment_output fragment_main_text_world(fragment_input input) {
  return fogged_output(text_color(input), input.sv_position);
}
