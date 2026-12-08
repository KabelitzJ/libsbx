// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_SCENES_COMPONENT_CODEC_HPP_
#define LIBSBX_SCENES_COMPONENT_CODEC_HPP_

#include <array>
#include <cstdint>
#include <meta>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>

#include <yaml-cpp/yaml.h>

#include <libsbx/utility/logger.hpp>

#include <libsbx/math/uuid.hpp>

#include <libsbx/reflection/annotations.hpp>
#include <libsbx/reflection/enum.hpp>
#include <libsbx/reflection/struct.hpp>

#include <libsbx/core/engine.hpp>

#include <libsbx/assets/assets_module.hpp>
#include <libsbx/assets/particle_effect.hpp>

#include <libsbx/scenes/annotations.hpp>
#include <libsbx/scenes/node.hpp>

namespace sbx::scenes {

/** @brief The assets tables of a scene document, in the order they are written. */
inline constexpr auto asset_tables = std::array<std::string_view, 9u>{"static_meshes", "materials", "environment_maps", "particle_effects", "animation_graphs", "textures", "fonts", "audio_clips", "prefabs"};

template<typename Type>
struct is_asset_handle : std::false_type { };

template<typename Asset>
struct is_asset_handle<assets::asset_handle<Asset>> : std::true_type { };

/**
 * @brief The assets table a kind of asset is keyed in.
 *
 * @tparam Asset The asset type.
 *
 * @return The table's name.
 */
template<typename Asset>
consteval auto asset_table() -> std::string_view {
  if constexpr (std::is_same_v<Asset, assets::mesh>) {
    return "static_meshes";
  } else if constexpr (std::is_same_v<Asset, assets::material>) {
    return "materials";
  } else if constexpr (std::is_same_v<Asset, assets::environment_map>) {
    return "environment_maps";
  } else if constexpr (std::is_same_v<Asset, assets::particle_effect>) {
    return "particle_effects";
  } else if constexpr (std::is_same_v<Asset, assets::animation_graph>) {
    return "animation_graphs";
  } else if constexpr (std::is_same_v<Asset, assets::texture2d>) {
    return "textures";
  } else if constexpr (std::is_same_v<Asset, assets::font>) {
    return "fonts";
  } else if constexpr (std::is_same_v<Asset, assets::audio_clip>) {
    return "audio_clips";
  } else if constexpr (std::is_same_v<Asset, assets::prefab>) {
    return "prefabs";
  } else {
    static_assert(false, "This asset type has no assets table");
  }
}

/**
 * @brief The name a mesh is keyed under: a built-in primitive's name, otherwise its file's stem.
 *
 * @param id The mesh's id.
 *
 * @return The name.
 */
auto mesh_asset_name(const math::uuid& id) -> std::string;

/**
 * @brief The name an asset is keyed under: a material's own name, a mesh's mesh_asset_name(), otherwise the asset file's stem.
 *
 * @tparam Asset The asset type.
 *
 * @param handle A valid handle.
 *
 * @return The name.
 */
template<typename Asset>
auto asset_name(const assets::asset_handle<Asset>& handle) -> std::string {
  if constexpr (std::is_same_v<Asset, assets::mesh>) {
    return mesh_asset_name(handle->id());
  } else if constexpr (std::is_same_v<Asset, assets::material>) {
    return handle->name();
  } else {
    const auto& assets_module = core::engine::get_module<assets::assets_module>();

    const auto path = assets_module.path_of(handle->id());

    return path.stem().string();
  }
}

/**
 * @brief Loads an asset by id through assets_module.
 *
 * @tparam Asset The asset type.
 *
 * @param id The asset's id.
 * @param format The format a texture is loaded in; ignored for every other asset.
 *
 * @return The handle.
 */
template<typename Asset>
auto load_asset(const math::uuid& id, graphics::format format) -> assets::asset_handle<Asset> {
  auto& assets_module = core::engine::get_module<assets::assets_module>();

  if constexpr (std::is_same_v<Asset, assets::mesh>) {
    return assets_module.load_mesh(id);
  } else if constexpr (std::is_same_v<Asset, assets::material>) {
    return assets_module.load_material(id);
  } else if constexpr (std::is_same_v<Asset, assets::environment_map>) {
    return assets_module.load_environment_map(id);
  } else if constexpr (std::is_same_v<Asset, assets::particle_effect>) {
    return assets_module.load_particle_effect(id);
  } else if constexpr (std::is_same_v<Asset, assets::animation_graph>) {
    return assets_module.load_animation_graph(id);
  } else if constexpr (std::is_same_v<Asset, assets::texture2d>) {
    return assets_module.load_texture(id, format);
  } else if constexpr (std::is_same_v<Asset, assets::font>) {
    return assets_module.load_font(id);
  } else if constexpr (std::is_same_v<Asset, assets::audio_clip>) {
    return assets_module.load_audio_clip(id);
  } else if constexpr (std::is_same_v<Asset, assets::prefab>) {
    return assets_module.load_prefab(id);
  } else {
    static_assert(false, "This asset type has no loader");
  }
}

/**
 * @brief Write-side state of one serialization: short asset keys unique within the document, so nodes sharing an asset repeat the key instead of the uuid.
 */
class serialization_context {

public:

