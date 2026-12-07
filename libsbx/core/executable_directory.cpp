// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/core/executable_directory.hpp>

#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

#include <libsbx/utility/target.hpp>

#if defined(SBX_PLATFORM_WIN32)
  #define WIN32_LEAN_AND_MEAN
  #include <windows.h>
#elif defined(SBX_PLATFORM_APPLE)
  #include <cstdint>
  #include <mach-o/dyld.h>
#endif

namespace sbx::core {

auto executable_directory() -> std::filesystem::path {
#if defined(SBX_PLATFORM_WIN32)
  auto buffer = std::vector<wchar_t>(MAX_PATH);

  for (;;) {
    const auto size = ::GetModuleFileNameW(nullptr, buffer.data(), static_cast<::DWORD>(buffer.size()));

    if (size == 0) {
      throw std::runtime_error{"GetModuleFileNameW failed"};
    }

    if (size < buffer.size()) {
      return std::filesystem::path{std::wstring{buffer.data(), size}}.parent_path();
    }

    buffer.resize(buffer.size() * 2);
  }
#elif defined(SBX_PLATFORM_APPLE)
  auto buffer = std::vector<char>(1024);
  auto size = static_cast<std::uint32_t>(buffer.size());

  if (::_NSGetExecutablePath(buffer.data(), &size) != 0) {
    buffer.resize(size);
    if (::_NSGetExecutablePath(buffer.data(), &size) != 0) {
      throw std::runtime_error{"_NSGetExecutablePath failed"};
    }
  }

  return std::filesystem::canonical(std::filesystem::path{buffer.data()}).parent_path();
#else
  return std::filesystem::canonical("/proc/self/exe").parent_path();
#endif
}

auto packaged_data_directory() -> const std::optional<std::filesystem::path>& {
  static const auto directory = []() -> std::optional<std::filesystem::path> {
    const auto candidate = executable_directory() / "data";
    auto error = std::error_code{};

    if (std::filesystem::is_regular_file(candidate / packaged_build_file_name, error)) {
      return candidate;
    }

    return std::nullopt;
  }();

  return directory;
}

} // namespace sbx::core
