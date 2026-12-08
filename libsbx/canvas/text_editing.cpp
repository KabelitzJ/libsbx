// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/canvas/text_editing.hpp>

#include <algorithm>
#include <string_view>

#include <libsbx/canvas/text_layout.hpp>

namespace sbx::canvas {

auto is_continuation_byte(char byte) -> bool {
  return (static_cast<std::uint8_t>(byte) & 0xc0u) == 0x80u;
}

auto is_word_character(char byte) -> bool {
  const auto value = static_cast<std::uint8_t>(byte);

  return value >= 0x80u || (value >= '0' && value <= '9') || (value >= 'a' && value <= 'z') || (value >= 'A' && value <= 'Z') || value == '_';
}

auto next_offset(const std::string& text, std::size_t offset) -> std::size_t {
  if (offset >= text.size()) {
    return text.size();
  }

  ++offset;

  while (offset < text.size() && is_continuation_byte(text[offset])) {
    ++offset;
  }

  return offset;
}

auto previous_offset(const std::string& text, std::size_t offset) -> std::size_t {
  if (offset == 0u) {
    return 0u;
  }

  offset = std::min(offset, text.size()) - 1u;

  while (offset > 0u && is_continuation_byte(text[offset])) {
    --offset;
  }

  return offset;
}

auto next_word_offset(const std::string& text, std::size_t offset) -> std::size_t {
  while (offset < text.size() && !is_word_character(text[offset])) {
    offset = next_offset(text, offset);
  }

  while (offset < text.size() && is_word_character(text[offset])) {
    offset = next_offset(text, offset);
  }

  return offset;
}

auto previous_word_offset(const std::string& text, std::size_t offset) -> std::size_t {
  offset = std::min(offset, text.size());

  while (offset > 0u && !is_word_character(text[previous_offset(text, offset)])) {
    offset = previous_offset(text, offset);
  }

  while (offset > 0u && is_word_character(text[previous_offset(text, offset)])) {
    offset = previous_offset(text, offset);
  }

  return offset;
}

auto codepoint_index(const std::string& text, std::size_t offset) -> std::size_t {
  auto index = std::size_t{0u};

  for (auto position = std::size_t{0u}; position < offset && position < text.size(); position = next_offset(text, position)) {
    ++index;
  }

  return index;
}

auto offset_of_codepoint(const std::string& text, std::size_t index) -> std::size_t {
  auto offset = std::size_t{0u};

  for (auto count = std::size_t{0u}; count < index && offset < text.size(); ++count) {
    offset = next_offset(text, offset);
  }

  return offset;
}

auto encode_utf8(std::uint32_t codepoint) -> std::string {
  auto result = std::string{};

  if (codepoint < 0x80u) {
    result += static_cast<char>(codepoint);
  } else if (codepoint < 0x800u) {
    result += static_cast<char>(0xc0u | (codepoint >> 6u));
    result += static_cast<char>(0x80u | (codepoint & 0x3fu));
  } else if (codepoint < 0x10000u) {
    result += static_cast<char>(0xe0u | (codepoint >> 12u));
    result += static_cast<char>(0x80u | ((codepoint >> 6u) & 0x3fu));
    result += static_cast<char>(0x80u | (codepoint & 0x3fu));
  } else if (codepoint < 0x110000u) {
    result += static_cast<char>(0xf0u | (codepoint >> 18u));
    result += static_cast<char>(0x80u | ((codepoint >> 12u) & 0x3fu));
    result += static_cast<char>(0x80u | ((codepoint >> 6u) & 0x3fu));
    result += static_cast<char>(0x80u | (codepoint & 0x3fu));
  }

  return result;
}

auto is_ascii_alphanumeric(std::uint32_t codepoint) -> bool {
  return (codepoint >= '0' && codepoint <= '9') || (codepoint >= 'a' && codepoint <= 'z') || (codepoint >= 'A' && codepoint <= 'Z');
}

auto is_allowed(const ui_input_field& field, const std::string& current, std::size_t position, std::uint32_t codepoint) -> bool {
  if (codepoint == '\n') {
    return field.multi_line && field.content_type != input_content_type::password;
  }

  if (codepoint < 0x20u || codepoint == 0x7fu) {
    return false;
  }

  const auto is_digit = codepoint >= '0' && codepoint <= '9';
  const auto is_sign = codepoint == '-' && position == 0u && !current.contains('-');

  switch (field.content_type) {
    case input_content_type::integer: {
      return is_digit || is_sign;
    }
    case input_content_type::decimal: {
      return is_digit || is_sign || (codepoint == '.' && !current.contains('.'));
    }
    case input_content_type::alphanumeric: {
      return is_ascii_alphanumeric(codepoint);
    }
    case input_content_type::email: {
      if (codepoint == '@') {
        return !current.contains('@');
      }

      return is_ascii_alphanumeric(codepoint) || std::string_view{"!#$%&'*+-/=?^_`{|}~."}.contains(static_cast<char>(codepoint));
    }
    case input_content_type::standard:
    case input_content_type::password: {
      return true;
    }
  }

  return true;
}

auto filter_insertion(const ui_input_field& field, const std::string& text, std::size_t at, const std::string& inserted) -> std::string {
  auto result = std::string{};
  auto count = codepoint_index(text, text.size());

  for (auto i = std::size_t{0u}; i < inserted.size();) {
    const auto codepoint = next_codepoint(inserted, i);

    if (codepoint == '\r') {
      continue;
    }

    if (field.character_limit > 0u && count >= field.character_limit) {
      break;
    }

    const auto current = text.substr(0u, at) + result + text.substr(at);

    if (!is_allowed(field, current, at + result.size(), codepoint)) {
      continue;
    }

    result += encode_utf8(codepoint);
    ++count;
  }

  return result;
}

} // namespace sbx::canvas
