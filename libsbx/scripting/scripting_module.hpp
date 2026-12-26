// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_SCRIPTING_SCRIPTING_MODULE_HPP_
#define LIBSBX_SCRIPTING_SCRIPTING_MODULE_HPP_

#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <filesystem>
#include <unordered_map>
#include <string>
#include <vector>

#include <libsbx/utility/hashed_string.hpp>
#include <libsbx/utility/exception.hpp>

#include <libsbx/memory/observer_ptr.hpp>

#include <libsbx/core/module.hpp>

#include <libsbx/platform/platform_module.hpp>

#include <libsbx/scenes/components.hpp>
#include <libsbx/scenes/scenes_module.hpp>

#include <libsbx/physics/physics_module.hpp>
#include <libsbx/physics/contact.hpp>

#include <libsbx/animation/animation_module.hpp>

#include <libsbx/canvas/canvas_module.hpp>

#include <libsbx/render/presentation_module.hpp>

#include <libsbx/filesystem/filesystem_module.hpp>

#include <libsbx/scripting/managed/runtime.hpp>
#include <libsbx/scripting/script_compiler.hpp>
#include <libsbx/scripting/script_resources.hpp>

namespace sbx::scripting {

struct scripts {
  std::vector<managed::object> instances;
}; // struct scripts

/** @brief A game-provided internal call for load_assembly; build signature with internal_call_traits<&function>::signature(). */
struct internal_call {
  std::string type_name;
  std::string method_name;
  std::string signature;
  void* function;
}; // struct internal_call

struct script_runtime_error : public std::runtime_error {
  using std::runtime_error::runtime_error;
}; // struct script_runtime_error

/**
 * @brief Maps a managed field's full type name to the script_field_type it is edited as.
 *
 * Shared by seed_missing_field_defaults and the Inspector so both agree on which C# types are supported.
 * Sbx.Core.Node fields cross as the referenced node's uuid via INativeHandle, since Sbx.Managed can't reference Sbx.Core.
 *
 * @param managed_type The field's managed type.
 *
 * @return The matching script_field_type, or nullopt if the type isn't supported.
 */
[[nodiscard]] inline auto script_field_type_of(const managed::type& managed_type) -> std::optional<scenes::script_field_type> {
  const auto full_name = std::string{managed_type.get_full_name()};
  const auto managed_type_full_name = std::string_view{full_name};

  if (managed_type_full_name == "System.Single") { return scenes::script_field_type::float32; }
  if (managed_type_full_name == "System.Int32") { return scenes::script_field_type::int32; }
  if (managed_type_full_name == "System.Boolean") { return scenes::script_field_type::boolean; }
  if (managed_type_full_name == "System.String") { return scenes::script_field_type::string; }
  if (managed_type_full_name == "Sbx.Core.Math.Vector2") { return scenes::script_field_type::vector2; }
  if (managed_type_full_name == "Sbx.Core.Math.Vector3") { return scenes::script_field_type::vector3; }
  if (managed_type_full_name == "Sbx.Core.Node") { return scenes::script_field_type::node; }
  if (managed_type_full_name == "Sbx.Core.Physics.LayerMask") { return scenes::script_field_type::layer_mask; }
  if (managed_type_full_name == "Sbx.Core.Material") { return scenes::script_field_type::material; }
  if (managed_type_full_name == "Sbx.Core.Math.Color") { return scenes::script_field_type::color; }
  if (managed_type_full_name == "Sbx.Core.Texture2D") { return scenes::script_field_type::texture; }
  if (managed_type_full_name == "Sbx.Core.AudioClip") { return scenes::script_field_type::audio_clip; }
  if (managed_type_full_name == "Sbx.Core.Mesh") { return scenes::script_field_type::mesh; }
  if (!managed_type.get_enum_entries().empty()) { return scenes::script_field_type::enumeration; }
  return std::nullopt;
}

/**
 * @brief Reads an enum field whatever its underlying integer type (byte through long), widened to 64 bits.
 *
 * @param instance The object.
 * @param name The field's name.
 * @param enum_type The field's enum type.
 *
 * @return The value, sign-extended when the underlying type is signed.
 */
[[nodiscard]] inline auto get_enum_field_value(const managed::object& instance, std::string_view name, const managed::type& enum_type) -> std::int64_t {
  // The managed side writes only the underlying type's bytes, which land in the low end of the zeroed value (little-endian).
  auto value = std::int64_t{0};
  instance.get_field_value_raw(name, &value);

  const auto underlying = enum_type.get_enum_underlying_type_name();
  const auto bits = underlying == "System.SByte" ? 8u : underlying == "System.Int16" ? 16u : underlying == "System.Int32" ? 32u : 0u;

  if (bits == 0u) {
    return value;
  }

  const auto shift = 64u - bits;

  return static_cast<std::int64_t>(static_cast<std::uint64_t>(value) << shift) >> shift;
}

/**
 * @brief Writes an enum field whatever its underlying integer type.
 *
 * @param instance The object.
 * @param name The field's name.
 * @param value The value; the managed side reads only the underlying type's bytes, its low end (little-endian).
 */
inline auto set_enum_field_value(const managed::object& instance, std::string_view name, std::int64_t value) -> void {
  instance.set_field_value(name, value);
}

class scripting_module final : public utility::noncopyable {
  
public:

