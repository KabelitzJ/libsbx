// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_SCRIPTING_INTEROP_HPP_
#define LIBSBX_SCRIPTING_INTEROP_HPP_

#include <cstdint>
#include <functional>
#include <string_view>

#include <libsbx/reflection/enum.hpp>

#include <libsbx/utility/type_name.hpp>
#include <libsbx/utility/exception.hpp>
#include <libsbx/utility/logger.hpp>

#include <libsbx/memory/observer_ptr.hpp>

#include <libsbx/core/engine.hpp>

#include <libsbx/math/quaternion.hpp>
#include <libsbx/math/ray.hpp>
#include <libsbx/math/vector2.hpp>
#include <libsbx/math/vector3.hpp>
#include <libsbx/math/color.hpp>

#include <libsbx/physics/nav/nav_settings.hpp>

#include <libsbx/platform/input.hpp>
#include <libsbx/platform/mouse_mode.hpp>

#include <libsbx/input/input_map.hpp>

#include <libsbx/scenes/scenes_module.hpp>
#include <libsbx/scenes/scene.hpp>
#include <libsbx/scenes/instance_buffer.hpp>

#include <libsbx/scripting/managed/type.hpp>
#include <libsbx/scripting/managed/utf8.hpp>
#include <libsbx/scripting/managed/assembly.hpp>

namespace sbx::scripting {

/** @brief Mirrors Sbx.Core.FontGlyph: same fields and units as assets::font::glyph, per unit of font size, y down. */
struct font_glyph_data {
  std::float_t uv_x0;
  std::float_t uv_y0;
  std::float_t uv_x1;
  std::float_t uv_y1;
  std::float_t width;
  std::float_t height;
  std::float_t bearing_x;
  std::float_t bearing_y;
  std::float_t advance;
}; // struct font_glyph_data

/** @brief Mirrors Sbx.Core.PostProcessSettings: scenes::post_process_settings with bools and enums as uint32 and the lookup table as a texture uuid (0 = none). */
struct post_process_data {
  std::float_t exposure;

  std::uint32_t bloom_enabled;
  std::float_t bloom_intensity;
  std::float_t bloom_threshold;
  std::float_t bloom_knee;

  std::uint32_t dof_enabled;
  std::uint32_t dof_mode;  // 0 distance, 1 screen band
  std::float_t dof_focus_distance;
  std::float_t dof_focus_range;
  std::float_t dof_band_center;
  std::float_t dof_band_height;
  std::float_t dof_max_blur;
  std::uint32_t dof_samples;

  std::uint64_t lut;       // texture uuid, 0 = none
  std::float_t lut_contribution;
  std::float_t contrast;
  std::float_t saturation;

  std::uint32_t ao_enabled;
  std::float_t ao_radius;
  std::float_t ao_intensity;
  std::uint32_t ao_samples;

  std::uint32_t anti_aliasing; // scenes::post_anti_aliasing
  std::uint32_t tonemapper;    // scenes::post_tonemapper
}; // struct post_process_data

/** @brief Mirrors Sbx.Core.CameraSettingsData: scenes::camera without its post processing and target, with bools and enums as uint32. */
struct camera_settings_data {
  std::uint32_t projection; // scenes::camera_projection
  std::float_t orthographic_size;
  std::float_t fov_degrees;
  std::float_t near_plane;
  std::float_t far_plane;
  std::uint32_t culling_mask;
  std::uint32_t render_shadows;
  std::uint32_t clear_mode; // scenes::camera_clear_mode
  math::color background_color;
  std::int32_t priority;
  math::vector4 viewport;
  std::uint32_t render_mode; // scenes::camera_render_mode
}; // struct camera_settings_data

static_assert(sizeof(camera_settings_data) == 72u, "camera_settings_data must stay byte-mirrored with Sbx.Core.CameraSettingsData");

// Whole-component mirrors for the layout calls: flags are uint32 (0/1) and enums their underlying value, so the managed structs lay out identically.

struct layout_group_data {
  std::float_t spacing;
  std::float_t padding_left;
  std::float_t padding_top;
  std::float_t padding_right;
  std::float_t padding_bottom;
  std::uint32_t child_alignment;
  std::uint32_t control_child_width;
  std::uint32_t control_child_height;
  std::uint32_t child_force_expand_width;
  std::uint32_t child_force_expand_height;
}; // struct layout_group_data

struct layout_element_data {
  std::float_t min_width;
  std::float_t min_height;
  std::float_t preferred_width;
  std::float_t preferred_height;
  std::float_t flexible_width;
  std::float_t flexible_height;
  std::uint32_t ignore_layout;
}; // struct layout_element_data

// Mirrors Sbx.Core.NativeInputEvent. kind: 0 key, 1 mouse button, 2 mouse wheel, 3 gamepad button, 4 gamepad axis; code is the key, button, wheel direction or axis value.
struct input_event_data {
  std::uint32_t kind;
  std::int32_t code;
  std::int32_t modifiers;
  std::int32_t device;
  std::float_t direction;
}; // struct input_event_data

// Mirrors Sbx.Core.Components.AudioSourceSettings: the authored audio_source fields, flags as uint32 and the rolloff enum as its value.
struct audio_source_data {
  std::float_t volume;
  std::float_t pitch;
  std::float_t min_distance;
  std::float_t max_distance;
  std::float_t doppler_level;
  std::uint32_t priority;
  std::uint32_t rolloff;
  std::uint32_t loop;
  std::uint32_t play_on_awake;
  std::uint32_t spatial;
}; // struct audio_source_data

// Mirrors Sbx.Core.Physics.PhysicsShape: a query shape and its world pose. kind: 0 sphere, 1 box, 2 capsule (Y-up).
struct physics_shape_data {
  std::uint32_t kind;
  std::float_t radius;
  std::float_t half_height; // capsule: half the straight section, excluding the caps
  math::vector3 half_extents;
  math::vector3 position;
  math::quaternion rotation;
}; // struct physics_shape_data

// Mirrors Sbx.Core.Physics.CharacterControllerSettings: the authored character_controller fields.
struct character_controller_data {
  std::float_t height;
  std::float_t radius;
  std::float_t skin_width;
  std::float_t slope_limit;
  std::float_t step_offset;
  std::float_t min_move_distance;
  math::vector3 center;
}; // struct character_controller_data

/** @brief Mirrors Sbx.Core.Components.Decal's DecalData: scenes::decal with the textures as uuids (0 = none). */
struct decal_component_data {
  std::uint64_t albedo;
  std::uint64_t normal;
  math::color color;
  std::float_t opacity;
  std::float_t normal_strength;
  std::float_t angle_fade_start;
  std::float_t angle_fade_end;
  std::float_t edge_fade;
  std::int32_t sort_order;
}; // struct decal_component_data

/** @brief Mirrors Sbx.Core.Components.WorldEnvironment's WorldEnvironmentData: scenes::world_environment without its sky map, with bools and enums as uint32. */
struct world_environment_data {
  std::uint32_t background; // scenes::environment_background
  math::color background_color;
  std::float_t sky_intensity;
  std::uint32_t ambient_source; // scenes::environment_ambient_source
  math::color ambient_color;
  std::float_t ambient_intensity;
  std::uint32_t reflection_source; // scenes::environment_reflection_source
  std::uint32_t fog_enabled;
  math::color fog_color;
  std::float_t fog_density;
  std::float_t fog_start;
  std::float_t fog_height_falloff;
  std::float_t fog_base_height;
  std::float_t fog_max_opacity;
  std::uint32_t fog_affects_sky;
  std::uint32_t sky_mode; // scenes::sky_mode
}; // struct world_environment_data

/** @brief Mirrors Sbx.Core.Components.AtmosphereSettings: scenes::world_environment::sky_settings::atmosphere_settings with the night sky as a uuid (0 = none). */
struct atmosphere_component_data {
  std::uint64_t night_sky;
  math::color ground_color;
  std::float_t mie_eccentricity;
  std::float_t sun_disk_scale;
  std::float_t energy_multiplier;
  std::uint32_t use_debanding;
  std::uint32_t tint_sun;
  std::float_t planet_radius;
  std::float_t atmosphere_height;
  math::vector3 rayleigh_scattering;
  std::float_t rayleigh_scale_height;
  std::float_t mie_scattering;
  std::float_t mie_absorption;
  std::float_t mie_scale_height;
  math::vector3 ozone_absorption;
}; // struct atmosphere_component_data

static_assert(sizeof(atmosphere_component_data) == 96u, "atmosphere_component_data must stay byte-mirrored with Sbx.Core.Components.AtmosphereSettings");

/** @brief Mirrors Sbx.Core.Components.VolumetricFogSettings: scenes::world_environment::volumetric_fog_settings. */
struct volumetric_fog_component_data {
  std::uint32_t enabled;
  std::float_t density;
  math::color albedo;
  math::color emission;
  std::float_t emission_energy;
  std::float_t anisotropy;
  std::float_t length;
  std::float_t detail_spread;
  std::float_t ambient_inject;
  std::float_t sky_affect;
  std::uint32_t temporal_reprojection_enabled;
  std::float_t temporal_reprojection_amount;
}; // struct volumetric_fog_component_data

static_assert(sizeof(volumetric_fog_component_data) == 72u, "volumetric_fog_component_data must stay byte-mirrored with Sbx.Core.Components.VolumetricFogSettings");

/** @brief Mirrors Sbx.Core.Components.FogVolume's FogVolumeData: scenes::fog_volume. */
struct fog_volume_component_data {
  std::uint32_t shape; // scenes::fog_volume_shape
  math::vector3 size;
  std::float_t density;
  math::color albedo;
  math::color emission;
  std::float_t height_falloff;
  std::float_t edge_fade;
}; // struct fog_volume_component_data

static_assert(sizeof(fog_volume_component_data) == 60u, "fog_volume_component_data must stay byte-mirrored with Sbx.Core.Components.FogVolumeData");

/** @brief Mirrors Sbx.Core.Components.SpotLight's SpotLightData: the scripted fields of scenes::spot_light. */
struct spot_light_component_data {
  math::color color;
  std::float_t intensity;
  std::float_t range;
  std::float_t inner_angle;
  std::float_t outer_angle;
  std::uint32_t casts_shadows;
}; // struct spot_light_component_data

static_assert(sizeof(spot_light_component_data) == 36u, "spot_light_component_data must stay byte-mirrored with Sbx.Core.Components.SpotLightData");

/** @brief Mirrors Sbx.Core.Components.PointLight's PointLightData: the scripted fields of scenes::point_light. */
struct point_light_component_data {
  math::color color;
  std::float_t intensity;
  std::float_t range;
  std::uint32_t casts_shadows;
}; // struct point_light_component_data

static_assert(sizeof(point_light_component_data) == 28u, "point_light_component_data must stay byte-mirrored with Sbx.Core.Components.PointLightData");

/** @brief Mirrors Sbx.Core.Components.ReflectionProbe's ReflectionProbeData: the runtime-tunable part of scenes::reflection_probe (the bake stays editor-side). */
struct reflection_probe_component_data {
  math::vector3 box_extents;
  std::float_t blend_distance;
  std::float_t intensity;
  std::int32_t importance;
  std::uint32_t box_projection;
}; // struct reflection_probe_component_data

// A string argument is a managed::utf8_view, borrowed for the duration of the call: copy what you keep.
// A string result is written into a trailing managed::utf8_buffer result parameter, and the function returns result.write(value): the full length, so the managed caller can retry with a larger buffer.
struct interop {

