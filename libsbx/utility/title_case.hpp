// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_UTILITY_TITLE_CASE_HPP_
#define LIBSBX_UTILITY_TITLE_CASE_HPP_

#include <cctype>
#include <string>
#include <string_view>

namespace sbx::utility {

/**
 * @brief Turns a snake_case identifier into a label, e.g. left_shift into Left Shift.
 *
 * @param name The identifier.
 *
 * @return The label.
 */
[[nodiscard]] inline auto title_case(std::string_view name) -> std::string {
  auto result = std::string{name};
  auto is_word_start = true;

  for (auto& character : result) {
    if (character == '_') {
      character = ' ';
      is_word_start = true;
    } else if (is_word_start) {
      character = static_cast<char>(std::toupper(static_cast<unsigned char>(character)));
      is_word_start = false;
    }
  }

  return result;
}

} // namespace sbx::utility

#endif // LIBSBX_UTILITY_TITLE_CASE_HPP_
