// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef EDITOR_PANELS_INSPECTOR_REFLECTED_HPP_
#define EDITOR_PANELS_INSPECTOR_REFLECTED_HPP_

#include <algorithm>
#include <array>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <meta>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#include <fmt/format.h>

#include <imgui.h>

#include <libsbx/render/ui/fonts/material_design_icons.hpp>

#include <libsbx/core/engine.hpp>

#include <libsbx/math/color.hpp>
#include <libsbx/math/vector.hpp>

#include <libsbx/reflection/annotations.hpp>
#include <libsbx/reflection/enum.hpp>
#include <libsbx/reflection/struct.hpp>

#include <libsbx/graphics/types.hpp>

#include <libsbx/assets/assets_module.hpp>
#include <libsbx/assets/audio_clip.hpp>
#include <libsbx/assets/environment_map.hpp>
#include <libsbx/assets/font.hpp>
#include <libsbx/assets/mesh.hpp>
#include <libsbx/assets/particle_effect.hpp>
#include <libsbx/assets/texture2d.hpp>

#include <libsbx/scenes/component_codec.hpp>
#include <libsbx/scenes/node.hpp>
#include <libsbx/scenes/scene.hpp>

#include <editor/editor_state.hpp>

#include <editor/commands/component_commands.hpp>
#include <editor/commands/prefab_override.hpp>

#include <editor/panels/inspector_asset_pickers.hpp>

#include <editor/widgets/prefab_override_menu.hpp>
#include <editor/widgets/property_row.hpp>
#include <editor/widgets/text_field.hpp>
#include <editor/widgets/vector_fields.hpp>

