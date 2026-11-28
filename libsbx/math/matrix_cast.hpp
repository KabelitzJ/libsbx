// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz

/**
 * @file libsbx/math/matrix_cast.hpp
 *
 * @brief Casting between matrix representations and decomposition of transformation matrices into position, rotation, and scale.
 *
 * @ingroup libsbx-math
 */

#ifndef LIBSBX_MATH_MATRIX_CAST_HPP_
#define LIBSBX_MATH_MATRIX_CAST_HPP_

#include <type_traits>
#include <concepts>
#include <utility>

#include <libsbx/math/concepts.hpp>
#include <libsbx/math/matrix.hpp>
#include <libsbx/math/matrix3x3.hpp>
#include <libsbx/math/matrix4x4.hpp>
#include <libsbx/math/quaternion.hpp>

namespace sbx::math {

/**
 * @brief Concept describing a valid dispatcher implementation.
 *
 * @tparam Type   Dispatcher type.
 * @tparam Return Expected return type.
 * @tparam Args   Argument types passed to `invoke`.
 */
template<typename Type, typename Return, typename... Args>
concept dispatcher_for = requires() {
  { std::remove_cvref_t<Type>::invoke(std::declval<Args>()...) } -> std::same_as<Return>;
};

/** @cond TURN_OFF_DOXYGEN */
namespace detail {

/**
 * @brief Primary template for matrix cast dispatch.
 *
 * @tparam To   Target type.
 * @tparam From Source type.
 */
template<typename To, typename From>
struct matrix_cast_impl;

} // namespace detail
/** @endcond */

/**
 * @brief Casts between matrix-related types.
 *
 * @tparam To   Target type.
 * @tparam From Source type.
 *
 * @param from Source value.
 *
 * @return Converted value.
 */
template<typename To, typename From>
requires (dispatcher_for<detail::matrix_cast_impl<To, std::remove_cvref_t<From>>, To, From>)
[[nodiscard]] constexpr auto matrix_cast(const From& from) -> To;

/**
 * @brief Result of matrix decomposition.
 */
struct decompose_result {
  vector3 position;
  quaternion rotation;
  vector3 scale;
}; // struct decompose_result

/**
 * @brief Decomposes a transformation matrix into position, rotation, and scale.
 *
 * @param matrix Input transformation matrix.
 *
 * @return Decomposed transformation components.
 *
 * @note An axis whose extracted scale is below math::epsilonf is treated as unscaled/unrotated (its rotation-matrix column falls back to the corresponding identity basis vector) rather than dividing by a near-zero value.
 *
 * @note A mirrored matrix (negative determinant) yields all three scale components negated and the rotation of the negated basis, matching Godot's Basis::get_scale()/get_rotation_quaternion(); recomposing translation * rotation * scale reproduces the matrix either way.
 */
[[nodiscard]] auto decompose(const matrix4x4& matrix) noexcept -> decompose_result;

} // namespace sbx::math

#include <libsbx/math/matrix_cast.ipp>

#endif // LIBSBX_MATH_MATRIX_CAST_HPP_
