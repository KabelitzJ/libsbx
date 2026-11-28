// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/math/vector.hpp>

namespace sbx::math {

template<std::size_t Size, scalar Type>
requires (Size > 1u)
constexpr basic_vector<Size, Type>::basic_vector() noexcept
: _components{} { }

template<std::size_t Size, scalar Type>
requires (Size > 1u)
template<scalar Other>
constexpr basic_vector<Size, Type>::basic_vector(Other value) noexcept
: _components{utility::make_array<value_type, Size>(value)} { }

template<std::size_t Size, scalar Type>
requires (Size > 1u)
template<scalar Other>
constexpr basic_vector<Size, Type>::basic_vector(const basic_vector<Size, Other>& other) noexcept
: _components{utility::make_array<value_type, Size>(other._components)} { }

template<std::size_t Size, scalar Type>
requires (Size > 1u)
constexpr auto basic_vector<Size, Type>::data() noexcept -> value_type* {
  return _components.data();
}

template<std::size_t Size, scalar Type>
requires (Size > 1u)
constexpr auto basic_vector<Size, Type>::data() const noexcept -> const value_type* {
  return _components.data();
}

template<std::size_t Size, scalar Type>
requires (Size > 1u)
[[nodiscard]] constexpr auto basic_vector<Size, Type>::operator[](size_type index) noexcept -> reference {
  return _components[index];
}

template<std::size_t Size, scalar Type>
requires (Size > 1u)
[[nodiscard]] constexpr auto basic_vector<Size, Type>::operator[](size_type index) const noexcept -> const_reference {
  return _components[index];
}

template<std::size_t Size, scalar Type>
requires (Size > 1u)
template<typename Self, scalar Other>
constexpr auto basic_vector<Size, Type>::operator+=(this Self& self, const basic_vector<Size, Other>& other) noexcept -> Self& {
  for (auto i = std::size_t{0u}; i < Size; ++i) {
    self[i] += static_cast<value_type>(other[i]);
  }

  return self;
}

template<std::size_t Size, scalar Type>
requires (Size > 1u)
template<typename Self, scalar Other>
constexpr auto basic_vector<Size, Type>::operator-=(this Self& self, const basic_vector<Size, Other>& other) noexcept -> Self& {
  for (auto i = std::size_t{0u}; i < Size; ++i) {
    self[i] -= static_cast<value_type>(other[i]);
  }

  return self;
}

template<std::size_t Size, scalar Type>
requires (Size > 1u)
template<typename Self, scalar Other>
constexpr auto basic_vector<Size, Type>::operator*=(this Self& self, Other scalar) noexcept -> Self& {
  for (auto i = std::size_t{0u}; i < Size; ++i) {
    self[i] *= static_cast<value_type>(scalar);
  }

  return self;
}

template<std::size_t Size, scalar Type>
requires (Size > 1u)
template<typename Self, scalar Other>
constexpr auto basic_vector<Size, Type>::operator*=(this Self& self, const basic_vector<Size, Other>& other) noexcept -> Self& {
  for (auto i = std::size_t{0u}; i < Size; ++i) {
    self[i] *= static_cast<value_type>(other[i]);
  }

  return self;
}

template<std::size_t Size, scalar Type>
requires (Size > 1u)
template<typename Self, scalar Other>
constexpr auto basic_vector<Size, Type>::operator/=(this Self& self, Other scalar) noexcept -> Self& {
  utility::assert_that(scalar != Other{0}, "Division by zero");

  for (auto i = std::size_t{0u}; i < Size; ++i) {
    self[i] /= static_cast<value_type>(scalar);
  }

  return self;
}

template<std::size_t Size, scalar Type>
requires (Size > 1u)
template<typename Self, scalar Other>
constexpr auto basic_vector<Size, Type>::operator/=(this Self& self, const basic_vector<Size, Other>& other) noexcept -> Self& {
  for (auto i = std::size_t{0u}; i < Size; ++i) {
    self[i] /= static_cast<value_type>(other[i]);
  }

  return self;
}

template<std::size_t Size, scalar Type>
requires (Size > 1u)
[[nodiscard]] constexpr auto basic_vector<Size, Type>::length_squared() const noexcept -> length_type {
  auto result = static_cast<length_type>(0);

  for (auto i = std::size_t{0u}; i < Size; ++i) {
    result += static_cast<length_type>(_components[i] * _components[i]);
  }

  return result;
}

template<std::size_t Size, scalar Type>
requires (Size > 1u)
[[nodiscard]] constexpr auto basic_vector<Size, Type>::length() const noexcept -> length_type {
  return std::sqrt(length_squared());
}

template<std::size_t Size, scalar Type>
requires (Size > 1u)
template<typename Self>
constexpr auto basic_vector<Size, Type>::normalize(this Self& self) noexcept -> Self& {
  const auto length_squared = self.length_squared();

  if (length_squared == length_type{0}) {
    for (auto i = std::size_t{0u}; i < Size; ++i) {
      self[i] = value_type{0};
    }

    return self;
  }

  self /= std::sqrt(length_squared);

  return self;
}

template<std::size_t Size, scalar Type>
requires (Size > 1u)
template<std::convertible_to<typename basic_vector<Size, Type>::value_type>... Args>
requires (sizeof...(Args) == Size)
constexpr basic_vector<Size, Type>::basic_vector(Args&&... args) noexcept
: _components{utility::make_array<value_type, Size>(std::forward<Args>(args)...)} { }

template<std::size_t Size, scalar Type>
requires (Size > 1u)
constexpr basic_vector<Size, Type>::basic_vector(std::array<value_type, Size>&& components) noexcept
: _components{std::move(components)} { }

template<std::size_t Size, scalar Type>
requires (Size > 1u)
template<scalar Other>
[[nodiscard]] constexpr auto basic_vector<Size, Type>::fill(Other value) noexcept -> basic_vector {
  return basic_vector{value};
}

template<std::size_t Size, scalar Type>
requires (Size > 1u)
template<std::size_t Index, scalar Other>
[[nodiscard]] constexpr auto basic_vector<Size, Type>::axis(Other value) noexcept -> basic_vector {
  return basic_vector{utility::make_array<value_type, Size, Index>(value)};
}

template<std::size_t Size, scalar Lhs, scalar Rhs>
[[nodiscard]] constexpr auto operator==(const basic_vector<Size, Lhs>& lhs, const basic_vector<Size, Rhs>& rhs) noexcept -> bool {
  for (auto i = std::size_t{0u}; i < Size; ++i) {
    if (lhs[i] != static_cast<Lhs>(rhs[i])) {
      return false;
    }
  }

  return true;
}

} // namespace sbx::math
