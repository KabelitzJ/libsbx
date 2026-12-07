// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/core/user_data_directory.hpp>

#include <cstdlib>
#include <stdexcept>
#include <string>

#include <libsbx/utility/target.hpp>

#if defined(SBX_PLATFORM_WIN32)
  #define WIN32_LEAN_AND_MEAN
  #include <windows.h>
  #include <shlobj.h>
#endif

namespace sbx::core {

#if defined(SBX_PLATFORM_WIN32)
auto roaming_app_data_directory() -> std::filesystem::path {
  auto* path = static_cast<wchar_t*>(nullptr);

  if (::SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &path) != S_OK) {
    throw std::runtime_error{"SHGetKnownFolderPath(FOLDERID_RoamingAppData) failed"};
  }

  auto result = std::filesystem::path{path};
  ::CoTaskMemFree(path);

  return result;
}
#endif

auto file_name_safe(std::string_view name) -> std::string {
  constexpr auto invalid = std::string_view{"<>:\"/\\|?*"};

  auto result = std::string{name};

  for (auto& character : result) {
    if (static_cast<unsigned char>(character) < 0x20u || invalid.contains(character)) {
      character = '_';
    }
  }

  // Windows drops trailing dots and spaces from directory names, so two products differing only there would share one.
  while (!result.empty() && (result.back() == '.' || result.back() == ' ')) {
    result.back() = '_';
  }

  return result.empty() ? std::string{"_"} : result;
}

auto user_data_directory() -> std::filesystem::path {
#if defined(SBX_PLATFORM_WIN32)
  return roaming_app_data_directory() / "libsbx";
#elif defined(SBX_PLATFORM_APPLE)
  if (auto* home = std::getenv("HOME")) {
    return std::filesystem::path{home} / "Library" / "Application Support" / "libsbx";
  }

  throw std::runtime_error{"HOME environment variable not set"};
#else
  if (auto* xdg_config_home = std::getenv("XDG_CONFIG_HOME")) {
    return std::filesystem::path{xdg_config_home} / "libsbx";
  }

  if (auto* home = std::getenv("HOME")) {
    return std::filesystem::path{home} / ".config" / "libsbx";
  }

  throw std::runtime_error{"Neither XDG_CONFIG_HOME nor HOME environment variable is set"};
#endif
}

auto game_data_directory(std::string_view company, std::string_view product) -> std::filesystem::path {
  const auto relative = std::filesystem::path{file_name_safe(company)} / file_name_safe(product);

#if defined(SBX_PLATFORM_WIN32)
  return roaming_app_data_directory() / relative;
#elif defined(SBX_PLATFORM_APPLE)
  if (auto* home = std::getenv("HOME")) {
    return std::filesystem::path{home} / "Library" / "Application Support" / relative;
  }

  throw std::runtime_error{"HOME environment variable not set"};
#else
  if (auto* xdg_data_home = std::getenv("XDG_DATA_HOME"); xdg_data_home != nullptr && *xdg_data_home != '\0') {
    return std::filesystem::path{xdg_data_home} / relative;
  }

  if (auto* home = std::getenv("HOME")) {
    return std::filesystem::path{home} / ".local" / "share" / relative;
  }

  throw std::runtime_error{"Neither XDG_DATA_HOME nor HOME environment variable is set"};
#endif
}

auto user_home_directory() -> std::filesystem::path {
#if defined(SBX_PLATFORM_WIN32)
  if (auto* profile = std::getenv("USERPROFILE")) {
    return std::filesystem::path{profile};
  }

  throw std::runtime_error{"USERPROFILE environment variable not set"};
#else
  if (auto* home = std::getenv("HOME")) {
    return std::filesystem::path{home};
  }

  throw std::runtime_error{"HOME environment variable not set"};
#endif
}

} // namespace sbx::core