  enum class log_level : std::int32_t {
    trace = utility::bit_v<0>,
    debug = utility::bit_v<1>,
    info = utility::bit_v<2>,
    warn = utility::bit_v<3>,
    error = utility::bit_v<4>,
    critical = utility::bit_v<5>
  }; // enum class log_level

  static auto log_log_message(log_level level, managed::utf8_view message) -> void;

  static auto scripting_attach_script(std::uint64_t uuid, managed::utf8_view class_name) -> void;
  static auto scripting_get_instance(std::uint64_t uuid, managed::utf8_view class_name) -> managed::object;

  static auto behavior_add_component(std::uint64_t uuid, managed::reflection_type component_type) -> void;
  static auto behavior_has_component(std::uint64_t uuid, managed::reflection_type component_type) -> managed::bool32;
  static auto behavior_remove_component(std::uint64_t uuid, managed::reflection_type component_type) -> managed::bool32;

  static auto tag_get_tag(std::uint64_t uuid, managed::utf8_buffer result) -> std::int32_t;

  static auto tag_set_tag(std::uint64_t uuid, managed::utf8_view tag) -> void;

  /** @brief The node's layer index (0-31); 0 for an invalid node. */
  static auto node_get_layer(std::uint64_t uuid) -> std::uint8_t;

  /** @brief Values above 31 are rejected, leaving the layer unchanged. */
  static auto node_set_layer(std::uint64_t uuid, std::uint8_t layer) -> void;

  static auto transform_get_position(std::uint64_t uuid, math::vector3* position) -> void;

  static auto transform_set_position(std::uint64_t uuid, math::vector3* position) -> void;

  static auto transform_get_world_position(std::uint64_t uuid, math::vector3* position) -> void;

  static auto transform_get_rotation(std::uint64_t uuid, math::quaternion* rotation) -> void;

  static auto transform_set_rotation(std::uint64_t uuid, math::quaternion* rotation) -> void;

  static auto transform_get_right(std::uint64_t uuid, math::vector3* right) -> void;

  static auto transform_get_forward(std::uint64_t uuid, math::vector3* forward) -> void;

  static auto transform_get_up(std::uint64_t uuid, math::vector3* up) -> void;

  static auto transform_get_scale(std::uint64_t uuid, math::vector3* scale) -> void;

  static auto transform_set_scale(std::uint64_t uuid, math::vector3* scale) -> void;

  static auto transform_look_at(std::uint64_t uuid, math::vector3* target) -> void;

  static auto animator_get_playing(std::uint64_t uuid) -> managed::bool32;

  static auto animator_set_playing(std::uint64_t uuid, managed::bool32 value) -> void;

  static auto animator_get_current_state_name(std::uint64_t uuid, managed::utf8_buffer result) -> std::int32_t;

  /** @brief The name of the animation event being delivered (see scripting_module::current_animation_event); empty outside a delivery. */
  static auto animation_event_get_name(managed::utf8_buffer result) -> std::int32_t;

  static auto animation_event_get_string_parameter(managed::utf8_buffer result) -> std::int32_t;

  static auto animation_event_get_clip_name(managed::utf8_buffer result) -> std::int32_t;

  /** @brief Called by a script's OnAnimatorMove dispatch: the engine won't apply this root motion itself. */
  static auto animator_mark_root_motion_handled() -> void;

  static auto animator_get_apply_root_motion(std::uint64_t uuid) -> managed::bool32;

  static auto animator_set_apply_root_motion(std::uint64_t uuid, managed::bool32 value) -> void;

  /** @brief This frame's root motion as a world-space displacement, as CharacterController.Move takes it. */
  static auto animator_get_delta_position(std::uint64_t uuid, math::vector3* out_value) -> void;

  /** @brief This frame's root turn, to multiply onto the node's local rotation. */
  static auto animator_get_delta_rotation(std::uint64_t uuid, math::quaternion* out_value) -> void;

  /** @brief An IK chain's world-space goal position; takes effect by its position weight. */
  static auto animator_set_ik_position(std::uint64_t uuid, managed::utf8_view chain, math::vector3* position) -> void;

  /** @brief An IK chain's world-space goal rotation for its end joint; takes effect by its rotation weight. */
  static auto animator_set_ik_rotation(std::uint64_t uuid, managed::utf8_view chain, math::quaternion* rotation) -> void;

  /** @brief Where an IK chain's middle joint should point (a knee, an elbow), world space. */
  static auto animator_set_ik_hint(std::uint64_t uuid, managed::utf8_view chain, math::vector3* position) -> void;

  static auto animator_clear_ik_hint(std::uint64_t uuid, managed::utf8_view chain) -> void;

  /** @brief How far an IK chain follows its goal position and rotation, 0 to 1 each. */
  static auto animator_set_ik_weights(std::uint64_t uuid, managed::utf8_view chain, std::float_t position_weight, std::float_t rotation_weight) -> void;

  /** @brief Turns a chain's automatic foot placement on or off, e.g. off for a body sinking into the ground or a ragdoll. */
  static auto animator_set_foot_placement(std::uint64_t uuid, managed::utf8_view chain, managed::bool32 enabled) -> void;

  /** @brief A joint's world position in the node's last evaluated pose (like Unity's Animator.GetBoneTransform); false, leaving the output alone, if the node has no pose or no such joint. */
  static auto animator_get_joint_position(std::uint64_t uuid, managed::utf8_view joint, math::vector3* out_position) -> managed::bool32;

  /** @brief The look-at goal (world space) and how much the head turns toward it, 0 to 1. */
  static auto animator_set_look_at(std::uint64_t uuid, math::vector3* position, std::float_t weight) -> void;

  /** @brief The current state of one layer (0 is the base layer); empty for an unknown layer. */
  static auto animator_get_layer_state_name(std::uint64_t uuid, std::int32_t layer, managed::utf8_buffer result) -> std::int32_t;

  static auto animator_get_layer_count(std::uint64_t uuid) -> std::int32_t;

  /** @brief A layer's index by name, -1 if the graph has none by that name. */
  static auto animator_get_layer_index(std::uint64_t uuid, managed::utf8_view name) -> std::int32_t;

  /** @brief A layer's runtime weight; always 1 for the base layer. */
  static auto animator_get_normalized_time(std::uint64_t uuid, std::int32_t layer) -> std::float_t;
  static auto animator_set_normalized_time(std::uint64_t uuid, std::int32_t layer, std::float_t time) -> void;
  static auto animator_get_cycle_offset(std::uint64_t uuid) -> std::float_t;
  static auto animator_set_cycle_offset(std::uint64_t uuid, std::float_t offset) -> void;
  static auto animator_get_layer_weight(std::uint64_t uuid, std::int32_t layer) -> std::float_t;

  /** @brief Sets a layer's runtime weight, clamped to [0, 1]; the base layer ignores it. */
  static auto animator_set_layer_weight(std::uint64_t uuid, std::int32_t layer, std::float_t weight) -> void;

  static auto animator_set_float(std::uint64_t uuid, managed::utf8_view name, std::float_t value) -> void;

  static auto animator_set_bool(std::uint64_t uuid, managed::utf8_view name, managed::bool32 value) -> void;

  static auto animator_set_int(std::uint64_t uuid, managed::utf8_view name, std::int32_t value) -> void;

  static auto animator_set_trigger(std::uint64_t uuid, managed::utf8_view name) -> void;

  static auto animator_get_float(std::uint64_t uuid, managed::utf8_view name) -> std::float_t;

  static auto animator_get_bool(std::uint64_t uuid, managed::utf8_view name) -> managed::bool32;

  static auto animator_get_int(std::uint64_t uuid, managed::utf8_view name) -> std::int32_t;

  static auto rigidbody_get_linear_velocity(std::uint64_t uuid, math::vector3* velocity) -> void;

  static auto rigidbody_set_linear_velocity(std::uint64_t uuid, math::vector3* velocity) -> void;

  static auto rigidbody_get_angular_velocity(std::uint64_t uuid, math::vector3* velocity) -> void;

  static auto rigidbody_set_angular_velocity(std::uint64_t uuid, math::vector3* velocity) -> void;

  static auto rigidbody_get_mass(std::uint64_t uuid, std::float_t* mass) -> void;

  /** @brief The body's collision_detection_mode as its underlying value; 0 (discrete) for a node without a rigidbody. */
  static auto rigidbody_get_collision_detection(std::uint64_t uuid) -> std::uint32_t;

  /** @brief Values other than discrete/continuous are ignored. */
  static auto rigidbody_set_collision_detection(std::uint64_t uuid, std::uint32_t mode) -> void;

  static auto rigidbody_set_mass(std::uint64_t uuid, std::float_t mass) -> void;

  static auto rigidbody_get_gravity_scale(std::uint64_t uuid, std::float_t* scale) -> void;

  static auto rigidbody_set_gravity_scale(std::uint64_t uuid, std::float_t scale) -> void;

  static auto rigidbody_add_force(std::uint64_t uuid, math::vector3* force) -> void;

  static auto rigidbody_add_torque(std::uint64_t uuid, math::vector3* torque) -> void;

  static auto node_find_by_name(managed::utf8_view name) -> std::uint64_t;

  static auto node_set_subtree_active(std::uint64_t uuid, managed::bool32 active) -> void;

  static auto node_find_child(std::uint64_t uuid, managed::utf8_view name) -> std::uint64_t;

  static auto node_create(managed::utf8_view name) -> std::uint64_t;

  /**
   * @brief Instantiates the prefab at @p path (project-relative) as a new subtree under @p parent_uuid (0 = top level).
   *
   * Scripts in the prefab are instantiated immediately if the scene is simulating.
   * An invalid @p parent_uuid leaves the instance at the top level.
   *
   * @return The new root's uuid, or 0 if @p path isn't a valid prefab.
   */
  static auto node_instantiate_prefab(managed::utf8_view path, std::uint64_t parent_uuid) -> std::uint64_t;

  static auto node_destroy(std::uint64_t uuid) -> void;

  static auto node_set_parent(std::uint64_t uuid, std::uint64_t parent_uuid) -> void;

  static auto node_set_active(std::uint64_t uuid, managed::bool32 active) -> void;

  static auto node_get_is_active(std::uint64_t uuid) -> managed::bool32;


  /** @brief Saves the active scene to @p path (project-relative) and registers it as a scene asset. */
  static auto scene_save(managed::utf8_view path) -> void;

