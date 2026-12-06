// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_UNITS_MASS_HPP_
#define LIBSBX_UNITS_MASS_HPP_

#include <cmath>
#include <ratio>

#include <libsbx/units/quantity.hpp>

namespace sbx::units {

/** @brief Mass quantities, in grams and kilograms (the SI base scale). */
using grams = quantity<mass_dimension, std::float_t, std::milli>;
using kilograms = quantity<mass_dimension, std::float_t>;

template<>
struct unit_formatter<mass_dimension, std::milli> {
  static constexpr auto symbol = "g";
}; // struct unit_formatter

template<>
struct unit_formatter<mass_dimension, std::ratio<1>> {
  static constexpr auto symbol = "kg";
}; // struct unit_formatter

/** @brief Literal suffixes for constructing mass quantities directly, e.g. `250.0_g`, `2.5_kg`. */
namespace literals {

consteval auto operator""_g(long double value) -> grams {
  return grams{static_cast<typename grams::representation_type>(value)};
}

consteval auto operator""_g(unsigned long long int value) -> grams {
  return grams{static_cast<typename grams::representation_type>(value)};
}

consteval auto operator""_kg(long double value) -> kilograms {
  return kilograms{static_cast<typename kilograms::representation_type>(value)};
}

consteval auto operator""_kg(unsigned long long int value) -> kilograms {
  return kilograms{static_cast<typename kilograms::representation_type>(value)};
}

} // namespace literals

} // namespace sbx::units

#endif // LIBSBX_UNITS_MASS_HPP_
