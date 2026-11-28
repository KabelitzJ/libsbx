// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/math/algorithm.hpp>

#include <algorithm>

namespace sbx::math {

template<floating_point Type>
inline constexpr auto mix(const Type x, const Type y, const Type a) -> Type {
  return x * (static_cast<Type>(1) - a) + y * a;
}

template<floating_point Type>
inline constexpr auto abs(const Type value) -> Type {
  return std::abs(value);
}

template<floating_point Type>
inline constexpr auto sqrt(const Type value) -> Type {
  if (value < Type{0}) {
    return std::numeric_limits<Type>::quiet_NaN();
  }

  if (value == Type{0} || value == std::numeric_limits<Type>::infinity()) {
    return value;
  }

  auto result = value;

  for (auto iteration = 0; iteration < 64; ++iteration) {
    const auto next = Type{0.5} * (result + value / result);

    if (next == result) {
      break;
    }

    result = next;
  }

  return result;
}

template<comparison Mode, scalar Type>
inline constexpr auto is_equal(const Type lhs, const Type rhs) noexcept -> bool {
  if constexpr (Mode == comparison::exact || !floating_point<Type>) {
    return lhs == rhs;
  } else {
    if (lhs == rhs) {
      return true;
    }

    const auto tolerance = std::max(comparison_epsilon_v<Type> * std::abs(lhs), comparison_epsilon_v<Type>);

    return std::abs(lhs - rhs) < tolerance;
  }
}

template<comparison Mode, scalar Type>
inline constexpr auto is_zero(const Type value) noexcept -> bool {
  if constexpr (Mode == comparison::exact || !floating_point<Type>) {
    return value == Type{0};
  } else {
    return std::abs(value) < comparison_epsilon_v<Type>;
  }
}

} // namespace sbx::math