  serialization_context() = default;

  /**
   * @brief Seeds the keys from a document's assets tables (cloned, so appends don't touch the document), so re-serializing a prefab reuses its keys.
   *
   * @param document A scene or subtree document.
   */
  explicit serialization_context(const YAML::Node& document);

  /**
   * @brief The key of an asset, registered in @p table under @p name on first use.
   *
   * @param table The assets table, one of asset_tables.
   * @param id The asset's id.
   * @param name The name the key is derived from, used only on first use.
   *
   * @return The key.
   */
  auto key_of(std::string_view table, const math::uuid& id, const std::string& name) -> std::string;

  /**
   * @brief The key of an asset, registered in its table on first use.
   *
   * @tparam Asset The asset type.
   *
   * @param handle A valid handle to a saved asset.
   *
   * @return The key.
   */
  template<typename Asset>
  auto key_of(const assets::asset_handle<Asset>& handle) -> std::string {
    if (const auto found = _keys.find(handle->id()); found != _keys.end()) {
      return found->second;
    }

    return key_of(asset_table<Asset>(), handle->id(), asset_name(handle));
  }

  /**
   * @brief Whether an asset already has a key.
   *
   * @param id The asset's id.
   *
   * @return true if it has one.
   */
  [[nodiscard]] auto has_key(const math::uuid& id) const -> bool;

  /**
   * @brief The document's assets node: every table in asset_tables order, empty ones included.
   *
   * @return The assets node.
   */
  [[nodiscard]] auto assets() const -> YAML::Node;

private:

  std::unordered_map<math::uuid, std::string> _keys{};
  std::unordered_set<std::string> _used_keys{};
  std::unordered_map<std::string, YAML::Node> _tables{};

}; // class serialization_context

/** @brief Read-side state of one deserialization: the document's asset keys. */
class deserialization_context {

public:

  /**
   * @brief Reads the asset keys of a document's assets tables; a document without them has no keys.
   *
   * @param document A scene or subtree document.
   */
  explicit deserialization_context(const YAML::Node& document);

  /**
   * @brief Loads the asset a key names.
   *
   * @tparam Asset The asset type.
   *
   * @param key The key's YAML scalar.
   * @param format The format a texture is loaded in; ignored for every other asset.
   *
   * @return The handle, or an invalid one with a warning if the document has no such key.
   */
  template<typename Asset>
  auto load(const YAML::Node& key, graphics::format format = graphics::format::r8g8b8a8_srgb) const -> assets::asset_handle<Asset> {
    const auto name = key.as<std::string>();

    if (const auto found = _uuids.find(name); found != _uuids.end()) {
      return load_asset<Asset>(found->second, format);
    }

    utility::logger<"scenes">::warn("Unknown asset key '{}'", name);

    return {};
  }

private:

