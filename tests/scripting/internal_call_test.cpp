// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz

#include <gtest/gtest.h>

#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <string_view>

#include <libsbx/scripting/internal_call.hpp>

namespace internal_call_test {

auto throws_exception(std::uint64_t, std::float_t) -> std::uint32_t {
  throw std::runtime_error{"failure"};
}

auto throws_non_exception(std::uint64_t) -> void {
  throw 42;
}

auto adds(std::uint32_t lhs, std::uint32_t rhs) -> std::uint32_t {
  return lhs + rhs;
}

auto sets(std::uint64_t, std::float_t) -> void { }

auto has_component(std::uint64_t, sbx::scripting::managed::reflection_type) -> sbx::scripting::managed::bool32 {
  return 0u;
}

auto writes(std::uint64_t, std::float_t*) -> void { }

enum class small_enum : std::uint8_t { };

auto takes_enum_and_bool(small_enum, bool) -> void { }

auto takes_string(std::uint64_t, sbx::scripting::managed::utf8_view) -> void { }

auto returns_string(std::int32_t, sbx::scripting::managed::utf8_buffer) -> std::int32_t {
  return 0;
}

struct buffer_layout {
  char* data;
  std::int32_t capacity;
}; // struct buffer_layout

} // namespace internal_call_test

using sbx::scripting::internal_call_traits;

TEST(internal_call_test, thunk_returns_a_value_initialized_result_when_the_function_throws) {
  using traits = internal_call_traits<&internal_call_test::throws_exception>;

  EXPECT_EQ(traits::invoke<"ThrowsException">(1u, 2.0f), 0u);
}

TEST(internal_call_test, thunk_does_not_propagate_non_exception_throws) {
  using traits = internal_call_traits<&internal_call_test::throws_non_exception>;

  EXPECT_NO_THROW(traits::invoke<"ThrowsNonException">(1u));
}

TEST(internal_call_test, thunk_forwards_arguments_and_result) {
  using traits = internal_call_traits<&internal_call_test::adds>;

  EXPECT_EQ(traits::invoke<"Adds">(2u, 3u), 5u);
}

TEST(internal_call_test, signature_codes_parameters_and_result) {
  EXPECT_EQ(internal_call_traits<&internal_call_test::sets>::signature(), "v(u64,f32)");
  EXPECT_EQ(internal_call_traits<&internal_call_test::has_component>::signature(), "u32(u64,type)");
  EXPECT_EQ(internal_call_traits<&internal_call_test::writes>::signature(), "v(u64,ptr)");
}

TEST(internal_call_test, signature_codes_enums_by_underlying_type_and_bool_apart_from_bool32) {
  EXPECT_EQ(internal_call_traits<&internal_call_test::takes_enum_and_bool>::signature(), "v(u8,b8)");
}

TEST(internal_call_test, signature_codes_string_arguments_and_result_buffers_apart_from_pointers) {
  EXPECT_EQ(internal_call_traits<&internal_call_test::takes_string>::signature(), "v(u64,utf8view)");
  EXPECT_EQ(internal_call_traits<&internal_call_test::returns_string>::signature(), "i32(i32,utf8buffer)");
}

TEST(internal_call_test, utf8_view_reads_the_string_and_treats_null_as_empty) {
  const auto view = std::bit_cast<sbx::scripting::managed::utf8_view>(static_cast<const char*>("Speed"));
  const auto null = std::bit_cast<sbx::scripting::managed::utf8_view>(static_cast<const char*>(nullptr));

  EXPECT_EQ(view.view(), "Speed");
  EXPECT_EQ(view.str(), "Speed");
  EXPECT_TRUE(null.view().empty());
}

TEST(internal_call_test, utf8_buffer_writes_what_fits_and_returns_the_full_length) {
  auto storage = std::array<char, 4u>{};
  const auto buffer = std::bit_cast<sbx::scripting::managed::utf8_buffer>(internal_call_test::buffer_layout{storage.data(), static_cast<std::int32_t>(storage.size())});

  EXPECT_EQ(buffer.write("Attack 1"), 8);
  EXPECT_EQ((std::string_view{storage.data(), storage.size()}), "Atta");

  EXPECT_EQ(buffer.write("Hi"), 2);
  EXPECT_EQ((std::string_view{storage.data(), 2u}), "Hi");

  EXPECT_EQ(buffer.write(""), 0);
}