  /** @brief Replaces the active scene with an empty one containing a default camera. Unsaved changes are discarded. */
  static auto scene_new() -> void;

  /** @brief Queues a load by scene-list name or path (see project::resolve_scene); outside the list, a path is still tried as-is. Returns the operation id and writes the scene's handle. */
  static auto scene_load_by_name(managed::utf8_view name_or_path, std::uint32_t mode, std::uint32_t* out_handle) -> std::uint32_t;

  /** @brief Queues a load by build index in the project's scene list; 0 (no operation) for a bad index. */
  static auto scene_load_by_index(std::int32_t build_index, std::uint32_t mode, std::uint32_t* out_handle) -> std::uint32_t;

  /** @brief scene_load_by_name, through scenes_module::load_scene_async. */
  static auto scene_load_async_by_name(managed::utf8_view name_or_path, std::uint32_t mode, std::uint32_t* out_handle) -> std::uint32_t;

  /** @brief scene_load_by_index, through scenes_module::load_scene_async. */
  static auto scene_load_async_by_index(std::int32_t build_index, std::uint32_t mode, std::uint32_t* out_handle) -> std::uint32_t;

  static auto scene_get_operation_progress(std::uint32_t operation) -> std::float_t;

  static auto scene_get_allow_activation(std::uint32_t operation) -> managed::bool32;

  static auto scene_set_allow_activation(std::uint32_t operation, managed::bool32 allow) -> void;

  /** @brief Queues unloading a loaded scene; returns the operation id. */
  static auto scene_unload(std::uint32_t handle) -> std::uint32_t;

  static auto scene_is_operation_done(std::uint32_t operation) -> managed::bool32;

  /** @brief Loaded scenes, not counting the persistent DontDestroyOnLoad scene (like Unity's sceneCount). */
  static auto scene_get_count() -> std::int32_t;

  /** @brief The loaded scene at @p index in load order, excluding the persistent one; invalid_scene_handle when out of range. */
  static auto scene_get_at(std::int32_t index) -> std::uint32_t;

  static auto scene_get_active() -> std::uint32_t;

  static auto scene_set_active(std::uint32_t handle) -> managed::bool32;

  /** @brief A loaded scene by name (case-insensitive), path, or build index; invalid_scene_handle when none is loaded. */
  static auto scene_find_by_name(managed::utf8_view name) -> std::uint32_t;

  static auto scene_find_by_path(managed::utf8_view path) -> std::uint32_t;

  static auto scene_find_by_build_index(std::int32_t build_index) -> std::uint32_t;

  static auto scene_get_name(std::uint32_t handle, managed::utf8_buffer result) -> std::int32_t;

  static auto scene_get_path(std::uint32_t handle, managed::utf8_buffer result) -> std::int32_t;

  static auto scene_get_build_index(std::uint32_t handle) -> std::int32_t;

  static auto scene_is_loaded(std::uint32_t handle) -> managed::bool32;

  /** @brief The scene's top-level nodes; writes up to @p capacity uuids and returns the total. */
  static auto scene_get_root_nodes(std::uint32_t handle, std::uint64_t* out_node_uuids, std::uint32_t capacity) -> std::uint32_t;

  static auto scene_move_node(std::uint64_t node_uuid, std::uint32_t handle) -> managed::bool32;

  static auto node_dont_destroy_on_load(std::uint64_t node_uuid) -> void;

  static auto scene_count_in_build_settings() -> std::int32_t;

  /** @brief Sets which .particle_effect asset (project-relative @p path) the node's ParticleEffect plays. */
  static auto particle_effect_load(std::uint64_t uuid, managed::utf8_view path) -> void;

  static auto particle_effect_play(std::uint64_t uuid) -> void;

  static auto particle_effect_pause(std::uint64_t uuid) -> void;

  static auto particle_effect_stop(std::uint64_t uuid) -> void;

  static auto particle_effect_get_loop(std::uint64_t uuid) -> managed::bool32;

  static auto particle_effect_set_loop(std::uint64_t uuid, managed::bool32 value) -> void;

  static auto particle_effect_get_is_playing(std::uint64_t uuid) -> managed::bool32;

  /** @brief Loads a project-relative audio clip; 0 when it can't be resolved. */
  static auto audio_clip_load(managed::utf8_view path) -> std::uint64_t;

  static auto audio_clip_is_loaded(std::uint64_t clip_uuid) -> managed::bool32;

  /** @brief Seconds; 0 until loaded. */
  static auto audio_clip_get_length(std::uint64_t clip_uuid) -> std::float_t;

  static auto audio_clip_get_channels(std::uint64_t clip_uuid) -> std::uint32_t;

  static auto audio_clip_get_frequency(std::uint64_t clip_uuid) -> std::uint32_t;

  static auto audio_source_get_settings(std::uint64_t uuid, audio_source_data* out_value) -> void;

  static auto audio_source_set_settings(std::uint64_t uuid, const audio_source_data* value) -> void;

  /** @brief The assigned clip's uuid, or 0. */
  static auto audio_source_get_clip(std::uint64_t uuid) -> std::uint64_t;

  /** @brief 0 clears the clip. */
  static auto audio_source_set_clip(std::uint64_t uuid, std::uint64_t clip_uuid) -> void;

  /** @brief The output mixer group's name; "Master" when unset or unknown. */
  static auto audio_source_get_output_group(std::uint64_t uuid, managed::utf8_buffer result) -> std::int32_t;

  /** @brief Routes to the first mixer group named @p name; false (and unchanged) if there is none. */
  static auto audio_source_set_output_group(std::uint64_t uuid, managed::utf8_view name) -> managed::bool32;

  /** @brief Restarts from the beginning, like Unity's AudioSource.Play. */
  static auto audio_source_play(std::uint64_t uuid) -> void;

  static auto audio_source_pause(std::uint64_t uuid) -> void;

  /** @brief Resumes a paused source where it left off; no-op otherwise. */
  static auto audio_source_unpause(std::uint64_t uuid) -> void;

  static auto audio_source_stop(std::uint64_t uuid) -> void;

  static auto audio_source_get_is_playing(std::uint64_t uuid) -> managed::bool32;

  static auto audio_source_get_time(std::uint64_t uuid) -> std::float_t;

  static auto audio_source_set_time(std::uint64_t uuid, std::float_t seconds) -> void;

  /** @brief Plays @p clip_uuid once from the source's position, output group and spatial setting, without interrupting its own clip. */
  static auto audio_source_play_one_shot(std::uint64_t uuid, std::uint64_t clip_uuid, std::float_t volume_scale) -> void;

  static auto audio_listener_get_volume(std::uint64_t uuid) -> std::float_t;

  static auto audio_listener_set_volume(std::uint64_t uuid, std::float_t volume) -> void;

  static auto audio_play_clip_at_point(std::uint64_t clip_uuid, math::vector3* position, std::float_t volume) -> void;

  /** @brief Overrides the first mixer group named @p name for this session; false if there is none. */
  static auto audio_set_mixer_group_volume(managed::utf8_view name, std::float_t volume) -> managed::bool32;

  /** @brief The group's own volume including any session override; 1 for an unknown group. */
  static auto audio_get_mixer_group_volume(managed::utf8_view name) -> std::float_t;

  static auto audio_reset_mixer_group_volume(managed::utf8_view name) -> void;

  static auto input_is_key_pressed(platform::key key) -> managed::bool32;

  static auto input_is_key_down(platform::key key) -> managed::bool32;

  static auto input_is_key_released(platform::key key) -> managed::bool32;

  static auto input_is_mouse_button_pressed(platform::mouse_button mouse_button) -> managed::bool32;

  static auto input_is_mouse_button_down(platform::mouse_button mouse_button) -> managed::bool32;

  static auto input_is_mouse_button_released(platform::mouse_button mouse_button) -> managed::bool32;

  static auto input_mouse_position(math::vector2* position) -> void;

  static auto input_scroll_delta(math::vector2* scroll_delta) -> void;

  static auto input_mouse_delta(math::vector2* mouse_delta) -> void;

  static auto input_get_mouse_mode() -> platform::mouse_mode;

  static auto input_set_mouse_mode(platform::mouse_mode mode) -> void;

  static auto input_get_key_label(platform::key key, managed::utf8_buffer result) -> std::int32_t;

  static auto input_is_gamepad_connected(std::int32_t device) -> managed::bool32;

  static auto input_get_gamepad_name(std::int32_t device, managed::utf8_buffer result) -> std::int32_t;

  static auto input_is_gamepad_button_pressed(std::int32_t device, platform::gamepad_button button) -> managed::bool32;

  static auto input_is_gamepad_button_down(std::int32_t device, platform::gamepad_button button) -> managed::bool32;

  static auto input_is_gamepad_button_released(std::int32_t device, platform::gamepad_button button) -> managed::bool32;

  static auto input_get_gamepad_axis(std::int32_t device, platform::gamepad_axis axis) -> std::float_t;

  static auto input_add_gamepad_mappings(managed::utf8_view mappings) -> managed::bool32;

  static auto input_is_action_pressed(std::uint64_t action, managed::bool32 exact_match) -> managed::bool32;

  static auto input_is_action_just_pressed(std::uint64_t action, managed::bool32 exact_match) -> managed::bool32;

  static auto input_is_action_just_released(std::uint64_t action, managed::bool32 exact_match) -> managed::bool32;

  static auto input_get_action_strength(std::uint64_t action, managed::bool32 exact_match) -> std::float_t;

  static auto input_get_action_raw_strength(std::uint64_t action, managed::bool32 exact_match) -> std::float_t;

  static auto input_get_axis(std::uint64_t negative, std::uint64_t positive) -> std::float_t;

  static auto input_get_vector(std::uint64_t negative_x, std::uint64_t positive_x, std::uint64_t negative_y, std::uint64_t positive_y, std::float_t deadzone, math::vector2* result) -> void;

  /** @brief This frame's first pressed event (see input::input_module::pressed_event), while the game has input. */
  static auto input_try_get_pressed_event(input_event_data* event) -> managed::bool32;

  static auto input_event_get_display_string(const input_event_data* event, managed::utf8_buffer result) -> std::int32_t;

  static auto input_map_add_action(managed::utf8_view name, std::float_t deadzone) -> managed::bool32;

  static auto input_map_erase_action(std::uint64_t action) -> managed::bool32;

  static auto input_map_has_action(std::uint64_t action) -> managed::bool32;

  static auto input_map_get_action_count() -> std::int32_t;

  static auto input_map_get_action_name(std::int32_t index, managed::utf8_buffer result) -> std::int32_t;

  static auto input_map_action_add_event(std::uint64_t action, const input_event_data* event) -> managed::bool32;

  static auto input_map_action_erase_event(std::uint64_t action, const input_event_data* event) -> managed::bool32;

  static auto input_map_action_erase_events(std::uint64_t action) -> managed::bool32;

  static auto input_map_action_get_event_count(std::uint64_t action) -> std::int32_t;

  static auto input_map_action_get_event(std::uint64_t action, std::int32_t index, input_event_data* event) -> managed::bool32;

