// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <pbr/geometry_common.slang>
// Before the properties struct, whose attributes it declares; Slang resolves the stub load_properties against the struct declared below.
#include <material_properties.slang>

// The engine's impostor surface shader, used by the material the engine builds from a mesh's impostor import settings (mesh_import_options::impostor_color_atlas and the settings after it).
// The engine draws it as one unit quad per instance, in the instances the mesh's last level hands over.
//
// The atlas holds N x N views of the mesh over its upper hemisphere, laid out hemi-octahedrally: a view direction maps to a cell, and the three nearest cells are blended.
// The color atlas has the albedo in rgb and the coverage in alpha.
// The normal atlas has the object space normal, octahedral in rg, and a leaf mask in b.
// The normal atlas is sampled as linear data and may not be compressed to two channels.
//
// The shadow views draw the same quad turned to the sun, so a far tree casts the shadow of its own silhouette.

struct properties {
  [Property("_ColorAtlas", "Color Atlas")] Texture2D color_atlas;
  [Property("_NormalAtlas", "Normal Atlas"), Linear] Texture2D normal_atlas;
  // Height of the baked ball's centre above the instance's origin, and its radius, both in metres at scale 1.
  [Property("_CentreHeight", "Centre Height"), Default(5, 0, 0, 0)] float centre_height;
  [Property("_Radius", "Radius"), Default(5, 0, 0, 0)] float radius;
  [Property("_Roughness", "Roughness"), Range(0, 1), Default(0.8, 0, 0, 0)] float roughness;
  // The baked colour already holds the mesh's vertex occlusion, so a mesh that does not multiply it in needs this above 1 to match.
  [Property("_AlbedoScale", "Albedo Scale"), Default(1, 0, 0, 0)] float albedo_scale;
}; // struct properties


static const float cells_per_side = 8.0;

// Opacity above which a texel counts as the tree; the depth and color stages clip with the same value, or masked pixels turn into holes.
static const float coverage_cutoff = 0.42;

float2 hemi_encode(float3 d) {
  d /= dot(abs(d), float3(1.0, 1.0, 1.0));

  return float2(d.x + d.z, d.x - d.z);
}

float3 hemi_decode(float2 e) {
  float2 p = float2(e.x + e.y, e.x - e.y) * 0.5;

  return normalize(float3(p.x, 1.0 - abs(p.x) - abs(p.y), p.y));
}

void view_basis(float3 d, out float3 right, out float3 up) {
  // Looking straight down has no horizontal side to take, so the world X axis stands in.
  float3 side = cross(float3(0.0, 1.0, 0.0), d);
  right = dot(side, side) < 1e-6 ? float3(1.0, 0.0, 0.0) : normalize(side);
  up = cross(d, right);
}

float3 rotate_y(float3 p, float angle) {
  float s = sin(angle);
  float c = cos(angle);

  return float3(c * p.x + s * p.z, p.y, c * p.z - s * p.x);
}

// Where a point of the unit ball falls in the cell baked from direction d.
float2 project_to_cell(float3 p, float2 cell) {
  float3 d = hemi_decode(cell / (cells_per_side - 1.0) * 2.0 - 1.0);
  float3 right;
  float3 up;
  view_basis(d, right, up);

  return float2(dot(p, right), dot(p, up)) * 0.5 + 0.5;
}

struct impostor_vertex_output {
  [[vk::location(0)]] float3 position : POSITION;
  [[vk::location(1)]] float2 uv_a : TEXCOORD0;
  [[vk::location(2)]] float2 uv_b : TEXCOORD1;
  [[vk::location(3)]] float2 uv_c : TEXCOORD2;
  [[vk::location(4)]] nointerpolation float3 weights : WEIGHTS;
  [[vk::location(5)]] nointerpolation float2 base_cell : BASE_CELL;
  [[vk::location(6)]] nointerpolation float upper : UPPER;
  [[vk::location(7)]] nointerpolation float yaw : YAW;
  [[vk::location(8)]] nointerpolation float lod_fade : LOD_FADE;
  float4 sv_position : SV_Position;
}; // struct impostor_vertex_output

