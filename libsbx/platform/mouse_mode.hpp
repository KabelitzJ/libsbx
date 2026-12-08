// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_PLATFORM_MOUSE_MODE_HPP_
#define LIBSBX_PLATFORM_MOUSE_MODE_HPP_

#include <cstdint>

#include <libsbx/reflection/enum.hpp>

namespace sbx::platform {

/** @brief How the window shows and constrains the cursor. */
enum class [[=reflection::named]] mouse_mode : std::uint8_t {
  visible,
  hidden,
  captured,
  confined,
  confined_hidden
}; // enum class mouse_mode

} // namespace sbx::platform

#endif // LIBSBX_PLATFORM_MOUSE_MODE_HPP_
