// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz

/**
 * @file libsbx/math/matrix.hpp
 *
 * @brief A generic, statically sized, column-major matrix type parameterized by dimensions and scalar type.
 *
 * Every operation that doesn't depend on the dimensions lives here once: compound assignments return the derived type via an explicit object parameter, transposed() deduces the caller's matrix type, and the free operators return their left operand's type (or its column type for matrix * vector).
 *
 * @ingroup libsbx-math
 */

#ifndef LIBSBX_MATH_MATRIX_HPP_
#define LIBSBX_MATH_MATRIX_HPP_

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <span>
#include <type_traits>
#include <utility>

#include <fmt/format.h>

#include <libsbx/utility/make_array.hpp>

#include <libsbx/math/concepts.hpp>
#include <libsbx/math/vector.hpp>
#include <libsbx/math/vector2.hpp>
#include <libsbx/math/vector3.hpp>
#include <libsbx/math/vector4.hpp>

namespace sbx::math {

/** @cond TURN_OFF_DOXYGEN */
namespace detail {

/**
 * @brief Maps a vector length to the vector type of that size: basic_vector2/3/4 for 2/3/4 components, so matrix columns and rows need no downcast, and basic_vector otherwise.
 *
 * @tparam Size Number of components.
 * @tparam Type Scalar value type.
 */
template<std::size_t Size, scalar Type>
struct matrix_column {
  using type = basic_vector<Size, Type>;
}; // struct matrix_column

template<scalar Type>
struct matrix_column<2u, Type> {
  using type = basic_vector2<Type>;
}; // struct matrix_column<2u, Type>

template<scalar Type>
struct matrix_column<3u, Type> {
  using type = basic_vector3<Type>;
}; // struct matrix_column<3u, Type>

template<scalar Type>
struct matrix_column<4u, Type> {
  using type = basic_vector4<Type>;
}; // struct matrix_column<4u, Type>

} // namespace detail
/** @endcond */

/**
 * @brief Fixed-size column-major matrix.
 *
 * @tparam Columns Number of columns.
 * @tparam Rows    Number of rows.
 * @tparam Type    Scalar value type.
 */
template<std::size_t Columns, std::size_t Rows, scalar Type>
requires (Columns > 1u && Rows > 1u)
class basic_matrix {

public:

  /**
   * @brief Matrix traversal direction.
   */
  enum class direction : std::uint8_t {
    column = 0u,
    row = 1u
  }; // enum class direction

  /**
   * @brief Number of matrix columns.
   */
  inline static constexpr auto columns = Columns;

  /**
   * @brief Number of matrix rows.
   */
  inline static constexpr auto rows = Rows;

  using value_type = Type;
  using reference = value_type&;
  using const_reference = const value_type&;
  using size_type = std::size_t;
  using column_type = typename detail::matrix_column<Rows, Type>::type;
  using row_type = typename detail::matrix_column<Columns, Type>::type;

  /**
   * @brief Constructs a zero-initialized matrix.
   */
  constexpr basic_matrix() noexcept;

  /**
   * @brief Constructs a matrix with value on the diagonal and zero everywhere else. Explicit, so a scalar never silently becomes a matrix.
   *
   * @tparam Other Scalar type.
   *
   * @param value Diagonal value.
   */
  template<scalar Other>
  constexpr explicit basic_matrix(const Other value) noexcept;

  /**
   * @brief Constructs a matrix from another matrix with convertible type.
   *
   * @tparam Other Source scalar type.
   *
   * @param other Source matrix.
   */
  template<scalar Other = value_type>
  constexpr basic_matrix(const basic_matrix<Columns, Rows, Other>& other) noexcept;

  constexpr basic_matrix(const basic_matrix& other) noexcept = default;

  constexpr basic_matrix(basic_matrix&& other) noexcept = default;

  auto operator=(const basic_matrix& other) noexcept -> basic_matrix& = default;

  auto operator=(basic_matrix&& other) noexcept -> basic_matrix& = default;

  /**
   * @brief Transposes a square matrix.
   *
   * @tparam Matrix Matrix type; also the result type.
   *
   * @param matrix Input matrix.
   *
   * @return matrix with rows and columns swapped.
   */
  template<std::derived_from<basic_matrix> Matrix>
  requires (Columns == Rows)
  [[nodiscard]] static constexpr auto transposed(const Matrix& matrix) noexcept -> Matrix {
    auto result = Matrix{};

    for (auto column = std::size_t{0u}; column < Columns; ++column) {
      for (auto row = std::size_t{0u}; row < Rows; ++row) {
        result[column][row] = matrix[row][column];
      }
    }

    return result;
  }