struct impostor_fragment_input {
  [[vk::location(0)]] float3 position : POSITION;
  [[vk::location(1)]] float2 uv_a : TEXCOORD0;
  [[vk::location(2)]] float2 uv_b : TEXCOORD1;
  [[vk::location(3)]] float2 uv_c : TEXCOORD2;
  [[vk::location(4)]] nointerpolation float3 weights : WEIGHTS;
  [[vk::location(5)]] nointerpolation float2 base_cell : BASE_CELL;
  [[vk::location(6)]] nointerpolation float upper : UPPER;
  [[vk::location(7)]] nointerpolation float yaw : YAW;
  [[vk::location(8)]] nointerpolation float lod_fade : LOD_FADE;
  float4 sv_position : SV_Position;
  bool is_front_face : SV_IsFrontFace;
}; // struct impostor_fragment_input

// What the depth stages need: the cell coordinates and the placement, no lighting.
struct impostor_depth_vertex_output {
  [[vk::location(0)]] float2 uv_a : TEXCOORD0;
  [[vk::location(1)]] float2 uv_b : TEXCOORD1;
  [[vk::location(2)]] float2 uv_c : TEXCOORD2;
  [[vk::location(3)]] nointerpolation float3 weights : WEIGHTS;
  [[vk::location(4)]] nointerpolation float2 base_cell : BASE_CELL;
  [[vk::location(5)]] nointerpolation float upper : UPPER;
  [[vk::location(6)]] nointerpolation float lod_fade : LOD_FADE;
  float4 sv_position : SV_Position;
}; // struct impostor_depth_vertex_output

struct impostor_depth_fragment_input {
  [[vk::location(0)]] float2 uv_a : TEXCOORD0;
  [[vk::location(1)]] float2 uv_b : TEXCOORD1;
  [[vk::location(2)]] float2 uv_c : TEXCOORD2;
  [[vk::location(3)]] nointerpolation float3 weights : WEIGHTS;
  [[vk::location(4)]] nointerpolation float2 base_cell : BASE_CELL;
  [[vk::location(5)]] nointerpolation float upper : UPPER;
  [[vk::location(6)]] nointerpolation float lod_fade : LOD_FADE;
  float4 sv_position : SV_Position;
}; // struct impostor_depth_fragment_input

// Everything the vertex stages derive from the instance: where the quad stands, and which cells it shows.
struct impostor_placement {
  float3 position;
  float2 uv_a;
  float2 uv_b;
  float2 uv_c;
  float3 weights;
  float2 base_cell;
  float upper;
  float yaw;
}; // struct impostor_placement

// The quad corner (in [-1, 1]) at the vertex, placed to face to_eye: the camera, or for a shadow view the sun.
// Both vertex stages of a pass pair call this, so the depth pre-pass and the color pass agree on every pixel's depth.
impostor_placement place_impostor(properties p, transform_data instance, float2 corner, float3 to_eye_world) {
  float3 axis_x = mul(instance.model, float4(1.0, 0.0, 0.0, 0.0)).xyz;
  float scale = length(axis_x);
  float yaw = atan2(-axis_x.z, axis_x.x);

  float3 centre = mul(instance.model, float4(0.0, 0.0, 0.0, 1.0)).xyz + float3(0.0, p.centre_height * scale, 0.0);

  // In the instance's own frame, with its yaw undone, and never from below the baked hemisphere.
  float3 v = rotate_y(to_eye_world, -yaw);
  v.y = max(v.y, 0.02);
  v = normalize(v);

  float3 right;
  float3 up;
  view_basis(v, right, up);

  float3 unit_point = right * corner.x + up * corner.y;

  float2 g = clamp((hemi_encode(v) * 0.5 + 0.5) * (cells_per_side - 1.0), 0.0, cells_per_side - 1.001);
  float2 f = floor(g);
  float2 q = g - f;

  impostor_placement result;
  result.upper = q.x + q.y < 1.0 ? 0.0 : 1.0;
  result.base_cell = f;

  float2 c0 = result.upper > 0.5 ? f + 1.0 : f;
  float2 c1 = f + float2(1.0, 0.0);
  float2 c2 = f + float2(0.0, 1.0);

  result.weights = result.upper > 0.5 ? float3(q.x + q.y - 1.0, 1.0 - q.y, 1.0 - q.x) : float3(1.0 - q.x - q.y, q.x, q.y);
  result.uv_a = project_to_cell(unit_point, c0);
  result.uv_b = project_to_cell(unit_point, c1);
  result.uv_c = project_to_cell(unit_point, c2);
  result.yaw = yaw;
  result.position = centre + rotate_y(unit_point * p.radius * scale, yaw);

  return result;
}

