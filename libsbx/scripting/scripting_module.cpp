// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/scripting/scripting_module.hpp>

#include <algorithm>
#include <array>

#include <fmt/core.h>
#include <fmt/args.h>
#include <fmt/format.h>

#include <libsbx/utility/logger.hpp>
#include <libsbx/utility/exception.hpp>

#include <libsbx/core/engine.hpp>
#include <libsbx/core/executable_directory.hpp>

#include <libsbx/assets/assets_module.hpp>

#include <libsbx/scenes/scenes_module.hpp>
#include <libsbx/scenes/components.hpp>

#include <libsbx/particles/components.hpp>

#include <libsbx/canvas/components.hpp>

#include <libsbx/physics/nav/nav_area.hpp>

#include <libsbx/scripting/interop.hpp>
#include <libsbx/scripting/internal_call.hpp>
#include <libsbx/scripting/managed/field_info.hpp>

namespace sbx::scripting {

scripting_module::scripting_module() {
  const auto dotnet_dir = _dotnet_directory();

  auto config = scripting::managed::rumtime_config{
		.backend_path = dotnet_dir.generic_string(),
		.message_callback = nullptr,
		.exception_callback = _exception_callback
	};

  _runtime.initialize(config);

  _context = _runtime.create_assembly_load_context("ScriptingContext");

  auto core_assembly_path = std::filesystem::path{dotnet_dir / "Sbx.Core.dll"};

	_core_assembly = _context.load_assembly(core_assembly_path.string());

  register_internal_call<"Log_LogMessage", &interop::log_log_message>(_core_assembly, "Sbx.Core.InternalCalls");

  register_internal_call<"Scripting_AttachScript", &interop::scripting_attach_script>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Scripting_GetInstance", &interop::scripting_get_instance>(_core_assembly, "Sbx.Core.InternalCalls");

  register_internal_call<"Behavior_AddComponent", &interop::behavior_add_component>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Behavior_HasComponent", &interop::behavior_has_component>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Behavior_RemoveComponent", &interop::behavior_remove_component>(_core_assembly, "Sbx.Core.InternalCalls");

  register_internal_call<"Tag_GetTag", &interop::tag_get_tag>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Tag_SetTag", &interop::tag_set_tag>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Node_GetLayer", &interop::node_get_layer>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Node_SetLayer", &interop::node_set_layer>(_core_assembly, "Sbx.Core.InternalCalls");

  register_internal_call<"Transform_GetPosition", &interop::transform_get_position>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Transform_SetPosition", &interop::transform_set_position>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Transform_GetWorldPosition", &interop::transform_get_world_position>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Transform_GetRotation", &interop::transform_get_rotation>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Transform_SetRotation", &interop::transform_set_rotation>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Transform_GetRight", &interop::transform_get_right>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Transform_GetForward", &interop::transform_get_forward>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Transform_GetUp", &interop::transform_get_up>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Transform_GetScale", &interop::transform_get_scale>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Transform_SetScale", &interop::transform_set_scale>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Transform_LookAt", &interop::transform_look_at>(_core_assembly, "Sbx.Core.InternalCalls");

  register_internal_call<"Animator_GetPlaying", &interop::animator_get_playing>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Animator_SetPlaying", &interop::animator_set_playing>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Animator_GetCurrentStateName", &interop::animator_get_current_state_name>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Animator_GetLayerStateName", &interop::animator_get_layer_state_name>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"AnimationEvent_GetName", &interop::animation_event_get_name>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"AnimationEvent_GetStringParameter", &interop::animation_event_get_string_parameter>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"AnimationEvent_GetClipName", &interop::animation_event_get_clip_name>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Animator_MarkRootMotionHandled", &interop::animator_mark_root_motion_handled>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Animator_GetApplyRootMotion", &interop::animator_get_apply_root_motion>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Animator_SetApplyRootMotion", &interop::animator_set_apply_root_motion>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Animator_GetDeltaPosition", &interop::animator_get_delta_position>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Animator_GetDeltaRotation", &interop::animator_get_delta_rotation>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Animator_SetIKPosition", &interop::animator_set_ik_position>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Animator_SetIKRotation", &interop::animator_set_ik_rotation>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Animator_SetIKHint", &interop::animator_set_ik_hint>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Animator_ClearIKHint", &interop::animator_clear_ik_hint>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Animator_SetIKWeights", &interop::animator_set_ik_weights>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Animator_SetFootPlacement", &interop::animator_set_foot_placement>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Animator_GetJointPosition", &interop::animator_get_joint_position>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Animator_SetLookAt", &interop::animator_set_look_at>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Animator_GetLayerCount", &interop::animator_get_layer_count>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Animator_GetLayerIndex", &interop::animator_get_layer_index>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Animator_GetNormalizedTime", &interop::animator_get_normalized_time>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Animator_SetNormalizedTime", &interop::animator_set_normalized_time>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Animator_GetCycleOffset", &interop::animator_get_cycle_offset>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Animator_SetCycleOffset", &interop::animator_set_cycle_offset>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Animator_GetLayerWeight", &interop::animator_get_layer_weight>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Animator_SetLayerWeight", &interop::animator_set_layer_weight>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Animator_SetFloat", &interop::animator_set_float>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Animator_SetBool", &interop::animator_set_bool>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Animator_SetInt", &interop::animator_set_int>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Animator_SetTrigger", &interop::animator_set_trigger>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Animator_GetFloat", &interop::animator_get_float>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Animator_GetBool", &interop::animator_get_bool>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Animator_GetInt", &interop::animator_get_int>(_core_assembly, "Sbx.Core.InternalCalls");

  register_internal_call<"Rigidbody_GetLinearVelocity", &interop::rigidbody_get_linear_velocity>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Rigidbody_SetLinearVelocity", &interop::rigidbody_set_linear_velocity>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Rigidbody_GetAngularVelocity", &interop::rigidbody_get_angular_velocity>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Rigidbody_SetAngularVelocity", &interop::rigidbody_set_angular_velocity>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Rigidbody_GetMass", &interop::rigidbody_get_mass>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Rigidbody_SetMass", &interop::rigidbody_set_mass>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Rigidbody_GetGravityScale", &interop::rigidbody_get_gravity_scale>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Rigidbody_SetGravityScale", &interop::rigidbody_set_gravity_scale>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Rigidbody_GetCollisionDetection", &interop::rigidbody_get_collision_detection>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Rigidbody_SetCollisionDetection", &interop::rigidbody_set_collision_detection>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Rigidbody_AddForce", &interop::rigidbody_add_force>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Rigidbody_AddTorque", &interop::rigidbody_add_torque>(_core_assembly, "Sbx.Core.InternalCalls");

  register_internal_call<"Node_FindByName", &interop::node_find_by_name>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Node_FindChild", &interop::node_find_child>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Node_SetSubtreeActive", &interop::node_set_subtree_active>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Node_Create", &interop::node_create>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Node_InstantiatePrefab", &interop::node_instantiate_prefab>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Node_Destroy", &interop::node_destroy>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Node_SetParent", &interop::node_set_parent>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Node_SetActive", &interop::node_set_active>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Node_GetIsActive", &interop::node_get_is_active>(_core_assembly, "Sbx.Core.InternalCalls");

  register_internal_call<"Scene_Save", &interop::scene_save>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Scene_New", &interop::scene_new>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Scene_LoadByName", &interop::scene_load_by_name>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Scene_LoadByIndex", &interop::scene_load_by_index>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Scene_CountInBuildSettings", &interop::scene_count_in_build_settings>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Scene_LoadAsyncByName", &interop::scene_load_async_by_name>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Scene_LoadAsyncByIndex", &interop::scene_load_async_by_index>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Scene_GetOperationProgress", &interop::scene_get_operation_progress>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Scene_GetAllowActivation", &interop::scene_get_allow_activation>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Scene_SetAllowActivation", &interop::scene_set_allow_activation>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Scene_Unload", &interop::scene_unload>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Scene_IsOperationDone", &interop::scene_is_operation_done>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Scene_GetCount", &interop::scene_get_count>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Scene_GetAt", &interop::scene_get_at>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Scene_GetActive", &interop::scene_get_active>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Scene_SetActive", &interop::scene_set_active>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Scene_FindByName", &interop::scene_find_by_name>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Scene_FindByPath", &interop::scene_find_by_path>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Scene_FindByBuildIndex", &interop::scene_find_by_build_index>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Scene_GetName", &interop::scene_get_name>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Scene_GetPath", &interop::scene_get_path>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Scene_GetBuildIndex", &interop::scene_get_build_index>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Scene_IsLoaded", &interop::scene_is_loaded>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Scene_GetRootNodes", &interop::scene_get_root_nodes>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Scene_MoveNode", &interop::scene_move_node>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Node_DontDestroyOnLoad", &interop::node_dont_destroy_on_load>(_core_assembly, "Sbx.Core.InternalCalls");

  register_internal_call<"ParticleEffect_Load", &interop::particle_effect_load>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"ParticleEffect_Play", &interop::particle_effect_play>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"ParticleEffect_Pause", &interop::particle_effect_pause>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"ParticleEffect_Stop", &interop::particle_effect_stop>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"ParticleEffect_GetLoop", &interop::particle_effect_get_loop>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"ParticleEffect_SetLoop", &interop::particle_effect_set_loop>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"ParticleEffect_GetIsPlaying", &interop::particle_effect_get_is_playing>(_core_assembly, "Sbx.Core.InternalCalls");

  register_internal_call<"AudioClip_Load", &interop::audio_clip_load>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"AudioClip_IsLoaded", &interop::audio_clip_is_loaded>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"AudioClip_GetLength", &interop::audio_clip_get_length>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"AudioClip_GetChannels", &interop::audio_clip_get_channels>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"AudioClip_GetFrequency", &interop::audio_clip_get_frequency>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"AudioSource_GetSettings", &interop::audio_source_get_settings>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"AudioSource_SetSettings", &interop::audio_source_set_settings>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"AudioSource_GetClip", &interop::audio_source_get_clip>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"AudioSource_SetClip", &interop::audio_source_set_clip>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"AudioSource_GetOutputGroup", &interop::audio_source_get_output_group>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"AudioSource_SetOutputGroup", &interop::audio_source_set_output_group>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"AudioSource_Play", &interop::audio_source_play>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"AudioSource_Pause", &interop::audio_source_pause>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"AudioSource_UnPause", &interop::audio_source_unpause>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"AudioSource_Stop", &interop::audio_source_stop>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"AudioSource_GetIsPlaying", &interop::audio_source_get_is_playing>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"AudioSource_GetTime", &interop::audio_source_get_time>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"AudioSource_SetTime", &interop::audio_source_set_time>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"AudioSource_PlayOneShot", &interop::audio_source_play_one_shot>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"AudioListener_GetVolume", &interop::audio_listener_get_volume>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"AudioListener_SetVolume", &interop::audio_listener_set_volume>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Audio_PlayClipAtPoint", &interop::audio_play_clip_at_point>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Audio_SetMixerGroupVolume", &interop::audio_set_mixer_group_volume>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Audio_GetMixerGroupVolume", &interop::audio_get_mixer_group_volume>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Audio_ResetMixerGroupVolume", &interop::audio_reset_mixer_group_volume>(_core_assembly, "Sbx.Core.InternalCalls");

  register_internal_call<"Input_IsKeyPressed", &interop::input_is_key_pressed>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Input_IsKeyDown", &interop::input_is_key_down>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Input_IsKeyReleased", &interop::input_is_key_released>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Input_IsMouseButtonPressed", &interop::input_is_mouse_button_pressed>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Input_IsMouseButtonDown", &interop::input_is_mouse_button_down>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Input_IsMouseButtonReleased", &interop::input_is_mouse_button_released>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Input_MousePosition", &interop::input_mouse_position>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Input_ScrollDelta", &interop::input_scroll_delta>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Input_MouseDelta", &interop::input_mouse_delta>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Input_GetMouseMode", &interop::input_get_mouse_mode>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Input_SetMouseMode", &interop::input_set_mouse_mode>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Input_GetKeyLabel", &interop::input_get_key_label>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Input_IsGamepadConnected", &interop::input_is_gamepad_connected>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Input_GetGamepadName", &interop::input_get_gamepad_name>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Input_IsGamepadButtonPressed", &interop::input_is_gamepad_button_pressed>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Input_IsGamepadButtonDown", &interop::input_is_gamepad_button_down>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Input_IsGamepadButtonReleased", &interop::input_is_gamepad_button_released>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Input_GetGamepadAxis", &interop::input_get_gamepad_axis>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Input_AddGamepadMappings", &interop::input_add_gamepad_mappings>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Input_IsActionPressed", &interop::input_is_action_pressed>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Input_IsActionJustPressed", &interop::input_is_action_just_pressed>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Input_IsActionJustReleased", &interop::input_is_action_just_released>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Input_GetActionStrength", &interop::input_get_action_strength>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Input_GetActionRawStrength", &interop::input_get_action_raw_strength>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Input_GetAxis", &interop::input_get_axis>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Input_GetVector", &interop::input_get_vector>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Input_TryGetPressedEvent", &interop::input_try_get_pressed_event>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"InputEvent_GetDisplayString", &interop::input_event_get_display_string>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"InputMap_AddAction", &interop::input_map_add_action>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"InputMap_EraseAction", &interop::input_map_erase_action>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"InputMap_HasAction", &interop::input_map_has_action>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"InputMap_GetActionCount", &interop::input_map_get_action_count>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"InputMap_GetActionName", &interop::input_map_get_action_name>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"InputMap_ActionAddEvent", &interop::input_map_action_add_event>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"InputMap_ActionEraseEvent", &interop::input_map_action_erase_event>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"InputMap_ActionEraseEvents", &interop::input_map_action_erase_events>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"InputMap_ActionGetEventCount", &interop::input_map_action_get_event_count>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"InputMap_ActionGetEvent", &interop::input_map_action_get_event>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"InputMap_ActionSetDeadzone", &interop::input_map_action_set_deadzone>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"InputMap_ActionGetDeadzone", &interop::input_map_action_get_deadzone>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"InputMap_LoadFromProjectSettings", &interop::input_map_load_from_project_settings>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"InputMap_SaveOverrides", &interop::input_map_save_overrides>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"InputMap_LoadOverrides", &interop::input_map_load_overrides>(_core_assembly, "Sbx.Core.InternalCalls");

  register_internal_call<"Camera_ScreenPointToRay", &interop::camera_screen_point_to_ray>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Camera_WorldToScreenPoint", &interop::camera_world_to_screen_point>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Camera_GetViewport", &interop::camera_get_viewport>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Camera_GetMain", &interop::camera_get_main>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Camera_GetAll", &interop::camera_get_all>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Camera_Render", &interop::camera_render>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Camera_GetSettings", &interop::camera_get_settings>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Camera_SetSettings", &interop::camera_set_settings>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Camera_GetTarget", &interop::camera_get_target>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Camera_SetTarget", &interop::camera_set_target>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Camera_GetViewportOffset", &interop::camera_get_viewport_offset>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"RenderSettings_SetWireframeEnabled", &interop::render_settings_set_wireframe_enabled>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"RenderSettings_GetWireframeEnabled", &interop::render_settings_get_wireframe_enabled>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"RenderSettings_GetMsaaSamples", &interop::render_settings_get_msaa_samples>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"RenderSettings_SetMsaaSamples", &interop::render_settings_set_msaa_samples>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"RenderSettings_GetLodBias", &interop::render_settings_get_lod_bias>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"RenderSettings_SetLodBias", &interop::render_settings_set_lod_bias>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"RenderSettings_GetOcclusionCulling", &interop::render_settings_get_occlusion_culling>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"RenderSettings_SetOcclusionCulling", &interop::render_settings_set_occlusion_culling>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"RenderSettings_GetVolumetricFogVolumeSize", &interop::render_settings_get_volumetric_fog_volume_size>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"RenderSettings_SetVolumetricFogVolumeSize", &interop::render_settings_set_volumetric_fog_volume_size>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"RenderSettings_GetVolumetricFogVolumeDepth", &interop::render_settings_get_volumetric_fog_volume_depth>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"RenderSettings_SetVolumetricFogVolumeDepth", &interop::render_settings_set_volumetric_fog_volume_depth>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"RenderSettings_GetVolumetricFogFilter", &interop::render_settings_get_volumetric_fog_filter>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"RenderSettings_SetVolumetricFogFilter", &interop::render_settings_set_volumetric_fog_filter>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Camera_GetPostProcess", &interop::camera_get_post_process>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"WorldEnvironment_Get", &interop::world_environment_get>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"WorldEnvironment_Set", &interop::world_environment_set>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"WorldEnvironment_GetAtmosphere", &interop::world_environment_get_atmosphere>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"WorldEnvironment_SetAtmosphere", &interop::world_environment_set_atmosphere>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"WorldEnvironment_GetVolumetricFog", &interop::world_environment_get_volumetric_fog>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"WorldEnvironment_SetVolumetricFog", &interop::world_environment_set_volumetric_fog>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"FogVolume_Get", &interop::fog_volume_get>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"FogVolume_Set", &interop::fog_volume_set>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"SpotLight_Get", &interop::spot_light_get>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"SpotLight_Set", &interop::spot_light_set>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"PointLight_Get", &interop::point_light_get>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"PointLight_Set", &interop::point_light_set>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Camera_GetEnvironment", &interop::camera_get_environment>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Camera_SetEnvironment", &interop::camera_set_environment>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Decal_Get", &interop::decal_get>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Decal_Set", &interop::decal_set>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"ReflectionProbe_Get", &interop::reflection_probe_get>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"ReflectionProbe_Set", &interop::reflection_probe_set>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Camera_SetPostProcess", &interop::camera_set_post_process>(_core_assembly, "Sbx.Core.InternalCalls");

  register_internal_call<"Time_DeltaTime", &interop::time_delta_time>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Time_FixedDeltaTime", &interop::time_fixed_delta_time>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Time_UnscaledDeltaTime", &interop::time_unscaled_delta_time>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Time_GetTimeScale", &interop::time_get_time_scale>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Time_SetTimeScale", &interop::time_set_time_scale>(_core_assembly, "Sbx.Core.InternalCalls");

  register_internal_call<"Physics_Raycast", &interop::physics_raycast>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Physics_OverlapSphere", &interop::physics_overlap_sphere>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Physics_ShapeCast", &interop::physics_shape_cast>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Physics_OverlapShape", &interop::physics_overlap_shape>(_core_assembly, "Sbx.Core.InternalCalls");

  register_internal_call<"CharacterController_GetSettings", &interop::character_controller_get_settings>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"CharacterController_SetSettings", &interop::character_controller_set_settings>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"CharacterController_GetIsGrounded", &interop::character_controller_get_is_grounded>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"CharacterController_GetFlags", &interop::character_controller_get_flags>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"CharacterController_GetVelocity", &interop::character_controller_get_velocity>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"CharacterController_Move", &interop::character_controller_move>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"CharacterController_SimpleMove", &interop::character_controller_simple_move>(_core_assembly, "Sbx.Core.InternalCalls");

  register_internal_call<"DebugDraw_Line", &interop::debug_draw_line>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"DebugDraw_WireSphere", &interop::debug_draw_wire_sphere>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"DebugDraw_WireBox", &interop::debug_draw_wire_box>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"DebugDraw_WireCircle", &interop::debug_draw_wire_circle>(_core_assembly, "Sbx.Core.InternalCalls");

  register_internal_call<"Nav_Bake", &interop::nav_bake>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Nav_HasNavMesh", &interop::nav_has_navmesh>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Nav_SamplePosition", &interop::nav_sample_position>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Nav_GetAreaAt", &interop::nav_get_area_at>(_core_assembly, "Sbx.Core.InternalCalls");

  register_internal_call<"NavAgent_SetDestination", &interop::nav_agent_set_destination>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"NavAgent_GetState", &interop::nav_agent_get_state>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"NavAgent_GetVelocity", &interop::nav_agent_get_velocity>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"NavAgent_SetVelocity", &interop::nav_agent_set_velocity>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"NavAgent_GetRemainingDistance", &interop::nav_agent_get_remaining_distance>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"NavAgent_GetRadius", &interop::nav_agent_get_radius>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"NavAgent_SetRadius", &interop::nav_agent_set_radius>(_core_assembly, "Sbx.Core.InternalCalls");

  register_internal_call<"NavAgent_GetHeight", &interop::nav_agent_get_height>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"NavAgent_SetHeight", &interop::nav_agent_set_height>(_core_assembly, "Sbx.Core.InternalCalls");

  register_internal_call<"NavAgent_GetBaseOffset", &interop::nav_agent_get_base_offset>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"NavAgent_SetBaseOffset", &interop::nav_agent_set_base_offset>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"NavAgent_GetSpeed", &interop::nav_agent_get_speed>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"NavAgent_SetSpeed", &interop::nav_agent_set_speed>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"NavAgent_GetAcceleration", &interop::nav_agent_get_acceleration>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"NavAgent_SetAcceleration", &interop::nav_agent_set_acceleration>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"NavAgent_GetUpdateRotation", &interop::nav_agent_get_update_rotation>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"NavAgent_SetUpdateRotation", &interop::nav_agent_set_update_rotation>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Nav_BakeProfiles", &interop::nav_bake_profiles>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Nav_GetProfileCount", &interop::nav_get_profile_count>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Nav_FindPath", &interop::nav_find_path>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Nav_Raycast", &interop::nav_raycast>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Nav_MoveAlongSurface", &interop::nav_move_along_surface>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Nav_AddObstacle", &interop::nav_add_obstacle>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Nav_RemoveObstacle", &interop::nav_remove_obstacle>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Nav_GetPendingTiles", &interop::nav_get_pending_tiles>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Nav_SetAreaCost", &interop::nav_set_area_cost>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"NavAgent_GetFollowing", &interop::nav_agent_get_following>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"NavAgent_SetFollowing", &interop::nav_agent_set_following>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"NavAgent_SetFollowGoal", &interop::nav_agent_set_follow_goal>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"BoneAttachment_GetJoint", &interop::bone_attachment_get_joint>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"BoneAttachment_SetJoint", &interop::bone_attachment_set_joint>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"NavArea_GetArea", &interop::nav_area_get_area>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"NavArea_SetArea", &interop::nav_area_set_area>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"NavAgent_GetProfile", &interop::nav_agent_get_profile>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"NavAgent_SetProfile", &interop::nav_agent_set_profile>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"NavAgent_GetGroup", &interop::nav_agent_get_group>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"NavAgent_SetGroup", &interop::nav_agent_set_group>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"NavAgent_GetPriority", &interop::nav_agent_get_priority>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"NavAgent_SetPriority", &interop::nav_agent_set_priority>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"NavAgent_GetFilterIndex", &interop::nav_agent_get_filter_index>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"NavAgent_SetFilterIndex", &interop::nav_agent_set_filter_index>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Nav_MoveGroup", &interop::nav_move_group>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"NavAgent_GetSpeedCap", &interop::nav_agent_get_speed_cap>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"NavAgent_SetSpeedCap", &interop::nav_agent_set_speed_cap>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"NavAgent_GetCohesion", &interop::nav_agent_get_cohesion>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"NavAgent_SetCohesion", &interop::nav_agent_set_cohesion>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"NavAgent_GetCohesionRadius", &interop::nav_agent_get_cohesion_radius>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"NavAgent_SetCohesionRadius", &interop::nav_agent_set_cohesion_radius>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"NavAgent_GetMinTurnRadius", &interop::nav_agent_get_min_turn_radius>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"NavAgent_SetMinTurnRadius", &interop::nav_agent_set_min_turn_radius>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"NavAgent_GetMaxTurnRate", &interop::nav_agent_get_max_turn_rate>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"NavAgent_SetMaxTurnRate", &interop::nav_agent_set_max_turn_rate>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"NavAgent_GetCornerSmoothing", &interop::nav_agent_get_corner_smoothing>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"NavAgent_SetCornerSmoothing", &interop::nav_agent_set_corner_smoothing>(_core_assembly, "Sbx.Core.InternalCalls");

  register_internal_call<"Terrain_Generate", &interop::terrain_generate>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Terrain_Load", &interop::terrain_load>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Terrain_Create", &interop::terrain_create>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Terrain_SetHeights", &interop::terrain_set_heights>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Terrain_GetHeights", &interop::terrain_get_heights>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Terrain_GetSize", &interop::terrain_get_size>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Terrain_SetMaterial", &interop::terrain_set_material>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Terrain_GetPixelError", &interop::terrain_get_pixel_error>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Terrain_SetPixelError", &interop::terrain_set_pixel_error>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Terrain_SampleHeight", &interop::terrain_sample_height>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Terrain_SampleNormal", &interop::terrain_sample_normal>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Math_NoiseSimplex", &interop::math_noise_simplex>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Math_NoiseFractal", &interop::math_noise_fractal>(_core_assembly, "Sbx.Core.InternalCalls");

  register_internal_call<"MeshRenderer_SetGeometry", &interop::mesh_renderer_set_geometry>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"MeshRenderer_SetMaterial", &interop::mesh_renderer_set_material>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"MeshRenderer_GetLodBias", &interop::mesh_renderer_get_lod_bias>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"MeshRenderer_SetLodBias", &interop::mesh_renderer_set_lod_bias>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"MeshRenderer_SetMaterialOverlay", &interop::mesh_renderer_set_material_overlay>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"InstancedMeshRenderer_GetLodBias", &interop::instanced_mesh_renderer_get_lod_bias>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"InstancedMeshRenderer_SetLodBias", &interop::instanced_mesh_renderer_set_lod_bias>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"InstancedMeshRenderer_SetGeometry", &interop::instanced_mesh_renderer_set_geometry>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"InstancedMeshRenderer_SetMaterial", &interop::instanced_mesh_renderer_set_material>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"InstancedMeshRenderer_SetImpostor", &interop::instanced_mesh_renderer_set_impostor>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"InstancedMeshRenderer_SetInstances", &interop::instanced_mesh_renderer_set_instances>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"InstancedMeshRenderer_SetMesh", &interop::instanced_mesh_renderer_set_mesh>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Mesh_Load", &interop::mesh_load>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Mesh_Primitive", &interop::mesh_primitive>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Mesh_IsLoaded", &interop::mesh_is_loaded>(_core_assembly, "Sbx.Core.InternalCalls");

  register_internal_call<"Material_Load", &interop::material_load>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Material_CreateInstance", &interop::material_create_instance>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Material_SetTexture", &interop::material_set_texture>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Material_SetGenericParam", &interop::material_set_generic_param>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Material_SetGenericTexture", &interop::material_set_generic_texture>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Material_HasProperty", &interop::material_has_property>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Material_SetProperty", &interop::material_set_property>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Material_SetPropertyTexture", &interop::material_set_property_texture>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Material_SetPropertyTextureArray", &interop::material_set_property_texture_array>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Material_SetPropertyFont", &interop::material_set_property_font>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Material_Release", &interop::material_release>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Material_IsLoaded", &interop::material_is_loaded>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Project_GetAssetsDirectory", &interop::project_get_assets_directory>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Texture_Load", &interop::texture_load>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Texture_CreateStorageImage", &interop::texture_create_storage_image>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Texture_ReadPixels", &interop::texture_read_pixels>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Texture_Release", &interop::texture_release>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"RenderTexture_Create", &interop::render_texture_create>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"RenderTexture_Load", &interop::render_texture_load>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Debug_WritePng", &interop::debug_write_png>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Texture_IsResident", &interop::texture_is_resident>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Texture2DArray_Create", &interop::texture2d_array_create>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Texture2DArray_IsResident", &interop::texture2d_array_is_resident>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Texture2DArray_Release", &interop::texture2d_array_release>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Material_SetGenericTextureArray", &interop::material_set_generic_texture_array>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Font_Load", &interop::font_load>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Font_IsResident", &interop::font_is_resident>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Font_GetGlyph", &interop::font_get_glyph>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Font_GetMetrics", &interop::font_get_metrics>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Material_SetGenericTextureFont", &interop::material_set_generic_texture_font>(_core_assembly, "Sbx.Core.InternalCalls");

  register_internal_call<"ComputeBuffer_Create", &interop::compute_buffer_create>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"ComputeBuffer_SetData", &interop::compute_buffer_set_data>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"ComputeBuffer_GetData", &interop::compute_buffer_get_data>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"ComputeBuffer_Release", &interop::compute_buffer_release>(_core_assembly, "Sbx.Core.InternalCalls");

  register_internal_call<"ComputeShader_Load", &interop::compute_shader_load>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"ComputeShader_SetValue", &interop::compute_shader_set_value>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"ComputeShader_SetTexture", &interop::compute_shader_set_texture>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"ComputeShader_SetBuffer", &interop::compute_shader_set_buffer>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"ComputeShader_Release", &interop::compute_shader_release>(_core_assembly, "Sbx.Core.InternalCalls");

  register_internal_call<"ComputeCommands_Begin", &interop::compute_commands_begin>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"ComputeCommands_Dispatch", &interop::compute_commands_dispatch>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"ComputeCommands_Submit", &interop::compute_commands_submit>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"ComputeCommands_IsComplete", &interop::compute_commands_is_complete>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"ComputeCommands_Release", &interop::compute_commands_release>(_core_assembly, "Sbx.Core.InternalCalls");

  register_internal_call<"Canvas_GetFocused", &interop::canvas_get_focused>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Canvas_SetFocused", &interop::canvas_set_focused>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Canvas_GetSortOrder", &interop::canvas_get_sort_order>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Canvas_SetSortOrder", &interop::canvas_set_sort_order>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Canvas_GetMode", &interop::canvas_get_mode>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Canvas_SetMode", &interop::canvas_set_mode>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Canvas_GetBillboard", &interop::canvas_get_billboard>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Canvas_SetBillboard", &interop::canvas_set_billboard>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Canvas_GetWorldScale", &interop::canvas_get_world_scale>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Canvas_SetWorldScale", &interop::canvas_set_world_scale>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"Canvas_WantsPointerCapture", &interop::canvas_wants_pointer_capture>(_core_assembly, "Sbx.Core.InternalCalls");

  register_internal_call<"RectTransform_GetAnchorMin", &interop::rect_transform_get_anchor_min>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"RectTransform_SetAnchorMin", &interop::rect_transform_set_anchor_min>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"RectTransform_GetAnchorMax", &interop::rect_transform_get_anchor_max>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"RectTransform_SetAnchorMax", &interop::rect_transform_set_anchor_max>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"RectTransform_GetAnchoredPosition", &interop::rect_transform_get_anchored_position>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"RectTransform_SetAnchoredPosition", &interop::rect_transform_set_anchored_position>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"RectTransform_GetSizeDelta", &interop::rect_transform_get_size_delta>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"RectTransform_SetSizeDelta", &interop::rect_transform_set_size_delta>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"RectTransform_GetPivot", &interop::rect_transform_get_pivot>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"RectTransform_SetPivot", &interop::rect_transform_set_pivot>(_core_assembly, "Sbx.Core.InternalCalls");

  register_internal_call<"UIImage_GetTint", &interop::ui_image_get_tint>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIImage_SetTint", &interop::ui_image_set_tint>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIImage_LoadSprite", &interop::ui_image_load_sprite>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIImage_SetSprite", &interop::ui_image_set_sprite>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIImage_GetUvRect", &interop::ui_image_get_uv_rect>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIImage_SetUvRect", &interop::ui_image_set_uv_rect>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIImage_GetType", &interop::ui_image_get_type>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIImage_SetType", &interop::ui_image_set_type>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIImage_GetFillAmount", &interop::ui_image_get_fill_amount>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIImage_SetFillAmount", &interop::ui_image_set_fill_amount>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIImage_GetFillReverse", &interop::ui_image_get_fill_reverse>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIImage_SetFillReverse", &interop::ui_image_set_fill_reverse>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIImage_GetBorder", &interop::ui_image_get_border>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIImage_SetBorder", &interop::ui_image_set_border>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIImage_GetBorderUv", &interop::ui_image_get_border_uv>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIImage_SetBorderUv", &interop::ui_image_set_border_uv>(_core_assembly, "Sbx.Core.InternalCalls");

  register_internal_call<"UIText_GetText", &interop::ui_text_get_text>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIText_SetText", &interop::ui_text_set_text>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIText_GetFontSize", &interop::ui_text_get_font_size>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIText_SetFontSize", &interop::ui_text_set_font_size>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIText_GetColor", &interop::ui_text_get_color>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIText_SetColor", &interop::ui_text_set_color>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIText_LoadFont", &interop::ui_text_load_font>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIText_GetAlignment", &interop::ui_text_get_alignment>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIText_SetAlignment", &interop::ui_text_set_alignment>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIText_GetFormatting", &interop::ui_text_get_formatting>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIDropdown_GetOptions", &interop::ui_dropdown_get_options>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIDropdown_SetOptions", &interop::ui_dropdown_set_options>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIDropdown_GetValue", &interop::ui_dropdown_get_value>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIDropdown_SetValue", &interop::ui_dropdown_set_value>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIInputField_GetText", &interop::ui_input_field_get_text>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIInputField_SetText", &interop::ui_input_field_set_text>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIInputField_GetPlaceholder", &interop::ui_input_field_get_placeholder>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIInputField_SetPlaceholder", &interop::ui_input_field_set_placeholder>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIInputField_GetOptions", &interop::ui_input_field_get_options>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIInputField_SetOptions", &interop::ui_input_field_set_options>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIInputField_LoadFont", &interop::ui_input_field_load_font>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIInputField_GetFontSize", &interop::ui_input_field_get_font_size>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIInputField_SetFontSize", &interop::ui_input_field_set_font_size>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIInputField_GetTextColor", &interop::ui_input_field_get_text_color>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIInputField_SetTextColor", &interop::ui_input_field_set_text_color>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIInputField_GetBackgroundColor", &interop::ui_input_field_get_background_color>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIInputField_SetBackgroundColor", &interop::ui_input_field_set_background_color>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIInputField_IsEditing", &interop::ui_input_field_is_editing>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIInputField_SetEditing", &interop::ui_input_field_set_editing>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIText_SetFormatting", &interop::ui_text_set_formatting>(_core_assembly, "Sbx.Core.InternalCalls");

  register_internal_call<"UIButton_GetInteractable", &interop::ui_button_get_interactable>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIButton_SetInteractable", &interop::ui_button_set_interactable>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIButton_GetNormalColor", &interop::ui_button_get_normal_color>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIButton_SetNormalColor", &interop::ui_button_set_normal_color>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIButton_GetHoveredColor", &interop::ui_button_get_hovered_color>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIButton_SetHoveredColor", &interop::ui_button_set_hovered_color>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIButton_GetPressedColor", &interop::ui_button_get_pressed_color>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIButton_SetPressedColor", &interop::ui_button_set_pressed_color>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIButton_GetIsHovered", &interop::ui_button_get_is_hovered>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIButton_GetIsPressed", &interop::ui_button_get_is_pressed>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIButton_GetWasClicked", &interop::ui_button_get_was_clicked>(_core_assembly, "Sbx.Core.InternalCalls");

  register_internal_call<"CanvasGroup_GetAlpha", &interop::canvas_group_get_alpha>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"CanvasGroup_SetAlpha", &interop::canvas_group_set_alpha>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"CanvasGroup_GetInteractable", &interop::canvas_group_get_interactable>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"CanvasGroup_SetInteractable", &interop::canvas_group_set_interactable>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"CanvasGroup_GetBlocksRaycasts", &interop::canvas_group_get_blocks_raycasts>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"CanvasGroup_SetBlocksRaycasts", &interop::canvas_group_set_blocks_raycasts>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"CanvasGroup_GetIgnoreParentGroups", &interop::canvas_group_get_ignore_parent_groups>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"CanvasGroup_SetIgnoreParentGroups", &interop::canvas_group_set_ignore_parent_groups>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"CanvasScaler_GetMode", &interop::canvas_scaler_get_mode>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"CanvasScaler_SetMode", &interop::canvas_scaler_set_mode>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"CanvasScaler_GetReferenceResolution", &interop::canvas_scaler_get_reference_resolution>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"CanvasScaler_SetReferenceResolution", &interop::canvas_scaler_set_reference_resolution>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"CanvasScaler_GetMatchWidthOrHeight", &interop::canvas_scaler_get_match_width_or_height>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"CanvasScaler_SetMatchWidthOrHeight", &interop::canvas_scaler_set_match_width_or_height>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"CanvasScaler_GetScaleFactor", &interop::canvas_scaler_get_scale_factor>(_core_assembly, "Sbx.Core.InternalCalls");

  register_internal_call<"UIToggle_GetIsOn", &interop::ui_toggle_get_is_on>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIToggle_SetIsOn", &interop::ui_toggle_set_is_on>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIToggle_GetInteractable", &interop::ui_toggle_get_interactable>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIToggle_SetInteractable", &interop::ui_toggle_set_interactable>(_core_assembly, "Sbx.Core.InternalCalls");

  register_internal_call<"UISlider_GetValue", &interop::ui_slider_get_value>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UISlider_SetValue", &interop::ui_slider_set_value>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UISlider_GetMinValue", &interop::ui_slider_get_min_value>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UISlider_SetMinValue", &interop::ui_slider_set_min_value>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UISlider_GetMaxValue", &interop::ui_slider_get_max_value>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UISlider_SetMaxValue", &interop::ui_slider_set_max_value>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UISlider_GetWholeNumbers", &interop::ui_slider_get_whole_numbers>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UISlider_SetWholeNumbers", &interop::ui_slider_set_whole_numbers>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UISlider_GetInteractable", &interop::ui_slider_get_interactable>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UISlider_SetInteractable", &interop::ui_slider_set_interactable>(_core_assembly, "Sbx.Core.InternalCalls");

  register_internal_call<"UIScrollbar_GetValue", &interop::ui_scrollbar_get_value>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIScrollbar_SetValue", &interop::ui_scrollbar_set_value>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIScrollbar_GetSize", &interop::ui_scrollbar_get_size>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIScrollbar_SetSize", &interop::ui_scrollbar_set_size>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIScrollbar_GetInteractable", &interop::ui_scrollbar_get_interactable>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIScrollbar_SetInteractable", &interop::ui_scrollbar_set_interactable>(_core_assembly, "Sbx.Core.InternalCalls");

  register_internal_call<"UIScrollRect_GetNormalizedPosition", &interop::ui_scroll_rect_get_normalized_position>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIScrollRect_SetNormalizedPosition", &interop::ui_scroll_rect_set_normalized_position>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIScrollRect_GetHorizontal", &interop::ui_scroll_rect_get_horizontal>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIScrollRect_SetHorizontal", &interop::ui_scroll_rect_set_horizontal>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIScrollRect_GetVertical", &interop::ui_scroll_rect_get_vertical>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIScrollRect_SetVertical", &interop::ui_scroll_rect_set_vertical>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIScrollRect_SetContent", &interop::ui_scroll_rect_set_content>(_core_assembly, "Sbx.Core.InternalCalls");

  register_internal_call<"UIMask_GetShowMaskGraphic", &interop::ui_mask_get_show_mask_graphic>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"UIMask_SetShowMaskGraphic", &interop::ui_mask_set_show_mask_graphic>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"LayoutGroup_Get", &interop::layout_group_get>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"LayoutGroup_Set", &interop::layout_group_set>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"LayoutElement_Get", &interop::layout_element_get>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"LayoutElement_Set", &interop::layout_element_set>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"ContentSizeFitter_Get", &interop::content_size_fitter_get>(_core_assembly, "Sbx.Core.InternalCalls");
  register_internal_call<"ContentSizeFitter_Set", &interop::content_size_fitter_set>(_core_assembly, "Sbx.Core.InternalCalls");

  _register_managed_components();

  _core_assembly.upload_internal_calls();

  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();

  scenes_module.on_scene_unloading().connect([this](std::uint32_t handle) { _destroy_scene_member_scripts(handle); });
  scenes_module.on_scene_loaded().connect([this](const scenes::scene_loaded_event& event) {
    // Before instantiating, so a scene saved before its script was renamed still starts the right class.
    resolve_renamed_scripts(core::engine::get_module<scenes::scenes_module>().active_scene());
    _instantiate_scene_member_scripts(event.handle);
    _broadcast("DispatchSceneLoaded", event.handle, static_cast<std::uint32_t>(event.mode));
  });
  scenes_module.on_scene_unloaded().connect([this](const scenes::loaded_scene& scene) { _broadcast("DispatchSceneUnloaded", scene.handle); });
  scenes_module.on_active_scene_changed().connect([this](const scenes::active_scene_changed_event& event) { _broadcast("DispatchActiveSceneChanged", event.previous, event.current); });

  auto& physics_module = core::engine::get_module<physics::physics_module>();

  physics_module.on_contact_began().connect([this](const physics::collision_event& event) { _dispatch_collision_event(event, true); });
  physics_module.on_contact_ended().connect([this](const physics::collision_event& event) { _dispatch_collision_event(event, false); });
  physics_module.on_controller_hit().connect([this](const physics::controller_hit& hit) { _dispatch_controller_hit(hit); });

  auto& platform_module = core::engine::get_module<platform::platform_module>();

  platform_module.on_gamepad_connection_changed().connect([this](const platform::gamepad_connection_event& event) { _broadcast("DispatchGamepadConnectionChanged", event.device, event.is_connected); });

  // Like Unity, FixedUpdate runs before each simulation step.
  physics_module.on_before_step().connect([this]() {
    _invoke_active_scripts(core::engine::get_module<scenes::scenes_module>().active_scene(), "OnFixedUpdate");
  });

  auto& animation_module = core::engine::get_module<animation::animation_module>();

  animation_module.on_event().connect([this](const animation::fired_animation_event& event) { _dispatch_animation_event(event); });
  animation_module.on_animator_move().connect([this](animation::root_motion_event& motion) { _dispatch_animator_move(motion); });
  animation_module.on_animator_ik().connect([this](const math::uuid& node_id) { _dispatch_animator_ik(node_id); });

  auto& canvas_module = core::engine::get_module<canvas::canvas_module>();

  canvas_module.on_button_clicked().connect([this](const scenes::node& node) { _dispatch_button_click(node); });

  // Queued geometry is swapped in here, where the render thread can't be using the mesh it replaces.
  auto& presentation_module = core::engine::get_module<render::presentation_module>();

  presentation_module.on_render_idle().connect([]() { interop::apply_pending_geometry(); });
  canvas_module.on_value_changed().connect([this](const scenes::node& node) { _dispatch_value_changed(node); });
  canvas_module.on_submit().connect([this](const scenes::node& node) { _dispatch_canvas_event(node, "OnSubmit"); });
  canvas_module.on_end_edit().connect([this](const scenes::node& node) { _dispatch_canvas_event(node, "OnEndEdit"); });

  _load_game_assembly();
}

scripting_module::~scripting_module() {
  _runtime.shutdown();
}

auto scripting_module::update() -> void {
  SBX_PROFILE_SCOPE("scripting_module::update");

  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();

  if (!scenes_module.is_simulating()) {
    return;
  }

  auto& scene = scenes_module.active_scene();

  _invoke_active_scripts(scene, "OnUpdate");
}

auto scripting_module::_invoke_active_scripts(scenes::scene& scene, std::string_view method) -> void {
  SBX_PROFILE_SCOPE("scripting_module::invoke_active_scripts");

  // Destroys requested from event callbacks since the last batch.
  _flush_destroyed_nodes(scene);

  // Like Unity, inactive nodes don't receive OnUpdate/OnFixedUpdate; OnCreate/OnDestroy still fire.
  // Collected first, then one call into managed code: a script may create nodes, which would invalidate the view mid-iteration.
  _batch.clear();

  for (auto&& [node, scripts] : scene.query<scripting::scripts>(ecs::exclude<scenes::inactive>).each()) {
    _batch.insert(_batch.end(), scripts.instances.begin(), scripts.instances.end());
  }

  managed::object::invoke_batch(_batch, method);

  _flush_destroyed_nodes(scene);
}

auto scripting_module::destroy_node_deferred(const math::uuid& node) -> void {
  _nodes_to_destroy.push_back(node);
}

auto scripting_module::_flush_destroyed_nodes(scenes::scene& scene) -> void {
  // destroy_node removes the whole subtree, so every descendant's scripts need OnDestroy too or their GCHandles leak.
  const auto destroy_scripts = [](this const auto& self, scenes::scene& scene, scenes::node current) -> void {
    if (auto* scripts = current.try_get_component<scripting::scripts>().get()) {
      for (auto& instance : scripts->instances) {
        instance.invoke("OnDestroy");
        instance.destroy();
      }
    }

    for (const auto child : current.get_component<scenes::relationship>().children) {
      self(scene, scene.node_of(child));
    }
  };

  // OnDestroy may destroy more nodes, which land in the list and are handled in this same flush.
  for (auto index = std::size_t{0u}; index < _nodes_to_destroy.size(); ++index) {
    // Destroyed twice, or already gone with an ancestor.
    if (auto node = scene.find(_nodes_to_destroy[index]); node.is_valid()) {
      destroy_scripts(scene, node);
      scene.destroy_node(node);
    }
  }

  _nodes_to_destroy.clear();
}

auto scripting_module::load_assembly(const std::filesystem::path& assembly_path, std::initializer_list<internal_call> bindings) -> void {
  _assembly_path = assembly_path;

  auto& assembly = _context.get_or_load_assembly(_assembly_path.string());

  for (const auto& binding : bindings) {
    assembly.add_internal_call(binding.type_name, binding.method_name, binding.signature, binding.function);
  }

  assembly.upload_internal_calls();

  utility::logger<"scripting">::info("Loaded game assembly '{}' with {} bindings", assembly_path.string(), bindings.size());
}

auto scripting_module::instantiate(scenes::node& node, std::string_view class_name) -> managed::object {
  if (!_has_game_assembly) {
    utility::logger<"scripting">::error("Cannot instantiate '{}' — no compiled game assembly is loaded", class_name);
    return managed::object{};
  }

  auto& type = _game_assembly.get_type(class_name);
  auto instance = type.create_instance(node.get_component<scenes::id>().value());

  if (!instance.is_valid()) {
    utility::logger<"scripting">::error("Failed to instantiate script '{}' — construction failed on the C# side (see the exception logged above)", class_name);
    return managed::object{};
  }

  if (node.has_component<scenes::script_component>()) {
    const auto& persisted = node.get_component<scenes::script_component>();
    for (const auto& entry : persisted.scripts) {
      if (entry.class_name == class_name) {
        _apply_field_overrides(instance, entry);
        break;
      }
    }
  }

  auto& scripts = node.get_or_add_component<scripting::scripts>();
  scripts.instances.push_back(instance);

  return instance;
}

auto scripting_module::instantiate_scene_scripts(scenes::scene& target) -> void {
  // Play restores the scene's node ids, so a destroy left over from the last session would hit the same node in this one.
  _nodes_to_destroy.clear();

  // Create every instance before any OnCreate runs, so GetComponent in OnCreate can find siblings' scripts.
  for (auto&& [entity, list] : target.query<scenes::script_component>().each()) {
    auto node = target.node_of(entity);

    for (const auto& entry : list.scripts) {
      instantiate(node, entry.class_name);
    }
  }

  for (auto&& [entity, scripts] : target.query<scripting::scripts>().each()) {
    for (auto& instance : scripts.instances) {
      instance.invoke("OnCreate");
    }
  }
}

auto scripting_module::instantiate_subtree_scripts(scenes::scene& target, scenes::node subtree_root) -> void {
  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();

  if (!scenes_module.is_simulating()) {
    return;
  }

  // Create every instance before any OnCreate runs, so GetComponent in OnCreate can find siblings' scripts.
  auto created = std::vector<managed::object>{};

  const auto collect = [&](this const auto& self, scenes::node current) -> void {
    if (const auto* list = current.try_get_component<scenes::script_component>().get()) {
      for (const auto& entry : list->scripts) {
        created.push_back(instantiate(current, entry.class_name));
      }
    }

    for (const auto child : current.get_component<scenes::relationship>().children) {
      self(target.node_of(child));
    }
  };

  collect(subtree_root);

  for (auto& instance : created) {
    instance.invoke("OnCreate");
  }
}

auto scripting_module::attach_script(scenes::node& node, std::string_view class_name) -> void {
  auto& scripts = node.get_or_add_component<scenes::script_component>();

  const auto already_attached = std::ranges::any_of(scripts.scripts, [&](const auto& entry) {
    return entry.class_name == class_name;
  });

  if (already_attached) {
    return;
  }

  scripts.scripts.push_back(scenes::script_entry{.class_name = std::string{class_name}, .script = script_asset_of(class_name)});

  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();

  if (scenes_module.is_simulating()) {
    auto instance = instantiate(node, class_name);
    instance.invoke("OnCreate");
  } else {
    seed_missing_field_defaults(node, scripts.scripts.back());
  }
}

auto scripting_module::seed_missing_field_defaults(scenes::node& node, scenes::script_entry& entry) -> void {
  if (!_has_game_assembly) {
    return;
  }

  auto& type = _game_assembly.get_type(entry.class_name);

  if (!type) {
    return;
  }

  const auto already_seeded = [&](std::string_view field_name) {
    return std::ranges::any_of(entry.field_overrides, [&](const auto& existing) { return existing.name == field_name; });
  };

  // Runs on every Inspector draw, so skip constructing a scratch instance when nothing is missing.
  const auto has_missing = std::ranges::any_of(type.get_fields(), [&](auto& field) {
    return field.get_accessibility() == managed::type_accessibility::public_access
        && script_field_type_of(field.get_type())
        && !already_seeded(std::string{field.get_name()});
  });

  if (!has_missing) {
    return;
  }

  // A throwaway instance just to read field defaults; assumes real setup happens in OnCreate, not the constructor.
  auto scratch = type.create_instance(node.get_component<scenes::id>().value());

  if (!scratch.is_valid()) {
    utility::logger<"scripting">::warn("Could not construct '{}' to read its script field defaults", entry.class_name);
    return;
  }

  for (auto& field : type.get_fields()) {
    if (field.get_accessibility() != managed::type_accessibility::public_access) {
      continue;
    }

    const auto field_type = script_field_type_of(field.get_type());

    if (!field_type) {
      continue;
    }

    const auto field_name = std::string{field.get_name()};

    if (already_seeded(field_name)) {
      continue;
    }

    auto default_value = scenes::script_field_override{.name = field_name, .type = *field_type};

    switch (*field_type) {
      case scenes::script_field_type::float32: default_value.float_value = scratch.get_field_value<std::float_t>(field_name); break;
      case scenes::script_field_type::int32:   default_value.int_value = scratch.get_field_value<std::int32_t>(field_name); break;
      case scenes::script_field_type::boolean: default_value.bool_value = scratch.get_field_value<bool>(field_name); break;
      case scenes::script_field_type::string:  default_value.string_value = scratch.get_field_value<std::string>(field_name); break;
      case scenes::script_field_type::vector2: default_value.vector2_value = scratch.get_field_value<math::vector2>(field_name); break;
      case scenes::script_field_type::vector3: default_value.vector3_value = scratch.get_field_value<math::vector3>(field_name); break;
      case scenes::script_field_type::node:    default_value.node_value = math::uuid::from_value(scratch.get_field_value<std::uint64_t>(field_name)); break;
      case scenes::script_field_type::layer_mask: default_value.layer_mask_value = scratch.get_field_value<std::uint32_t>(field_name); break;
      case scenes::script_field_type::material: default_value.material_value = math::uuid::from_value(scratch.get_field_value<std::uint64_t>(field_name)); break;
      case scenes::script_field_type::color: default_value.color_value = scratch.get_field_value<math::color>(field_name); break;
      case scenes::script_field_type::enumeration: default_value.int_value = get_enum_field_value(scratch, field_name, field.get_type()); break;
      case scenes::script_field_type::texture: default_value.texture_value = math::uuid::from_value(scratch.get_field_value<std::uint64_t>(field_name)); break;
      case scenes::script_field_type::audio_clip: default_value.audio_clip_value = math::uuid::from_value(scratch.get_field_value<std::uint64_t>(field_name)); break;
      case scenes::script_field_type::mesh: default_value.mesh_value = math::uuid::from_value(scratch.get_field_value<std::uint64_t>(field_name)); break;
    }

    entry.field_overrides.push_back(std::move(default_value));
  }

  scratch.destroy();
}

auto scripting_module::detach_script(scenes::node& node, std::string_view class_name) -> void {
  if (!node.has_component<scenes::script_component>()) {
    return;
  }

  auto& persisted = node.get_component<scenes::script_component>();

  std::erase_if(persisted.scripts, [&](const auto& entry) {
    return entry.class_name == class_name;
  });

  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();

  if (scenes_module.is_simulating() && node.has_component<scripting::scripts>()) {
    auto& runtime_scripts = node.get_component<scripting::scripts>();

    std::erase_if(runtime_scripts.instances, [&](auto& instance) {
      if (instance.get_type().get_full_name() == class_name) {
        instance.invoke("OnDestroy");
        instance.destroy();
        return true;
      }

      return false;
    });
  }
}

auto scripting_module::_apply_field_overrides(managed::object& instance, const scenes::script_entry& entry) -> void {
  for (const auto& field : entry.field_overrides) {
    switch (field.type) {
      case scenes::script_field_type::float32: instance.set_field_value(field.name, field.float_value); break;
      case scenes::script_field_type::int32:   instance.set_field_value(field.name, static_cast<std::int32_t>(field.int_value)); break;
      case scenes::script_field_type::boolean: instance.set_field_value(field.name, field.bool_value); break;
      case scenes::script_field_type::string:  instance.set_field_value(field.name, field.string_value); break;
      case scenes::script_field_type::vector2: instance.set_field_value(field.name, field.vector2_value); break;
      case scenes::script_field_type::vector3: instance.set_field_value(field.name, field.vector3_value); break;
      // Managed references cross as a raw uuid via INativeHandle.
      case scenes::script_field_type::node:    instance.set_field_value(field.name, field.node_value.value()); break;
      case scenes::script_field_type::layer_mask: instance.set_field_value(field.name, field.layer_mask_value); break;
      case scenes::script_field_type::material: instance.set_field_value(field.name, field.material_value.value()); break;
      case scenes::script_field_type::color: instance.set_field_value(field.name, field.color_value); break;
      case scenes::script_field_type::enumeration: set_enum_field_value(instance, field.name, field.int_value); break;
      case scenes::script_field_type::texture: instance.set_field_value(field.name, field.texture_value.value()); break;
      case scenes::script_field_type::audio_clip: instance.set_field_value(field.name, field.audio_clip_value.value()); break;
      case scenes::script_field_type::mesh: instance.set_field_value(field.name, field.mesh_value.value()); break;
    }
  }
}

auto scripting_module::_invoke_collision_handler(scenes::node& self, const scenes::node& other, const physics::collision_event& event, bool began) -> void {
  if (!self.is_valid()) {
    return;
  }

  auto scripts = self.try_get_component<scripting::scripts>();

  if (!scripts) {
    return;
  }

  const auto other_uuid = other.is_valid() ? other.get_component<scenes::id>().value() : std::uint64_t{0u};

  static constexpr auto dispatch_method_names = std::array<const char*, 4u>{
    "DispatchCollisionExit",
    "DispatchCollisionEnter",
    "DispatchTriggerExit",
    "DispatchTriggerEnter",
  };

  const auto method = dispatch_method_names[(static_cast<std::uint32_t>(event.is_trigger) << 1) | static_cast<std::uint32_t>(began)];

  for (auto& instance : scripts->instances) {
    instance.invoke(method, other_uuid, event.normal.x(), event.normal.y(), event.normal.z(), event.point.x(), event.point.y(), event.point.z());
  }
}

auto scripting_module::_dispatch_collision_event(const physics::collision_event& event, bool began) -> void {
  auto node_a = event.node_a;
  auto node_b = event.node_b;

  _invoke_collision_handler(node_a, node_b, event, began);
  _invoke_collision_handler(node_b, node_a, event, began);
}

auto scripting_module::_dispatch_controller_hit(const physics::controller_hit& hit) -> void {
  auto controller = hit.controller;

  if (!controller.is_valid()) {
    return;
  }

  auto scripts = controller.try_get_component<scripting::scripts>();

  if (!scripts) {
    return;
  }

  const auto other_uuid = hit.other.is_valid() ? hit.other.get_component<scenes::id>().value() : std::uint64_t{0u};

  for (auto& instance : scripts->instances) {
    instance.invoke("DispatchControllerColliderHit", other_uuid, hit.point.x(), hit.point.y(), hit.point.z(), hit.normal.x(), hit.normal.y(), hit.normal.z(), hit.move_direction.x(), hit.move_direction.y(), hit.move_direction.z(), hit.move_length);
  }
}

auto scripting_module::_dispatch_animation_event(const animation::fired_animation_event& event) -> void {
  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();

  auto& scene = scenes_module.active_scene();

  auto node = scene.find(event.node);

  if (!node.is_valid()) {
    return;
  }

  auto scripts = node.try_get_component<scripting::scripts>();

  if (!scripts) {
    return;
  }

  // Copied first: a handler may add or remove scripts on this node.
  const auto instances = scripts->instances;

  _current_animation_event = memory::make_observer(event);

  for (const auto& instance : instances) {
    instance.invoke("DispatchAnimationEvent", event.float_parameter, event.int_parameter, event.layer, event.weight);
  }

  _current_animation_event = nullptr;
}

auto scripting_module::_dispatch_animator_move(animation::root_motion_event& motion) -> void {
  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();

  auto& scene = scenes_module.active_scene();

  auto node = scene.find(motion.node);

  if (!node.is_valid()) {
    return;
  }

  auto scripts = node.try_get_component<scripting::scripts>();

  if (!scripts) {
    return;
  }

  const auto instances = scripts->instances;

  _current_root_motion = memory::make_observer(motion);

  for (const auto& instance : instances) {
    instance.invoke("DispatchAnimatorMove");
  }

  _current_root_motion = nullptr;
}

auto scripting_module::_dispatch_animator_ik(const math::uuid& node_id) -> void {
  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();

  auto& scene = scenes_module.active_scene();

  auto node = scene.find(node_id);

  if (!node.is_valid()) {
    return;
  }

  auto scripts = node.try_get_component<scripting::scripts>();

  if (!scripts) {
    return;
  }

  const auto instances = scripts->instances;

  for (const auto& instance : instances) {
    instance.invoke("DispatchAnimatorIK");
  }
}

auto scripting_module::_dispatch_button_click(const scenes::node& node) -> void {
  if (!node.is_valid()) {
    return;
  }

  auto scripts = node.try_get_component<scripting::scripts>();

  if (!scripts) {
    return;
  }

  for (const auto& instance : scripts->instances) {
    instance.invoke("OnClick");
  }
}

auto scripting_module::_dispatch_canvas_event(const scenes::node& node, std::string_view method) -> void {
  if (!node.is_valid()) {
    return;
  }

  auto scripts = node.try_get_component<scripting::scripts>();

  if (!scripts) {
    return;
  }

  for (const auto& instance : scripts->instances) {
    instance.invoke(method);
  }
}

auto scripting_module::_dispatch_value_changed(const scenes::node& node) -> void {
  if (!node.is_valid()) {
    return;
  }

  auto scripts = node.try_get_component<scripting::scripts>();

  if (!scripts) {
    return;
  }

  for (const auto& instance : scripts->instances) {
    instance.invoke("OnValueChanged");
  }
}

auto scripting_module::_instantiate_scene_member_scripts(std::uint32_t handle) -> void {
  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();

  // Edit mode loads scenes too, and their scripts must not run.
  if (!scenes_module.is_simulating()) {
    return;
  }

  // Create every instance before any OnCreate runs, so GetComponent in OnCreate can find siblings' scripts.
  auto created = std::vector<managed::object>{};

  for (auto node : scenes_module.active_scene().members_of(handle)) {
    if (const auto* list = node.try_get_component<scenes::script_component>().get()) {
      for (const auto& entry : list->scripts) {
        created.push_back(instantiate(node, entry.class_name));
      }
    }
  }

  for (auto& instance : created) {
    instance.invoke("OnCreate");
  }
}

auto scripting_module::_destroy_scene_member_scripts(std::uint32_t handle) -> void {
  auto& scenes_module = core::engine::get_module<scenes::scenes_module>();

  if (!scenes_module.is_simulating()) {
    return;
  }

  for (auto node : scenes_module.active_scene().members_of(handle)) {
    if (auto scripts = node.try_get_component<scripting::scripts>()) {
      for (auto& instance : scripts->instances) {
        instance.invoke("OnDestroy");
        instance.destroy();
      }

      scripts->instances.clear();
    }
  }
}

auto scripting_module::run_on_destroy(scenes::scene& target) -> void {
  auto scripts_query = target.query<scripting::scripts>();

  for (auto&& [node, scripts] : scripts_query.each()) {
    for (auto& instance : scripts.instances) {
      instance.invoke("OnDestroy");
      instance.destroy();
    }
  }

  _resources.clear();
}

auto scripting_module::compile_scripts(core::script_build_type build_type) -> bool {
  return _script_compiler.compile_if_stale(_runtime, _dotnet_directory() / "Sbx.Core.dll", build_type);
}

auto scripting_module::recompile_scripts() -> bool {
  _load_game_assembly();

  return resolve_renamed_scripts(core::engine::get_module<scenes::scenes_module>().active_scene());
}

// A class's name without its namespace, which is what its .cs file is named.
static auto short_class_name(std::string_view class_name) -> std::string_view {
  const auto dot = class_name.rfind('.');
  return dot == std::string_view::npos ? class_name : class_name.substr(dot + 1u);
}

auto scripting_module::script_asset_of(std::string_view class_name) const -> math::uuid {
  const auto name = short_class_name(class_name);

  for (const auto& [id, path] : core::engine::get_module<assets::assets_module>().assets_of(assets::asset_type::script)) {
    if (path.stem().string() == name) {
      return id;
    }
  }

  return math::uuid::nil();
}

auto scripting_module::resolve_renamed_scripts(scenes::scene& target) -> bool {
  if (!_has_game_assembly) {
    return false;
  }

  auto& assets_module = core::engine::get_module<assets::assets_module>();

  const auto exists = [this](const std::string& class_name) {
    return _game_assembly.get_type(class_name).get_type_id() != -1;
  };

  auto changed = false;

  for (auto&& [entity, component] : target.query<scenes::script_component>().each()) {
    for (auto& entry : component.scripts) {
      if (entry.script == math::uuid::nil() || exists(entry.class_name)) {
        continue;
      }

      const auto path = assets_module.path_of(entry.script);

      if (path.empty()) {
        continue; // the script was deleted: stays missing, like Unity's "Missing (Mono Script)"
      }

      // Keeps any namespace: only the class's own name follows the file.
      const auto short_name = short_class_name(entry.class_name);
      const auto renamed = entry.class_name.substr(0u, entry.class_name.size() - short_name.size()) + path.stem().string();

      if (renamed != entry.class_name && exists(renamed)) {
        utility::logger<"scripting">::info("Script '{}' was renamed to '{}'", entry.class_name, renamed);
        entry.class_name = renamed;
        changed = true;
      }
    }
  }

  return changed;
}

auto scripting_module::assign_missing_script_ids(scenes::scene& target, std::uint32_t handle) -> void {
  for (auto node : target.members_of(handle)) {
    if (auto component = node.try_get_component<scenes::script_component>()) {
      for (auto& entry : component->scripts) {
        if (entry.script == math::uuid::nil()) {
          entry.script = script_asset_of(entry.class_name);
        }
      }
    }
  }
}

auto scripting_module::_dotnet_directory() const -> std::filesystem::path {
  auto& filesystem_module = core::engine::get_module<filesystem::filesystem_module>();
  return filesystem_module.native_path_of(std::filesystem::path{"engine://dotnet"});
}

auto scripting_module::_load_game_assembly() -> void {
  const auto& packaged = core::packaged_data_directory();

  const auto build_type = core::engine::project().script_build_type();

  // A packaged game ships its scripts prebuilt, so it never compiles and never loads Roslyn.
  if (!packaged) {
    _last_compile_succeeded = compile_scripts(build_type);

    if (!_last_compile_succeeded) {
      return;
    }
  }

  if (_has_game_assembly) {
    _resources.clear();
    _runtime.unload_assembly_load_context(_game_context);
    _has_game_assembly = false;

    _core_assembly.reload_types();

    // reload_types gives every Sbx.Core type a fresh id, so the component lookup tables must be rebuilt.
    _register_managed_components();
  }

  _game_context = _runtime.create_assembly_load_context("GameScripts");

  const auto game_assembly_path = packaged ? *packaged / "managed" / "Game.dll" : compiled_assembly_path(build_type);

  if (std::filesystem::exists(game_assembly_path)) {
    _game_assembly = _game_context.load_assembly(game_assembly_path.string());
    _has_game_assembly = true;
  }
}

auto scripting_module::_register_managed_components() -> void {
  interop::register_managed_component<scenes::tag>("Sbx.Core.Components.Tag", _core_assembly);
  interop::register_managed_component<scenes::local_transform>("Sbx.Core.Components.Transform", _core_assembly);
  interop::register_managed_component<scenes::animator>("Sbx.Core.Components.Animator", _core_assembly);
  interop::register_managed_component<particles::particle_effect>("Sbx.Core.Components.ParticleEffect", _core_assembly);
  interop::register_managed_component<scenes::audio_source>("Sbx.Core.Components.AudioSource", _core_assembly);
  interop::register_managed_component<scenes::audio_listener>("Sbx.Core.Components.AudioListener", _core_assembly);
  interop::register_managed_component<scenes::camera>("Sbx.Core.Camera", _core_assembly);
  interop::register_managed_component<scenes::decal>("Sbx.Core.Components.Decal", _core_assembly);
  interop::register_managed_component<scenes::fog_volume>("Sbx.Core.Components.FogVolume", _core_assembly);
  interop::register_managed_component<scenes::spot_light>("Sbx.Core.Components.SpotLight", _core_assembly);
  interop::register_managed_component<scenes::point_light>("Sbx.Core.Components.PointLight", _core_assembly);
  interop::register_managed_component<scenes::world_environment>("Sbx.Core.Components.WorldEnvironment", _core_assembly);
  interop::register_managed_component<scenes::reflection_probe>("Sbx.Core.Components.ReflectionProbe", _core_assembly);
  interop::register_managed_component<physics::rigidbody>("Sbx.Core.Physics.Rigidbody", _core_assembly);
  interop::register_managed_component<physics::nav_agent>("Sbx.Core.Physics.NavAgent", _core_assembly);
  interop::register_managed_component<physics::nav_area>("Sbx.Core.Physics.NavArea", _core_assembly);
  interop::register_managed_component<scenes::bone_attachment>("Sbx.Core.Components.BoneAttachment", _core_assembly);
  interop::register_managed_component<physics::character_controller>("Sbx.Core.Physics.CharacterController", _core_assembly);
  interop::register_managed_component<scenes::mesh_renderer>("Sbx.Core.Components.MeshRenderer", _core_assembly);
  interop::register_managed_component<scenes::instanced_mesh_renderer>("Sbx.Core.Components.InstancedMeshRenderer", _core_assembly);
  interop::register_managed_component<canvas::canvas>("Sbx.Core.UI.Canvas", _core_assembly);
  interop::register_managed_component<canvas::rect_transform>("Sbx.Core.UI.RectTransform", _core_assembly);
  interop::register_managed_component<canvas::ui_image>("Sbx.Core.UI.UIImage", _core_assembly);
  interop::register_managed_component<canvas::ui_text>("Sbx.Core.UI.UIText", _core_assembly);
  interop::register_managed_component<canvas::ui_input_field>("Sbx.Core.UI.UIInputField", _core_assembly);
  interop::register_managed_component<canvas::ui_dropdown>("Sbx.Core.UI.UIDropdown", _core_assembly);
  interop::register_managed_component<canvas::ui_button>("Sbx.Core.UI.UIButton", _core_assembly);
  interop::register_managed_component<canvas::canvas_group>("Sbx.Core.UI.CanvasGroup", _core_assembly);
  interop::register_managed_component<canvas::canvas_scaler>("Sbx.Core.UI.CanvasScaler", _core_assembly);
  interop::register_managed_component<canvas::ui_toggle>("Sbx.Core.UI.UIToggle", _core_assembly);
  interop::register_managed_component<canvas::ui_slider>("Sbx.Core.UI.UISlider", _core_assembly);
  interop::register_managed_component<canvas::ui_scrollbar>("Sbx.Core.UI.UIScrollbar", _core_assembly);
  interop::register_managed_component<canvas::ui_scroll_rect>("Sbx.Core.UI.UIScrollRect", _core_assembly);
  interop::register_managed_component<canvas::ui_mask>("Sbx.Core.UI.UIMask", _core_assembly);
  interop::register_managed_component<canvas::horizontal_layout_group>("Sbx.Core.UI.HorizontalLayoutGroup", _core_assembly);
  interop::register_managed_component<canvas::vertical_layout_group>("Sbx.Core.UI.VerticalLayoutGroup", _core_assembly);
  interop::register_managed_component<canvas::layout_element>("Sbx.Core.UI.LayoutElement", _core_assembly);
  interop::register_managed_component<canvas::content_size_fitter>("Sbx.Core.UI.ContentSizeFitter", _core_assembly);
}

auto scripting_module::_exception_callback(std::string_view message) -> void {
  // Never throw: this is called from managed code, and a C++ exception can't unwind through the CLR frame.
  utility::logger<"scripting">::error("Script runtime error: {}", message);
}

} // namespace sbx::scripting
