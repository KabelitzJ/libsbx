// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_UNITS_QUANTITY_HPP_
#define LIBSBX_UNITS_QUANTITY_HPP_

#include <compare>
#include <concepts>
#include <cstdint>
#include <numeric>
#include <ratio>
#include <type_traits>

#include <fmt/format.h>

#include <libsbx/units/dimension.hpp>

namespace sbx::units {

/**
 * @brief An arithmetic type usable as a quantity's representation or as a scalar factor.
 *
 * @tparam Type The type to check.
 */
template<typename Type>
concept representation = (std::integral<Type> || std::floating_point<Type>) && !std::same_as<Type, bool>;

/**
 * @brief Whether Type is a std::ratio.
 *
 * @tparam Type The type to check.
 */
template<typename Type>
inline constexpr auto is_ratio_v = false;

/**
 * @brief See is_ratio_v.
 *
 * @tparam Numerator The ratio's numerator.
 * @tparam Denominator The ratio's denominator.
 */
template<std::intmax_t Numerator, std::intmax_t Denominator>
inline constexpr auto is_ratio_v<std::ratio<Numerator, Denominator>> = true;

/**
 * @brief The coarsest scale both Lhs and Rhs are integer multiples of — the std::chrono common_type rule.
 *
 * @tparam Lhs The first scale.
 * @tparam Rhs The second scale.
 */
template<typename Lhs, typename Rhs>
using common_scale_t = std::ratio<std::gcd(Lhs::num, Rhs::num), std::lcm(Lhs::den, Rhs::den)>;

namespace detail {

/**
 * @brief Converts a value from one scale to another, within the same dimension.
 *
 * @tparam ToScale The scale to convert to.
 * @tparam FromScale The scale to convert from.
 * @tparam ToRepresentation The representation type to return.
 * @tparam FromRepresentation The representation type of value.
 *
 * @param value The value to convert, in FromScale units.
 *
 * @return value, converted to ToScale units.
 *
 * @note Computes in the common type of both representations and std::intmax_t and multiplies before dividing, like std::chrono::duration_cast, so integer down-scaling truncates the value rather than the factor.
 */
template<typename ToScale, typename FromScale, typename ToRepresentation, typename FromRepresentation>
constexpr auto convert_value(const FromRepresentation value) noexcept -> ToRepresentation {
  using factor = std::ratio_divide<FromScale, ToScale>;
  using common_type = std::common_type_t<ToRepresentation, FromRepresentation, std::intmax_t>;

  if constexpr (factor::num == 1 && factor::den == 1) {
    return static_cast<ToRepresentation>(value);
  } else if constexpr (factor::den == 1) {
    return static_cast<ToRepresentation>(static_cast<common_type>(value) * static_cast<common_type>(factor::num));
  } else if constexpr (factor::num == 1) {
    return static_cast<ToRepresentation>(static_cast<common_type>(value) / static_cast<common_type>(factor::den));
  } else {
    return static_cast<ToRepresentation>(static_cast<common_type>(value) * static_cast<common_type>(factor::num) / static_cast<common_type>(factor::den));
  }
}

/**
 * @brief Whether converting a FromRepresentation in FromScale to a ToRepresentation in ToScale never loses information: the representation does not narrow, and an integer target scale divides the source scale.
 *
 * @tparam ToRepresentation The representation type converted to.
 * @tparam ToScale The scale converted to.
 * @tparam FromRepresentation The representation type converted from.
 * @tparam FromScale The scale converted from.
 */
template<typename ToRepresentation, typename ToScale, typename FromRepresentation, typename FromScale>
inline constexpr auto is_lossless_conversion_v = std::same_as<std::common_type_t<ToRepresentation, FromRepresentation>, ToRepresentation> && (std::floating_point<ToRepresentation> || std::ratio_divide<FromScale, ToScale>::den == 1);

} // namespace detail

/**
 * @brief A scalar value tagged with an SI dimension, e.g. a length or a duration. See the per-dimension headers (length.hpp, time.hpp, ...) for the concrete aliases and literals.
 *
 * @tparam Dimension The quantity's dimension tag (see dimension.hpp).
 * @tparam Representation The underlying scalar type.
 * @tparam Scale The unit scale relative to the dimension's SI base unit, as a std::ratio. Defaults to std::ratio<1> (the base unit itself, e.g. metres for length).
 */
template<dimension_tag Dimension, representation Representation, typename Scale = std::ratio<1>>
requires (is_ratio_v<Scale>)
class quantity {

public:

  using dimension_type = Dimension;
  using representation_type = Representation;
  using scale = Scale;

  /** @brief Constructs a zero quantity. */
  constexpr quantity() noexcept = default;

  /**
   * @brief Constructs from a raw value, in this quantity's own Scale.
   *
   * @param value The value, in Scale units.
   */
  explicit constexpr quantity(const representation_type value) noexcept
  : _value{value} { }

  /**
   * @brief Converts from a quantity of the same dimension but a different representation and/or scale (e.g. milliseconds to seconds). Implicit only when the conversion is lossless, otherwise explicit (see quantity_cast).
   *
   * @tparam OtherRepresentation The other quantity's representation type.
   * @tparam OtherScale The other quantity's scale.
   *
   * @param other The quantity to convert from.
   */
  template<representation OtherRepresentation, typename OtherScale>
  constexpr explicit(!detail::is_lossless_conversion_v<Representation, Scale, OtherRepresentation, OtherScale>) quantity(const quantity<Dimension, OtherRepresentation, OtherScale>& other) noexcept
  : _value{detail::convert_value<Scale, OtherScale, Representation>(other.value())} { }

  /**
   * @brief The raw value, in this quantity's own Scale.
   *
   * @return The raw value.
   */
  [[nodiscard]] constexpr auto value() const noexcept -> representation_type {
    return _value;
  }

  /**
   * @brief Adds other, converting it to this quantity's scale first.
   *
   * @tparam OtherRepresentation The other quantity's representation type.
   * @tparam OtherScale The other quantity's scale.
   *
   * @param other The quantity to add, losslessly convertible to this quantity's type.
   *
   * @return *this.
   */
  template<representation OtherRepresentation, typename OtherScale>
  requires (std::convertible_to<quantity<Dimension, OtherRepresentation, OtherScale>, quantity>)
  constexpr auto operator+=(const quantity<Dimension, OtherRepresentation, OtherScale>& other) noexcept -> quantity& {
    _value += quantity{other}.value();

    return *this;
  }

  /**
   * @brief Subtracts other, converting it to this quantity's scale first.
   *
   * @tparam OtherRepresentation The other quantity's representation type.
   * @tparam OtherScale The other quantity's scale.
   *
   * @param other The quantity to subtract, losslessly convertible to this quantity's type.
   *
   * @return *this.
   */
  template<representation OtherRepresentation, typename OtherScale>
  requires (std::convertible_to<quantity<Dimension, OtherRepresentation, OtherScale>, quantity>)
  constexpr auto operator-=(const quantity<Dimension, OtherRepresentation, OtherScale>& other) noexcept -> quantity& {
    _value -= quantity{other}.value();

    return *this;
  }

  /**
   * @brief Multiplies the value by a scalar.
   *
   * @tparam Scalar The scalar type.
   *
   * @param scalar The factor.
   *
   * @return *this.
   */
  template<representation Scalar>
  constexpr auto operator*=(const Scalar scalar) noexcept -> quantity& {
    _value *= scalar;

    return *this;
  }

  /**
   * @brief Divides the value by a scalar.
   *
   * @tparam Scalar The scalar type.
   *
   * @param scalar The divisor.
   *
   * @return *this.
   */
  template<representation Scalar>
  constexpr auto operator/=(const Scalar scalar) noexcept -> quantity& {
    _value /= scalar;

    return *this;
  }

private:

  representation_type _value{};

}; // class quantity

} // namespace sbx::units

