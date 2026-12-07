// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_SCENES_ANNOTATIONS_HPP_
#define LIBSBX_SCENES_ANNOTATIONS_HPP_

namespace sbx::scenes {

/** @brief Marks a texture field holding data rather than color (normal maps, lookup tables): the serializer loads it unorm instead of sRGB-decoded. */
struct linear_texture_t { };

inline constexpr auto linear_texture = linear_texture_t{};

} // namespace sbx::scenes

#endif // LIBSBX_SCENES_ANNOTATIONS_HPP_