  using dependencies = core::dependency_list<platform::platform_module, filesystem::filesystem_module, scenes::scenes_module, physics::physics_module, canvas::canvas_module, render::presentation_module, animation::animation_module>;

  scripting_module();

  ~scripting_module();

  auto update() -> void;

  auto load_assembly(const std::filesystem::path& assembly_path, std::initializer_list<internal_call> bindings = {}) -> void;

  /**
   * @brief Creates a managed instance of @p class_name on @p node, applies its persisted field overrides, invokes OnCreate and appends it to the node's scripting::scripts.
   *
   * @warning Never reuse an instance across nodes: two nodes with the same class need two instances. Caching the resolved managed::type is fine.
   *
   * @param node The node the script belongs to.
   * @param class_name The script's full class name.
   *
   * @return The new instance.
   */
  auto instantiate(scenes::node& node, std::string_view class_name) -> managed::object;

  /**
   * @brief Instantiates every persisted script in @p target. Called once when a scene starts playing.
   *
   * @param target The scene to instantiate scripts in.
   */
  auto instantiate_scene_scripts(scenes::scene& target) -> void;

  /**
   * @brief Instantiates the scripts of a subtree that appeared after play started, such as a prefab instantiated from a script. No-op unless simulating.
   *
   * Never call instantiate_scene_scripts mid-play instead: it would duplicate every running instance.
   *
   * @param target The scene containing the subtree.
   * @param subtree_root The subtree's root node.
   */
  auto instantiate_subtree_scripts(scenes::scene& target, scenes::node subtree_root) -> void;

  /**
   * @brief Destroys a node and its subtree once the scripts running now have returned, calling OnDestroy on every script in it first.
   *
   * Destroying at once would leave scripts still queued in the same batch, such as the node's own, running on a deleted node.
   *
   * @param node The node's id.
   */
  auto destroy_node_deferred(const math::uuid& node) -> void;

  /**
   * @brief Attaches @p class_name to @p node (at most one per class), instantiating it immediately if the scene is simulating.
   *
   * @param node The node to attach to.
   * @param class_name The script's full class name.
   */
  auto attach_script(scenes::node& node, std::string_view class_name) -> void;

  /**
   * @brief Fills @p entry's missing field overrides with the defaults of a throwaway instance, so the Inspector shows the C# initializers.
   *
   * Cheap once every field has an entry, so the Inspector calls it on every draw; a no-op without a compiled game assembly.
   *
   * @param node The node the script is attached to.
   * @param entry The script entry to fill.
   */
  auto seed_missing_field_defaults(scenes::node& node, scenes::script_entry& entry) -> void;

