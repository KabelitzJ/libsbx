// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef FRAME_DATA_SLANG_
#define FRAME_DATA_SLANG_

#include <common.slang>
#include <descriptors.slang>
#include <atmosphere.slang>

static const uint shadow_cascade_count = 4;

static const uint material_max_params = 8;
static const uint material_max_textures = 16;

struct vertex {
  float3 position;
  float3 normal;
  float2 uv0;
  float4 tangent;
  float4 color;
  float2 uv1;
}; // struct vertex

// Mirrors render_packet.hpp's transform_data. color multiplies the vertex colour in the engine's
// shaders (white unless instanced); custom_data is a material's own per-instance data.
struct transform_data {
  float4x4 model;
  float4x4 normal;
  float4 color;
  float4 custom_data;
}; // struct transform_data

// An instance's LOD crossfade. frustum_cull keeps it in a culled transform's normal[3][3], which the normal transform never reads (w = 0); a source transform has 1 there.
float lod_fade_of(transform_data instance) {
  return instance.normal[3][3];
}

// Screen-door dither for a level crossfading with its neighbour: 1 = drawn whole; [0, 1) = the level fading in, kept where the dither is below it;
// (1, 2] = the level fading out, kept where the dither reaches fade - 1. The two halves of one fade cover every pixel exactly once, in every pass.
void apply_lod_fade(float fade, float4 sv_position) {
  if (fade == 1.0) {
    return;
  }

  float noise = frac(52.9829189 * frac(dot(sv_position.xy, float2(0.06711056, 0.00583715))));
  bool keep = fade > 1.0 ? noise >= fade - 1.0 : noise < fade;

  if (!keep) {
    discard;
  }
}

// A tangent-space normal from a sampled normal map. Only red and green are read: BC5 stores nothing else, and for RGBA8 maps the rebuilt z matches the stored one.
float3 unpack_tangent_normal(float4 texel) {
  float2 xy = texel.rg * 2.0 - 1.0;

  return float3(xy, sqrt(saturate(1.0 - dot(xy, xy))));
}

enum class material_flags : uint {
  none = 0,
  alpha_masked = 1 << 0,
  receives_shadow = 1 << 1,
  use_vertex_color = 1 << 2,
  // A texture slot sampled with the second coordinate set instead of the first.
  albedo_uv1 = 1 << 3,
  normal_uv1 = 1 << 4,
  metallic_roughness_uv1 = 1 << 5,
  occlusion_uv1 = 1 << 6,
  emissive_uv1 = 1 << 7,
  // A double sided surface keeps its interpolated normal on the back face.
  keep_back_face_normals = 1 << 8
}; // enum material_flags

struct material_data {
  float4 base_color_factor;
  float4 emissive_factor;
  uint albedo_index;
  uint normal_index;
  uint metallic_roughness_index;
  uint occlusion_index;
  uint emissive_index;
  float metallic_factor;
  float roughness_factor;
  float alpha_cutoff;
  uint flags;
  float normal_scale;
  float occlusion_strength;
  float emissive_strength;
  float ior;
  float2 uv0_tiling;
  float2 uv0_offset;
  float2 uv1_tiling;
  float2 uv1_offset;
  float specular_strength;
  float4 generic_params[material_max_params];
  uint generic_textures[material_max_textures];
}; // struct material_data

// The material's UV0 tiling and offset, applied to a first-set texture coordinate.
float2 apply_uv_transform(material_data material, float2 uv) {
  return uv * material.uv0_tiling + material.uv0_offset;
}

// The same for the second texture coordinate set.
float2 apply_uv1_transform(material_data material, float2 uv) {
  return uv * material.uv1_tiling + material.uv1_offset;
}

// The coordinates a texture slot samples with: the second set, with its own tiling and offset, when the material's flag for the slot is set, the first set otherwise.
float2 material_uv(material_data material, material_flags uv1_flag, float2 uv0, float2 uv1) {
  return (material.flags & uv1_flag) != 0u ? apply_uv1_transform(material, uv1) : apply_uv_transform(material, uv0);
}

void apply_alpha_cutout(material_data material, float2 uv0, float2 uv1, uint sampler_index) {
  float2 transformed_uv = material_uv(material, material_flags::albedo_uv1, uv0, uv1);
  float alpha = material.base_color_factor.a * textures[material.albedo_index].Sample(samplers[sampler_index], transformed_uv).a;
  uint is_alpha_masked = (material.flags & material_flags::alpha_masked) != 0u;

  clip(is_alpha_masked * (alpha - material.alpha_cutoff));
}

enum class light_type : uint {
  directional = 0,
  point = 1,
  spot = 2
}; // enum light_type

struct light_data {
  float4 color;
  float4 position;
  float4 direction;
  light_type type;
  float inner_cos;
  float outer_cos;
  uint shadow_index; // into frame_data.local_shadow_views, 0xFFFFFFFF: no shadow
}; // struct light_data