  static auto input_map_action_set_deadzone(std::uint64_t action, std::float_t deadzone) -> managed::bool32;

  static auto input_map_action_get_deadzone(std::uint64_t action) -> std::float_t;

  static auto input_map_load_from_project_settings() -> void;

  static auto input_map_save_overrides() -> managed::bool32;

  static auto input_map_load_overrides() -> managed::bool32;

  /**
   * @brief The ray from a camera through a screen point.
   *
   * @param uuid The camera node's id.
   * @param ray The ray, written on success.
   * @param position The point, in window pixels.
   */
  static auto camera_screen_point_to_ray(std::uint64_t uuid, math::ray* ray, math::vector2* position) -> void;

  /**
   * @brief Inverse of camera_screen_point_to_ray.
   *
   * @param uuid The camera node's id.
   * @param world_position The point to project.
   * @param out_position The window pixel, written on success.
   *
   * @return False, leaving out_position untouched, if world_position is behind the camera.
   */
  static auto camera_world_to_screen_point(std::uint64_t uuid, math::vector3* world_position, math::vector2* out_position) -> managed::bool32;

  /**
   * @brief The active scene's active camera.
   *
   * @return Its node id, or 0 without one.
   */
  static auto camera_get_main() -> std::uint64_t;

  /**
   * @brief Every camera that isn't inactive: those drawing into textures first, then the screen's, each by ascending priority.
   *
   * @param out_uuids Receives up to capacity node ids; may be null to only count.
   * @param capacity The size of out_uuids.
   *
   * @return The number of cameras, which may exceed capacity.
   */
  static auto camera_get_all(std::uint64_t* out_uuids, std::uint32_t capacity) -> std::uint32_t;

  /**
   * @brief Draws an on-demand camera with a target texture on the next frame.
   *
   * @param uuid The camera node's id.
   */
  static auto camera_render(std::uint64_t uuid) -> void;

  /**
   * @brief Reads every camera field except the post processing and the target.
   *
   * @param uuid The camera node's id.
   * @param out_value The fields.
   */
  static auto camera_get_settings(std::uint64_t uuid, camera_settings_data* out_value) -> void;

  /**
   * @brief Writes every camera field except the post processing and the target.
   *
   * @param uuid The camera node's id.
   * @param value The fields.
   */
  static auto camera_set_settings(std::uint64_t uuid, const camera_settings_data* value) -> void;

  /**
   * @brief The texture a camera draws into.
   *
   * @param uuid The camera node's id.
   *
   * @return The texture's handle, or 0 for the screen.
   */
  static auto camera_get_target(std::uint64_t uuid) -> std::uint64_t;

  /**
   * @brief Sets the texture a camera draws into.
   *
   * @param uuid The camera node's id.
   * @param texture The texture's handle, or 0 for the screen.
   */
  static auto camera_set_target(std::uint64_t uuid, std::uint64_t texture) -> void;

  static auto camera_get_viewport(math::vector2* viewport) -> void;

  static auto camera_get_viewport_offset(math::vector2* offset) -> void;

  static auto render_settings_set_wireframe_enabled(managed::bool32 enabled) -> void;

  static auto render_settings_get_wireframe_enabled() -> managed::bool32;

  /** @brief The camera's whole post processing; the managed side edits a copy and writes it back. */
  static auto camera_get_post_process(std::uint64_t uuid, post_process_data* out_value) -> void;

  static auto camera_set_post_process(std::uint64_t uuid, const post_process_data* value) -> void;

  /** @brief The node's world environment; the managed side edits a copy and writes it back. */
  static auto world_environment_get(std::uint64_t uuid, world_environment_data* out_value) -> void;

  static auto world_environment_set(std::uint64_t uuid, const world_environment_data* value) -> void;

  /** @brief The world environment's physical sky settings; the managed side edits a copy and writes it back. */
  static auto world_environment_get_atmosphere(std::uint64_t uuid, atmosphere_component_data* out_value) -> void;

  static auto world_environment_set_atmosphere(std::uint64_t uuid, const atmosphere_component_data* value) -> void;

  /** @brief The world environment's volumetric fog settings; the managed side edits a copy and writes it back. */
  static auto world_environment_get_volumetric_fog(std::uint64_t uuid, volumetric_fog_component_data* out_value) -> void;

  static auto world_environment_set_volumetric_fog(std::uint64_t uuid, const volumetric_fog_component_data* value) -> void;

  /** @brief The node's whole fog volume; the managed side edits a copy and writes it back. */
  static auto fog_volume_get(std::uint64_t uuid, fog_volume_component_data* out_value) -> void;

  static auto fog_volume_set(std::uint64_t uuid, const fog_volume_component_data* value) -> void;

  /** @brief The node's spot light color, intensity, range, cone angles and shadow flag; the managed side edits a copy and writes it back. */
  static auto spot_light_get(std::uint64_t uuid, spot_light_component_data* out_value) -> void;

  /** @brief Writes the fields spot_light_get reads, keeping the outer angle at least the inner one. */
  static auto spot_light_set(std::uint64_t uuid, const spot_light_component_data* value) -> void;

  /**
   * @brief Reads the scripted fields of a node's point light. Logs an error if it has none.
   *
   * @param uuid The node.
   * @param out_value Receives the fields, untouched on failure.
   */
  static auto point_light_get(std::uint64_t uuid, point_light_component_data* out_value) -> void;

  /**
   * @brief Writes the fields point_light_get reads. Logs an error if the node has no point light.
   *
   * @param uuid The node.
   * @param value The fields. Intensity and range are kept at least 0.
   */
  static auto point_light_set(std::uint64_t uuid, const point_light_component_data* value) -> void;

  /** @brief The node whose world environment the camera uses instead of the scene's, or 0 for the scene's. */
  static auto camera_get_environment(std::uint64_t uuid) -> std::uint64_t;

  static auto camera_set_environment(std::uint64_t uuid, std::uint64_t environment) -> void;

  /** @brief The node's whole decal; the managed side edits a copy and writes it back. */
  static auto decal_get(std::uint64_t uuid, decal_component_data* out_value) -> void;

  static auto decal_set(std::uint64_t uuid, const decal_component_data* value) -> void;

  /** @brief The node's reflection probe settings; the managed side edits a copy and writes it back. */
  static auto reflection_probe_get(std::uint64_t uuid, reflection_probe_component_data* out_value) -> void;

  static auto reflection_probe_set(std::uint64_t uuid, const reflection_probe_component_data* value) -> void;

  /** @brief Game seconds since the last frame: real frame time scaled by the time scale. */
  static auto time_delta_time(std::float_t* delta_time) -> void;

  /** @brief Real seconds since the last frame, ignoring the time scale. */
  static auto time_unscaled_delta_time() -> std::float_t;

  /** @brief Seconds per fixed_update step. */
  static auto time_fixed_delta_time() -> std::float_t;

  static auto time_get_time_scale() -> std::float_t;

  static auto time_set_time_scale(std::float_t value) -> void;

  static auto render_settings_get_msaa_samples() -> std::uint32_t;

  /** @brief Sets the project's MSAA samples (1, 2, 4 or 8); the renderer picks it up next frame, clamped to the device. */
  static auto render_settings_set_msaa_samples(std::uint32_t samples) -> void;

  static auto render_settings_get_lod_bias() -> std::float_t;

  /** @brief Sets the project's LOD bias (see core::project::lod_bias); applies next frame. */
  static auto render_settings_set_lod_bias(std::float_t bias) -> void;

  static auto render_settings_get_occlusion_culling() -> managed::bool32;

  /** @brief Turns the project's occlusion culling (see core::project::occlusion_culling) on or off; applies next frame. */
  static auto render_settings_set_occlusion_culling(managed::bool32 enabled) -> void;

  /** @brief The project's volumetric fog froxels across the screen (see core::project::volumetric_fog_volume_size). */
  static auto render_settings_get_volumetric_fog_volume_size() -> std::uint32_t;

  /** @brief Sets the project's volumetric fog froxels across the screen, clamped to 16..256; the fog volumes are rebuilt next frame. */
  static auto render_settings_set_volumetric_fog_volume_size(std::uint32_t size) -> void;

  /** @brief The project's volumetric fog depth slices (see core::project::volumetric_fog_volume_depth). */
  static auto render_settings_get_volumetric_fog_volume_depth() -> std::uint32_t;

  /** @brief Sets the project's volumetric fog depth slices, clamped to 16..256; the fog volumes are rebuilt next frame. */
  static auto render_settings_set_volumetric_fog_volume_depth(std::uint32_t depth) -> void;

  /** @brief Whether the project blurs the volumetric fog (see core::project::volumetric_fog_use_filter). */
  static auto render_settings_get_volumetric_fog_filter() -> managed::bool32;

  /** @brief Turns the project's volumetric fog blur on or off; applies next frame. */
  static auto render_settings_set_volumetric_fog_filter(managed::bool32 enabled) -> void;

  /**
   * @brief Raycasts against the active scene's colliders and terrain.
   *
   * @p layer_mask is the raw bits of a Sbx.Core.Physics.LayerMask (0xFFFFFFFF = every layer).
   *
   * @return False, leaving every out parameter untouched, when nothing was hit within max_distance.
   */
  static auto physics_raycast(math::ray* ray, std::float_t max_distance, std::uint32_t layer_mask, std::uint64_t* out_node_uuid, math::vector3* out_point, math::vector3* out_normal, std::float_t* out_distance) -> managed::bool32;

  /**
   * @brief Every node whose collider overlaps the sphere (see physics_module::query_sphere_contacts).
   *
   * Writes at most @p capacity uuids to @p out_node_uuids.
   *
   * @return The total number of overlapping nodes, which may exceed @p capacity.
   */
  static auto physics_overlap_sphere(math::vector3* center, std::float_t radius, std::uint32_t layer_mask, std::uint64_t* out_node_uuids, std::uint32_t capacity) -> std::uint32_t;

  static auto character_controller_get_settings(std::uint64_t uuid, character_controller_data* out_value) -> void;

  static auto character_controller_set_settings(std::uint64_t uuid, const character_controller_data* value) -> void;

  static auto character_controller_get_is_grounded(std::uint64_t uuid) -> managed::bool32;

  /** @brief The last move's collision_below/above/sides flags. */
  static auto character_controller_get_flags(std::uint64_t uuid) -> std::uint32_t;

  static auto character_controller_get_velocity(std::uint64_t uuid, math::vector3* out_velocity) -> void;

  /** @brief See physics_module::move_character; returns the move's collision flags. */
  static auto character_controller_move(std::uint64_t uuid, math::vector3* displacement) -> std::uint32_t;

  /** @brief See physics_module::simple_move_character. */
  static auto character_controller_simple_move(std::uint64_t uuid, math::vector3* speed) -> managed::bool32;