  std::unordered_map<std::string, math::uuid> _uuids{};

}; // class deserialization_context

/**
 * @brief The format a texture field is loaded in: unorm if it is marked linear_texture, sRGB otherwise.
 *
 * @param member The field.
 *
 * @return The format.
 */
consteval auto texture_format_of(std::meta::info member) -> graphics::format {
  return std::meta::annotations_of_with_type(member, ^^linear_texture_t).empty() ? graphics::format::r8g8b8a8_srgb : graphics::format::r8g8b8a8_unorm;
}

template<typename Struct>
auto write_fields(YAML::Node& map, const Struct& value, serialization_context& context) -> void;

template<typename Struct>
auto read_fields(const YAML::Node& map, Struct& value, const deserialization_context& context) -> void;

/**
 * @brief Writes one field under @p key.
 *
 * Asset handles become keys and are left out when empty or unsaved, named enums their enumerator's name, one-byte integers numbers, aggregates nested maps of their fields; everything else goes through YAML::convert.
 *
 * @tparam Type The field's type.
 *
 * @param map The map to write into.
 * @param key The field's key.
 * @param value The field's value.
 * @param context The serialization's asset keys.
 */
template<typename Type>
auto write_value(YAML::Node& map, const std::string& key, const Type& value, serialization_context& context) -> void {
  if constexpr (is_asset_handle<Type>::value) {
    if (value.is_valid() && value->id() != math::uuid::nil()) {
      map[key] = context.key_of(value);
    }
  } else if constexpr (reflection::named_enum<Type>) {
    map[key] = std::string{reflection::to_string(value)};
  } else if constexpr (std::is_same_v<Type, bool>) {
    map[key] = value;
  } else if constexpr (std::is_integral_v<Type> && sizeof(Type) == 1u) {
    // yaml-cpp writes a one-byte integer as a character.
    map[key] = static_cast<std::conditional_t<std::is_signed_v<Type>, std::int32_t, std::uint32_t>>(value);
  } else if constexpr (std::is_aggregate_v<Type>) {
    auto nested = YAML::Node{YAML::NodeType::Map};
    write_fields(nested, value, context);
    map[key] = nested;
  } else {
    map[key] = value;
  }
}

/**
 * @brief Reads one field, the inverse of write_value().
 *
 * @tparam Type The field's type.
 *
 * @param node The field's YAML value.
 * @param value The field to read into; an unknown enumerator or asset key keeps it unchanged.
 * @param context The deserialization's asset keys.
 * @param format The format a texture field is loaded in.
 */
template<typename Type>
auto read_value(const YAML::Node& node, Type& value, const deserialization_context& context, graphics::format format) -> void {
  if constexpr (is_asset_handle<Type>::value) {
    value = context.load<typename Type::value_type>(node, format);
  } else if constexpr (reflection::named_enum<Type>) {
    value = reflection::from_string_or(node.as<std::string>(), value);
  } else if constexpr (std::is_same_v<Type, bool>) {
    value = node.as<bool>();
  } else if constexpr (std::is_integral_v<Type> && sizeof(Type) == 1u) {
    value = static_cast<Type>(node.as<std::conditional_t<std::is_signed_v<Type>, std::int32_t, std::uint32_t>>());
  } else if constexpr (std::is_aggregate_v<Type>) {
    read_fields(node, value, context);
  } else {
    value = node.as<Type>();
  }
}

/**
 * @brief Writes every public field of a struct not marked reflection::skip, keyed by its name or its reflection::rename.
 *
 * @tparam Struct The struct's type.
 *
 * @param map The map to write into.
 * @param value The struct.
 * @param context The serialization's asset keys.
 */
template<typename Struct>
auto write_fields(YAML::Node& map, const Struct& value, serialization_context& context) -> void {
  template for (constexpr auto member : std::define_static_array(std::meta::nonstatic_data_members_of(^^Struct, std::meta::access_context::current()))) {
    if constexpr (std::meta::annotations_of_with_type(member, ^^reflection::skip_t).empty()) {
      write_value(map, std::string{reflection::detail::display_name_of(member)}, value.[:member:], context);
    }
  }
}

/**
 * @brief Reads the fields write_fields() writes; a missing key keeps the field's current value.
 *
 * @tparam Struct The struct's type.
 *
 * @param map The map to read from.
 * @param value The struct to read into.
 * @param context The deserialization's asset keys.
 */
template<typename Struct>
auto read_fields(const YAML::Node& map, Struct& value, const deserialization_context& context) -> void {
  if (!map.IsMap()) {
    return;
  }

  template for (constexpr auto member : std::define_static_array(std::meta::nonstatic_data_members_of(^^Struct, std::meta::access_context::current()))) {
    if constexpr (std::meta::annotations_of_with_type(member, ^^reflection::skip_t).empty()) {
      if (const auto field = map[std::string{reflection::detail::display_name_of(member)}]) {
        read_value(field, value.[:member:], context, texture_format_of(member));
      }
    }
  }
}

/**
 * @brief Appends an entity's component as one `type: key` entry holding its fields; nothing if the entity lacks it.
 *
 * @tparam Component The component type.
 *
 * @param key The component's key.
 * @param registry The entity's registry.
 * @param entity The entity.
 * @param context The serialization's asset keys.
 * @param components The node's components sequence.
 */
template<typename Component>
auto write_component(std::string_view key, ecs::registry& registry, ecs::entity entity, serialization_context& context, YAML::Node& components) -> void {
  if (!registry.all_of<Component>(entity)) {
    return;
  }

  auto entry = YAML::Node{};
  entry["type"] = std::string{key};

  if constexpr (!std::is_empty_v<Component>) {
    write_fields(entry, registry.get<Component>(entity), context);
  }

  components.push_back(entry);
}

/**
 * @brief Adds the component if missing and reads an entry's fields into it.
 *
 * @tparam Component The component type.
 *
 * @param target The node.
 * @param entry The component's entry.
 * @param context The deserialization's asset keys.
 */
template<typename Component>
auto read_component(node& target, const YAML::Node& entry, const deserialization_context& context) -> void {
  if constexpr (std::is_empty_v<Component>) {
    static_cast<void>(target.get_or_add_component<Component>());
  } else {
    read_fields(entry, target.get_or_add_component<Component>(), context);
  }
}

} // namespace sbx::scenes

#endif // LIBSBX_SCENES_COMPONENT_CODEC_HPP_