/**
 * @brief The common type of two quantities of the same dimension: the common representation in the common scale, like std::chrono::duration.
 *
 * @tparam Dimension The shared dimension tag.
 * @tparam LhsRepresentation The first quantity's representation type.
 * @tparam LhsScale The first quantity's scale.
 * @tparam RhsRepresentation The second quantity's representation type.
 * @tparam RhsScale The second quantity's scale.
 */
template<sbx::units::dimension_tag Dimension, typename LhsRepresentation, typename LhsScale, typename RhsRepresentation, typename RhsScale>
struct std::common_type<sbx::units::quantity<Dimension, LhsRepresentation, LhsScale>, sbx::units::quantity<Dimension, RhsRepresentation, RhsScale>> {
  using type = sbx::units::quantity<Dimension, std::common_type_t<LhsRepresentation, RhsRepresentation>, sbx::units::common_scale_t<LhsScale, RhsScale>>;
}; // struct std::common_type

namespace sbx::units {

namespace detail {

/**
 * @brief Wraps the result of a quantity product/quotient: a quantity, or a plain number in scale 1 when the dimensions cancel out.
 *
 * @tparam Dimension The result's dimension tag.
 * @tparam Representation The result's representation type.
 * @tparam Scale The result's scale.
 *
 * @param value The result's raw value, in Scale units.
 *
 * @return quantity<Dimension, Representation, Scale>{value}, or value converted to scale 1 if Dimension is dimensionless.
 */
template<dimension_tag Dimension, representation Representation, typename Scale>
constexpr auto make_quantity(const Representation value) noexcept {
  if constexpr (std::same_as<Dimension, dimensionless>) {
    return convert_value<std::ratio<1>, Scale, Representation>(value);
  } else {
    return quantity<Dimension, Representation, Scale>{value};
  }
}

} // namespace detail

/**
 * @brief Unary plus.
 *
 * @tparam Dimension The quantity's dimension tag.
 * @tparam Representation The quantity's representation type.
 * @tparam Scale The quantity's scale.
 *
 * @param value The quantity.
 *
 * @return value.
 */
template<dimension_tag Dimension, typename Representation, typename Scale>
constexpr auto operator+(const quantity<Dimension, Representation, Scale>& value) noexcept -> quantity<Dimension, Representation, Scale> {
  return value;
}

/**
 * @brief Negates a quantity.
 *
 * @tparam Dimension The quantity's dimension tag.
 * @tparam Representation The quantity's representation type.
 * @tparam Scale The quantity's scale.
 *
 * @param value The quantity.
 *
 * @return The negated quantity.
 */
template<dimension_tag Dimension, typename Representation, typename Scale>
constexpr auto operator-(const quantity<Dimension, Representation, Scale>& value) noexcept -> quantity<Dimension, Representation, Scale> {
  return quantity<Dimension, Representation, Scale>{static_cast<Representation>(-value.value())};
}

/**
 * @brief Adds two quantities of the same dimension.
 *
 * @tparam Dimension The shared dimension tag.
 * @tparam LhsRepresentation The left-hand representation type.
 * @tparam LhsScale The left-hand scale.
 * @tparam RhsRepresentation The right-hand representation type.
 * @tparam RhsScale The right-hand scale.
 *
 * @param lhs The left-hand quantity.
 * @param rhs The right-hand quantity.
 *
 * @return The sum, in the common type of both quantities (e.g. metres + centimetres yields centimetres).
 */
template<dimension_tag Dimension, typename LhsRepresentation, typename LhsScale, typename RhsRepresentation, typename RhsScale>
constexpr auto operator+(const quantity<Dimension, LhsRepresentation, LhsScale>& lhs, const quantity<Dimension, RhsRepresentation, RhsScale>& rhs) noexcept {
  using result_type = std::common_type_t<quantity<Dimension, LhsRepresentation, LhsScale>, quantity<Dimension, RhsRepresentation, RhsScale>>;
  using representation_type = typename result_type::representation_type;

  return result_type{static_cast<representation_type>(result_type{lhs}.value() + result_type{rhs}.value())};
}

/**
 * @brief Subtracts two quantities of the same dimension.
 *
 * @tparam Dimension The shared dimension tag.
 * @tparam LhsRepresentation The left-hand representation type.
 * @tparam LhsScale The left-hand scale.
 * @tparam RhsRepresentation The right-hand representation type.
 * @tparam RhsScale The right-hand scale.
 *
 * @param lhs The left-hand quantity.
 * @param rhs The right-hand quantity.
 *
 * @return The difference, in the common type of both quantities.
 */
template<dimension_tag Dimension, typename LhsRepresentation, typename LhsScale, typename RhsRepresentation, typename RhsScale>
constexpr auto operator-(const quantity<Dimension, LhsRepresentation, LhsScale>& lhs, const quantity<Dimension, RhsRepresentation, RhsScale>& rhs) noexcept {
  using result_type = std::common_type_t<quantity<Dimension, LhsRepresentation, LhsScale>, quantity<Dimension, RhsRepresentation, RhsScale>>;
  using representation_type = typename result_type::representation_type;

  return result_type{static_cast<representation_type>(result_type{lhs}.value() - result_type{rhs}.value())};
}

/**
 * @brief Multiplies two quantities.
 *
 * @tparam LhsDimension The left-hand dimension tag.
 * @tparam LhsRepresentation The left-hand representation type.
 * @tparam LhsScale The left-hand scale.
 * @tparam RhsDimension The right-hand dimension tag.
 * @tparam RhsRepresentation The right-hand representation type.
 * @tparam RhsScale The right-hand scale.
 *
 * @param lhs The left-hand quantity.
 * @param rhs The right-hand quantity.
 *
 * @return The product in the canonical product dimension, or a plain number if the dimensions cancel out.
 */
template<dimension_tag LhsDimension, typename LhsRepresentation, typename LhsScale, dimension_tag RhsDimension, typename RhsRepresentation, typename RhsScale>
constexpr auto operator*(const quantity<LhsDimension, LhsRepresentation, LhsScale>& lhs, const quantity<RhsDimension, RhsRepresentation, RhsScale>& rhs) noexcept {
  using representation_type = std::common_type_t<LhsRepresentation, RhsRepresentation>;

  return detail::make_quantity<canonical_dimension_t<LhsDimension::value * RhsDimension::value>, representation_type, std::ratio_multiply<LhsScale, RhsScale>>(static_cast<representation_type>(lhs.value() * rhs.value()));
}

/**
 * @brief Divides two quantities.
 *
 * @tparam LhsDimension The left-hand dimension tag.
 * @tparam LhsRepresentation The left-hand representation type.
 * @tparam LhsScale The left-hand scale.
 * @tparam RhsDimension The right-hand dimension tag.
 * @tparam RhsRepresentation The right-hand representation type.
 * @tparam RhsScale The right-hand scale.
 *
 * @param lhs The left-hand (numerator) quantity.
 * @param rhs The right-hand (denominator) quantity.
 *
 * @return The quotient in the canonical quotient dimension, or a plain number if the dimensions cancel out (e.g. 1_km / 1_m yields 1000).
 */
template<dimension_tag LhsDimension, typename LhsRepresentation, typename LhsScale, dimension_tag RhsDimension, typename RhsRepresentation, typename RhsScale>
constexpr auto operator/(const quantity<LhsDimension, LhsRepresentation, LhsScale>& lhs, const quantity<RhsDimension, RhsRepresentation, RhsScale>& rhs) noexcept {
  using representation_type = std::common_type_t<LhsRepresentation, RhsRepresentation>;

  return detail::make_quantity<canonical_dimension_t<LhsDimension::value / RhsDimension::value>, representation_type, std::ratio_divide<LhsScale, RhsScale>>(static_cast<representation_type>(lhs.value() / rhs.value()));
}

/**
 * @brief Multiplies a quantity by a scalar.
 *
 * @tparam Dimension The quantity's dimension tag.
 * @tparam Representation The quantity's representation type.
 * @tparam Scale The quantity's scale.
 * @tparam Scalar The scalar type.
 *
 * @param lhs The quantity.
 * @param rhs The factor.
 *
 * @return The scaled quantity, in the common representation type.
 */
template<dimension_tag Dimension, typename Representation, typename Scale, representation Scalar>
constexpr auto operator*(const quantity<Dimension, Representation, Scale>& lhs, const Scalar rhs) noexcept {
  using representation_type = std::common_type_t<Representation, Scalar>;

  return quantity<Dimension, representation_type, Scale>{static_cast<representation_type>(lhs.value() * rhs)};
}

/**
 * @brief Multiplies a scalar by a quantity.
 *
 * @tparam Scalar The scalar type.
 * @tparam Dimension The quantity's dimension tag.
 * @tparam Representation The quantity's representation type.
 * @tparam Scale The quantity's scale.
 *
 * @param lhs The factor.
 * @param rhs The quantity.
 *
 * @return The scaled quantity, in the common representation type.
 */
template<representation Scalar, dimension_tag Dimension, typename Representation, typename Scale>
constexpr auto operator*(const Scalar lhs, const quantity<Dimension, Representation, Scale>& rhs) noexcept {
  return rhs * lhs;
}

/**
 * @brief Divides a quantity by a scalar.
 *
 * @tparam Dimension The quantity's dimension tag.
 * @tparam Representation The quantity's representation type.
 * @tparam Scale The quantity's scale.
 * @tparam Scalar The scalar type.
 *
 * @param lhs The quantity.
 * @param rhs The divisor.
 *
 * @return The scaled quantity, in the common representation type.
 */
template<dimension_tag Dimension, typename Representation, typename Scale, representation Scalar>
constexpr auto operator/(const quantity<Dimension, Representation, Scale>& lhs, const Scalar rhs) noexcept {
  using representation_type = std::common_type_t<Representation, Scalar>;

  return quantity<Dimension, representation_type, Scale>{static_cast<representation_type>(lhs.value() / rhs)};
}

/**
 * @brief Divides a scalar by a quantity, e.g. 1 / seconds yields a frequency.
 *
 * @tparam Scalar The scalar type.
 * @tparam Dimension The quantity's dimension tag.
 * @tparam Representation The quantity's representation type.
 * @tparam Scale The quantity's scale.
 *
 * @param lhs The dividend.
 * @param rhs The quantity.
 *
 * @return The quotient in the canonical inverse dimension and the inverse scale.
 */
template<representation Scalar, dimension_tag Dimension, typename Representation, typename Scale>
constexpr auto operator/(const Scalar lhs, const quantity<Dimension, Representation, Scale>& rhs) noexcept {
  using representation_type = std::common_type_t<Scalar, Representation>;

  return quantity<canonical_dimension_t<dimensionless::value / Dimension::value>, representation_type, std::ratio_divide<std::ratio<1>, Scale>>{static_cast<representation_type>(lhs / rhs.value())};
}

/**
 * @brief Compares two quantities of the same dimension for equality, in their common type.
 *
 * @tparam Dimension The shared dimension tag.
 * @tparam LhsRepresentation The left-hand representation type.
 * @tparam LhsScale The left-hand scale.
 * @tparam RhsRepresentation The right-hand representation type.
 * @tparam RhsScale The right-hand scale.
 *
 * @param lhs The left-hand quantity.
 * @param rhs The right-hand quantity.
 *
 * @return Whether both quantities are equal.
 */
template<dimension_tag Dimension, typename LhsRepresentation, typename LhsScale, typename RhsRepresentation, typename RhsScale>
constexpr auto operator==(const quantity<Dimension, LhsRepresentation, LhsScale>& lhs, const quantity<Dimension, RhsRepresentation, RhsScale>& rhs) noexcept -> bool {
  using common_type = std::common_type_t<quantity<Dimension, LhsRepresentation, LhsScale>, quantity<Dimension, RhsRepresentation, RhsScale>>;

  return common_type{lhs}.value() == common_type{rhs}.value();
}

/**
 * @brief Orders two quantities of the same dimension, in their common type.
 *
 * @tparam Dimension The shared dimension tag.
 * @tparam LhsRepresentation The left-hand representation type.
 * @tparam LhsScale The left-hand scale.
 * @tparam RhsRepresentation The right-hand representation type.
 * @tparam RhsScale The right-hand scale.
 *
 * @param lhs The left-hand quantity.
 * @param rhs The right-hand quantity.
 *
 * @return The ordering of lhs relative to rhs.
 */
template<dimension_tag Dimension, typename LhsRepresentation, typename LhsScale, typename RhsRepresentation, typename RhsScale>
constexpr auto operator<=>(const quantity<Dimension, LhsRepresentation, LhsScale>& lhs, const quantity<Dimension, RhsRepresentation, RhsScale>& rhs) noexcept {
  using common_type = std::common_type_t<quantity<Dimension, LhsRepresentation, LhsScale>, quantity<Dimension, RhsRepresentation, RhsScale>>;

  return common_type{lhs}.value() <=> common_type{rhs}.value();
}

/**
 * @brief Explicitly converts a quantity to a differently-scaled/represented quantity of the same dimension, including lossy conversions.
 *
 * @tparam ToQuantity The quantity type to convert to.
 * @tparam Dimension The source quantity's dimension tag.
 * @tparam Representation The source quantity's representation type.
 * @tparam Scale The source quantity's scale.
 *
 * @param value The quantity to convert.
 *
 * @return value, converted to ToQuantity.
 */
template<typename ToQuantity, dimension_tag Dimension, typename Representation, typename Scale>
constexpr auto quantity_cast(const quantity<Dimension, Representation, Scale>& value) noexcept -> ToQuantity {
  return ToQuantity{value};
}

/**
 * @brief The unit symbol fmt::formatter<quantity<...>> appends after the value (e.g. "m", "kg"). Specialized per dimension/scale in each unit header (length.hpp, mass.hpp, ...); the primary template's empty symbol is the fallback for dimension/scale pairs with no specialization.
 *
 * @tparam Dimension The quantity's dimension tag.
 * @tparam Scale The quantity's scale.
 */
template<typename Dimension, typename Scale>
struct unit_formatter {
  static constexpr auto symbol = "";
}; // struct unit_formatter

} // namespace sbx::units