  /** @brief Sweeps @p shape along @p direction (see physics_module::shape_cast); triggers included. */
  static auto physics_shape_cast(const physics_shape_data* shape, math::vector3* direction, std::float_t max_distance, std::uint32_t layer_mask, std::uint64_t* out_node_uuid, math::vector3* out_point, math::vector3* out_normal, std::float_t* out_distance) -> managed::bool32;

  /** @brief Every distinct node overlapping @p shape; writes up to @p capacity and returns the total. */
  static auto physics_overlap_shape(const physics_shape_data* shape, std::uint32_t layer_mask, std::uint64_t* out_node_uuids, std::uint32_t capacity) -> std::uint32_t;

  static auto debug_draw_line(math::vector3* start, math::vector3* end, math::color* color) -> void;

  static auto debug_draw_wire_sphere(math::vector3* center, std::float_t radius, math::color* color) -> void;

  static auto debug_draw_wire_box(math::vector3* center, math::quaternion* rotation, math::vector3* half_extents, math::color* color) -> void;

  static auto debug_draw_wire_circle(math::vector3* center, math::vector3* normal, std::float_t radius, math::color* color) -> void;

  /** @brief Bakes the navmesh from the active scene's static geometry. Returns whether any usable polygons were produced. */
  static auto nav_bake(std::float_t agent_radius, std::float_t agent_height, std::float_t agent_max_slope, std::float_t agent_max_climb, std::float_t cell_size, std::float_t cell_height, std::float_t region_min_size, std::float_t region_merge_size, std::float_t edge_max_length, std::float_t edge_max_error, std::int32_t verts_per_poly) -> managed::bool32;

  static auto nav_has_navmesh() -> managed::bool32;

  /** @brief The closest point on the navmesh to @p point. False, leaving out_result untouched, if there's no navmesh. */
  static auto nav_sample_position(math::vector3* point, std::int32_t profile, math::vector3* out_result) -> managed::bool32;

  /** @brief The area id of the navmesh polygon nearest to @p point on a profile's navmesh, or -1 if there is no navmesh, no such profile or no polygon. */
  static auto nav_get_area_at(math::vector3* point, std::int32_t profile) -> std::int32_t;

  /** @brief Requests a path to @p target. False if there's no navmesh, the node has no nav_agent, or no path was found. */
  static auto nav_move_group(std::uint64_t* uuids, std::int32_t count, math::vector3* targets, std::int32_t target_count) -> std::int32_t;
  static auto bone_attachment_get_joint(std::uint64_t uuid, managed::utf8_buffer result) -> std::int32_t;
  static auto bone_attachment_set_joint(std::uint64_t uuid, managed::utf8_view joint) -> void;
  static auto nav_agent_set_destination(std::uint64_t uuid, math::vector3* target) -> managed::bool32;

  /** @brief nav_agent_state as a byte: 0 = Idle, 1 = Moving, 2 = TargetUnreachable. */
  static auto nav_agent_get_state(std::uint64_t uuid) -> std::uint8_t;

  static auto nav_agent_get_velocity(std::uint64_t uuid, math::vector3* out_velocity) -> void;

  static auto nav_agent_set_velocity(std::uint64_t uuid, const math::vector3* velocity) -> void;

  static auto nav_agent_get_remaining_distance(std::uint64_t uuid, std::float_t* out_distance) -> void;

  static auto nav_agent_get_radius(std::uint64_t uuid, std::float_t* out_radius) -> void;
  static auto nav_agent_set_radius(std::uint64_t uuid, std::float_t radius) -> void;

  /** @brief Agents whose height gap exceeds half the sum of their heights never collide, even when close in X/Z. */
  static auto nav_agent_get_height(std::uint64_t uuid, std::float_t* out_height) -> void;
  static auto nav_agent_set_height(std::uint64_t uuid, std::float_t height) -> void;

  /** @brief Height of the node's pivot above the navmesh surface (half the height for a centered capsule, 0 for a foot pivot). */
  static auto nav_agent_get_base_offset(std::uint64_t uuid, std::float_t* out_base_offset) -> void;
  static auto nav_agent_set_base_offset(std::uint64_t uuid, std::float_t base_offset) -> void;

  static auto nav_agent_get_speed(std::uint64_t uuid, std::float_t* out_speed) -> void;
  static auto nav_agent_set_speed(std::uint64_t uuid, std::float_t speed) -> void;

  static auto nav_agent_get_acceleration(std::uint64_t uuid, std::float_t* out_acceleration) -> void;
  static auto nav_agent_set_acceleration(std::uint64_t uuid, std::float_t acceleration) -> void;

  /** @brief Whether the crowd turns the node to face its velocity. */
  static auto nav_agent_get_update_rotation(std::uint64_t uuid) -> managed::bool32;
  static auto nav_agent_set_update_rotation(std::uint64_t uuid, managed::bool32 value) -> void;

  /** @brief Bakes one navmesh per agent profile. @p profiles points at @p count nav_settings laid out like Sbx.Core.Physics.NavProfile. */
  static auto nav_bake_profiles(physics::nav_settings* profiles, std::int32_t count) -> managed::bool32;

  /** @brief How many profiles the current navmeshes were baked for, 0 without a navmesh. */
  static auto nav_get_profile_count() -> std::int32_t;

  /** @brief Writes the corners of a path between two points into @p out_corners and returns how many, or -1 if there is no path. The first corner is the start and the last the end. */
  static auto nav_find_path(math::vector3* start, math::vector3* end, std::int32_t profile, std::int32_t filter, math::vector3* out_corners, std::int32_t capacity) -> std::int32_t;

  /** @brief Walks a straight line over the navmesh. True if the line is blocked, with the point where it stops in @p out_hit. */
  static auto nav_raycast(math::vector3* start, math::vector3* end, std::int32_t profile, std::int32_t filter, math::vector3* out_hit) -> managed::bool32;

  /** @brief Moves a point toward another one while staying on the navmesh. False if the start is not near the navmesh. */
  static auto nav_move_along_surface(math::vector3* start, math::vector3* end, std::int32_t profile, std::int32_t filter, math::vector3* out_result) -> managed::bool32;

  /** @brief Adds a runtime obstacle. @p shape is 0 for a cylinder, 1 for a box. Returns its id, or 0 if no profile was baked with runtime obstacles. */
  static auto nav_add_obstacle(std::uint8_t shape, math::vector3* center, math::vector3* half_extents, std::float_t yaw) -> std::uint32_t;

  static auto nav_remove_obstacle(std::uint32_t id) -> managed::bool32;

  /** @brief Tiles waiting for a rebuild after obstacle changes. */
  static auto nav_get_pending_tiles() -> std::int32_t;

  /** @brief Sets what walking through an area costs for a filter slot. Infinity blocks the area. False if the slot or area is out of range or the cost is not above 0. */
  static auto nav_set_area_cost(std::int32_t filter, std::int32_t area, std::float_t cost) -> managed::bool32;

  static auto nav_agent_get_following(std::uint64_t uuid) -> managed::bool32;
  static auto nav_agent_set_following(std::uint64_t uuid, managed::bool32 value) -> void;

  /** @brief The point a following agent walks to. Set it every frame while following. */
  static auto nav_agent_set_follow_goal(std::uint64_t uuid, math::vector3* goal) -> void;

  static auto nav_area_get_area(std::uint64_t uuid) -> std::int32_t;
  static auto nav_area_set_area(std::uint64_t uuid, std::int32_t area) -> void;

  /** @brief Which agent profile, and so which baked navmesh, the agent walks on. */
  static auto nav_agent_get_profile(std::uint64_t uuid) -> std::int32_t;
  static auto nav_agent_set_profile(std::uint64_t uuid, std::int32_t value) -> void;

  /** @brief Agents with the same nonzero group never push each other apart. */
  static auto nav_agent_get_group(std::uint64_t uuid) -> std::int32_t;
  static auto nav_agent_set_group(std::uint64_t uuid, std::int32_t value) -> void;

  /** @brief An agent is only pushed aside by agents of equal or higher priority. */
  static auto nav_agent_get_priority(std::uint64_t uuid) -> std::int32_t;
  static auto nav_agent_set_priority(std::uint64_t uuid, std::int32_t value) -> void;

  /** @brief Which path cost filter slot the agent plans with. */
  static auto nav_agent_get_filter_index(std::uint64_t uuid) -> std::int32_t;
  static auto nav_agent_set_filter_index(std::uint64_t uuid, std::int32_t value) -> void;

  static auto nav_agent_get_speed_cap(std::uint64_t uuid, std::float_t* out_value) -> void;
  static auto nav_agent_set_speed_cap(std::uint64_t uuid, std::float_t value) -> void;
  static auto nav_agent_get_cohesion(std::uint64_t uuid, std::float_t* out_value) -> void;
  static auto nav_agent_set_cohesion(std::uint64_t uuid, std::float_t value) -> void;
  static auto nav_agent_get_cohesion_radius(std::uint64_t uuid, std::float_t* out_value) -> void;
  static auto nav_agent_set_cohesion_radius(std::uint64_t uuid, std::float_t value) -> void;

  static auto nav_agent_get_min_turn_radius(std::uint64_t uuid, std::float_t* out_value) -> void;
  static auto nav_agent_set_min_turn_radius(std::uint64_t uuid, std::float_t value) -> void;
  static auto nav_agent_get_max_turn_rate(std::uint64_t uuid, std::float_t* out_value) -> void;
  static auto nav_agent_set_max_turn_rate(std::uint64_t uuid, std::float_t value) -> void;

  static auto nav_agent_get_corner_smoothing(std::uint64_t uuid, std::float_t* out_value) -> void;
  static auto nav_agent_set_corner_smoothing(std::uint64_t uuid, std::float_t value) -> void;

  /** @brief Regenerates the active scene's terrain, replacing any previous one. */
  static auto terrain_generate(std::uint32_t width, std::uint32_t depth, std::float_t cell_size, std::float_t frequency, std::float_t amplitude, std::uint32_t octaves) -> void;

  /** @brief See terrain_module::load; @p path is relative to the assets directory. */
  static auto terrain_load(managed::utf8_view path, std::float_t cell_size, std::float_t height_scale) -> managed::bool32;

  /** @brief See terrain_module::create; @p heights holds width * depth values. */
  static auto terrain_create(std::uint32_t width, std::uint32_t depth, std::float_t cell_size, std::float_t* heights) -> managed::bool32;

  /** @brief See terrain_module::set_heights; @p heights holds width * depth values. */
  static auto terrain_set_heights(std::uint32_t x, std::uint32_t z, std::uint32_t width, std::uint32_t depth, std::float_t* heights) -> managed::bool32;

  /** @brief Copies a rectangle of height samples into @p out_heights, which holds width * depth values; false without terrain or outside the grid. */
  static auto terrain_get_heights(std::uint32_t x, std::uint32_t z, std::uint32_t width, std::uint32_t depth, std::float_t* out_heights) -> managed::bool32;

  /** @brief The grid's samples along X and Z and their distance, all 0 if no terrain exists. */
  static auto terrain_get_size(std::uint32_t* out_width, std::uint32_t* out_depth, std::float_t* out_cell_size) -> void;