// The direction a depth pass faces the quad: the camera for the pre-pass, the sun for a cascade, whose far shadow is then the silhouette seen from the sun.
// The color pass always faces the camera, whatever it has in cascade_index, so it agrees with the pre-pass.
float3 impostor_depth_to_eye(frame_data frame, float3 centre) {
  if (push.cascade_index != 0xFFFFFFFFu && push.cascade_index < shadow_cascade_count && frame.directional_light_count > 0u) {
    return -normalize(frame.lights[0].direction.xyz);
  }

  return frame.camera_position.xyz - centre;
}

float3 impostor_centre(properties p, transform_data instance) {
  float3 axis_x = mul(instance.model, float4(1.0, 0.0, 0.0, 0.0)).xyz;

  return mul(instance.model, float4(0.0, 0.0, 0.0, 1.0)).xyz + float3(0.0, p.centre_height * length(axis_x), 0.0);
}

// One cell's coverage-weighted sample.
// The cell holds only its own view, so the coordinate outside it counts as empty, and the mip is limited so a neighbour's texels never blur in.
float4 sample_cell(Texture2D atlas, float2 u, float2 cell, float weight) {
  float width;
  float height;
  atlas.GetDimensions(width, height);

  float cell_pixels = width / cells_per_side;

  // Derivatives of the unclamped coordinate, in the cell's own texels, so the level follows the view and not the clamp.
  float spread = max(length(ddx(u)), length(ddy(u))) * cell_pixels;
  float level = clamp(log2(max(spread, 1.0)), 0.0, log2(cell_pixels) - 3.0);

  float2 atlas_uv = (floor(cell + 0.5) + clamp(u, 0.004, 0.996)) / cells_per_side;
  float4 texel = atlas.SampleLevel(samplers[push.clamp_sampler_index], atlas_uv, level);

  if (any(abs(u - 0.5) > 0.5)) {
    texel.a = 0.0;
  }

  return float4(texel.rgb, 1.0) * texel.a * weight;
}

// The cells the three corners of the triangle the view fell in refer to.
void impostor_cells(float2 base_cell, float upper, out float2 c0, out float2 c1, out float2 c2) {
  c0 = upper > 0.5 ? base_cell + 1.0 : base_cell;
  c1 = base_cell + float2(1.0, 0.0);
  c2 = base_cell + float2(0.0, 1.0);
}

// The coverage of the view with the largest blend weight alone; the depth stages and the color stage clip on this so they agree on every pixel.
// One atlas sample instead of three: the depth pre-pass and the shadow cascades draw every impostor quad, mostly empty, so their cost is almost all this lookup.
float impostor_coverage(properties p, float2 uv_a, float2 uv_b, float2 uv_c, float3 weights, float2 base_cell, float upper) {
  float2 c0;
  float2 c1;
  float2 c2;
  impostor_cells(base_cell, upper, c0, c1, c2);

  // The weights are flat across the quad, so this branch is the same for every pixel of it.
  bool first = weights.x >= weights.y && weights.x >= weights.z;
  bool second = !first && weights.y >= weights.z;

  float2 uv = first ? uv_a : (second ? uv_b : uv_c);
  float2 cell = first ? c0 : (second ? c1 : c2);

  return sample_cell(p.color_atlas, uv, cell, 1.0).a;
}