  /**
   * @brief Accesses a column by index.
   *
   * @param index Column index.
   *
   * @return Reference to the column.
   */
  [[nodiscard]] constexpr auto operator[](size_type index) noexcept -> column_type&;

  /**
   * @brief Accesses a column by index (const).
   *
   * @param index Column index.
   *
   * @return Const reference to the column.
   */
  [[nodiscard]] constexpr auto operator[](size_type index) const noexcept -> const column_type&;

  /**
   * @brief Adds another matrix to this matrix.
   *
   * @tparam Self The derived matrix type.
   * @tparam Other Scalar type of the operand.
   *
   * @param self This matrix.
   * @param other Right-hand side matrix.
   *
   * @return Reference to this matrix, as its derived type.
   */
  template<typename Self, scalar Other>
  constexpr auto operator+=(this Self& self, const basic_matrix<Columns, Rows, Other>& other) noexcept -> Self&;

  /**
   * @brief Subtracts another matrix from this matrix.
   *
   * @tparam Self The derived matrix type.
   * @tparam Other Scalar type of the operand.
   *
   * @param self This matrix.
   * @param other Right-hand side matrix.
   *
   * @return Reference to this matrix, as its derived type.
   */
  template<typename Self, scalar Other>
  constexpr auto operator-=(this Self& self, const basic_matrix<Columns, Rows, Other>& other) noexcept -> Self&;

  /**
   * @brief Multiplies this matrix by a scalar.
   *
   * @tparam Self The derived matrix type.
   * @tparam Other Scalar type.
   *
   * @param self This matrix.
   * @param scalar Scalar multiplier.
   *
   * @return Reference to this matrix, as its derived type.
   */
  template<typename Self, scalar Other>
  constexpr auto operator*=(this Self& self, Other scalar) noexcept -> Self&;

  /**
   * @brief Divides this matrix by a scalar.
   *
   * @tparam Self The derived matrix type.
   * @tparam Other Scalar type.
   *
   * @param self This matrix.
   * @param scalar Scalar divisor.
   *
   * @return Reference to this matrix, as its derived type.
   *
   * @throws assertion_failure If scalar is zero (debug builds only — see utility::assert_that).
   */
  template<typename Self, scalar Other>
  constexpr auto operator/=(this Self& self, Other scalar) noexcept -> Self&;

  /**
   * @brief Extracts a row as a vector.
   *
   * @param row Row index.
   *
   * @return Row vector.
   */
  constexpr auto row(const size_type row) const noexcept -> row_type;

  /**
   * @brief Returns a pointer to the underlying contiguous storage.
   *
   * @return Pointer to the first scalar element.
   */
  constexpr auto data() noexcept -> value_type*;

  /**
   * @brief Returns a pointer to the underlying contiguous storage (const).
   *
   * @return Pointer to the first scalar element.
   */
  constexpr auto data() const noexcept -> const value_type*;

protected:

  /**
   * @brief Constructs a matrix from its columns.
   *
   * @tparam Args Column argument types; exactly one per column, each convertible to column_type, so this never competes with a derived class's converting constructors.
   *
   * @param args Values used to initialize the columns.
   */
  template<typename... Args>
  requires (sizeof...(Args) == Columns && (std::convertible_to<Args, column_type> && ...))
  constexpr basic_matrix(Args&&... args) noexcept
  : _columns{utility::make_array<column_type, Columns>(std::forward<Args>(args)...)} { }

  /**
   * @brief Constructs an identity matrix.
   *
   * @param value Diagonal value.
   *
   * @return Identity matrix.
   */
  constexpr static auto identity(const value_type value = static_cast<value_type>(1)) noexcept -> basic_matrix;

private:

  std::array<column_type, Columns> _columns;

}; // class basic_matrix

/**
 * @brief Type trait identifying basic_matrix and every type derived from it (basic_matrix3x3/4x4).
 *
 * @tparam Type Type to test.
 */
template<typename Type>
struct is_matrix : std::bool_constant<requires(const Type& value) { []<std::size_t Columns, std::size_t Rows, scalar Component>(const basic_matrix<Columns, Rows, Component>&) { }(value); }> { };

/**
 * @brief Convenience variable for @ref is_matrix.
 *
 * @tparam Type Type to test.
 */
template<typename Type>
inline constexpr bool is_matrix_v = is_matrix<Type>::value;

/**
 * @brief Concept for basic_matrix and every type derived from it (basic_matrix3x3/4x4).
 *
 * @tparam Type Type to test.
 */
template<typename Type>
concept matrix = is_matrix_v<Type>;

/**
 * @brief Concept for two matrix types with the same dimensions.
 *
 * @tparam Lhs Left-hand type.
 * @tparam Rhs Right-hand type.
 */
template<typename Lhs, typename Rhs>
concept same_shape_matrices = matrix<Lhs> && matrix<Rhs> && (Lhs::columns == Rhs::columns) && (Lhs::rows == Rhs::rows);

/**
 * @brief Exact equality comparison for matrices; use is_equal() to compare with a tolerance.
 *
 * @tparam Columns Column count.
 * @tparam Rows    Row count.
 * @tparam Lhs     Left-hand scalar type.
 * @tparam Rhs     Right-hand scalar type.
 *
 * @param lhs Left-hand side matrix.
 * @param rhs Right-hand side matrix.
 *
 * @return True if all elements are equal.
 */
template<std::size_t Columns, std::size_t Rows, scalar Lhs, scalar Rhs>
[[nodiscard]] constexpr auto operator==(const basic_matrix<Columns, Rows, Lhs>& lhs, const basic_matrix<Columns, Rows, Rhs>& rhs) noexcept -> bool;

/**
 * @brief Checks whether two matrices are equal, element by element, like Godot's Basis::is_equal_approx() in comparison::approximate mode.
 *
 * @tparam Mode How to compare elements; approximate by default.
 * @tparam Lhs Left-hand matrix type.
 * @tparam Rhs Right-hand matrix type.
 *
 * @param lhs Left-hand side matrix.
 * @param rhs Right-hand side matrix.
 *
 * @return Whether every pair of columns satisfies is_equal<Mode>().
 */
template<comparison Mode = comparison::approximate, matrix Lhs, matrix Rhs>
requires (same_shape_matrices<Lhs, Rhs>)
[[nodiscard]] constexpr auto is_equal(const Lhs& lhs, const Rhs& rhs) noexcept -> bool {
  for (auto column = std::size_t{0u}; column < Lhs::columns; ++column) {
    if (!is_equal<Mode>(lhs[column], rhs[column])) {
      return false;
    }
  }

  return true;
}

/**
 * @brief Matrix addition.
 *
 * @tparam Lhs Left-hand matrix type; also the result type.
 * @tparam Rhs Right-hand matrix type.
 *
 * @param lhs Left-hand side matrix.
 * @param rhs Right-hand side matrix.
 *
 * @return Sum of both matrices.
 */
template<matrix Lhs, matrix Rhs>
requires (same_shape_matrices<Lhs, Rhs>)
[[nodiscard]] constexpr auto operator+(Lhs lhs, const Rhs& rhs) noexcept -> Lhs {
  return lhs += rhs;
}

/**
 * @brief Matrix subtraction.
 *
 * @tparam Lhs Left-hand matrix type; also the result type.
 * @tparam Rhs Right-hand matrix type.
 *
 * @param lhs Left-hand side matrix.
 * @param rhs Right-hand side matrix.
 *
 * @return Difference of both matrices.
 */
template<matrix Lhs, matrix Rhs>
requires (same_shape_matrices<Lhs, Rhs>)
[[nodiscard]] constexpr auto operator-(Lhs lhs, const Rhs& rhs) noexcept -> Lhs {
  return lhs -= rhs;
}

/**
 * @brief Scalar multiplication.
 *
 * @tparam Matrix Matrix type; also the result type.
 * @tparam Scalar Scalar type.
 *
 * @param matrix Matrix operand.
 * @param scalar Scalar multiplier.
 *
 * @return Scaled matrix.
 */
template<matrix Matrix, scalar Scalar>
[[nodiscard]] constexpr auto operator*(Matrix matrix, Scalar scalar) noexcept -> Matrix {
  return matrix *= scalar;
}

/**
 * @brief Scalar multiplication with the scalar on the left.
 *
 * @tparam Scalar Scalar type.
 * @tparam Matrix Matrix type; also the result type.
 *
 * @param scalar Scalar multiplier.
 * @param matrix Matrix operand.
 *
 * @return Scaled matrix.
 */
template<scalar Scalar, matrix Matrix>
[[nodiscard]] constexpr auto operator*(Scalar scalar, Matrix matrix) noexcept -> Matrix {
  return matrix *= scalar;
}

/**
 * @brief Scalar division.
 *
 * @tparam Matrix Matrix type; also the result type.
 * @tparam Scalar Scalar type.
 *
 * @param matrix Matrix operand.
 * @param scalar Scalar divisor.
 *
 * @return Scaled matrix.
 *
 * @throws assertion_failure If scalar is zero (debug builds only — see utility::assert_that).
 */
template<matrix Matrix, scalar Scalar>
[[nodiscard]] constexpr auto operator/(Matrix matrix, Scalar scalar) noexcept -> Matrix {
  return matrix /= scalar;
}

/**
 * @brief Transforms a vector: the sum of the matrix's columns, each weighted by the matching vector component.
 *
 * @tparam Matrix Matrix type.
 * @tparam Vector Vector type with one component per matrix column.
 *
 * @param lhs The matrix.
 * @param rhs The vector.
 *
 * @return The transformed vector, as the matrix's column type.
 */
template<matrix Matrix, vector Vector>
requires (Matrix::columns == Vector::size)
[[nodiscard]] constexpr auto operator*(const Matrix& lhs, const Vector& rhs) noexcept -> typename Matrix::column_type {
  using value_type = typename Matrix::value_type;

  auto result = lhs[0] * static_cast<value_type>(rhs[0]);

  for (auto column = std::size_t{1u}; column < Matrix::columns; ++column) {
    result += lhs[column] * static_cast<value_type>(rhs[column]);
  }

  return result;
}

/**
 * @brief Matrix product: column i of the result is lhs * rhs[i].
 *
 * @tparam Lhs Left-hand matrix type; also the result type.
 * @tparam Rhs Right-hand square matrix type with as many rows as Lhs has columns.
 *
 * @param lhs Left-hand side matrix.
 * @param rhs Right-hand side matrix.
 *
 * @return The product lhs * rhs, which applies rhs first when transforming a vector.
 */
template<matrix Lhs, matrix Rhs>
requires (Lhs::columns == Rhs::rows && Rhs::columns == Lhs::columns)
[[nodiscard]] constexpr auto operator*(const Lhs& lhs, const Rhs& rhs) noexcept -> Lhs {
  auto result = Lhs{};

  for (auto column = std::size_t{0u}; column < Rhs::columns; ++column) {
    result[column] = lhs * rhs[column];
  }

  return result;
}

/**
 * @brief Constructs a matrix from a contiguous array.
 *
 * @tparam Matrix Target matrix type.
 *
 * @param array Source array containing matrix elements.
 *
 * @return Constructed matrix.
 */
template<typename Matrix>
[[nodiscard]] constexpr auto from_array(std::span<typename Matrix::value_type, Matrix::columns * Matrix::rows> array) -> Matrix;

} // namespace sbx::math

/**
 * @brief Formats every matrix type row by row, each row on its own line, floating-point elements with two decimals.
 *
 * @tparam Matrix Matrix type.
 */
template<sbx::math::matrix Matrix>
struct fmt::formatter<Matrix> {

  template<typename ParseContext>
  constexpr auto parse(ParseContext& context) -> decltype(context.begin()) {
    return context.begin();
  }

  template<typename FormatContext>
  auto format(const Matrix& matrix, FormatContext& context) const -> decltype(context.out()) {
    auto out = context.out();

    for (auto row = std::size_t{0u}; row < Matrix::rows; ++row) {
      out = fmt::format_to(out, "\n");

      for (auto column = std::size_t{0u}; column < Matrix::columns; ++column) {
        if (column > 0u) {
          out = fmt::format_to(out, ", ");
        }

        if constexpr (sbx::math::floating_point<typename Matrix::value_type>) {
          out = fmt::format_to(out, "{:.2f}", matrix[column][row]);
        } else {
          out = fmt::format_to(out, "{}", matrix[column][row]);
        }
      }
    }

    return out;
  }

}; // struct fmt::formatter<Matrix>

#include <libsbx/math/matrix.ipp>

#endif // LIBSBX_MATH_MATRIX_HPP_
