// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/physics/nav/nav_filter.hpp>

namespace sbx::physics {

[[nodiscard]] auto default_nav_filter() noexcept -> const nav_filter& {
  static const auto filter = nav_filter{};

  return filter;
}

} // namespace sbx::physics