/**
 * @brief Formats a quantity as its value followed by its unit symbol. Honours the value's format spec; a floating-point quantity without one is formatted with two decimals.
 *
 * @tparam Dimension The quantity's dimension tag.
 * @tparam Representation The quantity's representation type.
 * @tparam Scale The quantity's scale.
 */
template<sbx::units::dimension_tag Dimension, typename Representation, typename Scale>
struct fmt::formatter<sbx::units::quantity<Dimension, Representation, Scale>> : fmt::formatter<Representation> {

  /**
   * @brief Parses the value's format spec.
   *
   * @param context The parse context.
   *
   * @return The end of the parsed spec.
   */
  constexpr auto parse(fmt::format_parse_context& context) -> decltype(context.begin()) {
    _has_specification = context.begin() != context.end() && *context.begin() != '}';

    return fmt::formatter<Representation>::parse(context);
  }

  /**
   * @brief Formats the quantity.
   *
   * @tparam FormatContext The format context type.
   *
   * @param quantity The quantity to format.
   * @param context The format context.
   *
   * @return The output iterator past the formatted quantity.
   */
  template<typename FormatContext>
  auto format(const sbx::units::quantity<Dimension, Representation, Scale>& quantity, FormatContext& context) const -> decltype(context.out()) {
    auto out = context.out();

    if constexpr (std::floating_point<Representation>) {
      out = _has_specification ? fmt::formatter<Representation>::format(quantity.value(), context) : fmt::format_to(out, "{:.2f}", quantity.value());
    } else {
      out = fmt::formatter<Representation>::format(quantity.value(), context);
    }

    return fmt::format_to(out, "{}", sbx::units::unit_formatter<Dimension, Scale>::symbol);
  }

private:

  bool _has_specification{false};

}; // struct fmt::formatter

#endif // LIBSBX_UNITS_QUANTITY_HPP_