  /** @brief See terrain_module::set_material; 0 restores the default material. */
  static auto terrain_set_material(std::uint64_t material_uuid) -> void;

  static auto terrain_get_pixel_error() -> std::float_t;

  static auto terrain_set_pixel_error(std::float_t pixels) -> void;

  /** @brief Terrain height at @p world_xz, 0 if no terrain exists. */
  static auto terrain_sample_height(math::vector2* world_xz, std::float_t* out_height) -> void;

  /** @brief Terrain normal at @p world_xz, +Y if no terrain exists. */
  static auto terrain_sample_normal(math::vector2* world_xz, math::vector3* out_normal) -> void;

  /** @brief math::noise::simplex, roughly in [-1, 1]. */
  static auto math_noise_simplex(std::float_t x, std::float_t y, std::float_t z) -> std::float_t;

  /** @brief math::noise::fractal (multi-octave simplex), roughly in [-1, 1]. */
  static auto math_noise_fractal(std::float_t x, std::float_t y, std::float_t z, std::uint32_t octaves, std::float_t lacunarity, std::float_t gain) -> std::float_t;

  /**
   * @brief Builds a mesh from raw vertex/index data for the node's mesh_renderer, creating the component and a material on first use.
   *
   * The node's material is reused across calls: create_material has a fixed capacity that per-frame calls would exhaust.
   * @p uv1s is optional (nullptr = zeros).
   * @p colors is optional (nullptr = opaque white) and multiplies the material's base color; @p tint is a single whole-mesh color.
   * The mesh is swapped in by apply_pending_geometry.
   */
  static auto mesh_renderer_set_geometry(std::uint64_t uuid, math::vector3* positions, math::vector3* normals, math::vector2* uvs, math::vector2* uv1s, math::color* colors, std::uint32_t vertex_count, std::uint32_t* indices, std::uint32_t index_count, math::color* tint) -> void;

  /** @brief Assigns a material to one submesh slot, creating the component and growing the slots as needed. material_uuid 0 clears the slot. */
  static auto mesh_renderer_set_material(std::uint64_t uuid, std::uint32_t submesh_index, std::uint64_t material_uuid) -> void;

  /** @brief The node's mesh_renderer LOD bias; 1 without one. */
  static auto mesh_renderer_get_lod_bias(std::uint64_t uuid) -> std::float_t;

  /** @brief Sets the node's mesh_renderer LOD bias (at least 0.01); no-op without one. */
  static auto mesh_renderer_set_lod_bias(std::uint64_t uuid, std::float_t bias) -> void;

  /** @brief Sets the material drawn over every submesh of the node's mesh_renderer; material_uuid 0 clears it, no-op without a mesh_renderer. */
  static auto mesh_renderer_set_material_overlay(std::uint64_t uuid, std::uint64_t material_uuid) -> void;

  /** @brief The node's instanced_mesh_renderer LOD bias; 1 without one. */
  static auto instanced_mesh_renderer_get_lod_bias(std::uint64_t uuid) -> std::float_t;

  /** @brief Sets the node's instanced_mesh_renderer LOD bias (at least 0.01); no-op without one. */
  static auto instanced_mesh_renderer_set_lod_bias(std::uint64_t uuid, std::float_t bias) -> void;

  /** @brief The mesh every instance draws, creating the instanced_mesh_renderer and a default material as needed. Swapped in by apply_pending_geometry. */
  static auto instanced_mesh_renderer_set_geometry(std::uint64_t uuid, math::vector3* positions, math::vector3* normals, math::vector2* uvs, math::color* colors, std::uint32_t vertex_count, std::uint32_t* indices, std::uint32_t index_count) -> void;

  /** @brief Sets the material override for every submesh; 0 clears it, so each submesh uses its own material. */
  static auto instanced_mesh_renderer_set_material(std::uint64_t uuid, std::uint64_t material_uuid) -> void;

  /** @brief Sets the atlases drawn in place of the mesh's own impostor atlases; 0 keeps the mesh's own. Each is loaded in the format its slot needs. */
  static auto instanced_mesh_renderer_set_impostor(std::uint64_t uuid, std::uint64_t color_uuid, std::uint64_t normal_uuid) -> void;

  /** @brief Instances a mesh asset (0 = none), replacing geometry from SetGeometry. */
  static auto instanced_mesh_renderer_set_mesh(std::uint64_t uuid, std::uint64_t mesh_uuid) -> void;

  /** @brief Loads a mesh asset by project-relative path. Returns its uuid, or 0 if the path isn't a mesh. */
  static auto mesh_load(managed::utf8_view path) -> std::uint64_t;

  /** @brief The built-in primitive mesh of a primitive_mesh_kind. Returns its uuid, or 0 for an unknown kind. */
  static auto mesh_primitive(std::uint32_t kind) -> std::uint64_t;

  /** @brief Whether a mesh asset's data has loaded. */
  static auto mesh_is_loaded(std::uint64_t mesh_uuid) -> managed::bool32;

  /** @brief Replaces every instance (count 0 = none). The GPU buffer is rebuilt by scene_renderer_module at render idle. */
  static auto instanced_mesh_renderer_set_instances(std::uint64_t uuid, scenes::instance_data* instances, std::uint32_t count) -> void;

  /** @brief Loads a .material by project-relative path. Returns its uuid, or 0 if the path isn't a material. */
  static auto material_load(managed::utf8_view path) -> std::uint64_t;

  /** @brief Absolute path of the active project's assets directory, for scripts reading their own data files. */
  static auto project_get_assets_directory(managed::utf8_buffer result) -> std::int32_t;

  static auto texture_load(managed::utf8_view path, std::uint32_t format) -> std::uint64_t;

  /** @brief Allocates an empty compute-writable storage image. format: 0 = RGBA8, 1 = R32 float, 2 = R8 unorm (Sbx.Core.TextureFormat order). */
  static auto texture_create_storage_image(std::uint32_t width, std::uint32_t height, std::uint32_t format) -> std::uint64_t;

  /**
   * @brief Copies a storage image's pixels into caller-sized @p out_pixels with a blocking GPU readback.
   *
   * format must match the image (0 = RGBA8, 1 = R32 float, 2 = R8 unorm); single-channel formats land in .r only.
   * Logs and does nothing on an invalid texture, a non-storage image, or mismatched size/format.
   */
  static auto texture_read_pixels(std::uint64_t texture_uuid, std::uint32_t width, std::uint32_t height, std::uint32_t format, math::color* out_pixels) -> void;

  /** @brief Frees the texture's bindless indices and GPU image. No-op if texture_uuid doesn't resolve. */
  static auto texture_release(std::uint64_t texture_uuid) -> void;

  /**
   * @brief Creates a texture a camera can draw into; free it with texture_release.
   *
   * @param width The width in pixels.
   * @param height The height in pixels.
   * @param format 0 for 8-bit color, 1 for 16-bit float color.
   *
   * @return The texture's handle.
   */
  static auto render_texture_create(std::uint32_t width, std::uint32_t height, std::uint32_t format) -> std::uint64_t;

  /**
   * @brief Loads a `.rendertexture` asset, shared like any loaded texture.
   *
   * @param path The asset's path, relative to the assets folder.
   *
   * @return The texture's handle, or 0 if the path isn't a render texture.
   */
  static auto render_texture_load(managed::utf8_view path) -> std::uint64_t;

  /** @brief A 2D texture array of the given layers, each exactly width x height. Returns 0 (and logs why) if any layer doesn't fit. */
  static auto texture2d_array_create(std::uint64_t* layer_uuids, std::uint32_t layer_count, std::uint32_t width, std::uint32_t height) -> std::uint64_t;

  static auto texture2d_array_is_resident(std::uint64_t array_uuid) -> managed::bool32;

  static auto texture2d_array_release(std::uint64_t array_uuid) -> void;

  /** @brief Puts a texture array into a material's generic slot (the shader reads texture_arrays[generic_textures[index]]). */
  static auto material_set_generic_texture_array(std::uint64_t material_uuid, std::uint32_t index, std::uint64_t array_uuid) -> void;

  /**
   * @brief Writes raw RGBA8 pixels (row-major, no padding) to a PNG on disk, for debugging compute output.
   *
   * @p path is a plain filesystem path, not an asset path; missing directories are created.
   *
   * @return False (and logs) on null pixels, zero size, or a failed write.
   */
  static auto debug_write_png(managed::utf8_view path, std::uint32_t width, std::uint32_t height, const std::uint8_t* rgba_pixels) -> managed::bool32;

  /**
   * @brief Whether a loaded texture's pixels have finished uploading. False for an unknown uuid, always true for storage images.
   *
   * Load() returns a valid handle immediately while the data streams in, so check this before sampling it in a compute shader.
   */
  static auto texture_is_resident(std::uint64_t texture_uuid) -> managed::bool32;

  /** @brief Loads a TTF as an SDF atlas font by project-relative path. Returns its uuid, or 0 on failure; glyphs arrive asynchronously (see font_is_resident). */
  static auto font_load(managed::utf8_view path) -> std::uint64_t;

  static auto font_is_resident(std::uint64_t font_uuid) -> managed::bool32;

  /** @brief False (out untouched) for a codepoint outside the font, or before it's resident. */
  static auto font_get_glyph(std::uint64_t font_uuid, std::uint32_t codepoint, font_glyph_data* out) -> managed::bool32;

  /** @brief x = line height, y = ascent, z = descent, per 1 unit of font size. */
  static auto font_get_metrics(std::uint64_t font_uuid, math::vector3* out) -> void;

  /** @brief Puts a font's SDF atlas (single channel, 0.5 = glyph edge) into a material's generic texture slot. */
  static auto material_set_generic_texture_font(std::uint64_t material_uuid, std::uint32_t index, std::uint64_t font_uuid) -> void;

  /** @brief Copies a material into a new, independently registered instance. Returns 0 if source_uuid doesn't resolve. */
  static auto material_create_instance(std::uint64_t source_uuid) -> std::uint64_t;

  /**
   * @brief Whether a loaded material's file content has been applied. False for an unknown uuid, always true for instances.
   *
   * Check this before CreateInstance on a loaded template: the copy is a one-time snapshot of whatever fields it has at that moment.
   */
  static auto material_is_loaded(std::uint64_t material_uuid) -> managed::bool32;

  /** @brief Frees a material instance's slot. No-op if material_uuid doesn't resolve; never call on a shared loaded material. */
  static auto material_release(std::uint64_t material_uuid) -> void;

  /**
   * @brief Overwrites one of a material's texture slots in place (0 albedo, 1 normal, 2 metallic_roughness, 3 occlusion, 4 emissive).
   *
   * Every handle to this material sees the change, so use an instance unless the change should be global.
   */
  static auto material_set_texture(std::uint64_t material_uuid, std::uint32_t slot, std::uint64_t texture_uuid) -> void;

  static auto material_set_generic_param(std::uint64_t material_uuid, std::uint32_t index, std::float_t x, std::float_t y, std::float_t z, std::float_t w) -> void;

