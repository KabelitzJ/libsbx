// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/math/matrix_cast.hpp>

#include <cmath>

namespace sbx::math {

auto decompose(const matrix4x4& matrix) noexcept -> decompose_result {
  auto result = decompose_result{};

  result.position = vector3{matrix[3][0], matrix[3][1], matrix[3][2]};

  auto x = vector3{matrix[0][0], matrix[0][1], matrix[0][2]};
  auto y = vector3{matrix[1][0], matrix[1][1], matrix[1][2]};
  auto z = vector3{matrix[2][0], matrix[2][1], matrix[2][2]};

  const auto sign = vector3::dot(vector3::cross(x, y), z) < 0.0f ? -1.0f : 1.0f;

  result.scale = vector3{x.length() * sign, y.length() * sign, z.length() * sign};

  const auto basis_column = [](const vector3& column, const std::float_t scale, const vector3& fallback) -> vector3 {
    return std::abs(scale) < math::epsilonf ? fallback : column / scale;
  };

  x = basis_column(x, result.scale.x(), vector3::right);
  y = basis_column(y, result.scale.y(), vector3::up);
  z = basis_column(z, result.scale.z(), vector3::backward);

  result.rotation = quaternion{matrix3x3{x, y, z}};

  return result;
}

} // namespace sbx::math
