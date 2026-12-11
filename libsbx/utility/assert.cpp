// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/utility/assert.hpp>

#include <cstddef>
#include <iostream>
#include <optional>
#include <string>
#include <version>

#include <fmt/format.h>

// GCC keeps std::stacktrace in libstdc++exp, which libsbx links; other compilers report failures without a call stack.
#if defined(SBX_COMPILER_GNU) && defined(__cpp_lib_stacktrace)
#include <stacktrace>
#define SBX_ASSERT_HAS_STACKTRACE 1
#endif

namespace sbx::utility::detail {

namespace {

// The failing call's stack, innermost first, starting at the caller of fail_assertion, so an intermittent failure can be traced from its log alone, without a debugger.
auto assertion_stacktrace() -> std::string {
#if defined(SBX_ASSERT_HAS_STACKTRACE)
  // Skips this function and fail_assertion.
  return fmt::format("Stack trace:\n{}\n", std::to_string(std::stacktrace::current(2)));
#else
  return std::string{};
#endif
}

// " at index N" for a check over a range, else nothing.
auto index_suffix(std::optional<std::size_t> index) -> std::string {
  return index ? fmt::format(" at index {}", *index) : std::string{};
}

} // namespace

auto fail_assertion(std::string_view message, const std::source_location& source_location, std::optional<std::size_t> index) -> void {
  const auto error = fmt::format("Assertion '{}' at {}:{} in '{}' failed{}. Terminating.\n{}", message, source_location.file_name(), source_location.line(), source_location.function_name(), index_suffix(index), assertion_stacktrace());

  std::cerr.write(error.data(), static_cast<std::streamsize>(error.size()));
  std::cerr.flush();

  throw assertion_failure{error};
}

auto warn_expectation(std::string_view message, const std::source_location& source_location, std::optional<std::size_t> index) -> void {
  const auto warning = fmt::format("Expectation '{}' at {}:{} in '{}' failed{}.\n", message, source_location.file_name(), source_location.line(), source_location.function_name(), index_suffix(index));

  std::cerr.write(warning.data(), static_cast<std::streamsize>(warning.size()));
  std::cerr.flush();
}

} // namespace sbx::utility::detail
