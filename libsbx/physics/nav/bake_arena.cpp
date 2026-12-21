// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/physics/nav/bake_arena.hpp>

#include <algorithm>

namespace sbx::physics {

bake_arena::bake_arena(std::size_t initial_permanent_bytes, std::size_t initial_temp_bytes)
: _permanent_buffer(initial_permanent_bytes),
  _temp_buffer(initial_temp_bytes) {
  _permanent.emplace(_permanent_buffer.data(), _permanent_buffer.size(), &_permanent_upstream);
  _temp.emplace(_temp_buffer.data(), _temp_buffer.size(), &_temp_upstream);
}

auto bake_arena::reset_temp() -> void {
  _temp_peak_upstream = std::max(_temp_peak_upstream, _temp_upstream.bytes());

  _temp->release();
  _temp_upstream.clear();
}

auto bake_arena::reset_all() -> void {
  reset_temp();

  const auto permanent_growth = _permanent_upstream.bytes();

  _permanent->release();
  _permanent_upstream.clear();

  if (permanent_growth > 0u) {
    _permanent_buffer.resize(_permanent_buffer.size() + permanent_growth);
  }

  if (_temp_peak_upstream > 0u) {
    _temp_buffer.resize(_temp_buffer.size() + _temp_peak_upstream);
    _temp_peak_upstream = 0u;
  }

  _permanent.emplace(_permanent_buffer.data(), _permanent_buffer.size(), &_permanent_upstream);
  _temp.emplace(_temp_buffer.data(), _temp_buffer.size(), &_temp_upstream);
}

} // namespace sbx::physics
