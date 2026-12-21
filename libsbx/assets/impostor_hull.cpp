// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/assets/impostor_hull.hpp>

#include <algorithm>
#include <limits>
#include <memory>

#include <stb_image.h>

namespace sbx::assets {

struct impostor_hull_point {
  double x;
  double y;
}; // struct impostor_hull_point

static auto hull_cross(const impostor_hull_point& origin, const impostor_hull_point& a, const impostor_hull_point& b) -> double {
  return (a.x - origin.x) * (b.y - origin.y) - (a.y - origin.y) * (b.x - origin.x);
}

// The convex hull of the points, counter-clockwise (with y pointing up in the cross product's own frame), without repeated or collinear points.
static auto convex_hull(std::vector<impostor_hull_point> points) -> std::vector<impostor_hull_point> {
  std::ranges::sort(points, [](const impostor_hull_point& lhs, const impostor_hull_point& rhs) { return lhs.x < rhs.x || (lhs.x == rhs.x && lhs.y < rhs.y); });

  points.erase(std::ranges::unique(points, [](const impostor_hull_point& lhs, const impostor_hull_point& rhs) { return lhs.x == rhs.x && lhs.y == rhs.y; }).begin(), points.end());

  if (points.size() < 3u) {
    return points;
  }

  auto hull = std::vector<impostor_hull_point>(2u * points.size());
  auto count = std::size_t{0u};

  for (const auto& point : points) {
    while (count >= 2u && hull_cross(hull[count - 2u], hull[count - 1u], point) <= 0.0) {
      --count;
    }

    hull[count++] = point;
  }

  const auto lower = count + 1u;

  for (auto index = points.size() - 1u; index-- > 0u;) {
    while (count >= lower && hull_cross(hull[count - 2u], hull[count - 1u], points[index]) <= 0.0) {
      --count;
    }

    hull[count++] = points[index];
  }

  hull.resize(count - 1u);

  return hull;
}

// One Sutherland-Hodgman step: keeps the part of a convex polygon on one side of an axis aligned line.
// axis is 0 for x and 1 for y; keep_greater keeps coordinates at or above the bound, else at or below.
static auto clip_polygon(const std::vector<impostor_hull_point>& polygon, std::uint32_t axis, double bound, bool keep_greater) -> std::vector<impostor_hull_point> {
  const auto coordinate = [axis](const impostor_hull_point& point) { return axis == 0u ? point.x : point.y; };
  const auto inside = [&](const impostor_hull_point& point) { return keep_greater ? coordinate(point) >= bound : coordinate(point) <= bound; };

  auto result = std::vector<impostor_hull_point>{};

  for (auto index = std::size_t{0u}; index < polygon.size(); ++index) {
    const auto& current = polygon[index];
    const auto& next = polygon[(index + 1u) % polygon.size()];

    if (inside(current)) {
      result.push_back(current);
    }

    if (inside(current) != inside(next)) {
      const auto t = (bound - coordinate(current)) / (coordinate(next) - coordinate(current));

      result.push_back(impostor_hull_point{current.x + (next.x - current.x) * t, current.y + (next.y - current.y) * t});
    }
  }

  return result;
}

// Removes the edge whose loss adds the least area: its two end points are replaced by the corner where the neighbouring edges, continued, meet, so the polygon only ever grows.
// The corner has to stay within [0, extent] on both axes, since nothing past the cell is ever sampled.
// Returns false when no edge can go: every edge's neighbours are parallel, diverge or meet outside the cell.
static auto remove_cheapest_edge(std::vector<impostor_hull_point>& polygon, double extent) -> bool {
  const auto count = polygon.size();

  auto best_index = std::size_t{0u};
  auto best_added = std::numeric_limits<double>::max();
  auto best_corner = impostor_hull_point{};

  for (auto index = std::size_t{0u}; index < count; ++index) {
    const auto& before = polygon[(index + count - 1u) % count];
    const auto& a = polygon[index];
    const auto& b = polygon[(index + 1u) % count];
    const auto& after = polygon[(index + 2u) % count];

    // a + t * d1 == b + s * d2, with d1 running along the edge into a and d2 along the edge out of b read backwards.
    const auto d1 = impostor_hull_point{a.x - before.x, a.y - before.y};
    const auto d2 = impostor_hull_point{b.x - after.x, b.y - after.y};
    const auto denominator = d1.x * d2.y - d1.y * d2.x;

    if (std::abs(denominator) < 1e-12) {
      continue;
    }

    const auto ab = impostor_hull_point{b.x - a.x, b.y - a.y};
    const auto t = (ab.x * d2.y - ab.y * d2.x) / denominator;
    const auto s = (ab.x * d1.y - ab.y * d1.x) / denominator;

    // Both must run on past their end points, or the edges meet behind the polygon and cutting there would shrink it.
    if (t <= 0.0 || s <= 0.0) {
      continue;
    }

    const auto corner = impostor_hull_point{a.x + d1.x * t, a.y + d1.y * t};

    if (corner.x < 0.0 || corner.x > extent || corner.y < 0.0 || corner.y > extent) {
      continue;
    }

    const auto added = 0.5 * std::abs(hull_cross(a, corner, b));

    if (added < best_added) {
      best_added = added;
      best_index = index;
      best_corner = corner;
    }
  }

  if (best_added == std::numeric_limits<double>::max()) {
    return false;
  }

  const auto second = (best_index + 1u) % count;

  auto result = std::vector<impostor_hull_point>{};
  result.reserve(count - 1u);

  for (auto index = std::size_t{0u}; index < count; ++index) {
    if (index == second) {
      continue;
    }

    result.push_back(index == best_index ? best_corner : polygon[index]);
  }

  polygon = std::move(result);

  return true;
}

auto fit_impostor_hull(std::span<const std::uint8_t> alpha, std::uint32_t width, std::uint32_t height, std::uint32_t cells_per_side, std::float_t cutoff, std::float_t margin_texels, std::uint32_t max_vertices) -> std::vector<math::vector2> {
  if (cells_per_side == 0u || max_vertices < 3u || width == 0u || width != height || width % cells_per_side != 0u || alpha.size() < static_cast<std::size_t>(width) * height) {
    return {};
  }

  const auto cell = width / cells_per_side;
  const auto threshold = std::max(cutoff * 255.0f - 1.0f, 0.0f);

  auto opaque = std::vector<bool>(static_cast<std::size_t>(cell) * cell, false);
  auto any = false;

  for (auto cell_y = std::uint32_t{0u}; cell_y < cells_per_side; ++cell_y) {
    for (auto cell_x = std::uint32_t{0u}; cell_x < cells_per_side; ++cell_x) {
      for (auto y = std::uint32_t{0u}; y < cell; ++y) {
        for (auto x = std::uint32_t{0u}; x < cell; ++x) {
          if (static_cast<float>(alpha[static_cast<std::size_t>(cell_y * cell + y) * width + cell_x * cell + x]) >= threshold) {
            opaque[static_cast<std::size_t>(y) * cell + x] = true;
            any = true;
          }
        }
      }
    }
  }

  if (!any) {
    return {};
  }

  auto corners = std::vector<impostor_hull_point>{};

  for (auto y = std::uint32_t{0u}; y < cell; ++y) {
    for (auto x = std::uint32_t{0u}; x < cell; ++x) {
      if (opaque[static_cast<std::size_t>(y) * cell + x]) {
        const auto left = static_cast<double>(x);
        const auto top = static_cast<double>(y);

        corners.push_back({left, top});
        corners.push_back({left + 1.0, top});
        corners.push_back({left, top + 1.0});
        corners.push_back({left + 1.0, top + 1.0});
      }
    }
  }

  // Growing a polygon by a margin: the hull of every vertex pushed out to the four corners of a square of that half width contains it grown by a disc of the same radius.
  const auto margin = static_cast<double>(std::max(margin_texels, 0.0f));
  auto polygon = convex_hull(std::move(corners));
  auto grown = std::vector<impostor_hull_point>{};

  for (const auto& point : polygon) {
    grown.push_back({point.x - margin, point.y - margin});
    grown.push_back({point.x + margin, point.y - margin});
    grown.push_back({point.x - margin, point.y + margin});
    grown.push_back({point.x + margin, point.y + margin});
  }

  polygon = convex_hull(std::move(grown));

  // Beyond the cell nothing is ever sampled.
  const auto extent = static_cast<double>(cell);

  polygon = clip_polygon(polygon, 0u, 0.0, true);
  polygon = clip_polygon(polygon, 0u, extent, false);
  polygon = clip_polygon(polygon, 1u, 0.0, true);
  polygon = clip_polygon(polygon, 1u, extent, false);

  if (polygon.size() < 3u) {
    return {};
  }

  while (polygon.size() > max_vertices && polygon.size() > 3u) {
    if (!remove_cheapest_edge(polygon, extent)) {
      break;
    }
  }

  // No vertex could go: the bounding rectangle is the simple polygon that still contains everything.
  if (polygon.size() > max_vertices) {
    auto low = impostor_hull_point{extent, extent};
    auto high = impostor_hull_point{0.0, 0.0};

    for (const auto& point : polygon) {
      low = {std::min(low.x, point.x), std::min(low.y, point.y)};
      high = {std::max(high.x, point.x), std::max(high.y, point.y)};
    }

    polygon = {{low.x, high.y}, {high.x, high.y}, {high.x, low.y}, {low.x, low.y}};
  }

  auto result = std::vector<math::vector2>{};
  result.reserve(polygon.size());

  for (const auto& point : polygon) {
    result.emplace_back(static_cast<std::float_t>(2.0 * point.x / extent - 1.0), static_cast<std::float_t>(2.0 * point.y / extent - 1.0));
  }

  return result;
}

auto fit_impostor_hull(const std::filesystem::path& atlas) -> std::vector<math::vector2> {
  auto width = std::int32_t{0};
  auto height = std::int32_t{0};
  auto channels = std::int32_t{0};

  const auto pixels = std::unique_ptr<stbi_uc, decltype(&stbi_image_free)>{stbi_load(atlas.string().c_str(), &width, &height, &channels, STBI_rgb_alpha), &stbi_image_free};

  if (!pixels || width <= 0 || height <= 0) {
    return {};
  }

  auto alpha = std::vector<std::uint8_t>(static_cast<std::size_t>(width) * static_cast<std::size_t>(height));

  for (auto index = std::size_t{0u}; index < alpha.size(); ++index) {
    alpha[index] = pixels.get()[index * 4u + 3u];
  }

  // A distant view is sampled from a mip whose bilinear blur reaches about 0.6 of its texel past the edge.
  // A hull grown by 0.6 texels of the mip 2 levels down leaves at most 0.6 of a screen pixel clipped at any mip, because the quad also shrinks by the same factor on screen.
  const auto cell = static_cast<std::float_t>(width) / static_cast<std::float_t>(impostor_cells_per_side);
  const auto margin = 0.6f * std::max(cell / 64.0f, 1.0f);

  return fit_impostor_hull(alpha, static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height), impostor_cells_per_side, impostor_coverage_cutoff, margin, impostor_hull_max_vertices);
}

} // namespace sbx::assets