namespace editor {

/**
 * @brief A collapsing header with a close button and a Reset / Copy / Paste / Remove menu; the clipboard is per component type.
 *
 * @tparam Component The component the section edits.
 *
 * @param state The editor state.
 * @param target The scene.
 * @param node The node.
 * @param icon The header icon.
 * @param name The header and undo label name.
 *
 * @return Whether to draw the fields: false when collapsed or just removed.
 */
template<typename Component>
auto draw_component_header(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node, const char* icon, const char* name) -> bool {
  static auto clipboard = std::optional<Component>{};

  auto is_open = true;

  const auto title = fmt::format("{} {}", icon, name);
  const auto is_expanded = ImGui::CollapsingHeader(title.c_str(), &is_open, ImGuiTreeNodeFlags_DefaultOpen);

  const auto override_entry = find_value_override(target, node, component_key<Component>());
  draw_override_header_marker(override_entry);

  if (ImGui::BeginPopupContextItem("##component_context")) {
    const auto current = node.get_component<Component>();

    if (ImGui::MenuItem(ICON_MDI_RESTORE " Reset")) {
      state.push_command(target, std::make_unique<modify_component_command<Component>>(node.id(), current, Component{}, fmt::format("Reset {}", name)));
    }

    ImGui::Separator();

    if (ImGui::MenuItem(ICON_MDI_CONTENT_COPY " Copy Values")) {
      clipboard = current;
    }

    if (ImGui::MenuItem(ICON_MDI_CONTENT_PASTE " Paste Values", nullptr, false, clipboard.has_value())) {
      state.push_command(target, std::make_unique<modify_component_command<Component>>(node.id(), current, *clipboard, fmt::format("Paste {}", name)));
    }

    ImGui::Separator();

    if (ImGui::MenuItem(ICON_MDI_DELETE " Remove Component")) {
      is_open = false;
    }

    draw_override_menu_items(target, node, component_key<Component>(), override_entry);

    ImGui::EndPopup();
  }

  if (!is_open) {
    state.push_command(target, std::make_unique<remove_component_command<Component>>(node.id(), node.get_component<Component>(), fmt::format("Remove {}", name)));
    return false;
  }

  return is_expanded;
}

/**
 * @brief A float math vector with one of the given sizes; a concept, so the conjunction stops before naming value_type on a type without one.
 *
 * @tparam Type The type to check.
 * @tparam Sizes The accepted component counts.
 */
template<typename Type, std::size_t... Sizes>
concept float_vector = sbx::math::vector<Type> && std::same_as<typename Type::value_type, std::float_t> && ((Type::size == Sizes) || ...);

/**
 * @brief The component a reflected section edits and where its edits go.
 *
 * @tparam Component The edited component.
 */
template<typename Component>
struct reflected_edit {
  editor_state& state;
  sbx::scenes::scene& target;
  sbx::scenes::node& node;
  Component& component;
  std::optional<Component>& pending;
  std::string label;
}; // struct reflected_edit

/** @brief A member's inspector bounds and step, from its reflection::range, reflection::min, reflection::max and reflection::step annotations. */
struct reflected_limits {
  std::optional<std::float_t> min;
  std::optional<std::float_t> max;
  std::optional<std::float_t> step;
}; // struct reflected_limits

/**
 * @brief The member's first annotation of type @p Annotation, if it has one.
 *
 * @tparam Annotation The annotation type.
 *
 * @param member The member.
 *
 * @return The annotation, if present.
 */
template<typename Annotation>
consteval auto reflected_annotation_of(std::meta::info member) -> std::optional<Annotation> {
  const auto annotations = std::meta::annotations_of_with_type(member, ^^Annotation);

  return annotations.empty() ? std::nullopt : std::optional{std::meta::extract<Annotation>(annotations.front())};
}

/**
 * @brief The member's bounds and step; reflection::min and reflection::max override either side of reflection::range.
 *
 * @param member The member.
 *
 * @return The limits, each side empty when not annotated.
 */
consteval auto reflected_limits_of(std::meta::info member) -> reflected_limits {
  auto result = reflected_limits{};

  if (const auto range = reflected_annotation_of<sbx::reflection::range_t>(member)) {
    result.min = range->min;
    result.max = range->max;
  }

  if (const auto min = reflected_annotation_of<sbx::reflection::min_t>(member)) {
    result.min = min->value;
  }

  if (const auto max = reflected_annotation_of<sbx::reflection::max_t>(member)) {
    result.max = max->value;
  }

  if (const auto step = reflected_annotation_of<sbx::reflection::step_t>(member)) {
    result.step = step->value;
  }

  return result;
}

/**
 * @brief Rounds @p value to the nearest multiple of the step, counted from the lower bound (or 0), then clamps it to the bounds and to what @p Type can hold.
 *
 * Computes in double, which holds every float and every 32-bit integer exactly.
 *
 * @tparam Type The field's numeric type.
 *
 * @param value The value.
 * @param limits The member's limits; without a positive step the value is only clamped.
 *
 * @return The snapped value.
 */
template<typename Type>
requires (std::integral<Type> || std::floating_point<Type>)
auto snap_to_limits(Type value, const reflected_limits& limits) -> Type {
  auto result = static_cast<std::double_t>(value);

  if (limits.step && *limits.step > 0.0f) {
    const auto origin = static_cast<std::double_t>(limits.min.value_or(0.0f));
    const auto step = static_cast<std::double_t>(*limits.step);

    result = origin + std::round((result - origin) / step) * step;
  }

  if (limits.min) {
    result = std::max(result, static_cast<std::double_t>(*limits.min));
  }

  if (limits.max) {
    result = std::min(result, static_cast<std::double_t>(*limits.max));
  }

  return static_cast<Type>(std::clamp(result, static_cast<std::double_t>(std::numeric_limits<Type>::lowest()), static_cast<std::double_t>(std::numeric_limits<Type>::max())));
}

/**
 * @brief Snaps every component of a float vector with snap_to_limits.
 *
 * @tparam Size The component count.
 *
 * @param values The components, snapped in place.
 * @param limits The member's limits.
 */
template<std::size_t Size>
auto snap_to_limits(std::array<std::float_t, Size>& values, const reflected_limits& limits) -> void {
  for (auto& component : values) {
    component = snap_to_limits(component, limits);
  }
}

/**
 * @brief The printf format showing a float with as many decimals as its step has, at most 6; "%.3f" without a step.
 *
 * @param step The member's step, if annotated.
 *
 * @return The format string.
 */
inline auto step_format(std::optional<std::float_t> step) -> std::string {
  if (!step || *step <= 0.0f) {
    return "%.3f";
  }

  auto decimals = 0;
  auto scaled = static_cast<double>(*step);

  // Shift the decimal point until the step is a whole number, with a tolerance relative to the step so float noise doesn't add digits.
  while (decimals < 6 && (std::round(scaled) == 0.0 || std::abs(scaled - std::round(scaled)) > 1e-3 * std::abs(scaled))) {
    scaled *= 10.0;
    ++decimals;
  }

  return fmt::format("%.{}f", decimals);
}

/**
 * @brief Pushes one undo entry turning @p before into the component's current value, for widgets that change in one frame.
 *
 * @tparam Component The edited component.
 *
 * @param edit The edit target.
 * @param before The component before the change.
 */
template<typename Component>
auto push_reflected_edit(reflected_edit<Component>& edit, const Component& before) -> void {
  edit.state.push_command(edit.target, std::make_unique<modify_component_command<Component>>(edit.node.id(), before, edit.component, edit.label));
}

/**
 * @brief Draws an asset picker in a property row and pushes an undo entry when it picks.
 *
 * @tparam Component The edited component.
 * @tparam Picker Invocable with the popup id, returning whether the slot changed.
 *
 * @param edit The edit target.
 * @param label The row label.
 * @param picker Draws the picker.
 */
template<typename Component, typename Picker>
auto draw_reflected_picker(reflected_edit<Component>& edit, const char* label, Picker&& picker) -> void {
  const auto before = edit.component;
  const auto popup_id = fmt::format("##{}_picker", label);

  if (draw_property_row(label, [&] { return std::invoke(picker, popup_id.c_str()); })) {
    push_reflected_edit(edit, before);
  }
}

template<typename Component, typename Struct>
auto draw_reflected_members(reflected_edit<Component>& edit, Struct& value, const std::optional<sbx::scenes::prefab_override>& override_entry) -> void;

/**
 * @brief Draws one field with the widget its type calls for; a nested struct becomes a tree node of its own fields.
 *
 * @tparam Component The edited component.
 * @tparam Type The field's type.
 *
 * @param edit The edit target.
 * @param label The field label.
 * @param value The field.
 * @param limits The field's bounds and step, each empty when not annotated.
 * @param texture_format The format a texture field is loaded in.
 */
template<typename Component, typename Type>
auto draw_reflected_value(reflected_edit<Component>& edit, const char* label, Type& value, const reflected_limits& limits, sbx::graphics::format texture_format) -> void {
  // ImGui treats min >= max as unbounded, so a missing side becomes the float limit when the other side is set.
  const auto is_bounded = limits.min || limits.max;
  const auto min = limits.min.value_or(is_bounded ? std::numeric_limits<std::float_t>::lowest() : 0.0f);
  const auto max = limits.max.value_or(is_bounded ? std::numeric_limits<std::float_t>::max() : 0.0f);
  const auto speed = limits.step ? *limits.step : (limits.min && limits.max ? std::min(0.05f, (max - min) * 0.005f) : 0.05f);

  if constexpr (std::same_as<Type, bool>) {
    const auto before = edit.component;

    if (ImGui::Checkbox(label, &value)) {
      push_reflected_edit(edit, before);
    }
  } else if constexpr (std::same_as<Type, std::float_t>) {
    const auto format = step_format(limits.step);

    if (ImGui::DragFloat(label, &value, speed, min, max, format.c_str())) {
      value = snap_to_limits(value, limits);
    }

    bracket_edit(edit.state, edit.target, edit.node, edit.component, edit.pending, edit.label.c_str());
  } else if constexpr (std::same_as<Type, std::int32_t> || std::same_as<Type, std::uint32_t>) {
    constexpr auto data_type = std::same_as<Type, std::int32_t> ? ImGuiDataType_S32 : ImGuiDataType_U32;

    // Through double, which holds every 32-bit integer, so an out-of-range bound clamps instead of overflowing.
    const auto to_bound = [](std::optional<std::float_t> bound, Type fallback) -> Type {
      if (!bound) {
        return fallback;
      }

      return static_cast<Type>(std::clamp(static_cast<double>(*bound), static_cast<double>(std::numeric_limits<Type>::lowest()), static_cast<double>(std::numeric_limits<Type>::max())));
    };

    const auto bounds = std::array<Type, 2u>{to_bound(limits.min, std::numeric_limits<Type>::lowest()), to_bound(limits.max, std::numeric_limits<Type>::max())};

    if (ImGui::DragScalar(label, data_type, &value, limits.step ? *limits.step : 0.1f, is_bounded ? &bounds[0] : nullptr, is_bounded ? &bounds[1] : nullptr) && limits.step) {
      value = snap_to_limits(value, limits);
    }

    bracket_edit(edit.state, edit.target, edit.node, edit.component, edit.pending, edit.label.c_str());
  } else if constexpr (sbx::reflection::named_enum<Type>) {
    const auto before = edit.component;

    if (ImGui::BeginCombo(label, pretty_field_name(sbx::reflection::to_string(value)).c_str())) {
      sbx::reflection::for_each<Type>([&](std::string_view name, Type entry) {
        if (ImGui::Selectable(pretty_field_name(name).c_str(), entry == value) && entry != value) {
          value = entry;
          push_reflected_edit(edit, before);
        }
      });

      ImGui::EndCombo();
    }
  } else if constexpr (std::same_as<Type, sbx::math::color>) {
    draw_color_field(label, value);
    bracket_edit(edit.state, edit.target, edit.node, edit.component, edit.pending, edit.label.c_str());
  } else if constexpr (float_vector<Type, 2u, 3u>) {
    auto values = std::array<std::float_t, Type::size>{};
    std::ranges::copy_n(value.data(), Type::size, values.begin());

    auto changed = false;

    if constexpr (Type::size == 2u) {
      changed = draw_vector2_control(label, values, 0.0f, speed, min, max).changed;
    } else {
      changed = draw_vector3_control(label, values, 0.0f, speed, min, max).changed;
    }

    if (changed) {
      snap_to_limits(values, limits);
      std::ranges::copy(values, value.data());
    }

    bracket_edit(edit.state, edit.target, edit.node, edit.component, edit.pending, edit.label.c_str());
  } else if constexpr (float_vector<Type, 4u>) {
    auto values = std::array<std::float_t, 4u>{};
    std::ranges::copy_n(value.data(), 4u, values.begin());

    if (draw_vector4_control(label, values, 0.0f, speed, min, max).changed) {
      snap_to_limits(values, limits);
      std::ranges::copy(values, value.data());
    }

    bracket_edit(edit.state, edit.target, edit.node, edit.component, edit.pending, edit.label.c_str());
  } else if constexpr (std::same_as<Type, std::string>) {
    draw_text_field(label, value);
    bracket_edit(edit.state, edit.target, edit.node, edit.component, edit.pending, edit.label.c_str());
  } else if constexpr (std::same_as<Type, std::vector<std::string>>) {
    if (ImGui::TreeNodeEx(label, ImGuiTreeNodeFlags_DefaultOpen)) {
      auto removed = std::optional<std::size_t>{};

      for (auto index = std::size_t{0u}; index < value.size(); ++index) {
        ImGui::PushID(static_cast<int>(index));

        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - ImGui::GetFrameHeight() - ImGui::GetStyle().ItemSpacing.x);
        draw_text_field("##item", value[index]);
        bracket_edit(edit.state, edit.target, edit.node, edit.component, edit.pending, edit.label.c_str());

        ImGui::SameLine();

        if (ImGui::Button(ICON_MDI_MINUS, ImVec2{ImGui::GetFrameHeight(), 0.0f})) {
          removed = index;
        }

        ImGui::PopID();
      }

      const auto before = edit.component;
      auto is_changed = false;

      if (removed) {
        value.erase(value.begin() + static_cast<std::ptrdiff_t>(*removed));
        is_changed = true;
      }

      if (ImGui::Button(ICON_MDI_PLUS " Add")) {
        value.emplace_back();
        is_changed = true;
      }

      if (is_changed) {
        edit.state.push_command(edit.target, std::make_unique<modify_component_command<Component>>(edit.node.id(), before, edit.component, edit.label));
      }

      ImGui::TreePop();
    }
  } else if constexpr (std::same_as<Type, sbx::assets::texture2d_handle>) {
    draw_reflected_picker(edit, label, [&](const char* popup_id) { return draw_texture_picker(edit.state, popup_id, value, texture_format); });
  } else if constexpr (std::same_as<Type, sbx::assets::mesh_handle>) {
    draw_reflected_picker(edit, label, [&](const char* popup_id) { return draw_mesh_picker(edit.state, popup_id, value); });
  } else if constexpr (std::same_as<Type, sbx::assets::particle_effect_handle>) {
    draw_reflected_picker(edit, label, [&](const char* popup_id) { return draw_particle_effect_picker(edit.state, popup_id, value); });
  } else if constexpr (std::same_as<Type, sbx::assets::font_handle>) {
    draw_reflected_picker(edit, label, [&](const char* popup_id) { return draw_font_picker(edit.state, popup_id, value); });
  } else if constexpr (std::same_as<Type, sbx::assets::audio_clip_handle>) {
    draw_reflected_picker(edit, label, [&](const char* popup_id) { return draw_audio_clip_picker(edit.state, popup_id, value); });
  } else if constexpr (std::same_as<Type, sbx::assets::environment_map_handle>) {
    draw_reflected_picker(edit, label, [&](const char* popup_id) { return draw_environment_map_picker(edit.state, popup_id, value); });
  } else if constexpr (std::is_aggregate_v<Type> && std::is_class_v<Type>) {
    if (ImGui::TreeNodeEx(label, ImGuiTreeNodeFlags_DefaultOpen)) {
      draw_reflected_members(edit, value, std::nullopt);
      ImGui::TreePop();
    }
  } else {
    ImGui::LabelText(label, "Not editable in the Inspector");
  }
}

