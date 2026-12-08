// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_PLATFORM_NATIVE_WINDOW_HPP_
#define LIBSBX_PLATFORM_NATIVE_WINDOW_HPP_

#include <cstdint>
#include <variant>

namespace sbx::platform {

/** @brief An X11 window: the connection (a Display*) and the window id. */
struct x11_window {
  std::uintptr_t display;
  std::uint64_t window;
}; // struct x11_window

/** @brief A Win32 window: the module instance (an HINSTANCE) and the window (an HWND). */
struct win32_window {
  std::uintptr_t instance;
  std::uintptr_t window;
}; // struct win32_window

/**
 * @brief The OS handles of a window, so a renderer can create its surface without knowing the windowing library.
 *
 * The handles are stored as integers so this header pulls in no OS headers; the user casts them back to the OS types.
 */
using native_window = std::variant<x11_window, win32_window>;

} // namespace sbx::platform

#endif // LIBSBX_PLATFORM_NATIVE_WINDOW_HPP_