  static auto material_set_generic_texture(std::uint64_t material_uuid, std::uint32_t index, std::uint64_t texture_uuid) -> void;

  /** @brief Whether the material's shader graph has a property named @p reference; false while the graph isn't resident. */
  static auto material_has_property(std::uint64_t material_uuid, managed::utf8_view reference) -> managed::bool32;

  /** @brief Writes a value property's own packed components (as many of x/y/z/w as its type has). False for an unknown reference or a texture property. */
  static auto material_set_property(std::uint64_t material_uuid, managed::utf8_view reference, std::float_t x, std::float_t y, std::float_t z, std::float_t w) -> managed::bool32;

  /** @brief Sets a texture property. False for an unknown reference or a value property. */
  static auto material_set_property_texture(std::uint64_t material_uuid, managed::utf8_view reference, std::uint64_t texture_uuid) -> managed::bool32;

  /** @brief Puts a texture array into a texture property's slot; the shader reads it as texture_arrays[index]. False for an unknown reference or a value property. */
  static auto material_set_property_texture_array(std::uint64_t material_uuid, managed::utf8_view reference, std::uint64_t array_uuid) -> managed::bool32;

  /** @brief Puts a font's SDF atlas into a texture property's slot. False for an unknown reference or a value property. */
  static auto material_set_property_font(std::uint64_t material_uuid, managed::utf8_view reference, std::uint64_t font_uuid) -> managed::bool32;

  // Script compute: every object is an opaque id into scripting_module::resources().
  // Functions returning bool log the reason and return false on misuse; the C# wrappers turn that into an exception.
  // Shader parameters bind by push_data field name via Slang reflection, type-checked against the setter.
  // Everything runs on the compute queue; dispatches are recorded into a command list and submitted together.

  /** @brief Allocates a host-visible storage buffer of max(count, 1) * stride bytes. access: 0 = upload (host writes, GPU reads), 1 = readback (GPU writes, host reads). Returns 0 on failure. */
  static auto compute_buffer_create(std::int32_t count, std::int32_t stride, std::uint32_t access) -> std::uint64_t;

  /** @brief Copies byte_count bytes into the buffer. False if the id is unknown or byte_count exceeds the buffer. */
  static auto compute_buffer_set_data(std::uint64_t id, const void* data, std::int32_t byte_count) -> managed::bool32;

  /** @brief Copies byte_count bytes out of a readback buffer. Only meaningful after the compute_commands that wrote it was submitted. */
  static auto compute_buffer_get_data(std::uint64_t id, void* data, std::int32_t byte_count) -> managed::bool32;

  /** @brief Retires the buffer. No-op for an unknown id. */
  static auto compute_buffer_release(std::uint64_t id) -> void;

  /** @brief Compiles and reflects a project-relative .slang path with a `compute_main` entry point. Returns 0 (and logs) if the file is missing, fails to compile, or its push_data doesn't fit the push-constant range. */
  static auto compute_shader_load(managed::utf8_view path) -> std::uint64_t;

  /** @brief Sets a scalar/vector field. kind must match the field's reflected kind; data points at exactly that field's size in bytes. */
  static auto compute_shader_set_value(std::uint64_t id, managed::utf8_view name, std::uint32_t kind, const void* data) -> managed::bool32;

  /** @brief Sets a sampled_texture (storage = false) or storage_texture (storage = true) field. */
  static auto compute_shader_set_texture(std::uint64_t id, managed::utf8_view name, std::uint64_t texture_uuid, managed::bool32 storage) -> managed::bool32;

  /** @brief Sets a pointer field to the buffer's device address. The buffer's stride must equal the pointee's reflected stride. */
  static auto compute_shader_set_buffer(std::uint64_t id, managed::utf8_view name, std::uint64_t buffer_id) -> managed::bool32;

  /** @brief Drops the shader's parameter state. The compiled shader/pipeline stay cached engine-side by path. */
  static auto compute_shader_release(std::uint64_t id) -> void;

  /** @brief Begins a command list on the compute queue. */
  static auto compute_commands_begin() -> std::uint64_t;

  /** @brief Records a dispatch with the shader's current parameters. False if any non-sampler field was never set. */
  static auto compute_commands_dispatch(std::uint64_t id, std::uint64_t shader_id, std::uint32_t group_count_x, std::uint32_t group_count_y, std::uint32_t group_count_z) -> managed::bool32;

  /**
   * @brief Submits the list. wait = true blocks until the GPU finishes and consumes the list.
   * wait = false returns immediately; poll compute_commands_is_complete, and keep every resource
   * the list uses alive until it reports true. Either way, results are then visible to later
   * sampling, transfer (ReadPixels) and host (GetData) reads.
   */
  static auto compute_commands_submit(std::uint64_t id, managed::bool32 wait) -> managed::bool32;

  /** @brief True once a list submitted with wait = false has finished on the GPU (or the id is unknown). Never blocks. */
  static auto compute_commands_is_complete(std::uint64_t id) -> managed::bool32;

  /** @brief Frees the list: discards it if never submitted, waits for it first if still running. No-op for an unknown id. */
  static auto compute_commands_release(std::uint64_t id) -> void;

  /** @brief The node whose button, toggle or slider has keyboard and gamepad focus, or 0. */
  static auto canvas_get_focused() -> std::uint64_t;

  static auto canvas_set_focused(std::uint64_t uuid) -> void;

  static auto canvas_get_sort_order(std::uint64_t uuid, std::int32_t* out_value) -> void;
  static auto canvas_set_sort_order(std::uint64_t uuid, std::int32_t value) -> void;
  static auto canvas_get_mode(std::uint64_t uuid, std::uint32_t* out_value) -> void;
  static auto canvas_set_mode(std::uint64_t uuid, std::uint32_t value) -> void;
  static auto canvas_get_billboard(std::uint64_t uuid) -> managed::bool32;
  static auto canvas_set_billboard(std::uint64_t uuid, managed::bool32 value) -> void;
  static auto canvas_get_world_scale(std::uint64_t uuid, std::float_t* out_value) -> void;
  static auto canvas_set_world_scale(std::uint64_t uuid, std::float_t value) -> void;

  static auto rect_transform_get_anchor_min(std::uint64_t uuid, math::vector2* out_value) -> void;
  static auto rect_transform_set_anchor_min(std::uint64_t uuid, math::vector2* value) -> void;
  static auto rect_transform_get_anchor_max(std::uint64_t uuid, math::vector2* out_value) -> void;
  static auto rect_transform_set_anchor_max(std::uint64_t uuid, math::vector2* value) -> void;
  static auto rect_transform_get_anchored_position(std::uint64_t uuid, math::vector2* out_value) -> void;
  static auto rect_transform_set_anchored_position(std::uint64_t uuid, math::vector2* value) -> void;
  static auto rect_transform_get_size_delta(std::uint64_t uuid, math::vector2* out_value) -> void;
  static auto rect_transform_set_size_delta(std::uint64_t uuid, math::vector2* value) -> void;
  static auto rect_transform_get_pivot(std::uint64_t uuid, math::vector2* out_value) -> void;
  static auto rect_transform_set_pivot(std::uint64_t uuid, math::vector2* value) -> void;

  static auto ui_image_get_tint(std::uint64_t uuid, math::color* out_value) -> void;
  static auto ui_image_set_tint(std::uint64_t uuid, math::color* value) -> void;

  /** @brief Loads the sprite at a project-relative @p path. */
  static auto ui_image_load_sprite(std::uint64_t uuid, managed::utf8_view path) -> void;

  /** @brief Draws a texture that is already loaded, by its id. 0 clears the sprite. */
  static auto ui_image_set_sprite(std::uint64_t uuid, std::uint64_t texture_uuid) -> void;

  static auto ui_image_get_uv_rect(std::uint64_t uuid, math::vector4* out_value) -> void;
  static auto ui_image_set_uv_rect(std::uint64_t uuid, math::vector4* value) -> void;

  static auto ui_image_get_type(std::uint64_t uuid) -> std::uint32_t;
  static auto ui_image_set_type(std::uint64_t uuid, std::uint32_t value) -> void;

  static auto ui_image_get_fill_amount(std::uint64_t uuid, std::float_t* out_value) -> void;
  static auto ui_image_set_fill_amount(std::uint64_t uuid, std::float_t value) -> void;

  static auto ui_image_get_fill_reverse(std::uint64_t uuid) -> managed::bool32;
  static auto ui_image_set_fill_reverse(std::uint64_t uuid, managed::bool32 value) -> void;

  static auto ui_image_get_border(std::uint64_t uuid, math::vector4* out_value) -> void;
  static auto ui_image_set_border(std::uint64_t uuid, math::vector4* value) -> void;

  static auto ui_image_get_border_uv(std::uint64_t uuid, math::vector4* out_value) -> void;
  static auto ui_image_set_border_uv(std::uint64_t uuid, math::vector4* value) -> void;

  static auto ui_text_get_text(std::uint64_t uuid, managed::utf8_buffer result) -> std::int32_t;
  static auto ui_text_set_text(std::uint64_t uuid, managed::utf8_view value) -> void;
  static auto ui_text_get_font_size(std::uint64_t uuid, std::float_t* out_value) -> void;
  static auto ui_text_set_font_size(std::uint64_t uuid, std::float_t value) -> void;
  static auto ui_text_get_color(std::uint64_t uuid, math::color* out_value) -> void;
  static auto ui_text_set_color(std::uint64_t uuid, math::color* value) -> void;

  /**
   * @brief Applies every queued set_geometry/set_instances call and retires released instance buffers.
   *
   * Runs on render idle: replacing a mesh while the render thread records would retire buffers it still uses.
   */
  static auto apply_pending_geometry() -> void;

  static auto ui_text_get_alignment(std::uint64_t uuid, std::uint32_t* out_horizontal, std::uint32_t* out_vertical) -> void;

  static auto ui_text_set_alignment(std::uint64_t uuid, std::uint32_t horizontal, std::uint32_t vertical) -> void;

  static auto ui_input_field_get_text(std::uint64_t uuid, managed::utf8_buffer result) -> std::int32_t;

  static auto ui_input_field_set_text(std::uint64_t uuid, managed::utf8_view value) -> void;

  static auto ui_input_field_get_placeholder(std::uint64_t uuid, managed::utf8_buffer result) -> std::int32_t;

  static auto ui_input_field_set_placeholder(std::uint64_t uuid, managed::utf8_view value) -> void;

  /** @brief Reads the content type, the character limit (0 = none) and flags: 1 multi line, 2 read only, 4 interactable. */
  static auto ui_input_field_get_options(std::uint64_t uuid, std::uint32_t* out_content_type, std::uint32_t* out_character_limit, std::uint32_t* out_flags) -> void;

  static auto ui_input_field_set_options(std::uint64_t uuid, std::uint32_t content_type, std::uint32_t character_limit, std::uint32_t flags) -> void;

