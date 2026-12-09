// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef ATMOSPHERE_SLANG_
#define ATMOSPHERE_SLANG_

#include <common.slang>
#include <descriptors.slang>

// The physical sky (Hillaire 2020, "A Scalable and Production Ready Sky and Atmosphere Rendering Technique").
// Distances are in km and the planet is centered below the camera, Y up; coefficients are per km.

static const uint atmosphere_enabled = 1u << 0;
static const uint atmosphere_tint_sun = 1u << 1;
static const uint atmosphere_debanding = 1u << 2;

static const uint2 transmittance_lut_size = uint2(256, 64);
static const uint2 multiscattering_lut_size = uint2(32, 32);
static const uint2 sky_view_lut_size = uint2(192, 108);

// Mirrors render_view.cpp's atmosphere_data.
struct atmosphere_data {
  float4 rayleigh_scattering; // xyz: per km at sea level, w: scale height in km
  float4 mie;                 // x: scattering, y: absorption (per km at sea level), z: scale height in km, w: eccentricity
  float4 ozone_absorption;    // xyz: per km at the layer's peak
  float4 ground_albedo;       // rgb
  float4 sun_illuminance;     // rgb: the sun's color times its intensity and the energy multiplier, 0 without a sun; w: cosine of the sun disk's angular radius
  float4 sun_direction;       // xyz: toward the sun
  float planet_radius;
  float top_radius;
  uint transmittance_index;   // bindless textures, valid while flags has atmosphere_enabled
  uint multiscattering_index;
  uint sky_view_index;
  uint night_sky_index;       // 0xFFFFFFFF: none
  uint flags;
  uint padding;
}; // struct atmosphere_data

struct atmosphere_medium {
  float3 scattering;
  float3 extinction;
  float3 rayleigh_scattering;
  float3 mie_scattering;
}; // struct atmosphere_medium

// The ozone layer: a tent peaking 25 km up, 30 km wide.
atmosphere_medium sample_medium(atmosphere_data atmosphere, float height) {
  const float altitude = max(height - atmosphere.planet_radius, 0.0);
  const float rayleigh_density = exp(-altitude / atmosphere.rayleigh_scattering.w);
  const float mie_density = exp(-altitude / atmosphere.mie.z);
  const float ozone_density = max(0.0, 1.0 - abs(altitude - 25.0) / 15.0);

  atmosphere_medium medium;
  medium.rayleigh_scattering = atmosphere.rayleigh_scattering.xyz * rayleigh_density;
  medium.mie_scattering = atmosphere.mie.x * mie_density;
  medium.scattering = medium.rayleigh_scattering + medium.mie_scattering;
  medium.extinction = medium.scattering + atmosphere.mie.y * mie_density + atmosphere.ozone_absorption.xyz * ozone_density;

  return medium;
}

// Distance along a ray from origin to a sphere at the planet's center, or -1 if it misses or lies behind.
// The nearest hit in front, so from inside the sphere it is the exit.
float ray_sphere(float3 origin, float3 direction, float radius) {
  const float b = dot(origin, direction);
  const float c = dot(origin, origin) - radius * radius;
  const float discriminant = b * b - c;

  if (discriminant < 0.0) {
    return -1.0;
  }

  const float root = sqrt(discriminant);
  const float entry = -b - root;
  const float exit = -b + root;

  if (entry >= 0.0) {
    return entry;
  }

  return exit >= 0.0 ? exit : -1.0;
}

// How far a ray from origin travels through the atmosphere: to the ground if it hits it, else to the top.
float atmosphere_ray_length(atmosphere_data atmosphere, float3 origin, float3 direction) {
  const float ground = ray_sphere(origin, direction, atmosphere.planet_radius);

  return ground > 0.0 ? ground : max(ray_sphere(origin, direction, atmosphere.top_radius), 0.0);
}

