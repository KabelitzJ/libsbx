// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_PLATFORM_GAMEPAD_HPP_
#define LIBSBX_PLATFORM_GAMEPAD_HPP_

#include <cstdint>

#include <libsbx/reflection/enum.hpp>

namespace sbx::platform {

/** @brief A gamepad button in the standard (SDL) layout; values match the glfw gamepad buttons, verified by static_asserts in input.cpp. */
enum class [[=reflection::named]] gamepad_button : std::int32_t {
  a = 0,
  b = 1,
  x = 2,
  y = 3,
  left_shoulder = 4,
  right_shoulder = 5,
  back = 6,
  start = 7,
  guide = 8,
  left_stick = 9,
  right_stick = 10,
  dpad_up = 11,
  dpad_right = 12,
  dpad_down = 13,
  dpad_left = 14
}; // enum class gamepad_button

/** @brief A gamepad axis in the standard (SDL) layout; values match the glfw gamepad axes, verified by static_asserts in input.cpp. */
enum class [[=reflection::named]] gamepad_axis : std::int32_t {
  left_x = 0,
  left_y = 1,
  right_x = 2,
  right_y = 3,
  trigger_left = 4,
  trigger_right = 5
}; // enum class gamepad_axis

} // namespace sbx::platform

#endif // LIBSBX_PLATFORM_GAMEPAD_HPP_