// The octahedral normal an atlas texel stores.
float3 decode_octahedral(float2 e) {
  e = e * 2.0 - 1.0;

  float3 n = float3(e.x, 1.0 - abs(e.x) - abs(e.y), e.y);

  if (n.y < 0.0) {
    n.xz = (1.0 - abs(n.zx)) * float2(n.x >= 0.0 ? 1.0 : -1.0, n.z >= 0.0 ? 1.0 : -1.0);
  }

  return normalize(n);
}

[shader("vertex")]
impostor_vertex_output vertex_main(vertex_input input) {
  vertex v = push.vertices[input.vertex_id];
  frame_data frame = *push.frame_data;

  transform_data instance = push.transforms[push.transform_offset + input.instance_id];
  properties p = load_properties(frame.materials[push.material_index]);

  float3 centre = impostor_centre(p, instance);
  impostor_placement placement = place_impostor(p, instance, v.position.xz * 2.0, frame.camera_position.xyz - centre);

  // The camera facing quad and the sun facing quad cross at the ball's centre, so the near half of the tree would sit inside the shadow of the far half.
  // Lighting and shadow lookups use a position moved toward the sun by part of the ball's radius, which keeps the quad out of its own shadow.
  float3 lit_position = placement.position;

  if (frame.directional_light_count > 0u) {
    float scale = length(mul(instance.model, float4(1.0, 0.0, 0.0, 0.0)).xyz);

    lit_position -= normalize(frame.lights[0].direction.xyz) * p.radius * scale * 0.42;
  }

  impostor_vertex_output output;
  output.position = lit_position;
  output.uv_a = placement.uv_a;
  output.uv_b = placement.uv_b;
  output.uv_c = placement.uv_c;
  output.weights = placement.weights;
  output.base_cell = placement.base_cell;
  output.upper = placement.upper;
  output.yaw = placement.yaw;
  output.lod_fade = lod_fade_of(instance);
  output.sv_position = camera_clip_position(frame, float4(placement.position, 1.0));

  return output;
}