// 0 where the planet blocks the sun from position, else 1.
float planet_shadow(atmosphere_data atmosphere, float3 position, float3 to_sun) {
  return ray_sphere(position, to_sun, atmosphere.planet_radius) > 0.0 ? 0.0 : 1.0;
}

// The direction in the XY plane whose angle from +Y has cosine cos_zenith.
float3 zenith_direction(float cos_zenith) {
  return float3(sqrt(max(1.0 - cos_zenith * cos_zenith, 0.0)), cos_zenith, 0.0);
}

float rayleigh_phase(float cos_theta) {
  return 3.0 / (16.0 * pi) * (1.0 + cos_theta * cos_theta);
}

// Cornette-Shanks, a Henyey-Greenstein variant closer to real haze.
float mie_phase(float cos_theta, float g) {
  const float g2 = g * g;
  const float k = 3.0 / (8.0 * pi) * (1.0 - g2) / (2.0 + g2);

  return k * (1.0 + cos_theta * cos_theta) / pow(max(1.0 + g2 - 2.0 * g * cos_theta, 1e-4), 1.5);
}

// Texel centers at 0 and 1, so a lookup at either end of the range doesn't blend with the edge.
float unit_to_texture(float x, uint size) {
  return 0.5 / float(size) + x * (1.0 - 1.0 / float(size));
}

float texture_to_unit(float u, uint size) {
  return (u - 0.5 / float(size)) / (1.0 - 1.0 / float(size));
}

// The transmittance LUT's parameterization (Bruneton): x is the distance to the top relative to its range for this height, y the height.
float2 transmittance_uv(atmosphere_data atmosphere, float height, float cos_zenith) {
  const float bottom = atmosphere.planet_radius;
  const float top = atmosphere.top_radius;
  const float horizon = sqrt(max(top * top - bottom * bottom, 0.0));
  const float rho = sqrt(max(height * height - bottom * bottom, 0.0));
  const float discriminant = height * height * (cos_zenith * cos_zenith - 1.0) + top * top;
  const float distance = max(0.0, -height * cos_zenith + sqrt(max(discriminant, 0.0)));
  const float distance_min = top - height;
  const float distance_max = rho + horizon;
  const float x_mu = (distance - distance_min) / max(distance_max - distance_min, 1e-6);
  const float x_r = rho / horizon;

  return float2(unit_to_texture(x_mu, transmittance_lut_size.x), unit_to_texture(x_r, transmittance_lut_size.y));
}

void transmittance_parameters(atmosphere_data atmosphere, float2 uv, out float height, out float cos_zenith) {
  const float bottom = atmosphere.planet_radius;
  const float top = atmosphere.top_radius;
  const float x_mu = texture_to_unit(uv.x, transmittance_lut_size.x);
  const float x_r = texture_to_unit(uv.y, transmittance_lut_size.y);
  const float horizon = sqrt(max(top * top - bottom * bottom, 0.0));
  const float rho = horizon * x_r;

  height = sqrt(rho * rho + bottom * bottom);

  const float distance_min = top - height;
  const float distance_max = rho + horizon;
  const float distance = distance_min + x_mu * (distance_max - distance_min);

  cos_zenith = distance == 0.0 ? 1.0 : (horizon * horizon - rho * rho - distance * distance) / (2.0 * height * distance);
  cos_zenith = clamp(cos_zenith, -1.0, 1.0);
}

// How much light survives from the top of the atmosphere to a point at height, arriving from cos_zenith above its horizon.
float3 atmosphere_transmittance(atmosphere_data atmosphere, uint sampler_index, float height, float cos_zenith) {
  const float2 uv = transmittance_uv(atmosphere, height, cos_zenith);

  return textures[atmosphere.transmittance_index].SampleLevel(samplers[sampler_index], uv, 0.0).rgb;
}

