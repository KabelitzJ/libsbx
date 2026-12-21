// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/physics/nav/nav_node_pool.hpp>

#include <algorithm>

namespace sbx::physics {

auto nav_node_pool::_hash(poly_reference reference) noexcept -> std::size_t {
  return static_cast<std::size_t>((reference * 0x9E3779B97F4A7C15ull) >> 32u);
}

auto nav_node_pool::clear() -> void {
  for (const auto& node : _nodes) {
    _table[node.slot] = 0u;
  }

  _nodes.clear();
}

auto nav_node_pool::find(poly_reference reference) const noexcept -> std::uint32_t {
  if (_table.empty()) {
    return no_nav_node;
  }

  const auto mask = _table.size() - 1u;

  for (auto slot = _hash(reference) & mask; _table[slot] != 0u; slot = (slot + 1u) & mask) {
    const auto index = _table[slot] - 1u;

    if (_nodes[index].reference == reference) {
      return index;
    }
  }

  return no_nav_node;
}

auto nav_node_pool::acquire(poly_reference reference, bool& created) -> std::uint32_t {
  if (_table.empty() || (_nodes.size() + 1u) * 2u > _table.size()) {
    _grow();
  }

  const auto mask = _table.size() - 1u;
  auto slot = _hash(reference) & mask;

  for (; _table[slot] != 0u; slot = (slot + 1u) & mask) {
    const auto index = _table[slot] - 1u;

    if (_nodes[index].reference == reference) {
      created = false;

      return index;
    }
  }

  const auto index = static_cast<std::uint32_t>(_nodes.size());

  auto node = nav_node{};
  node.reference = reference;
  node.slot = static_cast<std::uint32_t>(slot);

  _nodes.push_back(node);
  _table[slot] = index + 1u;

  created = true;

  return index;
}

auto nav_node_pool::_grow() -> void {
  constexpr auto initial_table_size = std::size_t{1024u};

  const auto size = std::max(initial_table_size, _table.size() * 2u);

  _table.assign(size, 0u);

  const auto mask = size - 1u;

  for (auto index = std::size_t{0}; index < _nodes.size(); ++index) {
    auto slot = _hash(_nodes[index].reference) & mask;

    while (_table[slot] != 0u) {
      slot = (slot + 1u) & mask;
    }

    _nodes[index].slot = static_cast<std::uint32_t>(slot);
    _table[slot] = static_cast<std::uint32_t>(index) + 1u;
  }
}

} // namespace sbx::physics
