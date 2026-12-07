// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_SCRIPTING_MANAGED_ASSEMBLY_HPP_
#define LIBSBX_SCRIPTING_MANAGED_ASSEMBLY_HPP_

#include <vector>

#include <libsbx/utility/hashed_string.hpp>

#include <libsbx/containers/stable_vector.hpp>

#include <libsbx/scripting/managed/fwd.hpp>
#include <libsbx/scripting/managed/core.hpp>
#include <libsbx/scripting/managed/platform.hpp>
#include <libsbx/scripting/managed/type.hpp>

namespace sbx::scripting::managed {

enum class assembly_load_status : std::uint8_t {
  success,
  file_not_found,
  file_load_failure,
  invalid_file_path,
  invalid_assembly,
  unknown_error
}; // enum class assembly_load_status

class assembly {

  friend class host_instance;
  friend class assembly_load_context;

public:

  auto get_assembly_id() const -> std::int32_t;

  auto get_load_status() const -> assembly_load_status;

  auto get_name() const -> std::string_view;

  /**
   * @brief Queues a native function for the managed function pointer field @p variable_name of @p class_name; upload_internal_calls() binds it.
   *
   * @param class_name The field's class, e.g. Sbx.Core.InternalCalls.
   * @param variable_name The field's name.
   * @param signature The native function's signature descriptor (see scripting::abi_code); the managed side refuses to bind a field whose own descriptor differs.
   * @param function_pointer The native function.
   */
  auto add_internal_call(std::string_view class_name, std::string_view variable_name, std::string_view signature, void* function_pointer) -> void;

  /** @brief Binds every queued internal call; mismatched or unknown fields are logged by the managed side and left unbound. */
  auto upload_internal_calls() -> void;

  auto get_type(std::string_view class_name) const -> type&;

  auto get_types() const -> const std::vector<type*>&;

  /**
   * @brief Re-registers this assembly's types with detail::type_cache without reloading the assembly.
   *
   * type_cache is process-wide, so unloading any assembly_load_context drops every assembly's cached types.
   * Call this on each assembly that survives such an unload (e.g. Sbx.Core after unloading the game scripts).
   */
  auto reload_types() -> void;

private:

  auto _populate_types() -> void;

  runtime* _runtime = nullptr;
  std::int32_t _assembly_id = -1;
  assembly_load_status _load_status = assembly_load_status::unknown_error;
  std::string _name;

  struct pending_internal_call {
    string_type name;
    string_type signature;
    void* function_pointer;
  }; // struct pending_internal_call

  std::vector<pending_internal_call> _internal_calls;

  std::vector<type*> _types;

}; // class assembly

class assembly_load_context {

  friend class runtime;

public:

  auto load_assembly(std::string_view file_path) -> assembly&;

  auto load_assembly_from_memory(const std::byte* data, std::int64_t data_length) -> assembly&;

  auto get_or_load_assembly(std::string_view file_path) -> assembly&;

  auto get_loaded_assemblies() const -> const containers::stable_vector<assembly>&;

private:

  std::int32_t _context_id;
  containers::stable_vector<assembly> _loaded_assemblies;
  std::unordered_map<utility::hashed_string, std::uint32_t> _assembly_indices;

  runtime* _runtime = nullptr;

}; // class assembly_load_context

}; // namespace sbx::scripting::managed

#endif // LIBSBX_SCRIPTING_MANAGED_ASSEMBLY_HPP_