// Light scattered more than once, per unit of scattering, from the multiple scattering LUT: x is the sun's cosine above the horizon, y the height.
float3 atmosphere_multiscattering(atmosphere_data atmosphere, uint sampler_index, float height, float cos_sun_zenith) {
  const float x = unit_to_texture(cos_sun_zenith * 0.5 + 0.5, multiscattering_lut_size.x);
  const float y = unit_to_texture(saturate((height - atmosphere.planet_radius) / (atmosphere.top_radius - atmosphere.planet_radius)), multiscattering_lut_size.y);

  return textures[atmosphere.multiscattering_index].SampleLevel(samplers[sampler_index], float2(x, y), 0.0).rgb;
}

// The camera's distance from the planet's center: its world height in meters above sea level, kept inside the atmosphere.
float atmosphere_view_height(atmosphere_data atmosphere, float world_height) {
  const float altitude = max(world_height * 0.001, 0.0) + 0.001;

  return min(atmosphere.planet_radius + altitude, atmosphere.top_radius - 0.001);
}

// The sky view LUT's parameterization: x is the angle to the sun around the horizon, squared to favor the sun's side; y puts the horizon at the middle, with more texels near it.
float2 sky_view_uv(atmosphere_data atmosphere, float view_height, float cos_view_zenith, float cos_light_view, bool hits_ground) {
  const float horizon = sqrt(max(view_height * view_height - atmosphere.planet_radius * atmosphere.planet_radius, 0.0));
  const float beta = acos(clamp(horizon / view_height, -1.0, 1.0));
  const float zenith_horizon_angle = pi - beta;
  const float view_zenith_angle = acos(clamp(cos_view_zenith, -1.0, 1.0));

  float v;

  if (!hits_ground) {
    float coord = view_zenith_angle / zenith_horizon_angle;
    coord = 1.0 - sqrt(max(1.0 - coord, 0.0));
    v = coord * 0.5;
  } else {
    float coord = (view_zenith_angle - zenith_horizon_angle) / beta;
    v = sqrt(max(coord, 0.0)) * 0.5 + 0.5;
  }

  const float u = sqrt(saturate(-cos_light_view * 0.5 + 0.5));

  return float2(unit_to_texture(u, sky_view_lut_size.x), unit_to_texture(v, sky_view_lut_size.y));
}

void sky_view_parameters(atmosphere_data atmosphere, float view_height, float2 uv, out float cos_view_zenith, out float cos_light_view) {
  const float u = texture_to_unit(uv.x, sky_view_lut_size.x);
  const float v = texture_to_unit(uv.y, sky_view_lut_size.y);
  const float horizon = sqrt(max(view_height * view_height - atmosphere.planet_radius * atmosphere.planet_radius, 0.0));
  const float beta = acos(clamp(horizon / view_height, -1.0, 1.0));
  const float zenith_horizon_angle = pi - beta;

  if (v < 0.5) {
    float coord = 1.0 - 2.0 * v;
    coord = 1.0 - coord * coord;
    cos_view_zenith = cos(zenith_horizon_angle * coord);
  } else {
    float coord = v * 2.0 - 1.0;
    cos_view_zenith = cos(zenith_horizon_angle + beta * coord * coord);
  }

  cos_light_view = -(u * u * 2.0 - 1.0);
}

// The sun's light reaching a world position, relative to its color above the atmosphere: 1 unless the atmosphere is on and tints the sun.
float3 sun_transmittance(atmosphere_data atmosphere, uint sampler_index, float3 world_position, float3 to_sun) {
  if ((atmosphere.flags & (atmosphere_enabled | atmosphere_tint_sun)) != (atmosphere_enabled | atmosphere_tint_sun)) {
    return float3(1.0, 1.0, 1.0);
  }

  const float height = atmosphere_view_height(atmosphere, world_position.y);

  // Below the horizon the planet itself blocks the sun.
  return planet_shadow(atmosphere, float3(0.0, height, 0.0), to_sun) * atmosphere_transmittance(atmosphere, sampler_index, height, to_sun.y);
}

#endif // ATMOSPHERE_SLANG_