/**
 * @brief Draws every public field of @p value not marked reflection::skip, labeled from its serialized key.
 *
 * @tparam Component The edited component.
 * @tparam Struct The struct whose fields are drawn: the component itself or a nested field.
 *
 * @param edit The edit target.
 * @param value The struct.
 * @param override_entry The component's prefab override, marking the fields it covers; std::nullopt for nested structs, whose keys aren't override keys.
 */
template<typename Component, typename Struct>
auto draw_reflected_members(reflected_edit<Component>& edit, Struct& value, const std::optional<sbx::scenes::prefab_override>& override_entry) -> void {
  template for (constexpr auto member : std::define_static_array(std::meta::nonstatic_data_members_of(^^Struct, std::meta::access_context::current()))) {
    if constexpr (std::meta::annotations_of_with_type(member, ^^sbx::reflection::skip_t).empty()) {
      constexpr auto key = sbx::reflection::detail::display_name_of(member);
      constexpr auto limits = reflected_limits_of(member);
      constexpr auto texture_format = sbx::scenes::texture_format_of(member);

      const auto label = pretty_field_name(key);

      ImGui::BeginGroup();
      draw_reflected_value(edit, label.c_str(), value.[:member:], limits, texture_format);
      ImGui::EndGroup();

      if (overrides_field(override_entry, key)) {
        draw_override_marker();
      }
    }
  }
}

/**
 * @brief A component section drawn entirely from reflection: the header, then one widget per field.
 *
 * Edits go through modify_component_command, so they undo, dirty the scene, reach every selected node and mark prefab overrides like the hand-written sections.
 *
 * @tparam Component The component the section edits.
 *
 * @param state The editor state.
 * @param target The scene.
 * @param node The node.
 * @param icon The header icon.
 * @param name The header and undo label name.
 */
template<typename Component>
auto draw_reflected_section(editor_state& state, sbx::scenes::scene& target, sbx::scenes::node& node, const char* icon, const char* name) -> void {
  if (!draw_component_header<Component>(state, target, node, icon, name)) {
    return;
  }

  static auto pending = std::optional<Component>{};

  auto edit = reflected_edit<Component>{state, target, node, node.get_component<Component>(), pending, fmt::format("Edit {}", name)};

  draw_reflected_members(edit, edit.component, find_value_override(target, node, component_key<Component>()));
}

} // namespace editor

#endif // EDITOR_PANELS_INSPECTOR_REFLECTED_HPP_