// One local light shadow tile; mirrors render_packet.hpp's local_shadow_view.
struct local_shadow_view {
  float4x4 view_projection;
  float4 atlas_rect; // xy: top-left, zw: size, both in atlas uv
  float4 bias;       // x: depth bias, y: normal bias (texels), z: one texel's world size at unit distance
}; // struct local_shadow_view

// One projected decal; mirrors render_packet.hpp's decal_data.
// The decal is the unit cube [-0.5, 0.5]^3 in its own space, projecting along its -Z onto whatever lies inside it.
struct decal_data {
  float4x4 world_to_decal;
  float4 center;  // xyz: world-space box center
  float4 axis_x;  // xyz: world-space half extent along the decal's X; w: normal strength
  float4 axis_y;  // xyz: the same along Y; w: cosine of the angle (surface normal vs +Z) where the angle fade starts
  float4 axis_z;  // xyz: the same along Z, pointing back at the projector; w: cosine of the angle where the decal is gone
  float4 color;   // rgb: albedo tint, a: opacity
  uint albedo_index; // bindless texture, 0xFFFFFFFF: the tint alone
  uint normal_index; // bindless tangent-space normal map, 0xFFFFFFFF: none
  float edge_fade;   // fraction of the box depth faded out at its near and far faces
  uint layer;        // the decal node's layer, tested against the camera's culling mask
}; // struct decal_data

// One baked reflection probe; mirrors render_packet.hpp's probe_data.
// Its box is centered on where it was captured and turns with its node, but ignores the node's scale.
struct probe_data {
  float4x4 world_to_box; // world -> box space: rotation and translation only, so lengths stay in world units
  float4 center;         // xyz: world-space box center (also the capture point), w: blend distance
  float4 axis_x;         // xyz: world-space half extent along the box's X, w: intensity
  float4 axis_y;         // xyz: the same along Y, w: 1 for box projection, 0 for an infinitely distant capture
  float4 axis_z;         // xyz: the same along Z
  float4 extents;        // xyz: half extents in box space
  uint irradiance_index; // bindless cubes
  uint prefiltered_index;
  uint prefiltered_mip_count;
  uint padding;
}; // struct probe_data

// One cluster's slice of frame_data.cluster_indices: its lights, then its decals, then its probes.
struct cluster_range {
  uint offset;
  uint light_count;
  uint decal_count;
  uint probe_count;
}; // struct cluster_range

// Mirrors render_packet.hpp's max_fog_volumes.
static const uint max_fog_volumes = 128u;

// fog_volume_data's shapes; mirror scenes::fog_volume_shape.
static const uint fog_shape_ellipsoid = 0u;
static const uint fog_shape_cone = 1u;
static const uint fog_shape_cylinder = 2u;
static const uint fog_shape_box = 3u;
static const uint fog_shape_world = 4u;

// One fog volume; mirrors render_packet.hpp's fog_volume_data.
struct fog_volume_data {
  float4x4 world_to_volume; // world -> the shape's space, where it fits inside [-1, 1]^3
  float4 bounds_min;        // xyz: world-space bounds, w: density
  float4 bounds_max;        // xyz: world-space bounds, w: height falloff
  float4 albedo;            // rgb: albedo, w: edge fade
  float4 emission;          // rgb: emission, w: world height the height falloff starts at
  uint shape;               // one of the fog_shape_* constants
  uint layer;               // the volume node's layer, tested against the camera's culling mask
  uint2 padding;
}; // struct fog_volume_data

// The view's volumetric fog; mirrors render_view.cpp's volumetric_fog_data.
struct volumetric_fog_data {
  float4 scattering;     // rgb: scattering per world unit (density times albedo), a: extinction per world unit (density)
  float4 emission;       // rgb: light given off per world unit (emission times energy times density)
  float length;          // world units in front of the camera the volume covers
  float detail_spread;   // slice t in [0, 1] lies length * t^detail_spread in front of the camera
  float anisotropy;
  float ambient_inject;
  float sky_affect;
  uint integrated_index; // volumes[], 0xFFFFFFFF: no volumetric fog
  uint volume_depth;     // slices
  uint sampler_index;    // a linear clamping sampler
  fog_volume_data* volumes;
  uint volume_count;
  uint volume_padding;
}; // struct volumetric_fog_data

