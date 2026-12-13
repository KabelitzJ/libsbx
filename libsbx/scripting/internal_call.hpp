// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_SCRIPTING_INTERNAL_CALL_HPP_
#define LIBSBX_SCRIPTING_INTERNAL_CALL_HPP_

#include <array>
#include <cmath>
#include <exception>
#include <string>
#include <string_view>
#include <type_traits>

#include <libsbx/utility/logger.hpp>
#include <libsbx/utility/string_literal.hpp>

#include <libsbx/scripting/managed/assembly.hpp>
#include <libsbx/scripting/managed/object.hpp>
#include <libsbx/scripting/managed/type.hpp>
#include <libsbx/scripting/managed/utf8.hpp>

namespace sbx::scripting {

/**
 * @brief The code a type contributes to an internal call's signature descriptor: how the value crosses the native boundary.
 *
 * Integers are coded by signedness and width, enums by their underlying type, every pointer as `ptr`.
 * Strings cross as managed::utf8_view (an argument) or managed::utf8_buffer (a result's buffer), each with its own code so a string is never mistaken for another pointer.
 * `bool` is `b8` and has no managed counterpart: the managed side passes `bool` as a 4-byte BOOL, so native code takes managed::bool32 instead.
 * Sbx.Managed's InternalCallsManager codes the managed function pointer's types the same way; both sides must stay in step.
 *
 * @tparam Type The parameter or return type.
 *
 * @return The type's code.
 */
template<typename Type>
consteval auto abi_code() -> std::string_view {
  if constexpr (std::is_void_v<Type>) {
    return "v";
  } else if constexpr (std::is_same_v<Type, bool>) {
    return "b8";
  } else if constexpr (std::is_enum_v<Type>) {
    return abi_code<std::underlying_type_t<Type>>();
  } else if constexpr (std::is_pointer_v<Type>) {
    return "ptr";
  } else if constexpr (std::is_same_v<Type, managed::utf8_view>) {
    return "utf8view";
  } else if constexpr (std::is_same_v<Type, managed::utf8_buffer>) {
    return "utf8buffer";
  } else if constexpr (std::is_same_v<Type, managed::reflection_type>) {
    return "type";
  } else if constexpr (std::is_same_v<Type, managed::object>) {
    return "obj";
  } else if constexpr (std::is_integral_v<Type> && sizeof(Type) == 1u) {
    return std::is_signed_v<Type> ? "i8" : "u8";
  } else if constexpr (std::is_integral_v<Type> && sizeof(Type) == 2u) {
    return std::is_signed_v<Type> ? "i16" : "u16";
  } else if constexpr (std::is_integral_v<Type> && sizeof(Type) == 4u) {
    return std::is_signed_v<Type> ? "i32" : "u32";
  } else if constexpr (std::is_integral_v<Type> && sizeof(Type) == 8u) {
    return std::is_signed_v<Type> ? "i64" : "u64";
  } else if constexpr (std::is_same_v<Type, float>) {
    return "f32";
  } else if constexpr (std::is_same_v<Type, double>) {
    return "f64";
  } else {
    static_assert(false, "This type can't cross the managed boundary: add a code here and in InternalCallsManager");
  }
}

template<auto Function>
struct internal_call_traits;

template<typename Return, typename... Args, Return(*Function)(Args...)>
struct internal_call_traits<Function> {

  /**
   * @brief The function's signature descriptor, e.g. `v(u64,ptr)`, compared against the managed field's on binding.
   *
   * @return The descriptor.
   */
  static auto signature() -> std::string {
    constexpr auto parameters = std::array<std::string_view, sizeof...(Args)>{abi_code<Args>()...};

    auto result = std::string{abi_code<Return>()};

    result += '(';

    for (auto index = std::size_t{0u}; index < parameters.size(); ++index) {
      if (index > 0u) {
        result += ',';
      }

      result += parameters[index];
    }

    result += ')';

    return result;
  }

  /**
   * @brief Calls @p Function and keeps every exception on the native side, where unwinding into the managed caller would terminate the process.
   *
   * @tparam Name The internal call's managed name, for the error message.
   *
   * @param args The arguments the managed caller passed.
   *
   * @return The function's result, or a value-initialized one if it threw.
   */
  template<utility::string_literal Name>
  static auto invoke(Args... args) -> Return {
    try {
      return Function(args...);
    } catch (const std::exception& exception) {
      utility::logger<"scripting">::error("Internal call {} threw: {}", Name.view(), exception.what());
    } catch (...) {
      utility::logger<"scripting">::error("Internal call {} threw an unknown exception", Name.view());
    }

    if constexpr (!std::is_void_v<Return>) {
      return Return{};
    }
  }

}; // struct internal_call_traits

/**
 * @brief Registers @p Function as the managed function pointer field @p Name of @p class_name, behind a thunk that catches exceptions and with its signature descriptor.
 *
 * @tparam Name The managed field's name.
 * @tparam Function The native function.
 *
 * @param assembly The assembly holding the field.
 * @param class_name The field's class, e.g. Sbx.Core.InternalCalls.
 */
template<utility::string_literal Name, auto Function>
auto register_internal_call(managed::assembly& assembly, std::string_view class_name) -> void {
  using traits = internal_call_traits<Function>;

  assembly.add_internal_call(class_name, Name.view(), traits::signature(), reinterpret_cast<void*>(&traits::template invoke<Name>));
}

} // namespace sbx::scripting

#endif // LIBSBX_SCRIPTING_INTERNAL_CALL_HPP_
