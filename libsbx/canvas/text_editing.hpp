// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_CANVAS_TEXT_EDITING_HPP_
#define LIBSBX_CANVAS_TEXT_EDITING_HPP_

#include <cstddef>
#include <cstdint>
#include <string>

#include <libsbx/canvas/components.hpp>

namespace sbx::canvas {

[[nodiscard]] auto next_offset(const std::string& text, std::size_t offset) -> std::size_t;

[[nodiscard]] auto previous_offset(const std::string& text, std::size_t offset) -> std::size_t;

[[nodiscard]] auto next_word_offset(const std::string& text, std::size_t offset) -> std::size_t;

[[nodiscard]] auto previous_word_offset(const std::string& text, std::size_t offset) -> std::size_t;

[[nodiscard]] auto codepoint_index(const std::string& text, std::size_t offset) -> std::size_t;

[[nodiscard]] auto offset_of_codepoint(const std::string& text, std::size_t index) -> std::size_t;

[[nodiscard]] auto encode_utf8(std::uint32_t codepoint) -> std::string;

[[nodiscard]] auto filter_insertion(const ui_input_field& field, const std::string& text, std::size_t at, const std::string& inserted) -> std::string;

} // namespace sbx::canvas

#endif // LIBSBX_CANVAS_TEXT_EDITING_HPP_
