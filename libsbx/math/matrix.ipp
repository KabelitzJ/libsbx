// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/math/matrix.hpp>

#include <algorithm>
#include <bit>

#include <libsbx/utility/make_array.hpp>

namespace sbx::math {

template<std::size_t Columns, std::size_t Rows, scalar Type>
requires (Columns > 1u && Rows > 1u)
inline constexpr basic_matrix<Columns, Rows, Type>::basic_matrix() noexcept
: _columns{} { }

template<std::size_t Columns, std::size_t Rows, scalar Type>
requires (Columns > 1u && Rows > 1u)
template<scalar Other>
inline constexpr basic_matrix<Columns, Rows, Type>::basic_matrix(const Other value) noexcept
: basic_matrix{identity(value)} { }

template<std::size_t Columns, std::size_t Rows, scalar Type>
requires (Columns > 1u && Rows > 1u)
template<scalar Other>
inline constexpr basic_matrix<Columns, Rows, Type>::basic_matrix(const basic_matrix<Columns, Rows, Other>& other) noexcept
: _columns{utility::make_array<column_type, Columns>(other._columns)} { }

template<std::size_t Columns, std::size_t Rows, scalar Type>
requires (Columns > 1u && Rows > 1u)
inline constexpr auto basic_matrix<Columns, Rows, Type>::operator[](size_type index) noexcept -> column_type& {
  return _columns[index];
}

template<std::size_t Columns, std::size_t Rows, scalar Type>
requires (Columns > 1u && Rows > 1u)
inline constexpr auto basic_matrix<Columns, Rows, Type>::operator[](size_type index) const noexcept -> const column_type& {
  return _columns[index];
}

template<std::size_t Columns, std::size_t Rows, scalar Type>
requires (Columns > 1u && Rows > 1u)
template<typename Self, scalar Other>
inline constexpr auto basic_matrix<Columns, Rows, Type>::operator+=(this Self& self, const basic_matrix<Columns, Rows, Other>& other) noexcept -> Self& {
  for (auto i = std::size_t{0u}; i < Columns; ++i) {
    self[i] += other[i];
  }

  return self;
}

template<std::size_t Columns, std::size_t Rows, scalar Type>
requires (Columns > 1u && Rows > 1u)
template<typename Self, scalar Other>
inline constexpr auto basic_matrix<Columns, Rows, Type>::operator-=(this Self& self, const basic_matrix<Columns, Rows, Other>& other) noexcept -> Self& {
  for (auto i = std::size_t{0u}; i < Columns; ++i) {
    self[i] -= other[i];
  }

  return self;
}

template<std::size_t Columns, std::size_t Rows, scalar Type>
requires (Columns > 1u && Rows > 1u)
template<typename Self, scalar Other>
inline constexpr auto basic_matrix<Columns, Rows, Type>::operator*=(this Self& self, Other scalar) noexcept -> Self& {
  for (auto i = std::size_t{0u}; i < Columns; ++i) {
    self[i] *= scalar;
  }

  return self;
}

template<std::size_t Columns, std::size_t Rows, scalar Type>
requires (Columns > 1u && Rows > 1u)
template<typename Self, scalar Other>
inline constexpr auto basic_matrix<Columns, Rows, Type>::operator/=(this Self& self, Other scalar) noexcept -> Self& {
  for (auto i = std::size_t{0u}; i < Columns; ++i) {
    self[i] /= scalar;
  }

  return self;
}

template<std::size_t Columns, std::size_t Rows, scalar Type>
requires (Columns > 1u && Rows > 1u)
inline constexpr auto basic_matrix<Columns, Rows, Type>::row(const size_type row) const noexcept -> row_type {
  auto result = row_type{};

  for (auto i = std::size_t{0u}; i < Columns; ++i) {
    result[i] = _columns[i][row];
  }

  return result;
}

template<std::size_t Columns, std::size_t Rows, scalar Type>
requires (Columns > 1u && Rows > 1u)
inline constexpr auto basic_matrix<Columns, Rows, Type>::data() noexcept -> value_type* {
  return _columns[0].data();
}

template<std::size_t Columns, std::size_t Rows, scalar Type>
requires (Columns > 1u && Rows > 1u)
inline constexpr auto basic_matrix<Columns, Rows, Type>::data() const noexcept -> const value_type* {
  return _columns[0].data();
}

template<std::size_t Columns, std::size_t Rows, scalar Type>
requires (Columns > 1u && Rows > 1u)
inline constexpr auto basic_matrix<Columns, Rows, Type>::identity(const value_type value) noexcept -> basic_matrix {
  auto matrix = basic_matrix{};

  for (auto i = std::size_t{0u}; i < std::min(Columns, Rows); ++i) {
    matrix[i][i] = value;
  }

  return matrix;
}

template<std::size_t Columns, std::size_t Rows, scalar Lhs, scalar Rhs>
inline constexpr auto operator==(const basic_matrix<Columns, Rows, Lhs>& lhs, const basic_matrix<Columns, Rows, Rhs>& rhs) noexcept -> bool {
  for (auto i = std::size_t{0u}; i < Columns; ++i) {
    if (lhs[i] != rhs[i]) {
      return false;
    }
  }

  return true;
}

template<typename Matrix>
inline constexpr auto from_array(std::span<typename Matrix::value_type, Matrix::columns * Matrix::rows> array) -> Matrix {
  auto storage = std::array<typename Matrix::value_type, Matrix::columns * Matrix::rows>{};

  for (auto i : std::views::iota(std::size_t{0}, array.size())) {
    storage[i] = array[i];
  }

  return std::bit_cast<Matrix>(storage);
}

} // namespace sbx::math