struct frame_data {
  float4x4 view;
  float4x4 projection;
  float4 camera_position;
  light_data* lights;
  uint light_count;
  uint culling_mask; // the camera's layers: one bit per layer index
  material_data* materials;
  uint irradiance_index;
  uint brdf_lut_index;
  uint prefiltered_index;
  uint prefiltered_mip_count;
  float environment_intensity;
  float ambient_intensity;
  uint directional_light_count;
  float cluster_scale;
  cluster_range* cluster_ranges;
  uint* cluster_indices;
  float cluster_bias;
  float2 cluster_tile_size;
  float4 cascade_splits;
  float4 cascade_depth_bias_per_texel;
  float4 cascade_texel_world_size;
  float4 cascade_spheres[shadow_cascade_count]; // xyz = world center, w = radius
  float4x4 light_view_projections[shadow_cascade_count];
  uint shadow_map_indices[shadow_cascade_count];
  uint shadow_enabled;
  float4 frustum_planes[6];
  uint scene_depth_index;
  float near_plane;
  float far_plane;
  float2 render_target_size;
  uint shadow_sampler_index;
  uint shadow_cascade_debug;
  float shadow_depth_bias;
  float shadow_normal_bias;
  float shadow_penumbra_scale; // tan(half the light's angular diameter): PCSS penumbra radius per unit of blocker distance
  float contact_shadow_length;
  uint ambient_occlusion_index;  // ambient_occlusion_pass's result, 0xFFFFFFFF: off
  uint local_shadow_view_count;
  local_shadow_view* local_shadow_views; // local light shadow tiles: shadow views shadow_cascade_count and up
  uint local_shadow_atlas_index;
  uint local_shadow_padding;
  float lod_projection_scale;       // pixels covered by one world unit at distance 1 from the camera, or at any distance for an orthographic camera
  float lod_error_threshold;        // pixels of simplification error a level may show, camera view
  float shadow_lod_error_threshold; // the same for shadow views
  uint camera_key; // canvases bound to a camera draw only where this matches; 0xFFFFFFFF draws them all
  uint* occlusion_visibility;      // per camera-view instance: 1 if it was visible last frame (see frustum_cull's occlusion modes)
  uint* occlusion_culled_counter;  // instances the late cull found hidden behind the depth pyramid this frame
  uint hiz_index;                  // the depth pyramid, sampled through Load with an explicit mip
  uint hiz_width;
  uint hiz_height;
  uint hiz_mip_count;
  uint occlusion_enabled;
  uint occlusion_padding;
  decal_data* decals;              // sorted by sort order: later ones draw over earlier ones
  uint decal_count;
  uint decal_padding;
  probe_data* probes;              // most important first
  uint probe_count;
  uint probe_padding;
  float4 ambient_color;            // rgb: the ambient light where irradiance_index is unset (the environment's ambient color, or 0 with ambient disabled)
  atmosphere_data atmosphere;      // the physical sky, when the environment's sky mode is physical
  volumetric_fog_data volumetric_fog;
  float4 wind;                     // xyz: unit world direction the wind blows toward, w: speed in metres per second
  float4 wind_gust;                // x: turbulence 0..1, y: gust frequency in hertz, zw: unused
}; // struct frame_data

// Whether the camera draws nodes on layer.
bool is_layer_visible(frame_data frame, uint layer) {
  return (frame.culling_mask & (1u << layer)) != 0u;
}

// An orthographic projection keeps w at 1, so its last element is 1; a perspective one's is 0.
bool is_orthographic(frame_data frame) {
  return frame.projection[3][3] == 1.0;
}

// How far in front of the camera a depth-buffer value lies (non-reversed depth: 0 near, 1 far).
float linear_view_depth(frame_data frame, float raw_depth) {
  if (is_orthographic(frame)) {
    return lerp(frame.near_plane, frame.far_plane, raw_depth);
  }

  return (frame.near_plane * frame.far_plane) / (frame.far_plane - raw_depth * (frame.far_plane - frame.near_plane));
}

// View-space position (camera looks down -z) of the point at ndc, depth in front of the camera.
float3 view_position_at(frame_data frame, float2 ndc, float depth) {
  float2 scaled = is_orthographic(frame) ? ndc : ndc * depth;

  return float3(scaled.x / frame.projection[0][0], scaled.y / frame.projection[1][1], -depth);
}

// NDC of a view-space point, without the depth.
float2 view_to_ndc(frame_data frame, float3 view_position) {
  float2 ndc = float2(view_position.x * frame.projection[0][0], view_position.y * frame.projection[1][1]);

  return is_orthographic(frame) ? ndc : ndc / -view_position.z;
}

// The unit vector from a surface toward the eye: toward the camera's position, or straight back along the view for an orthographic camera.
float3 direction_to_camera(frame_data frame, float3 world_position) {
  if (is_orthographic(frame)) {
    return normalize(mul(transpose((float3x3)frame.view), float3(0.0, 0.0, 1.0)));
  }

  return normalize(frame.camera_position.xyz - world_position);
}

// The view-projection of shadow view `view`: 0 to shadow_cascade_count - 1 are the sun's cascades, the rest local light shadow tiles.
// A depth vertex shader's push.cascade_index is a shadow view index; use this rather than indexing light_view_projections, which only holds the cascades.
// The camera clip position of a world position.
// Every vertex stage pair of a depth pre-pass and a color pass that rely on each other for a depth test of equal computes its position through this one function, from the same inputs.
float4 camera_clip_position(frame_data frame, float4 world_position) {
  return mul(frame.projection, mul(frame.view, world_position));
}

float4x4 shadow_view_projection(frame_data frame, uint view) {
  return view < shadow_cascade_count ? frame.light_view_projections[view] : frame.local_shadow_views[view - shadow_cascade_count].view_projection;
}

#endif // FRAME_DATA_SLANG_