  /**
   * @brief Removes @p class_name from @p node, invoking OnDestroy on its live instance first if the scene is simulating.
   *
   * @param node The node to detach from.
   * @param class_name The script's full class name.
   */
  auto detach_script(scenes::node& node, std::string_view class_name) -> void;

  [[nodiscard]] auto game_assembly() const -> const managed::assembly& {
    return _game_assembly;
  }

  /**
   * @brief Invokes OnDestroy on every script instance in @p target and clears resources().
   *
   * Call before a scene's registry is wiped (e.g. restoring the play-mode snapshot), since scene_serializer::load() has no lifecycle callbacks.
   *
   * @param target The scene whose instances are destroyed.
   */
  auto run_on_destroy(scenes::scene& target) -> void;

  /**
   * @brief Recompiles the scripts with the project's build type and, on success, reloads the game assembly and runs resolve_renamed_scripts(). Only call while no game script is instantiated.
   *
   * @return Whether resolving renamed scripts changed any attached script, so open scenes now differ from their files.
   */
  auto recompile_scripts() -> bool;

  /** @brief The .cs asset whose file name matches the class's name (without its namespace); nil if none. Scripts are named after their file. */
  [[nodiscard]] auto script_asset_of(std::string_view class_name) const -> math::uuid;

  /**
   * @brief Points attached scripts whose class no longer exists at the class now named after their .cs file, i.e. follows renames by script id.
   *
   * @return Whether any attached script changed.
   */
  auto resolve_renamed_scripts(scenes::scene& target) -> bool;

  /** @brief Gives one loaded scene's attached scripts their script id where it's missing (scenes saved before scripts had ids). Call before saving. */
  auto assign_missing_script_ids(scenes::scene& target, std::uint32_t handle) -> void;

  /**
   * @brief Whether the last script compile left a usable assembly.
   *
   * @return True if the game assembly is usable.
   */
  [[nodiscard]] auto last_compile_succeeded() const noexcept -> bool {
    return _last_compile_succeeded;
  }

  /**
   * @brief Compiles the scripts if they changed, without loading them. Independent of the project's own build type.
   *
   * @param build_type How to compile.
   *
   * @return True if compiled_assembly_path() of that type is up to date, or there are no scripts.
   */
  auto compile_scripts(core::script_build_type build_type) -> bool;

  /**
   * @brief Where the compiled game assembly lives; it doesn't exist when the project has no scripts.
   *
   * @param build_type Which one.
   *
   * @return The compiled `Game.dll` path.
   */
  [[nodiscard]] auto compiled_assembly_path(core::script_build_type build_type) const -> std::filesystem::path {
    return _script_compiler.output_path(build_type);
  }

  /**
   * @brief GPU resources and deferred geometry created by scripts; cleared by run_on_destroy and on script reload.
   *
   * @return The script resources.
   */
  [[nodiscard]] auto resources() noexcept -> script_resources& {
    return _resources;
  }

  /** @brief The animation event being delivered to scripts right now, for the internal calls that read its strings; null outside a delivery. */
  [[nodiscard]] auto current_animation_event() const noexcept -> memory::observer_ptr<const animation::fired_animation_event> {
    return _current_animation_event;
  }

  /** @brief The root motion being offered to OnAnimatorMove right now, which a script marks handled through an internal call; null outside one. */
  [[nodiscard]] auto current_root_motion() const noexcept -> memory::observer_ptr<animation::root_motion_event> {
    return _current_root_motion;
  }

private:

  static auto _exception_callback(std::string_view message) -> void;

  [[nodiscard]] auto _dotnet_directory() const -> std::filesystem::path;

  /** @brief Compiles the game scripts if stale and (re)loads the game assembly; a packaged build loads its prebuilt `data/managed/Game.dll` instead. */
  auto _load_game_assembly() -> void;