  /** @brief Loads the font at a project-relative @p path. */
  static auto ui_input_field_load_font(std::uint64_t uuid, managed::utf8_view path) -> void;

  static auto ui_input_field_get_font_size(std::uint64_t uuid, std::float_t* out_value) -> void;

  static auto ui_input_field_set_font_size(std::uint64_t uuid, std::float_t value) -> void;

  static auto ui_input_field_get_text_color(std::uint64_t uuid, math::color* out_value) -> void;

  /** @brief Also colors the caret. */
  static auto ui_input_field_set_text_color(std::uint64_t uuid, math::color* value) -> void;

  static auto ui_input_field_get_background_color(std::uint64_t uuid, math::color* out_value) -> void;

  static auto ui_input_field_set_background_color(std::uint64_t uuid, math::color* value) -> void;

  static auto ui_input_field_is_editing(std::uint64_t uuid) -> managed::bool32;

  /** @brief Focuses the field and starts editing it with all its text selected, or ends the edit when @p is_editing is false and it is the field being edited. */
  static auto ui_input_field_set_editing(std::uint64_t uuid, managed::bool32 is_editing) -> void;

  /** @brief The options joined with newlines. */
  static auto ui_dropdown_get_options(std::uint64_t uuid, managed::utf8_buffer result) -> std::int32_t;

  /** @brief Replaces the options with the newline-separated lines of @p value. */
  static auto ui_dropdown_set_options(std::uint64_t uuid, managed::utf8_view value) -> void;

  static auto ui_dropdown_get_value(std::uint64_t uuid) -> std::int32_t;

  static auto ui_dropdown_set_value(std::uint64_t uuid, std::int32_t value) -> void;

  static auto ui_text_get_formatting(std::uint64_t uuid, std::uint32_t* out_rich_text, std::uint32_t* out_wrap, std::uint32_t* out_overflow) -> void;

  static auto ui_text_set_formatting(std::uint64_t uuid, std::uint32_t rich_text, std::uint32_t wrap, std::uint32_t overflow) -> void;

  /** @brief Loads the font at a project-relative @p path. */
  static auto ui_text_load_font(std::uint64_t uuid, managed::utf8_view path) -> void;

  static auto ui_button_get_interactable(std::uint64_t uuid) -> managed::bool32;
  static auto ui_button_set_interactable(std::uint64_t uuid, managed::bool32 value) -> void;
  static auto ui_button_get_normal_color(std::uint64_t uuid, math::color* out_value) -> void;
  static auto ui_button_set_normal_color(std::uint64_t uuid, math::color* value) -> void;
  static auto ui_button_get_hovered_color(std::uint64_t uuid, math::color* out_value) -> void;
  static auto ui_button_set_hovered_color(std::uint64_t uuid, math::color* value) -> void;
  static auto ui_button_get_pressed_color(std::uint64_t uuid, math::color* out_value) -> void;
  static auto ui_button_set_pressed_color(std::uint64_t uuid, math::color* value) -> void;
  static auto ui_button_get_is_hovered(std::uint64_t uuid) -> managed::bool32;
  static auto ui_button_get_is_pressed(std::uint64_t uuid) -> managed::bool32;
  static auto ui_button_get_was_clicked(std::uint64_t uuid) -> managed::bool32;

  static auto canvas_group_get_alpha(std::uint64_t uuid, std::float_t* out_value) -> void;
  static auto canvas_group_set_alpha(std::uint64_t uuid, std::float_t value) -> void;
  static auto canvas_group_get_interactable(std::uint64_t uuid) -> managed::bool32;
  static auto canvas_group_set_interactable(std::uint64_t uuid, managed::bool32 value) -> void;
  static auto canvas_group_get_blocks_raycasts(std::uint64_t uuid) -> managed::bool32;
  static auto canvas_group_set_blocks_raycasts(std::uint64_t uuid, managed::bool32 value) -> void;
  static auto canvas_group_get_ignore_parent_groups(std::uint64_t uuid) -> managed::bool32;
  static auto canvas_group_set_ignore_parent_groups(std::uint64_t uuid, managed::bool32 value) -> void;

  static auto canvas_scaler_get_mode(std::uint64_t uuid) -> std::uint32_t;
  static auto canvas_scaler_set_mode(std::uint64_t uuid, std::uint32_t value) -> void;
  static auto canvas_scaler_get_reference_resolution(std::uint64_t uuid, math::vector2* out_value) -> void;
  static auto canvas_scaler_set_reference_resolution(std::uint64_t uuid, math::vector2* value) -> void;
  static auto canvas_scaler_get_match_width_or_height(std::uint64_t uuid, std::float_t* out_value) -> void;
  static auto canvas_scaler_set_match_width_or_height(std::uint64_t uuid, std::float_t value) -> void;

  /** @brief Screen pixels per canvas pixel on the current screen, for a canvas on top of the window. */
  static auto canvas_scaler_get_scale_factor(std::uint64_t uuid, std::float_t* out_value) -> void;

  /** @brief Whether the cursor is over an interactable UI element; world picking should check this first. */
  static auto canvas_wants_pointer_capture() -> managed::bool32;

  static auto ui_toggle_get_is_on(std::uint64_t uuid) -> managed::bool32;
  static auto ui_toggle_set_is_on(std::uint64_t uuid, managed::bool32 value) -> void;
  static auto ui_toggle_get_interactable(std::uint64_t uuid) -> managed::bool32;
  static auto ui_toggle_set_interactable(std::uint64_t uuid, managed::bool32 value) -> void;

  static auto ui_slider_get_value(std::uint64_t uuid, std::float_t* out_value) -> void;
  static auto ui_slider_set_value(std::uint64_t uuid, std::float_t value) -> void;
  static auto ui_slider_get_min_value(std::uint64_t uuid, std::float_t* out_value) -> void;
  static auto ui_slider_set_min_value(std::uint64_t uuid, std::float_t value) -> void;
  static auto ui_slider_get_max_value(std::uint64_t uuid, std::float_t* out_value) -> void;
  static auto ui_slider_set_max_value(std::uint64_t uuid, std::float_t value) -> void;
  static auto ui_slider_get_whole_numbers(std::uint64_t uuid) -> managed::bool32;
  static auto ui_slider_set_whole_numbers(std::uint64_t uuid, managed::bool32 value) -> void;
  static auto ui_slider_get_interactable(std::uint64_t uuid) -> managed::bool32;
  static auto ui_slider_set_interactable(std::uint64_t uuid, managed::bool32 value) -> void;

  static auto ui_scrollbar_get_value(std::uint64_t uuid, std::float_t* out_value) -> void;
  static auto ui_scrollbar_set_value(std::uint64_t uuid, std::float_t value) -> void;
  static auto ui_scrollbar_get_size(std::uint64_t uuid, std::float_t* out_value) -> void;
  static auto ui_scrollbar_set_size(std::uint64_t uuid, std::float_t value) -> void;
  static auto ui_scrollbar_get_interactable(std::uint64_t uuid) -> managed::bool32;
  static auto ui_scrollbar_set_interactable(std::uint64_t uuid, managed::bool32 value) -> void;

  static auto ui_scroll_rect_get_normalized_position(std::uint64_t uuid, math::vector2* out_value) -> void;
  static auto ui_scroll_rect_set_normalized_position(std::uint64_t uuid, math::vector2* value) -> void;
  static auto ui_scroll_rect_get_horizontal(std::uint64_t uuid) -> managed::bool32;
  static auto ui_scroll_rect_set_horizontal(std::uint64_t uuid, managed::bool32 value) -> void;
  static auto ui_scroll_rect_get_vertical(std::uint64_t uuid) -> managed::bool32;
  static auto ui_scroll_rect_set_vertical(std::uint64_t uuid, managed::bool32 value) -> void;
  static auto ui_scroll_rect_set_content(std::uint64_t uuid, std::uint64_t content) -> void;

  static auto ui_mask_get_show_mask_graphic(std::uint64_t uuid) -> managed::bool32;
  static auto ui_mask_set_show_mask_graphic(std::uint64_t uuid, managed::bool32 value) -> void;

  static auto layout_group_get(std::uint64_t uuid, managed::bool32 vertical, layout_group_data* out_value) -> void;

  static auto layout_group_set(std::uint64_t uuid, managed::bool32 vertical, const layout_group_data* value) -> void;

  static auto layout_element_get(std::uint64_t uuid, layout_element_data* out_value) -> void;

  static auto layout_element_set(std::uint64_t uuid, const layout_element_data* value) -> void;

  static auto content_size_fitter_get(std::uint64_t uuid, std::uint32_t* out_horizontal, std::uint32_t* out_vertical) -> void;

  static auto content_size_fitter_set(std::uint64_t uuid, std::uint32_t horizontal, std::uint32_t vertical) -> void;

  template<typename Type>
  static auto register_managed_component(std::string_view full_name, managed::assembly& core_assembly) -> void {
    auto& type = core_assembly.get_type(full_name);
  
    if (type) {
      _add_component_functions[type.get_type_id()] = [](scenes::node& node) -> void { 
        node.add_component<Type>();
      };
      _has_component_functions[type.get_type_id()] = [](const scenes::node& node) -> bool {
        return node.has_component<Type>();
      };
      _remove_component_functions[type.get_type_id()] = [](scenes::node& node) -> bool { 
        return node.remove_component<Type>();
      };
    } else {
      utility::logger<"scripting">::warn("No C# component class found for {}!", full_name);
    }
  }

private:

  inline static auto _add_component_functions = std::unordered_map<managed::type_id, std::function<void(scenes::node&)>>{};
  inline static auto _has_component_functions = std::unordered_map<managed::type_id, std::function<bool(const scenes::node&)>>{};
  inline static auto _remove_component_functions = std::unordered_map<managed::type_id, std::function<bool(scenes::node&)>>{};

}; // class interop

/**
 * @brief The component a script asks for, after checking that its node and the component still exist.
 *
 * Scripts can cache a component and keep using it after the node or component was destroyed, so every internal call that reads or writes a component other than the ones every node has goes through here instead of node::get_component.
 *
 * @tparam Component The component type.
 *
 * @param uuid The node's id, as the script passed it.
 * @param operation What the call was doing, for the error message.
 *
 * @return The component, or null (after logging) if the node or the component is gone.
 */
template<typename Component>
auto find_component(std::uint64_t uuid, std::string_view operation) -> memory::observer_ptr<Component> {
  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();

  auto& scene = scenes_module.active_scene();

  auto node = scene.find(math::uuid::from_value(uuid));

  if (!node.is_valid()) {
    utility::logger<"scripting">::error("{}: node {} does not exist", operation, uuid);
    return nullptr;
  }

  auto component = node.try_get_component<Component>();

  if (!component) {
    utility::logger<"scripting">::error("{}: node {} has no {}", operation, uuid, utility::type_name<Component>());
    return nullptr;
  }

  return component;
}

} // namespace sbx::scripting

#endif // LIBSBX_SCRIPTING_INTEROP_HPP_
