// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_PLATFORM_WINDOW_HPP_
#define LIBSBX_PLATFORM_WINDOW_HPP_

#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>

#include <GLFW/glfw3.h>

#include <libsbx/utility/noncopyable.hpp>

#include <libsbx/math/vector2.hpp>

#include <libsbx/signals/signal.hpp>

#include <libsbx/platform/events.hpp>
#include <libsbx/platform/mouse_mode.hpp>
#include <libsbx/platform/native_window.hpp>

namespace sbx::platform {

class window : public utility::noncopyable {

public:

  struct windowed_create_info {
    std::string title{};
    math::vector2u size{};
  }; // struct windowed_create_info

  struct fullscreen_create_info {
    std::string title{};
    math::vector2u size{};
  }; // struct fullscreen_create_info

  struct borderless_create_info {
    std::string title{};
  }; // struct borderless_create_info

  using create_info = std::variant<windowed_create_info, fullscreen_create_info, borderless_create_info>;

  using handle_type = GLFWwindow*;

  window(const create_info& create_info);

  ~window();

  auto handle() const noexcept -> handle_type;

  operator handle_type() const noexcept;

  auto title() const -> const std::string&;

  auto set_title(const std::string& title) -> void;

  auto width() const -> std::uint32_t;

  auto height() const -> std::uint32_t;

  auto aspect_ratio() const -> std::float_t;

  auto should_close() -> bool;

  auto show() -> void;

  auto hide() -> void;

  auto is_iconified() const noexcept -> bool;

  auto is_focused() const noexcept -> bool;

  auto is_visible() const noexcept -> bool;

  /**
   * @brief The window's OS handles, for creating a rendering surface.
   *
   * @return The handles of the windowing system the window runs on.
   */
  auto native_window() const -> platform::native_window;

  /**
   * @brief Shows, hides, locks or confines the cursor.
   *
   * mouse_mode::captured hides the cursor and locks it to the window, using raw (unaccelerated) motion where the platform supports it; read movement from input::mouse_delta.
   *
   * @param mode The new mode.
   */
  auto set_mouse_mode(platform::mouse_mode mode) -> void;

  /**
   * @brief The cursor's current mode.
   *
   * @return The mode set last, mouse_mode::visible by default.
   */
  auto mouse_mode() const noexcept -> platform::mouse_mode;

  auto on_window_closed() -> signals::signal<const window_closed_event&>&;

  auto on_window_moved() -> signals::signal<const window_moved_event&>&;

  auto on_window_resized() -> signals::signal<const window_resized_event&>&;

  auto on_framebuffer_resized() -> signals::signal<const framebuffer_resized_event&>&;

  auto on_key_pressed() -> signals::signal<const key_pressed_event&>&;

  auto on_key_released() -> signals::signal<const key_released_event&>&;

  auto on_mouse_moved() -> signals::signal<const mouse_moved_event&>&;

  auto on_mouse_button_pressed() -> signals::signal<const mouse_button_pressed_event&>&;

  auto on_mouse_button_released() -> signals::signal<const mouse_button_released_event&>&;

  auto on_mouse_scrolled() -> signals::signal<const mouse_scrolled_event&>&;

  auto on_files_dropped() -> signals::signal<const files_dropped_event&>&;

  auto on_key_typed() -> signals::signal<const key_typed_event&>&;

  auto on_char_typed() -> signals::signal<const char_typed_event&>&;

  /**
   * @brief The system clipboard's text.
   *
   * @return The text as UTF-8, empty when the clipboard holds no text.
   */
  [[nodiscard]] auto clipboard() const -> std::string;

  /**
   * @brief Replaces the system clipboard's content with text.
   *
   * @param text The text as UTF-8.
   */
  auto set_clipboard(const std::string& text) -> void;

private:

  auto _set_callbacks() -> void;

  std::string _title{};
  std::uint32_t _width{};
  std::uint32_t _height{};

  handle_type _handle{};

  std::optional<math::vector2> _last_mouse_position;

  platform::mouse_mode _mouse_mode{platform::mouse_mode::visible};
  GLFWcursor* _hidden_cursor{};

  signals::signal<const window_closed_event&> _on_window_closed;
  signals::signal<const window_moved_event&> _on_window_moved;
  signals::signal<const window_resized_event&> _on_window_resized;
  signals::signal<const framebuffer_resized_event&> _on_framebuffer_resized;
  signals::signal<const key_pressed_event&> _on_key_pressed;
  signals::signal<const key_released_event&> _on_key_released;
  signals::signal<const mouse_moved_event&> _on_mouse_moved;
  signals::signal<const mouse_button_pressed_event&> _on_mouse_button_pressed;
  signals::signal<const mouse_button_released_event&> _on_mouse_button_released;
  signals::signal<const mouse_scrolled_event&> _on_mouse_scrolled;
  signals::signal<const files_dropped_event&> _on_files_dropped;
  signals::signal<const key_typed_event&> _on_key_typed;
  signals::signal<const char_typed_event&> _on_char_typed;

}; // class window

} // namespace sbx::platform

#endif // LIBSBX_PLATFORM_WINDOW_HPP_