  auto _register_managed_components() -> void;

  auto _apply_field_overrides(managed::object& instance, const scenes::script_entry& entry) -> void;

  auto _flush_destroyed_nodes(scenes::scene& scene) -> void;

  /** @brief Delivers OnCollisionEnter/Exit (or OnTriggerEnter/Exit) to the scripts on both nodes of a contact, each receiving the other node. */
  auto _dispatch_collision_event(const physics::collision_event& event, bool began) -> void;

  auto _invoke_collision_handler(scenes::node& self, const scenes::node& other, const physics::collision_event& event, bool began) -> void;

  /** @brief Instantiates and starts the scripts of a just-loaded scene's nodes; no-op unless simulating. */
  auto _instantiate_scene_member_scripts(std::uint32_t handle) -> void;

  /** @brief Runs OnDestroy for a scene about to be unloaded; no-op unless simulating. */
  auto _destroy_scene_member_scripts(std::uint32_t handle) -> void;

  /** @brief Invokes @p method on every running script instance, for scene-wide events; no-op unless simulating. */
  template<typename... Args>
  auto _broadcast(std::string_view method, Args... args) -> void {
    auto& scenes_module = core::engine::get_module<scenes::scenes_module>();

    if (!scenes_module.is_simulating()) {
      return;
    }

    // Collected first: a handler may create or destroy nodes, which would invalidate the view mid-iteration.
    auto instances = std::vector<managed::object>{};

    for (auto&& [entity, scripts] : scenes_module.active_scene().query<scripting::scripts>().each()) {
      instances.insert(instances.end(), scripts.instances.begin(), scripts.instances.end());
    }

    for (auto& instance : instances) {
      instance.invoke(method, args...);
    }
  }

  // Invokes a parameterless method on the scripts of every active node with one call into managed code.
  auto _invoke_active_scripts(scenes::scene& scene, std::string_view method) -> void;

  /** @brief Delivers OnControllerColliderHit to the scripts on the moving controller's node. */
  auto _dispatch_controller_hit(const physics::controller_hit& hit) -> void;

  /** @brief Delivers OnAnimationEvent to the scripts on the animated node; the event's strings are read back through current_animation_event(). */
  auto _dispatch_animation_event(const animation::fired_animation_event& event) -> void;

  /** @brief Offers a node's root motion to OnAnimatorMove; a script overriding it applies the motion itself and marks it handled. */
  auto _dispatch_animator_move(animation::root_motion_event& motion) -> void;

  /** @brief Delivers OnAnimatorIK to the scripts on an animated node with IK, before its pose is evaluated. */
  auto _dispatch_animator_ik(const math::uuid& node_id) -> void;

  auto _dispatch_button_click(const scenes::node& node) -> void;

  auto _dispatch_value_changed(const scenes::node& node) -> void;

  auto _dispatch_canvas_event(const scenes::node& node, std::string_view method) -> void;

  std::filesystem::path _assembly_path;

  scripting::managed::runtime _runtime;
  scripting::managed::assembly_load_context _context;
  scripting::managed::assembly _core_assembly;

  // Separate from _context so recompiling scripts never disturbs the engine's own hosting assemblies.
  scripting::managed::assembly_load_context _game_context;
  scripting::managed::assembly _game_assembly;
  bool _has_game_assembly{false};
  std::vector<managed::object> _batch{}; // reused by _invoke_active_scripts
  std::vector<math::uuid> _nodes_to_destroy{};

  memory::observer_ptr<const animation::fired_animation_event> _current_animation_event{};
  memory::observer_ptr<animation::root_motion_event> _current_root_motion{};

  script_compiler _script_compiler;
  bool _last_compile_succeeded{true};

  script_resources _resources;

}; // class scripting_module

} // namespace sbx::scripting

#endif // LIBSBX_SCRIPTING_SCRIPTING_MODULE_HPP_
