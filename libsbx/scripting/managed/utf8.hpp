// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_SCRIPTING_MANAGED_UTF8_HPP_
#define LIBSBX_SCRIPTING_MANAGED_UTF8_HPP_

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <type_traits>

namespace sbx::scripting::managed {

/**
 * @brief A string argument from managed code: borrowed, null-terminated UTF-8 that is valid only during the internal call that received it.
 *
 * The managed side builds it with Utf8Arg; native code only reads it and copies what it keeps.
 */
class utf8_view {

public:

  /**
   * @brief The string.
   *
   * @return A view valid until the internal call returns; empty for a null managed string.
   */
  [[nodiscard]] auto view() const noexcept -> std::string_view {
    return _data != nullptr ? std::string_view{_data} : std::string_view{};
  }

  /**
   * @brief A copy of the string, for keeping it past the call.
   *
   * @return The copy.
   */
  [[nodiscard]] auto str() const -> std::string {
    return std::string{view()};
  }

private:

  const char* _data;

}; // class utf8_view

/**
 * @brief A managed buffer that an internal call writes its string result into.
 *
 * The managed side builds it with Utf8Result and calls again with a larger buffer when the returned length exceeds the capacity.
 */
class utf8_buffer {

public:

  /**
   * @brief Copies as much of a string as fits into the buffer, without a terminator.
   *
   * @param value The result string.
   *
   * @return The full length of @p value in bytes, which the internal call returns as its result.
   */
  auto write(std::string_view value) const noexcept -> std::int32_t {
    const auto count = std::min(value.size(), static_cast<std::size_t>(std::max(_capacity, std::int32_t{0})));

    if (count > 0u) {
      std::memcpy(_data, value.data(), count);
    }

    return static_cast<std::int32_t>(value.size());
  }

private:

  char* _data;
  std::int32_t _capacity;

}; // class utf8_buffer

static_assert(std::is_standard_layout_v<utf8_view> && std::is_trivially_copyable_v<utf8_view> && sizeof(utf8_view) == sizeof(void*), "utf8_view must cross the boundary as a single pointer");
static_assert(std::is_standard_layout_v<utf8_buffer> && std::is_trivially_copyable_v<utf8_buffer> && sizeof(utf8_buffer) == 2u * sizeof(void*), "utf8_buffer must match the managed Utf8Buffer layout");

} // namespace sbx::scripting::managed

#endif // LIBSBX_SCRIPTING_MANAGED_UTF8_HPP_
