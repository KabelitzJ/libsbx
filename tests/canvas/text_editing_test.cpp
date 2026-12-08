// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz

#include <string>

#include <gtest/gtest.h>

#include <libsbx/canvas/text_editing.hpp>

TEST(canvas_text_editing, steps_over_multibyte_codepoints) {
  const auto text = std::string{"a\xc3\xa9z"};

  EXPECT_EQ(sbx::canvas::next_offset(text, 1u), 3u);
  EXPECT_EQ(sbx::canvas::previous_offset(text, 3u), 1u);
  EXPECT_EQ(sbx::canvas::codepoint_index(text, 3u), 2u);
  EXPECT_EQ(sbx::canvas::offset_of_codepoint(text, 2u), 3u);
}

TEST(canvas_text_editing, jumps_by_word) {
  const auto text = std::string{"hello  big world"};

  EXPECT_EQ(sbx::canvas::next_word_offset(text, 0u), 5u);
  EXPECT_EQ(sbx::canvas::next_word_offset(text, 5u), 10u);
  EXPECT_EQ(sbx::canvas::previous_word_offset(text, 10u), 7u);
  EXPECT_EQ(sbx::canvas::previous_word_offset(text, 7u), 0u);
}

TEST(canvas_text_editing, integer_field_keeps_digits_and_a_leading_sign) {
  auto field = sbx::canvas::ui_input_field{};
  field.content_type = sbx::canvas::input_content_type::integer;

  EXPECT_EQ(sbx::canvas::filter_insertion(field, "", 0u, "-12a3-"), "-123");
  EXPECT_EQ(sbx::canvas::filter_insertion(field, "5", 1u, "-"), "");
}

TEST(canvas_text_editing, respects_character_limit_and_single_line) {
  auto field = sbx::canvas::ui_input_field{};
  field.character_limit = 4u;

  EXPECT_EQ(sbx::canvas::filter_insertion(field, "ab", 2u, "c\nde"), "cd");
}

TEST(canvas_text_editing, encodes_utf8) {
  EXPECT_EQ(sbx::canvas::encode_utf8(0x3042u), std::string{"\xe3\x81\x82"});
}