[shader("fragment")]
Policy::Output fragment_main<Policy : shading_policy>(impostor_fragment_input input) {
  apply_lod_fade(input.lod_fade, input.sv_position);

  frame_data frame = *push.frame_data;
  material_data material = frame.materials[push.material_index];
  properties p = load_properties(material);

  // The same test the depth stages make, before the other views are read.
  // Kept even where the depth pre-pass already discarded these fragments: the mip level comes from screen derivatives, which differ between the two passes wherever early depth testing removed part of a quad, and a fragment this pass would not keep must not be shaded.
  clip(impostor_coverage(p, input.uv_a, input.uv_b, input.uv_c, input.weights, input.base_cell, input.upper) - coverage_cutoff);

  float2 c0;
  float2 c1;
  float2 c2;
  impostor_cells(input.base_cell, input.upper, c0, c1, c2);

  float4 a = sample_cell(p.color_atlas, input.uv_a, c0, input.weights.x);
  float4 b = sample_cell(p.color_atlas, input.uv_b, c1, input.weights.y);
  float4 c = sample_cell(p.color_atlas, input.uv_c, c2, input.weights.z);
  float4 sum = a + b + c;

  float3 albedo = sum.rgb / sum.a * p.albedo_scale;

  // The normal atlas is half the colour atlas's size, so its cells are sampled at their own scale.
  float4 na = sample_cell(p.normal_atlas, input.uv_a, c0, 1.0);
  float4 nb = sample_cell(p.normal_atlas, input.uv_b, c1, 1.0);
  float4 nc = sample_cell(p.normal_atlas, input.uv_c, c2, 1.0);

  // sample_cell premultiplies by coverage, so the normals and the leaf mask come back weighted by it; the colour atlas's own weights then choose the views.
  float3 n = normalize(decode_octahedral(na.rg / max(na.a, 1e-4)) * a.a + decode_octahedral(nb.rg / max(nb.a, 1e-4)) * b.a + decode_octahedral(nc.rg / max(nc.a, 1e-4)) * c.a + 1e-5);
  n = rotate_y(n, input.yaw);

  // The lighting needs a tangent frame, but the normal comes in world space, so any tangent perpendicular to it will do.
  float3 tangent = abs(n.y) > 0.99 ? float3(1.0, 0.0, 0.0) : normalize(cross(float3(0.0, 1.0, 0.0), n));

  lighting_input lighting_input;
  lighting_input.position = input.position;
  lighting_input.normal = n;
  lighting_input.uv = float2(0.0, 0.0);
  lighting_input.uv1 = float2(0.0, 0.0);
  lighting_input.tangent = float4(tangent, 1.0);
  lighting_input.color = float4(1.0, 1.0, 1.0, 1.0);
  lighting_input.sv_position = input.sv_position;
  lighting_input.is_front_face = input.is_front_face;
  lighting_input.frame_data = frame;
  lighting_input.material_index = push.material_index;
  lighting_input.sampler_index = push.sampler_index;
  lighting_input.clamp_sampler_index = push.clamp_sampler_index;

  lit_surface surf;
  surf.albedo = albedo;
  surf.tangent_space_normal = float3(0.0, 0.0, 1.0);
  surf.metallic = 0.0;
  surf.roughness = p.roughness;
  surf.emissive = float3(0.0, 0.0, 0.0);
  surf.ao = 1.0;
  surf.alpha = 1.0;
  surf.dielectric_f0 = 0.04;
  surf.receives_shadow = true;

  lighting_output lit = evaluate_lit_surface<Policy::receives_shadows>(lighting_input, surf);

  shading_input shading_input;
  shading_input.lighting = lit;
  shading_input.depth = input.sv_position.z;

  return Policy::shade(shading_input);
}

[shader("vertex")]
impostor_depth_vertex_output depth_vertex_main(vertex_input input) {
  vertex v = push.vertices[input.vertex_id];
  frame_data frame = *push.frame_data;

  transform_data instance = push.transforms[push.transform_offset + input.instance_id];
  properties p = load_properties(frame.materials[push.material_index]);

  float3 centre = impostor_centre(p, instance);
  impostor_placement placement = place_impostor(p, instance, v.position.xz * 2.0, impostor_depth_to_eye(frame, centre));

  float4 world_position = float4(placement.position, 1.0);

  impostor_depth_vertex_output output;
  output.uv_a = placement.uv_a;
  output.uv_b = placement.uv_b;
  output.uv_c = placement.uv_c;
  output.weights = placement.weights;
  output.base_cell = placement.base_cell;
  output.upper = placement.upper;
  output.lod_fade = lod_fade_of(instance);

  // depth_pre_pass uses camera space, the shadow passes their view's light space; cascade_index 0xFFFFFFFF marks the depth pre-pass.
  if (push.cascade_index == 0xFFFFFFFFu) {
    output.sv_position = camera_clip_position(frame, world_position);
  } else {
    output.sv_position = mul(shadow_view_projection(frame, push.cascade_index), world_position);
  }

  return output;
}

[shader("fragment")]
void depth_fragment_main(impostor_depth_fragment_input input) {
  apply_lod_fade(input.lod_fade, input.sv_position);

  properties p = load_properties(push.frame_data->materials[push.material_index]);

  clip(impostor_coverage(p, input.uv_a, input.uv_b, input.uv_c, input.weights, input.base_cell, input.upper) - coverage_cutoff);
}
