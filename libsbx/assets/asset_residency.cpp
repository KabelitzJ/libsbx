// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/assets/asset_residency.hpp>
#include <libsbx/assets/render_texture.hpp>

#include <algorithm>
#include <array>
#include <exception>
#include <fstream>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>

#include <yaml-cpp/yaml.h>

#include <libsbx/utility/assert.hpp>
#include <libsbx/utility/logger.hpp>
#include <libsbx/utility/timer.hpp>
#include <libsbx/utility/profiler.hpp>

#include <libsbx/memory/alignment.hpp>

#include <libsbx/core/engine.hpp>

#include <libsbx/math/color.hpp>
#include <libsbx/math/vector2.hpp>
#include <libsbx/math/vector3.hpp>
#include <libsbx/math/vector4.hpp>

#include <libsbx/graphics/resources/buffer.hpp>
#include <libsbx/graphics/commands/command_buffer.hpp>

#include <libsbx/assets/primitive_meshes.hpp>
#include <libsbx/assets/shader_reflection.hpp>
#include <libsbx/filesystem/filesystem_module.hpp>
#include <libsbx/filesystem/packed_files.hpp>

namespace sbx::assets {

template<typename Settings>
static auto typed_import_settings(asset_manifest& manifest, const math::uuid& id) -> Settings {
  const auto settings = manifest.import_settings_of(id);
  const auto* typed = std::get_if<Settings>(&settings);

  return typed != nullptr ? *typed : Settings{};
}

inline constexpr auto material_flag_masked = std::uint32_t{1u << 0u};
inline constexpr auto material_flag_receives_shadow = std::uint32_t{1u << 1u};
inline constexpr auto material_flag_use_vertex_color = std::uint32_t{1u << 2u};
inline constexpr auto material_flag_albedo_uv1 = std::uint32_t{1u << 3u};
inline constexpr auto material_flag_normal_uv1 = std::uint32_t{1u << 4u};
inline constexpr auto material_flag_metallic_roughness_uv1 = std::uint32_t{1u << 5u};
inline constexpr auto material_flag_occlusion_uv1 = std::uint32_t{1u << 6u};
inline constexpr auto material_flag_emissive_uv1 = std::uint32_t{1u << 7u};
inline constexpr auto material_flag_keep_back_face_normals = std::uint32_t{1u << 8u};

static auto sanitize_file_name(std::string name) -> std::string {
  for (auto& character : name) {
    if (character == '/' || character == '\\' || character == ':' || character == '*' || character == '?' || character == '"' || character == '<' || character == '>' || character == '|') {
      character = '_';
    }
  }

  return name;
}

// Persists the alternative as a "type"+"value" pair; parsed back by load_animation_parameter_value in asset_cooker_animation_graph.cpp.
static auto save_animation_parameter_value(const animation_parameter_value& value) -> YAML::Node {
  auto node = YAML::Node{};

  std::visit([&node](const auto& alternative) {
    using alternative_type = std::decay_t<decltype(alternative)>;

    if constexpr (std::is_same_v<alternative_type, std::float_t>) {
      node["type"] = "float";
      node["value"] = alternative;
    } else if constexpr (std::is_same_v<alternative_type, bool>) {
      node["type"] = "bool";
      node["value"] = alternative;
    } else if constexpr (std::is_same_v<alternative_type, std::int32_t>) {
      node["type"] = "int";
      node["value"] = alternative;
    } else {
      static_assert(std::is_same_v<alternative_type, animation_trigger>);
      node["type"] = "trigger"; // triggers only carry a runtime "fired" flag, nothing authored
    }
  }, value);

  return node;
}

static auto save_animation_condition_comparator(animation_condition_comparator comparator) -> std::string {
  switch (comparator) {
    case animation_condition_comparator::not_equals: return "not_equals";
    case animation_condition_comparator::greater: return "greater";
    case animation_condition_comparator::greater_or_equal: return "greater_or_equal";
    case animation_condition_comparator::less: return "less";
    case animation_condition_comparator::less_or_equal: return "less_or_equal";
    default: return "equals";
  }
}

static auto save_animation_blend_type(animation_blend_type type) -> std::string {
  switch (type) {
    case animation_blend_type::freeform_directional_2d: return "freeform_directional_2d";
    case animation_blend_type::freeform_cartesian_2d: return "freeform_cartesian_2d";
    case animation_blend_type::direct: return "direct";
    default: return "linear_1d";
  }
}

// Parsed back by load_animation_motion in asset_cooker_animation_graph.cpp.
static auto save_animation_motion(const animation_motion& motion) -> YAML::Node {
  auto node = YAML::Node{};

  if (motion.kind == animation_motion_kind::blend) {
    node["kind"] = "blend";
    node["blend_type"] = save_animation_blend_type(motion.blend_type);
    node["parameter_x"] = motion.parameter_x;
    node["parameter_y"] = motion.parameter_y;

    auto children_node = YAML::Node{YAML::NodeType::Sequence};

    for (const auto& child : motion.children) {
      children_node.push_back(save_animation_motion(child));
    }

    node["children"] = children_node;
  } else {
    node["kind"] = "clip";
    node["clip_name"] = motion.clip_name;
  }

  node["threshold"] = motion.threshold;

  auto position_node = YAML::Node{};
  position_node["x"] = motion.position.x();
  position_node["y"] = motion.position.y();
  node["position"] = position_node;

  node["direct_parameter"] = motion.direct_parameter;

  return node;
}

asset_residency::asset_residency(asset_manifest& manifest, ibl_baker& baker)
: _manifest{manifest},
  _ibl{baker} {
  _white = _create_default_texture({255u, 255u, 255u, 255u});
  _normal = _create_default_texture({128u, 128u, 255u, 255u}); // (0,0,1) tangent-space normal
  _black = _create_default_texture({0u, 0u, 0u, 255u});
  _magenta = _create_default_texture({255u, 0u, 255u, 255u});   // load-error marker
}

asset_residency::~asset_residency() {
  // Stop the loader thread before the caches and queues it writes are destroyed.
  _loader.abort();
}

auto asset_residency::_texture_cache_key(const math::uuid& id, graphics::format format) const -> std::string {
  const auto is_srgb = (format == graphics::format::r8g8b8a8_srgb);

  return fmt::format("{}:{}", id.value(), (is_srgb ? "#srgb" : "#linear"));
}

// One record per render texture asset, whatever format a caller asks load_texture for.
auto render_texture_cache_key(const math::uuid& id) -> std::string {
  return fmt::format("{}:#render", id.value());
}

auto asset_residency::load_texture(const math::uuid& id, graphics::format format) -> texture2d_handle {
  const auto key = _texture_cache_key(id, format);

  {
    auto lock = std::lock_guard{_mutex};

    if (const auto entry = _textures.find(key); entry != _textures.end()) {
      return texture2d_handle{entry->second};
    }
  }

  const auto source = _manifest.path_of(id);

  if (source.empty()) {
    utility::logger<"assets">::warn("Unknown texture uuid {}", id);
    return texture2d_handle{};
  }

  if (asset_type_of(source) == asset_type::render_texture) {
    {
      auto lock = std::lock_guard{_mutex};

      if (const auto entry = _textures.find(render_texture_cache_key(id)); entry != _textures.end()) {
        return texture2d_handle{entry->second};
      }
    }

    const auto settings = load_render_texture_settings(source);

    return _add_render_texture(id, settings.width, settings.height, to_graphics_format(settings.format));
  }

  const auto cooked = _manifest.cooked_path(id, ".sbxtex");
  const auto needs_cook = _manifest.is_cooked_stale(id, source, cooked, texture_cook_version);

  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  auto& bindless_table = graphics_module.bindless_table();

  const auto index = bindless_table.reserve_sampled_image();

  auto record = std::make_shared<texture2d>(index);
  record->_id = id;

  {
    auto lock = std::lock_guard{_mutex};
    _textures.emplace(key, record);
  }

  _loader.submit(asset_loader::texture_request{id, format, typed_import_settings<texture_import_settings>(_manifest, id), source, cooked, needs_cook});

  return texture2d_handle{record};
}

auto asset_residency::load_texture(const std::filesystem::path& path, graphics::format format) -> texture2d_handle {
  const auto& project = core::engine::project();

  const auto assets_directory = project.assets_directory();

  return load_texture(_manifest.import(assets_directory / path), format);
}

auto asset_residency::create_storage_image(std::uint32_t width, std::uint32_t height, graphics::format format) -> texture2d_handle {
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  auto& registry = graphics_module.resource_registry();
  auto& bindless_table = graphics_module.bindless_table();

  const auto sampled_index = bindless_table.reserve_sampled_image();

  const auto handle = registry.emplace<graphics::image>(graphics::image::create_info{
    .extent = math::vector3u{width, height, 1u},
    .format = format,
    .usage = graphics::image_usage::storage | graphics::image_usage::sampled | graphics::image_usage::transfer_destination | graphics::image_usage::transfer_source,
    .mip_levels = 1u,
    .concurrent_sharing = true,
    .name = "Storage Image"
  });

  auto& image = registry.get<graphics::image>(handle);

  // The image stays in `general` for its whole life (storage writes, sampling, ReadPixels copies), transitioned here because upload_context's per-frame flush would land after a same-call bake.
  // Compute queue like every script submission; concurrent sharing lets the graphics queue sample it without an ownership transfer.
  auto command_buffer = graphics::command_buffer{graphics::queue::type::compute, true};

  auto to_general = graphics::command_buffer::image_transition_data{};
  to_general.image = image.handle();
  to_general.src_stage_mask = graphics::to_vk_enum<VkPipelineStageFlags2>(graphics::pipeline_stage::none);
  to_general.src_access_mask = graphics::to_vk_enum<VkAccessFlags2>(graphics::access::none);
  to_general.dst_stage_mask = graphics::to_vk_enum<VkPipelineStageFlags2>(graphics::pipeline_stage::all_commands);
  to_general.dst_access_mask = graphics::to_vk_enum<VkAccessFlags2>(graphics::access::memory_read | graphics::access::memory_write);
  to_general.old_layout = graphics::image_layout::undefined;
  to_general.new_layout = graphics::image_layout::general;
  to_general.aspect_mask = image.aspect();
  command_buffer.transition_image_layout(to_general);

  command_buffer.submit_idle();

  bindless_table.write_sampled_image(sampled_index, image.view(), VK_IMAGE_LAYOUT_GENERAL);

  const auto storage_index = bindless_table.register_storage_image(image.view());

  // Descriptor writes are normally flushed once per frame, too late for a ComputeCommands.Submit right after this returns.
  bindless_table.flush_writes();

  auto record = std::make_shared<texture2d>(sampled_index);
  record->_storage_index = storage_index;

  const auto id = math::uuid::create();
  record->_id = id;

  const auto key = _texture_cache_key(id, format);

  {
    auto lock = std::lock_guard{_mutex};
    _textures.emplace(key, record);
    _images.emplace(sampled_index, handle);

    // Fully written already, so resident immediately; otherwise materials using it are never drawn.
    _resident_frame.emplace(sampled_index, 0u);
    ++_texture_epoch;
  }

  return texture2d_handle{record};
}

auto asset_residency::_create_render_texture_image(std::uint32_t width, std::uint32_t height, graphics::format format) -> std::pair<graphics::image_handle, std::uint32_t> {
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  auto& registry = graphics_module.resource_registry();
  auto& bindless_table = graphics_module.bindless_table();

  const auto index = bindless_table.reserve_sampled_image();

  // Written by blits from the views that render into it.
  const auto handle = registry.emplace<graphics::image>(graphics::image::create_info{
    .extent = math::vector3u{width, height, 1u},
    .format = format,
    .usage = graphics::image_usage::sampled | graphics::image_usage::transfer_destination,
    .mip_levels = 1u,
    .name = "Render Texture"
  });

  auto& image = registry.get<graphics::image>(handle);

  auto command_buffer = graphics::command_buffer{graphics::queue::type::graphics, true};

  auto to_transfer = graphics::command_buffer::image_transition_data{};
  to_transfer.image = image.handle();
  to_transfer.src_stage_mask = VK_PIPELINE_STAGE_2_NONE;
  to_transfer.src_access_mask = VK_ACCESS_2_NONE;
  to_transfer.dst_stage_mask = VK_PIPELINE_STAGE_2_CLEAR_BIT;
  to_transfer.dst_access_mask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
  to_transfer.old_layout = graphics::image_layout::undefined;
  to_transfer.new_layout = graphics::image_layout::transfer_destination_optimal;
  to_transfer.aspect_mask = image.aspect();
  to_transfer.layer_count = 1u;
  command_buffer.transition_image_layout(to_transfer);

  // Black until a camera first renders into it, so an on-demand camera's texture never shows garbage.
  const auto black = VkClearColorValue{.float32 = {0.0f, 0.0f, 0.0f, 1.0f}};
  const auto range = image.subresource_range();

  vkCmdClearColorImage(command_buffer.handle(), image.handle(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1u, &range);

  auto to_read = graphics::command_buffer::image_transition_data{};
  to_read.image = image.handle();
  to_read.src_stage_mask = VK_PIPELINE_STAGE_2_CLEAR_BIT;
  to_read.src_access_mask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
  to_read.dst_stage_mask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
  to_read.dst_access_mask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
  to_read.old_layout = graphics::image_layout::transfer_destination_optimal;
  to_read.new_layout = graphics::image_layout::shader_read_only_optimal;
  to_read.aspect_mask = image.aspect();
  to_read.layer_count = 1u;
  command_buffer.transition_image_layout(to_read);

  command_buffer.submit_idle();

  bindless_table.write_sampled_image(index, image.view());
  bindless_table.flush_writes();

  return {handle, index};
}

auto asset_residency::_add_render_texture(const math::uuid& id, std::uint32_t width, std::uint32_t height, graphics::format format) -> texture2d_handle {
  const auto [image, index] = _create_render_texture_image(width, height, format);

  auto record = std::make_shared<texture2d>(index);
  record->_id = id;

  auto lock = std::lock_guard{_mutex};

  _textures.emplace(render_texture_cache_key(id), record);
  _images.emplace(index, image);

  // Cleared already, so resident immediately.
  _resident_frame.emplace(index, 0u);
  ++_texture_epoch;

  return texture2d_handle{record};
}

auto asset_residency::create_render_texture(std::uint32_t width, std::uint32_t height, graphics::format format) -> texture2d_handle {
  return _add_render_texture(math::uuid::create(), width, height, format);
}

auto asset_residency::resize_render_texture(const texture2d_handle& texture, std::uint32_t width, std::uint32_t height, graphics::format format) -> void {
  if (!texture.is_valid()) {
    return;
  }

  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  const auto frame_index = graphics_module.frame_context().frame_index();

  const auto [image, index] = _create_render_texture_image(width, height, format);

  auto lock = std::lock_guard{_mutex};

  const auto entry = std::ranges::find_if(_textures, [&texture](const auto& candidate) { return candidate.second.get() == texture.get(); });

  if (entry == _textures.end()) {
    graphics_module.resource_registry().retire(image, frame_index);
    graphics_module.bindless_table().unregister_sampled_image(index);
    return;
  }

  _images.emplace(index, image);
  _resident_frame.emplace(index, 0u);

  // A resize still waiting to take over is replaced, so the original index is discarded exactly once.
  const auto pending = std::ranges::find_if(_texture_swaps, [&texture](const auto& swap) { return swap.record.get() == texture.get(); });

  if (pending != _texture_swaps.end()) {
    _discard_texture_index(lock, pending->new_index, frame_index);
    pending->new_index = index;
    pending->ready_value = frame_index;
    return;
  }

  _texture_swaps.push_back(pending_texture_swap{entry->second, texture->index(), index, frame_index});
}

auto asset_residency::release_texture(const texture2d_handle& texture) -> void {
  if (!texture.is_valid()) {
    return;
  }

  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();
  auto& bindless_table = graphics_module.bindless_table();
  auto& registry = graphics_module.resource_registry();

  auto lock = std::lock_guard{_mutex};

  const auto image_entry = _images.find(texture->index());

  if (image_entry != _images.end()) {
    registry.retire(image_entry->second, graphics_module.frame_context().frame_index());
    _images.erase(image_entry);
  }

  // The sampled index is recycled, and emplace never overwrites, so a stale entry would mark the next texture resident too early.
  _resident_frame.erase(texture->index());
  ++_texture_epoch;

  // A reimport still waiting to swap in owns an index and image of its own.
  std::erase_if(_texture_swaps, [&](const auto& swap) {
    if (swap.record.get() != texture.get()) {
      return false;
    }

    _discard_texture_index(lock, swap.new_index, graphics_module.frame_context().frame_index());
    return true;
  });

  bindless_table.unregister_sampled_image(texture->index());

  if (texture->storage_index() != texture2d::invalid_index) {
    bindless_table.unregister_storage_image(texture->storage_index());
  }

  for (auto entry = _textures.begin(); entry != _textures.end(); ++entry) {
    if (entry->second.get() == texture.get()) {
      _textures.erase(entry);
      break;
    }
  }
}

auto asset_residency::find_texture(const math::uuid& id) const -> texture2d_handle {
  auto lock = std::lock_guard{_mutex};

  // The record's own handle first (what scripts hold), then any record of that asset.
  for (const auto& [key, record] : _textures) {
    if (record->handle() == id) {
      return texture2d_handle{record};
    }
  }

  for (const auto& [key, record] : _textures) {
    if (record->id() == id) {
      return texture2d_handle{record};
    }
  }

  return texture2d_handle{};
}

auto asset_residency::create_texture2d_array(std::span<const texture2d_handle> layers, const math::vector2u& size) -> texture2d_array_handle {
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();
  auto& registry = graphics_module.resource_registry();
  auto& bindless_table = graphics_module.bindless_table();

  if (layers.empty()) {
    utility::logger<"assets">::error("create_texture2d_array: no layers");
    return texture2d_array_handle{};
  }

  auto images = std::vector<graphics::image_handle>{};
  images.reserve(layers.size());

  auto format = graphics::format::undefined;
  auto mip_levels = 0u;

  for (auto i = std::size_t{0u}; i < layers.size(); ++i) {
    const auto& layer = layers[i];

    if (!layer.is_valid()) {
      utility::logger<"assets">::error("create_texture2d_array: layer {} is not a valid texture", i);
      return texture2d_array_handle{};
    }

    if (!is_resident(layer)) {
      utility::logger<"assets">::error("create_texture2d_array: layer {} is not resident yet", i);
      return texture2d_array_handle{};
    }

    const auto handle = image_handle_for(layer);

    if (!handle.is_valid()) {
      utility::logger<"assets">::error("create_texture2d_array: layer {} has no image", i);
      return texture2d_array_handle{};
    }

    const auto& image = registry.get<graphics::image>(handle);

    if (image.extent().x() != size.x() || image.extent().y() != size.y()) {
      utility::logger<"assets">::error("create_texture2d_array: layer {} is {}x{}, the array {}x{}", i, image.extent().x(), image.extent().y(), size.x(), size.y());
      return texture2d_array_handle{};
    }

    if (i == 0u) {
      format = image.format();
      mip_levels = image.mip_levels();
    } else if (image.format() != format || image.mip_levels() != mip_levels) {
      utility::logger<"assets">::error("create_texture2d_array: layer {} differs from layer 0 in format or mip count (load every layer with the same format)", i);
      return texture2d_array_handle{};
    }

    images.push_back(handle);
  }

  const auto image = registry.emplace<graphics::image>(graphics::image::create_info{
    .extent = math::vector3u{size.x(), size.y(), 1u},
    .format = format,
    .usage = graphics::image_usage::transfer_destination | graphics::image_usage::sampled,
    .mip_levels = mip_levels,
    .array_layers = static_cast<std::uint32_t>(layers.size()),
    .view_type = graphics::image_view_type::two_dimensional_array,
    .name = "Texture Array"
  });

  auto record = std::make_shared<texture2d_array>();
  record->_bindless_index = bindless_table.reserve_sampled_array();
  record->_layer_count = static_cast<std::uint32_t>(layers.size());
  record->_size = size;
  record->_id = math::uuid::create();

  auto lock = std::lock_guard{_mutex};

  _texture_arrays.emplace(record->_id, record);
  _pending_arrays.push_back(pending_array_upload{record, image, std::move(images)});

  return texture2d_array_handle{record};
}

auto asset_residency::find_texture2d_array(const math::uuid& id) const -> texture2d_array_handle {
  auto lock = std::lock_guard{_mutex};

  const auto entry = _texture_arrays.find(id);

  return entry != _texture_arrays.end() ? texture2d_array_handle{entry->second} : texture2d_array_handle{};
}

auto asset_residency::release_texture2d_array(const texture2d_array_handle& array) -> void {
  if (!array.is_valid()) {
    return;
  }

  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();
  auto& registry = graphics_module.resource_registry();
  const auto frame_index = graphics_module.frame_context().frame_index();

  auto lock = std::lock_guard{_mutex};

  if (const auto entry = _array_images.find(array->index()); entry != _array_images.end()) {
    registry.retire(entry->second, frame_index);
    _array_images.erase(entry);
  }

  // Not uploaded yet: drop the queued copy, and its image with it.
  for (auto pending = _pending_arrays.begin(); pending != _pending_arrays.end(); ++pending) {
    if (pending->record.get() == array.get()) {
      registry.retire(pending->image, frame_index);
      _pending_arrays.erase(pending);
      break;
    }
  }

  _array_resident_frame.erase(array->index());
  ++_texture_epoch;
  graphics_module.bindless_table().unregister_sampled_array(array->index());
  _texture_arrays.erase(array->id());
}

auto asset_residency::image_handle_for(const texture2d_handle& texture) const -> graphics::image_handle {
  if (!texture.is_valid()) {
    return graphics::image_handle{};
  }

  auto lock = std::lock_guard{_mutex};

  const auto entry = _images.find(texture->index());

  return entry != _images.end() ? entry->second : graphics::image_handle{};
}

auto asset_residency::load_font(const math::uuid& id) -> font_handle {
  {
    auto lock = std::lock_guard{_mutex};

    if (const auto entry = _fonts.find(id); entry != _fonts.end()) {
      return font_handle{entry->second};
    }
  }

  const auto source = _manifest.path_of(id);

  if (source.empty()) {
    utility::logger<"assets">::warn("Unknown font uuid {}", id);
    return font_handle{};
  }

  const auto cooked = _manifest.cooked_path(id, ".sbxfnt");
  const auto needs_cook = _manifest.is_cooked_stale(id, source, cooked, font_cook_version);

  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  auto& bindless_table = graphics_module.bindless_table();

  const auto index = bindless_table.reserve_sampled_image();

  auto record = std::make_shared<font>();
  record->_atlas = texture2d_handle{std::make_shared<texture2d>(index)};
  record->_id = id;

  {
    auto lock = std::lock_guard{_mutex};
    _fonts.emplace(id, record);
  }

  _loader.submit(asset_loader::font_request{id, typed_import_settings<font_import_settings>(_manifest, id), source, cooked, needs_cook});

  return font_handle{record};
}

auto asset_residency::load_font(const std::filesystem::path& path) -> font_handle {
  const auto& project = core::engine::project();

  const auto assets_directory = project.assets_directory();

  return load_font(_manifest.import(assets_directory / path));
}

auto asset_residency::load_audio_clip(const math::uuid& id) -> audio_clip_handle {
  {
    auto lock = std::lock_guard{_mutex};

    if (const auto entry = _audio_clips.find(id); entry != _audio_clips.end()) {
      return audio_clip_handle{entry->second};
    }
  }

  const auto source = _manifest.path_of(id);

  if (source.empty()) {
    utility::logger<"assets">::warn("Unknown audio clip uuid {}", id);
    return audio_clip_handle{};
  }

  const auto cooked = _manifest.cooked_path(id, ".sbxaud");
  const auto needs_cook = _manifest.is_cooked_stale(id, source, cooked, audio_clip_cook_version);

  auto record = std::make_shared<audio_clip>();
  record->_id = id;

  {
    auto lock = std::lock_guard{_mutex};
    _audio_clips.emplace(id, record);
  }

  _loader.submit(asset_loader::audio_clip_request{id, typed_import_settings<audio_clip_import_settings>(_manifest, id), source, cooked, needs_cook});

  return audio_clip_handle{record};
}

auto asset_residency::load_audio_clip(const std::filesystem::path& path) -> audio_clip_handle {
  const auto& project = core::engine::project();

  const auto assets_directory = project.assets_directory();

  return load_audio_clip(_manifest.import(assets_directory / path));
}

auto asset_residency::load_mesh(const math::uuid& id) -> mesh_handle {
  return _submit_mesh(id, false);
}

auto asset_residency::_submit_mesh(const math::uuid& id, bool force_recook) -> mesh_handle {
  if (!force_recook) {
    auto lock = std::lock_guard{_mutex};

    if (const auto entry = _meshes.find(id); entry != _meshes.end()) {
      return mesh_handle{entry->second};
    }
  }

  if (const auto kind = primitive_mesh_kind_of(id); kind.has_value()) {
    ensure_primitive_mesh_cooked(*kind);

    const auto cooked = asset_cooker::cooked_path(id, ".sbxmsh");

    auto record = std::make_shared<mesh>();
    record->_id = id;

    {
      auto lock = std::lock_guard{_mutex};
      _meshes.emplace(id, record);
    }

    _loader.submit(asset_loader::mesh_request{id, mesh_import_options{}, std::filesystem::path{}, cooked, false});

    return mesh_handle{record};
  }

  const auto source = _manifest.path_of(id);

  if (source.empty()) {
    utility::logger<"assets">::warn("Unknown mesh uuid {}", id);
    return mesh_handle{};
  }

  const auto cooked = _manifest.cooked_path(id, ".sbxmsh");

  // A part mesh is cooked with the rest of its model's parts, so it is stale when the model's parts are.
  const auto parts_of = _manifest.parent_of(id);

  auto needs_cook = false;

  if (parts_of == math::uuid::nil()) {
    needs_cook = force_recook || _manifest.is_cooked_stale(id, source, cooked, mesh_cooker_version);
  } else {
    const auto marker = _manifest.cooked_path(asset_cooker::derive_model_parts_uuid(parts_of), ".sbxprt");

    needs_cook = force_recook || _manifest.is_cooked_stale(asset_cooker::derive_model_parts_uuid(parts_of), source, marker, mesh_cooker_version) || (!core::engine::is_packaged() && !std::filesystem::exists(cooked));

    // The loader runs requests in order, so the first one cooks every part and the rest only read.
    if (needs_cook) {
      auto lock = std::lock_guard{_mutex};

      needs_cook = _parts_cook_pending.insert(parts_of).second;
    }
  }

  // On force_recook, reuse the existing record: emplace below would keep the old one and strand the new record.
  auto record = std::shared_ptr<mesh>{};

  {
    auto lock = std::lock_guard{_mutex};

    if (const auto entry = _meshes.find(id); entry != _meshes.end()) {
      record = entry->second;
    } else {
      record = std::make_shared<mesh>();
      record->_id = id;
      _meshes.emplace(id, record);
    }
  }

  _loader.submit(asset_loader::mesh_request{id, typed_import_settings<mesh_import_options>(_manifest, id), source, cooked, needs_cook, parts_of});

  return mesh_handle{record};
}

auto asset_residency::load_mesh(const std::filesystem::path& path) -> mesh_handle {
  const auto& project = core::engine::project();

  const auto assets_directory = project.assets_directory();

  return load_mesh(_manifest.import(assets_directory / path));
}

auto asset_residency::create_mesh(std::vector<vertex> vertices, std::vector<std::uint32_t> indices, std::vector<mesh::submesh> submeshes, const math::volume& bounds) -> mesh_handle {
  const auto vertex_count = static_cast<std::uint32_t>(vertices.size());

  auto record = std::make_shared<mesh>(std::move(submeshes), bounds, vertex_count);
  record->_id = math::uuid::create();

  {
    auto lock = std::lock_guard{_mutex};
    _pending_meshes.push_back(pending_mesh_upload{record, std::move(vertices), std::move(indices), {}});
  }

  return mesh_handle{record};
}

auto asset_residency::create_dynamic_mesh(std::span<const vertex> vertices, std::span<const std::uint32_t> indices, std::vector<mesh::submesh> submeshes, const math::volume& bounds) -> mesh_handle {
  const auto vertex_count = static_cast<std::uint32_t>(vertices.size());

  auto record = std::make_shared<mesh>(std::move(submeshes), bounds, vertex_count);
  record->_id = math::uuid::create();

  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();
  auto& registry = graphics_module.resource_registry();

  const auto vertex_buffer = registry.emplace<graphics::buffer>(graphics::buffer::create_info{
    .size = static_cast<graphics::buffer::size_type>(vertices.size_bytes()),
    .usage = graphics::buffer_usage::device_address,
    .memory = graphics::memory_usage::host_write,
    .name = "Dynamic Mesh Vertices"
  });

  const auto index_buffer = registry.emplace<graphics::buffer>(graphics::buffer::create_info{
    .size = static_cast<graphics::buffer::size_type>(indices.size_bytes()),
    .usage = graphics::buffer_usage::index,
    .memory = graphics::memory_usage::host_write,
    .name = "Dynamic Mesh Indices"
  });

  registry.get<graphics::buffer>(vertex_buffer).write(vertices);
  registry.get<graphics::buffer>(index_buffer).write(indices);

  const auto vertex_address = registry.get<graphics::buffer>(vertex_buffer).address();

  // 0 instead of the frame index: there is no transfer to wait for, so the mesh is resident immediately.
  record->_finalize(vertex_buffer, index_buffer, vertex_address, 0u);

  return mesh_handle{record};
}

auto asset_residency::release_mesh(const mesh_handle& mesh) -> void {
  if (!mesh.is_valid()) {
    return;
  }

  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  _retire_mesh_buffers(*mesh, graphics_module.frame_context().frame_index());
}

auto asset_residency::_retire_mesh_buffers(const mesh& record, std::uint64_t frame_index) -> void {
  if (!record.is_uploaded()) {
    return;
  }

  auto& registry = core::engine::get_module<graphics::graphics_module>().resource_registry();

  registry.retire(record._vertex_buffer, frame_index);
  registry.retire(record._index_buffer, frame_index);

  if (record._skin_vertex_buffer.is_valid()) {
    registry.retire(record._skin_vertex_buffer, frame_index);
  }
}

auto asset_residency::reimport(const math::uuid& id) -> void {
  const auto source = _manifest.path_of(id);

  if (source.empty()) {
    return;
  }

  // Every branch resubmits into the existing record, whose finalize updates it in place and bumps its generation.
  switch (asset_type_of(source)) {
    case asset_type::render_texture: {
      auto record = texture2d_handle{};

      {
        auto lock = std::lock_guard{_mutex};

        if (const auto entry = _textures.find(render_texture_cache_key(id)); entry != _textures.end()) {
          record = texture2d_handle{entry->second};
        }
      }

      if (record.is_valid()) {
        const auto settings = load_render_texture_settings(source);

        resize_render_texture(record, settings.width, settings.height, to_graphics_format(settings.format));
      }

      break;
    }
    case asset_type::texture: {
      const auto prefix = fmt::format("{}:", id.value());
      auto formats = std::vector<graphics::format>{};

      {
        auto lock = std::lock_guard{_mutex};

        for (const auto& [key, record] : _textures) {
          if (key.starts_with(prefix)) {
            formats.push_back(key.ends_with("#srgb") ? graphics::format::r8g8b8a8_srgb : graphics::format::r8g8b8a8_unorm);
          }
        }
      }

      const auto cooked = _manifest.cooked_path(id, ".sbxtex");

      for (const auto format : formats) {
        _loader.submit(asset_loader::texture_request{id, format, typed_import_settings<texture_import_settings>(_manifest, id), source, cooked, true});
      }

      break;
    }
    case asset_type::mesh: {
      auto is_loaded = false;

      {
        auto lock = std::lock_guard{_mutex};
        is_loaded = _meshes.contains(id);
      }

      if (is_loaded) {
        _submit_mesh(id, true);
      }

      // One cook rewrites every part; the first one's finalize reloads the rest.
      if (const auto parts = _loaded_parts_of(id); !parts.empty()) {
        _submit_mesh(parts.front(), true);
      }

      break;
    }
    case asset_type::font: {
      auto is_loaded = false;

      {
        auto lock = std::lock_guard{_mutex};
        is_loaded = _fonts.contains(id);
      }

      if (is_loaded) {
        _loader.submit(asset_loader::font_request{id, typed_import_settings<font_import_settings>(_manifest, id), source, _manifest.cooked_path(id, ".sbxfnt"), true});
      }

      break;
    }
    case asset_type::audio_clip: {
      auto is_loaded = false;

      {
        auto lock = std::lock_guard{_mutex};
        is_loaded = _audio_clips.contains(id);
      }

      if (is_loaded) {
        _loader.submit(asset_loader::audio_clip_request{id, typed_import_settings<audio_clip_import_settings>(_manifest, id), source, _manifest.cooked_path(id, ".sbxaud"), true});
      }

      break;
    }
    case asset_type::material: {
      auto lock = std::lock_guard{_mutex};

      if (_material_files.contains(id)) {
        _loader.submit(asset_loader::material_request{id, source});
      }

      break;
    }
    case asset_type::particle_effect: {
      auto lock = std::lock_guard{_mutex};

      if (_particle_effect_files.contains(id)) {
        _loader.submit(asset_loader::particle_effect_request{id, source});
      }

      break;
    }
    case asset_type::animation_graph: {
      auto lock = std::lock_guard{_mutex};

      if (_animation_graph_files.contains(id)) {
        _loader.submit(asset_loader::animation_graph_request{id, source});
      }

      break;
    }
    case asset_type::shader_graph: {
      auto lock = std::lock_guard{_mutex};

      if (_shader_graph_files.contains(id)) {
        _loader.submit(asset_loader::shader_graph_request{id, source});
      }

      break;
    }
    case asset_type::shader: {
      // The edited file itself if it's loaded, plus every loaded shader whose last reflection #included it, directly or not.
      auto error = std::error_code{};
      const auto canonical = std::filesystem::weakly_canonical(source, error);
      const auto edited = error ? source.lexically_normal() : canonical;

      auto lock = std::lock_guard{_mutex};

      for (const auto& [shader_id, record] : _shaders) {
        if (shader_id == id || record->_depends_on(edited)) {
          _loader.submit(asset_loader::shader_request{shader_id, record->path(), true});
        }
      }

      break;
    }
    default: {
      break;
    }
  }
}

auto asset_residency::load_skeleton(const math::uuid& id) -> skeleton_handle {
  if (id == math::uuid::nil()) {
    return skeleton_handle{};
  }

  {
    auto lock = std::lock_guard{_mutex};

    if (const auto entry = _skeletons.find(id); entry != _skeletons.end()) {
      return skeleton_handle{entry->second};
    }
  }

  auto record = std::make_shared<skeleton>();
  record->_id = id;

  {
    auto lock = std::lock_guard{_mutex};
    _skeletons.emplace(id, record);
  }

  _loader.submit(asset_loader::skeleton_request{id});

  return skeleton_handle{record};
}

auto asset_residency::load_animation_clip(const math::uuid& id) -> animation_clip_handle {
  if (id == math::uuid::nil()) {
    return animation_clip_handle{};
  }

  {
    auto lock = std::lock_guard{_mutex};

    if (const auto entry = _animation_clips.find(id); entry != _animation_clips.end()) {
      return animation_clip_handle{entry->second};
    }
  }

  auto record = std::make_shared<animation_clip>();
  record->_id = id;

  {
    auto lock = std::lock_guard{_mutex};
    _animation_clips.emplace(id, record);
  }

  _loader.submit(asset_loader::animation_clip_request{id});

  return animation_clip_handle{record};
}

auto asset_residency::load_material(const math::uuid& id) -> material_handle {
  _manifest.ensure_loaded();

  {
    auto lock = std::lock_guard{_mutex};
    if (const auto entry = _material_files.find(id); entry != _material_files.end()) {
      return material_handle{entry->second};
    }
  }

  // Only hand-authored materials have a `.material` path; materials cooked from a mesh import have none.
  const auto source_path = _manifest.path_of(id);

  auto record = std::make_shared<material>(material::create_info{});
  record->_id = id;

  auto handle = _register_material(record); // reserves the buffer index and queues an initial upload

  {
    auto lock = std::lock_guard{_mutex};
    _material_files.emplace(id, record);
  }

  _loader.submit(asset_loader::material_request{id, (source_path.extension() == ".material") ? source_path : std::filesystem::path{}});

  return handle;
}

auto asset_residency::load_material(const std::filesystem::path& path) -> material_handle {
  const auto& project = core::engine::project();

  const auto assets_directory = project.assets_directory();

  return load_material(_manifest.import(assets_directory / path));
}

auto asset_residency::create_material(const material::create_info& create_info) -> material_handle {
  return _register_material(std::make_shared<material>(create_info));
}

auto asset_residency::update_material(material_handle& material, const material::create_info& create_info) -> void {
  if (!material.is_valid()) {
    return;
  }

  material->_base_color_factor = create_info.base_color_factor;
  material->_emissive_factor = create_info.emissive_factor;
  material->_metallic_factor = create_info.metallic_factor;
  material->_roughness_factor = create_info.roughness_factor;
  material->_alpha = create_info.alpha;
  material->_shading = create_info.shading;
  material->_alpha_cutoff = create_info.alpha_cutoff;
  material->_is_double_sided = create_info.is_double_sided;
  material->_casts_shadow = create_info.casts_shadow;
  material->_receives_shadow = create_info.receives_shadow;
  material->_use_vertex_color = create_info.use_vertex_color;
  material->_flip_back_face_normals = create_info.flip_back_face_normals;
  material->_specular_strength = create_info.specular_strength;
  material->_uv1_slots = create_info.uv1_slots;
  material->_normal_scale = create_info.normal_scale;
  material->_occlusion_strength = create_info.occlusion_strength;
  material->_emissive_strength = create_info.emissive_strength;
  material->_ior = create_info.ior;
  material->_uv0_tiling = create_info.uv0_tiling;
  material->_uv0_offset = create_info.uv0_offset;
  material->_uv1_tiling = create_info.uv1_tiling;
  material->_uv1_offset = create_info.uv1_offset;
  material->_albedo = create_info.albedo;
  material->_normal = create_info.normal;
  material->_metallic_roughness = create_info.metallic_roughness;
  material->_occlusion = create_info.occlusion;
  material->_emissive = create_info.emissive;
  material->_shader = create_info.shader;
  material->_generic_params = create_info.generic_params;
  material->_generic_textures = create_info.generic_textures;
  material->_generic_texture_arrays = create_info.generic_texture_arrays;
  material->_name = create_info.name;

  // Its textures may have changed, so readiness is checked again.
  material->_resident_epoch.store(0u, std::memory_order_relaxed);

  material->_bump_generation();

  // _register_material only uploads at creation, so in-place edits must re-queue the upload.
  auto lock = std::lock_guard{_mutex};

  if (material->index() < _materials.size()) {
    _pending_materials.push_back(pending_material_upload{material->index(), _material_data_of(*material)});
  }
}

auto asset_residency::duplicate_material(const material_handle& source) -> material_handle {
  if (!source.is_valid()) {
    return material_handle{};
  }

  auto duplicated = _register_material(std::make_shared<material>(source->to_create_info()));

  const auto id = math::uuid::create();
  duplicated->_id = id;

  {
    auto lock = std::lock_guard{_mutex};
    _material_files[id] = duplicated.shared();
  }

  return duplicated;
}

auto asset_residency::save_material(material_handle& material, const std::filesystem::path& path) -> math::uuid {
  const auto& project = core::engine::project();

  const auto assets_directory = project.assets_directory();

  const auto resolved_path = assets_directory / path;

  if (!material.is_valid()) {
    utility::logger<"assets">::warn("Cannot save an invalid material to '{}'", resolved_path.generic_string());
    return math::uuid::nil();
  }

  const auto path_of = [this](const texture2d_handle& texture) -> std::optional<std::string> {
    if (!texture.is_valid()) {
      return std::nullopt;
    }

    const auto absolute = _manifest.path_of(texture->id());

    if (absolute.empty()) {
      return std::nullopt; // default/procedural texture (nil uuid): omit the slot
    }

    // Slots store the assets-relative path load_material passes to load_texture.
    return _manifest.relative(absolute).generic_string();
  };

  auto node = YAML::Node{};

  node["name"] = material->name();
  node["base_color_factor"] = material->base_color_factor();
  node["emissive_factor"] = material->emissive_factor();
  node["metallic_factor"] = material->metallic_factor();
  node["roughness_factor"] = material->roughness_factor();
  node["alpha_mode"] = (material->alpha() == alpha_mode::blend) ? "blend" : (material->alpha() == alpha_mode::mask) ? "mask" : "opaque";
  node["shading_model"] = (material->shading() == shading_model::unlit) ? "unlit" : (material->shading() == shading_model::custom) ? "custom" : "pbr";
  node["alpha_cutoff"] = material->alpha_cutoff();
  node["is_double_sided"] = material->is_double_sided();
  node["casts_shadow"] = material->casts_shadow();
  node["receives_shadow"] = material->receives_shadow();
  node["use_vertex_color"] = material->use_vertex_color();
  node["flip_back_face_normals"] = material->flip_back_face_normals();
  node["specular_strength"] = material->specular_strength();
  node["uv1_slots"]["albedo"] = material->uv1_slots().albedo;
  node["uv1_slots"]["normal"] = material->uv1_slots().normal;
  node["uv1_slots"]["metallic_roughness"] = material->uv1_slots().metallic_roughness;
  node["uv1_slots"]["occlusion"] = material->uv1_slots().occlusion;
  node["uv1_slots"]["emissive"] = material->uv1_slots().emissive;
  node["normal_scale"] = material->normal_scale();
  node["occlusion_strength"] = material->occlusion_strength();
  node["emissive_strength"] = material->emissive_strength();
  node["ior"] = material->ior();
  node["uv0_tiling"] = material->uv0_tiling();
  node["uv0_offset"] = material->uv0_offset();
  node["uv1_tiling"] = material->uv1_tiling();
  node["uv1_offset"] = material->uv1_offset();

  if (const auto slot = path_of(material->albedo())) {
    node["albedo"] = *slot;
  }

  if (const auto slot = path_of(material->normal())) {
    node["normal"] = *slot;
  }

  if (const auto slot = path_of(material->metallic_roughness())) {
    node["metallic_roughness"] = *slot;
  }

  if (const auto slot = path_of(material->occlusion())) {
    node["occlusion"] = *slot;
  }

  if (const auto slot = path_of(material->emissive())) {
    node["emissive"] = *slot;
  }

  auto shader_id = math::uuid::nil();

  if (const auto* graph = std::get_if<shader_graph_handle>(&material->shader()); graph != nullptr && graph->is_valid()) {
    shader_id = (*graph)->id();
  } else if (const auto* code = std::get_if<shader_handle>(&material->shader()); code != nullptr && code->is_valid()) {
    shader_id = (*code)->id();
  }

  if (const auto absolute = shader_id != math::uuid::nil() ? _manifest.path_of(shader_id) : std::filesystem::path{}; !absolute.empty()) {
    node["shader"] = _manifest.relative(absolute).generic_string();
  }

  auto generic_params_node = YAML::Node{YAML::NodeType::Sequence};

  for (const auto& value : material->generic_params()) {
    generic_params_node.push_back(value);
  }

  node["generic_params"] = generic_params_node;

  auto generic_textures_node = YAML::Node{YAML::NodeType::Sequence};
  auto generic_textures_linear_node = YAML::Node{YAML::NodeType::Sequence};
  auto any_linear = false;

  for (const auto& texture : material->generic_textures()) {
    generic_textures_node.push_back(path_of(texture).value_or(std::string{}));

    // A slot is linear iff its record is the one cached under the unorm key.
    auto linear = false;

    if (texture.is_valid()) {
      auto lock = std::lock_guard{_mutex};
      const auto entry = _textures.find(_texture_cache_key(texture->id(), graphics::format::r8g8b8a8_unorm));
      linear = entry != _textures.end() && entry->second.get() == texture.operator->();
    }

    generic_textures_linear_node.push_back(linear);
    any_linear |= linear;
  }

  node["generic_textures"] = generic_textures_node;

  // Only written when needed, so all-sRGB material files stay byte-identical on save.
  if (any_linear) {
    node["generic_textures_linear"] = generic_textures_linear_node;
  }

  if (!resolved_path.parent_path().empty()) {
    std::filesystem::create_directories(resolved_path.parent_path());
  }

  auto out = std::ofstream{resolved_path};
  out << node;

  const auto id = _manifest.import(resolved_path); // registers the file and creates its .meta

  // import() is idempotent, so this stamps the right id, including a created material's first save.
  material->_id = id;

  {
    // Cache it, or a later load_material(id) creates a second record for the same uuid that never sees edits made through this handle.
    auto lock = std::lock_guard{_mutex};
    _material_files[id] = material.shared();
  }

  utility::logger<"assets">::info("Saved material '{}'", resolved_path.generic_string());

  return id;
}

auto asset_residency::load_particle_effect(const math::uuid& id) -> particle_effect_handle {
  _manifest.ensure_loaded();

  {
    auto lock = std::lock_guard{_mutex};
    if (const auto entry = _particle_effect_files.find(id); entry != _particle_effect_files.end()) {
      return particle_effect_handle{entry->second};
    }
  }

  const auto source_path = _manifest.path_of(id);

  if (source_path.empty() || source_path.extension() != ".particle_effect") {
    utility::logger<"assets">::warn("Unknown particle_effect uuid {}", id);
    return particle_effect_handle{};
  }

  auto record = std::make_shared<particle_effect>();
  record->_id = id;

  {
    auto lock = std::lock_guard{_mutex};
    _particle_effect_files.emplace(id, record);
  }

  _loader.submit(asset_loader::particle_effect_request{id, source_path});

  return particle_effect_handle{record};
}

auto asset_residency::load_particle_effect(const std::filesystem::path& path) -> particle_effect_handle {
  const auto& project = core::engine::project();

  const auto assets_directory = project.assets_directory();

  return load_particle_effect(_manifest.import(assets_directory / path));
}

auto asset_residency::create_particle_effect(const particle_effect::create_info& create_info) -> particle_effect_handle {
  return particle_effect_handle{std::make_shared<particle_effect>(create_info)};
}

auto asset_residency::update_particle_effect(particle_effect_handle& effect, const particle_effect::create_info& create_info) -> void {
  if (!effect.is_valid()) {
    return;
  }

  effect->_emitters = create_info.emitters;
  effect->_name = create_info.name;
  effect->_bump_generation();
}

auto asset_residency::save_particle_effect(particle_effect_handle& effect, const std::filesystem::path& path) -> math::uuid {
  const auto& project = core::engine::project();

  const auto assets_directory = project.assets_directory();

  const auto resolved_path = assets_directory / path;

  if (!effect.is_valid()) {
    utility::logger<"assets">::warn("Cannot save an invalid particle_effect to '{}'", resolved_path.generic_string());
    return math::uuid::nil();
  }

  auto node = YAML::Node{};

  node["name"] = effect->name();

  auto emitters_node = YAML::Node{YAML::NodeType::Sequence};

  // nil uuid (no texture) omits the key.
  const auto texture_path_of = [this](const texture2d_handle& texture) -> std::optional<std::string> {
    if (!texture.is_valid()) {
      return std::nullopt;
    }

    const auto absolute = _manifest.path_of(texture->id());

    if (absolute.empty()) {
      return std::nullopt;
    }

    return _manifest.relative(absolute).generic_string();
  };

  const auto asset_path_of = [this](const auto& handle) -> std::optional<std::string> {
    if (!handle.is_valid()) {
      return std::nullopt;
    }

    const auto absolute = _manifest.path_of(handle->id());

    if (absolute.empty()) {
      return std::nullopt;
    }

    return _manifest.relative(absolute).generic_string();
  };

  const auto save_curve = [](const curve& value) -> YAML::Node {
    auto node = YAML::Node{YAML::NodeType::Sequence};

    for (const auto& key : value.keys) {
      auto key_node = YAML::Node{};
      key_node["time"] = key.time;
      key_node["value"] = key.value;
      node.push_back(key_node);
    }

    return node;
  };

  const auto save_gradient = [](const gradient& value) -> YAML::Node {
    auto node = YAML::Node{};

    auto color_keys_node = YAML::Node{YAML::NodeType::Sequence};

    for (const auto& key : value.color_keys) {
      auto key_node = YAML::Node{};
      key_node["time"] = key.time;
      key_node["color"] = key.color;
      color_keys_node.push_back(key_node);
    }

    node["color_keys"] = color_keys_node;

    auto alpha_keys_node = YAML::Node{YAML::NodeType::Sequence};

    for (const auto& key : value.alpha_keys) {
      auto key_node = YAML::Node{};
      key_node["time"] = key.time;
      key_node["alpha"] = key.alpha;
      alpha_keys_node.push_back(key_node);
    }

    node["alpha_keys"] = alpha_keys_node;

    return node;
  };

  for (const auto& emitter : effect->emitters()) {
    auto emitter_node = YAML::Node{};

    emitter_node["name"] = emitter.name;
    emitter_node["blend_mode"] = (emitter.blend_mode == emitter_blend_mode::alpha_blend) ? "alpha_blend" : "additive";
    emitter_node["simulation_mode"] = (emitter.simulation_mode == particle_simulation_mode::gpu) ? "gpu" : "cpu";
    emitter_node["emission_rate"] = emitter.emission_rate;
    emitter_node["burst_count"] = emitter.burst_count;
    emitter_node["shape"] = (emitter.shape == emitter_shape::sphere) ? "sphere" : (emitter.shape == emitter_shape::box) ? "box" : (emitter.shape == emitter_shape::cone) ? "cone" : "point";
    emitter_node["shape_extents"] = emitter.shape_extents;

    auto cone_node = YAML::Node{};
    cone_node["angle_degrees"] = emitter.cone.angle.to_degrees().value();
    cone_node["radius"] = emitter.cone.radius;
    cone_node["emit_from_volume"] = emitter.cone.emit_from_volume;
    emitter_node["cone"] = cone_node;

    emitter_node["velocity_min"] = emitter.velocity_min;
    emitter_node["velocity_max"] = emitter.velocity_max;
    emitter_node["lifetime_min"] = emitter.lifetime_min;
    emitter_node["lifetime_max"] = emitter.lifetime_max;
    emitter_node["start_color"] = emitter.start_color;
    emitter_node["end_color"] = emitter.end_color;
    emitter_node["color_over_lifetime"] = save_gradient(emitter.color_over_lifetime);
    emitter_node["size_min"] = emitter.size_min;
    emitter_node["size_max"] = emitter.size_max;
    emitter_node["size_over_lifetime"] = save_curve(emitter.size_over_lifetime);
    emitter_node["rotation_min"] = emitter.rotation_min;
    emitter_node["rotation_max"] = emitter.rotation_max;
    emitter_node["rotation_over_lifetime"] = save_curve(emitter.rotation_over_lifetime);

    auto velocity_curve_node = YAML::Node{};
    velocity_curve_node["x"] = save_curve(emitter.velocity_over_lifetime.x);
    velocity_curve_node["y"] = save_curve(emitter.velocity_over_lifetime.y);
    velocity_curve_node["z"] = save_curve(emitter.velocity_over_lifetime.z);
    emitter_node["velocity_over_lifetime"] = velocity_curve_node;

    emitter_node["force_over_lifetime_min"] = emitter.force_over_lifetime_min;
    emitter_node["force_over_lifetime_max"] = emitter.force_over_lifetime_max;

    emitter_node["gravity"] = emitter.gravity;
    emitter_node["drag"] = emitter.drag;

    if (const auto slot = texture_path_of(emitter.texture)) {
      emitter_node["texture"] = *slot;
    }

    emitter_node["render_mode"] = (emitter.render_mode == particle_render_mode::mesh) ? "mesh" : "billboard";

    if (const auto slot = asset_path_of(emitter.render_mesh)) {
      emitter_node["render_mesh"] = *slot;
    }

    if (const auto slot = asset_path_of(emitter.render_material)) {
      emitter_node["render_material"] = *slot;
    }

    auto collision_node = YAML::Node{};
    collision_node["mode"] = (emitter.collision.mode == particle_collision_mode::planes) ? "planes" : (emitter.collision.mode == particle_collision_mode::world) ? "world" : "none";
    collision_node["bounce"] = emitter.collision.bounce;
    collision_node["lifetime_loss"] = emitter.collision.lifetime_loss;
    collision_node["dampen"] = emitter.collision.dampen;
    collision_node["radius_scale"] = emitter.collision.radius_scale;
    collision_node["max_collisions_per_particle"] = emitter.collision.max_collisions_per_particle;

    auto planes_node = YAML::Node{YAML::NodeType::Sequence};

    for (const auto& plane : emitter.collision.planes) {
      auto plane_node = YAML::Node{};
      plane_node["normal"] = plane.normal;
      plane_node["distance"] = plane.distance;
      planes_node.push_back(plane_node);
    }

    collision_node["planes"] = planes_node;
    emitter_node["collision"] = collision_node;

    auto sub_emitters_node = YAML::Node{YAML::NodeType::Sequence};

    for (const auto& binding : emitter.sub_emitters) {
      auto binding_node = YAML::Node{};
      binding_node["event"] = (binding.event == sub_emitter_event::death) ? "death" : (binding.event == sub_emitter_event::collision) ? "collision" : "birth";

      if (const auto slot = asset_path_of(binding.effect)) {
        binding_node["effect"] = *slot;
      }

      binding_node["probability"] = binding.probability;
      binding_node["inherit_velocity"] = binding.inherit_velocity;
      sub_emitters_node.push_back(binding_node);
    }

    emitter_node["sub_emitters"] = sub_emitters_node;

    auto trail_node = YAML::Node{};
    trail_node["enabled"] = emitter.trail.enabled;
    trail_node["min_vertex_distance"] = emitter.trail.min_vertex_distance;
    trail_node["lifetime"] = emitter.trail.lifetime;
    trail_node["width"] = emitter.trail.width;
    trail_node["color_over_trail"] = save_gradient(emitter.trail.color_over_trail);
    trail_node["die_with_particle"] = emitter.trail.die_with_particle;
    emitter_node["trail"] = trail_node;

    emitters_node.push_back(emitter_node);
  }

  node["emitters"] = emitters_node;

  if (!resolved_path.parent_path().empty()) {
    std::filesystem::create_directories(resolved_path.parent_path());
  }

  auto out = std::ofstream{resolved_path};
  out << node;

  const auto id = _manifest.import(resolved_path);

  effect->_id = id;

  {
    // Cache it, or a later load_particle_effect(id) creates a second record for the same uuid.
    auto lock = std::lock_guard{_mutex};
    _particle_effect_files[id] = effect.shared();
  }

  utility::logger<"assets">::info("Saved particle_effect '{}'", resolved_path.generic_string());

  return id;
}

auto asset_residency::load_animation_graph(const math::uuid& id) -> animation_graph_handle {
  _manifest.ensure_loaded();

  {
    auto lock = std::lock_guard{_mutex};
    if (const auto entry = _animation_graph_files.find(id); entry != _animation_graph_files.end()) {
      return animation_graph_handle{entry->second};
    }
  }

  const auto source_path = _manifest.path_of(id);

  if (source_path.empty() || source_path.extension() != ".animation_graph") {
    utility::logger<"assets">::warn("Unknown animation_graph uuid {}", id);
    return animation_graph_handle{};
  }

  auto record = std::make_shared<animation_graph>();
  record->_id = id;

  {
    auto lock = std::lock_guard{_mutex};
    _animation_graph_files.emplace(id, record);
  }

  _loader.submit(asset_loader::animation_graph_request{id, source_path});

  return animation_graph_handle{record};
}

auto asset_residency::load_animation_graph(const std::filesystem::path& path) -> animation_graph_handle {
  const auto& project = core::engine::project();

  const auto assets_directory = project.assets_directory();

  return load_animation_graph(_manifest.import(assets_directory / path));
}

auto asset_residency::create_animation_graph(const animation_graph::create_info& create_info) -> animation_graph_handle {
  return animation_graph_handle{std::make_shared<animation_graph>(create_info)};
}

auto asset_residency::update_animation_graph(animation_graph_handle& graph, const animation_graph::create_info& create_info) -> void {
  if (!graph.is_valid()) {
    return;
  }

  graph->_name = create_info.name;
  graph->_parameters = create_info.parameters;
  graph->_layers = create_info.layers;
  graph->_bump_generation();
}

auto asset_residency::save_animation_graph(animation_graph_handle& graph, const std::filesystem::path& path) -> math::uuid {
  const auto& project = core::engine::project();

  const auto assets_directory = project.assets_directory();

  const auto resolved_path = assets_directory / path;

  if (!graph.is_valid()) {
    utility::logger<"assets">::warn("Cannot save an invalid animation_graph to '{}'", resolved_path.generic_string());
    return math::uuid::nil();
  }

  auto node = YAML::Node{};

  node["name"] = graph->name();

  auto parameters_node = YAML::Node{YAML::NodeType::Sequence};

  for (const auto& parameter : graph->parameters()) {
    auto parameter_node = save_animation_parameter_value(parameter.default_value);
    parameter_node["name"] = parameter.name;
    parameters_node.push_back(parameter_node);
  }

  node["parameters"] = parameters_node;

  auto layers_node = YAML::Node{YAML::NodeType::Sequence};

  for (const auto& layer : graph->layers()) {
    auto layer_node = YAML::Node{};

    layer_node["layer_name"] = layer.name;
    layer_node["entry_state_id"] = layer.entry_state_id;
    layer_node["weight"] = layer.weight;
    layer_node["blend_mode"] = layer.blend_mode == animation_layer_blend_mode::additive ? "additive" : "override";

    auto mask_node = YAML::Node{YAML::NodeType::Sequence};

    for (const auto& joint : layer.mask) {
      mask_node.push_back(joint);
    }

    layer_node["mask"] = mask_node;

    auto states_node = YAML::Node{YAML::NodeType::Sequence};

    for (const auto& state : layer.states) {
      auto state_node = YAML::Node{};

      state_node["id"] = state.id;
      state_node["name"] = state.name;
      state_node["motion"] = save_animation_motion(state.motion);
      state_node["speed"] = state.speed;
      state_node["speed_parameter"] = state.speed_parameter;
      state_node["loop"] = state.loop;

      auto position_node = YAML::Node{};
      position_node["x"] = state.editor_position.x();
      position_node["y"] = state.editor_position.y();
      state_node["editor_position"] = position_node;

      states_node.push_back(state_node);
    }

    layer_node["states"] = states_node;

    auto transitions_node = YAML::Node{YAML::NodeType::Sequence};

    for (const auto& transition : layer.transitions) {
      auto transition_node = YAML::Node{};

      if (transition.from_state) {
        transition_node["from_state"] = *transition.from_state;
      }

      transition_node["to_state"] = transition.to_state;
      transition_node["duration"] = transition.duration;
      transition_node["has_exit_time"] = transition.has_exit_time;
      transition_node["exit_time"] = transition.exit_time.value();

      auto conditions_node = YAML::Node{YAML::NodeType::Sequence};

      for (const auto& condition : transition.conditions) {
        auto condition_node = save_animation_parameter_value(condition.expected);
        condition_node["parameter_name"] = condition.parameter_name;
        condition_node["comparator"] = save_animation_condition_comparator(condition.comparator);
        conditions_node.push_back(condition_node);
      }

      transition_node["conditions"] = conditions_node;

      transitions_node.push_back(transition_node);
    }

    layer_node["transitions"] = transitions_node;

    layers_node.push_back(layer_node);
  }

  node["layers"] = layers_node;

  if (!resolved_path.parent_path().empty()) {
    std::filesystem::create_directories(resolved_path.parent_path());
  }

  auto out = std::ofstream{resolved_path};
  out << node;

  const auto id = _manifest.import(resolved_path);

  graph->_id = id;

  {
    // Cache it, or a later load_animation_graph(id) creates a second record for the same uuid.
    auto lock = std::lock_guard{_mutex};
    _animation_graph_files[id] = graph.shared();
  }

  utility::logger<"assets">::info("Saved animation_graph '{}'", resolved_path.generic_string());

  return id;
}

auto asset_residency::load_shader_graph(const math::uuid& id) -> shader_graph_handle {
  _manifest.ensure_loaded();

  {
    auto lock = std::lock_guard{_mutex};
    if (const auto entry = _shader_graph_files.find(id); entry != _shader_graph_files.end()) {
      return shader_graph_handle{entry->second};
    }
  }

  const auto source_path = _manifest.path_of(id);

  if (source_path.empty() || source_path.extension() != ".shadergraph") {
    utility::logger<"assets">::warn("Unknown shader_graph uuid {}", id);
    return shader_graph_handle{};
  }

  auto record = std::make_shared<shader_graph>();
  record->_id = id;

  {
    auto lock = std::lock_guard{_mutex};
    _shader_graph_files.emplace(id, record);
  }

  _loader.submit(asset_loader::shader_graph_request{id, source_path});

  return shader_graph_handle{record};
}

auto asset_residency::load_shader_graph(const std::filesystem::path& path) -> shader_graph_handle {
  const auto& project = core::engine::project();

  const auto assets_directory = project.assets_directory();

  return load_shader_graph(_manifest.import(assets_directory / path));
}

auto asset_residency::load_shader(const math::uuid& id, bool wait) -> shader_handle {
  if (id == math::uuid::nil()) {
    return shader_handle{};
  }

  auto existing = std::shared_ptr<shader>{};

  {
    auto lock = std::lock_guard{_mutex};

    if (const auto entry = _shaders.find(id); entry != _shaders.end()) {
      existing = entry->second;
    }
  }

  if (existing) {
    // Requested before its reflection came back: do it now; the loader's result is dropped (see asset_loader::shader_request).
    if (wait && !existing->is_loaded()) {
      _apply_shader_reflection(*existing, reflect_shader(existing->path()));
    }

    return shader_handle{existing};
  }

  const auto source = _manifest.path_of(id);

  if (source.empty()) {
    utility::logger<"assets">::warn("Unknown shader uuid {}", id);
    return shader_handle{};
  }

  auto record = std::make_shared<shader>();
  record->_id = id;
  record->_path = source;

  {
    auto lock = std::lock_guard{_mutex};
    _shaders.emplace(id, record);
  }

  if (wait) {
    _apply_shader_reflection(*record, reflect_shader(source));
  } else {
    _loader.submit(asset_loader::shader_request{id, source, false});
  }

  return shader_handle{record};
}

auto asset_residency::load_shader(const std::filesystem::path& path, bool wait) -> shader_handle {
  const auto& project = core::engine::project();

  const auto assets_directory = project.assets_directory();

  return load_shader(_manifest.import(assets_directory / path), wait);
}

auto asset_residency::_impostor_shader() -> shader_handle {
  if (!_impostor_shader_record) {
    auto record = std::make_shared<shader>();

    // The native path, not the engine:// one: a std::filesystem::path collapses the double slash, and the shader cache takes native paths as they are.
    record->_path = core::engine::get_module<filesystem::filesystem_module>().native_path_of(std::string{"engine://shaders/material/impostor.slang"});

    _apply_shader_reflection(*record, reflect_shader(record->_path));

    // Its depth stages clip on the same coverage as its color stage, from the same placement.
    record->_depth_clips_like_color = true;

    _impostor_shader_record = std::move(record);
  }

  return shader_handle{_impostor_shader_record};
}

// The mesh's impostor material with the given atlases in place of its own.
auto impostor_variant_info(const material_handle& impostor, const texture2d_handle& color, const texture2d_handle& normal) -> material::create_info {
  auto info = impostor->to_create_info();

  if (color.is_valid()) {
    info.generic_textures[0] = color;
  }

  if (normal.is_valid()) {
    info.generic_textures[1] = normal;
  }

  return info;
}

auto asset_residency::impostor_material(mesh_handle mesh, const texture2d_handle& color, const texture2d_handle& normal) -> material_handle {
  if (!mesh.is_valid() || !mesh->_impostor_material.is_valid()) {
    return material_handle{};
  }

  if (!color.is_valid() && !normal.is_valid()) {
    return mesh->_impostor_material;
  }

  for (const auto& variant : mesh->_impostor_variants) {
    if (variant.color.get() == color.get() && variant.normal.get() == normal.get()) {
      return variant.material;
    }
  }

  auto material = create_material(impostor_variant_info(mesh->_impostor_material, color, normal));

  mesh->_impostor_variants.emplace_back(color, normal, material);

  return material;
}

auto asset_residency::_apply_impostor(mesh& record, const mesh_import_options* options) -> void {
  const auto has_impostor = options != nullptr && options->impostor_color_atlas != math::uuid::nil() && options->impostor_normal_atlas != math::uuid::nil();

  // The billboard's outline: a triangle fan over the fitted hull, in the plane mesh's axes (the shader reads the corner from position.xz * 2).
  // Rebuilt only when the points changed, since a mesh created here is never freed on its own.
  const auto hull = has_impostor && options->impostor_hull.size() >= 3u ? options->impostor_hull : std::vector<math::vector2>{};

  const auto same_hull = std::ranges::equal(hull, record._impostor_hull_points, [](const math::vector2& lhs, const math::vector2& rhs) { return lhs.x() == rhs.x() && lhs.y() == rhs.y(); });

  if (!same_hull) {
    if (record._impostor_hull_mesh.is_valid()) {
      release_mesh(record._impostor_hull_mesh);
      record._impostor_hull_mesh = asset_handle<mesh>{};
    }

    if (!hull.empty()) {
      auto vertices = std::vector<vertex>{};
      vertices.reserve(hull.size());

      for (const auto& point : hull) {
        auto corner = vertex{};
        corner.position = math::vector3{point.x() * 0.5f, 0.0f, point.y() * 0.5f};
        corner.normal = math::vector3{0.0f, 1.0f, 0.0f};
        corner.uv0 = math::vector2{point.x() * 0.5f + 0.5f, point.y() * 0.5f + 0.5f};
        corner.tangent = math::vector4{1.0f, 0.0f, 0.0f, 1.0f};

        vertices.push_back(corner);
      }

      auto indices = std::vector<std::uint32_t>{};

      for (auto index = std::uint32_t{1u}; index + 1u < hull.size(); ++index) {
        indices.push_back(0u);
        indices.push_back(index);
        indices.push_back(index + 1u);
      }

      const auto bounds = math::volume{math::vector3{-0.5f, 0.0f, -0.5f}, math::vector3{0.5f, 0.0f, 0.5f}};

      auto submeshes = std::vector<mesh::submesh>{};
      submeshes.push_back(mesh::submesh{0u, static_cast<std::uint32_t>(indices.size()), bounds, material_handle{}});

      record._impostor_hull_mesh = create_mesh(std::move(vertices), std::move(indices), std::move(submeshes), bounds);
    }

    record._impostor_hull_points = hull;
  }

  if (!has_impostor) {
    record._impostor_material = material_handle{};
    return;
  }

  auto info = material::create_info{};
  info.shading = shading_model::custom;
  info.is_double_sided = true;
  info.flip_back_face_normals = false;
  info.specular_strength = 0.0f;
  info.shader = _impostor_shader();
  info.generic_textures[0] = load_texture(options->impostor_color_atlas, graphics::format::r8g8b8a8_srgb);
  info.generic_textures[1] = load_texture(options->impostor_normal_atlas, graphics::format::r8g8b8a8_unorm);

  // The shader's properties: centre height, radius, roughness, albedo scale.
  info.generic_params[0] = math::vector4{options->impostor_centre_height, std::max(options->impostor_radius, 0.001f), std::clamp(options->impostor_roughness, 0.0f, 1.0f), options->impostor_albedo_scale};

  if (record._impostor_material.is_valid()) {
    update_material(record._impostor_material, info);
  } else {
    record._impostor_material = create_material(info);
  }

  for (auto& variant : record._impostor_variants) {
    update_material(variant.material, impostor_variant_info(record._impostor_material, variant.color, variant.normal));
  }
}

auto asset_residency::_finalize_shader(asset_loader::shader_result& result) -> void {
  auto record = std::shared_ptr<shader>{};

  {
    auto lock = std::lock_guard{_mutex};

    if (const auto entry = _shaders.find(result.request.id); entry != _shaders.end()) {
      record = entry->second;
    }
  }

  if (!record || (!result.request.is_reload && record->is_loaded())) {
    return;
  }

  _apply_shader_reflection(*record, std::move(result.data));
}

auto asset_residency::_apply_shader_reflection(shader& record, shader_reflection_result data) -> void {
  record._dependencies = std::move(data.dependencies);
  record._finalize_content(data.kind, data.has_depth_entry_points, std::move(data.properties), std::move(data.material_loader), std::move(data.error));
}

auto asset_residency::create_shader_graph(const shader_graph::create_info& create_info) -> shader_graph_handle {
  return shader_graph_handle{std::make_shared<shader_graph>(create_info)};
}

auto asset_residency::update_shader_graph_data(shader_graph_handle& graph, const shader_graph::create_info& create_info) -> void {
  if (!graph.is_valid()) {
    return;
  }

  graph->_name = create_info.name;
  graph->_properties = create_info.properties;
  graph->_nodes = create_info.nodes;
  graph->_edges = create_info.edges;

  // Materials using the graph fill its inline Sample Texture slots at upload (see _material_data_of), so they re-upload with every change.
  auto lock = std::lock_guard{_mutex};

  for (const auto& record : _materials) {
    if (record && record->shader_graph().get() == graph.get()) {
      _pending_materials.push_back(pending_material_upload{record->index(), _material_data_of(*record)});
    }
  }
}

auto asset_residency::update_shader_graph(shader_graph_handle& graph, const shader_graph::create_info& create_info) -> void {
  if (!graph.is_valid()) {
    return;
  }

  update_shader_graph_data(graph, create_info);
  graph->_bump_generation();

  // The caches never invalidate; the generation-suffixed output path is what makes a re-cook take effect, so bump before cooking.
  auto info = shader_graph::create_info{};
  info.name = graph->name();
  info.properties = graph->properties();
  info.nodes = graph->nodes();
  info.edges = graph->edges();

  if (!asset_cooker::cook_shader_graph(graph->id(), graph->generation(), info)) {
    utility::logger<"assets">::warn("shader_graph {} failed to cook -- see the warning above for why", graph->id());
  }
}

auto asset_residency::update_shader_graph_node_position(shader_graph_handle& graph, std::uint32_t node_id, math::vector2 position) -> void {
  if (!graph.is_valid()) {
    return;
  }

  const auto entry = std::ranges::find(graph->_nodes, node_id, &shader_graph_node::id);

  if (entry == graph->_nodes.end()) {
    return;
  }

  entry->editor_position = position;
}

auto asset_residency::save_shader_graph(shader_graph_handle& graph, const std::filesystem::path& path) -> math::uuid {
  const auto& project = core::engine::project();

  const auto assets_directory = project.assets_directory();

  const auto resolved_path = assets_directory / path;

  if (!graph.is_valid()) {
    utility::logger<"assets">::warn("Cannot save an invalid shader_graph to '{}'", resolved_path.generic_string());
    return math::uuid::nil();
  }

  const auto path_of = [this](const texture2d_handle& texture) -> std::optional<std::string> {
    if (!texture.is_valid()) {
      return std::nullopt;
    }

    const auto absolute = _manifest.path_of(texture->id());

    if (absolute.empty()) {
      return std::nullopt;
    }

    return _manifest.relative(absolute).generic_string();
  };

  auto node = YAML::Node{};

  node["name"] = graph->name();

  auto nodes_node = YAML::Node{YAML::NodeType::Sequence};

  for (const auto& graph_node : graph->nodes()) {
    auto node_yaml = YAML::Node{};

    node_yaml["id"] = graph_node.id;
    node_yaml["type"] = shader_node_type_to_string(graph_node.type);
    node_yaml["position"] = graph_node.editor_position;
    node_yaml["name"] = graph_node.name;
    node_yaml["preview"] = graph_node.preview;

    if (graph_node.type == shader_node_type::property) {
      node_yaml["property"] = graph_node.property_id;
    }

    if (const auto* value = std::get_if<std::float_t>(&graph_node.value)) {
      node_yaml["value"] = *value;
    } else if (const auto* value = std::get_if<math::vector2>(&graph_node.value)) {
      node_yaml["value"] = *value;
    } else if (const auto* value = std::get_if<math::vector3>(&graph_node.value)) {
      node_yaml["value"] = *value;
    } else if (const auto* value = std::get_if<math::vector4>(&graph_node.value)) {
      node_yaml["value"] = *value;
    } else if (const auto* value = std::get_if<math::color>(&graph_node.value)) {
      node_yaml["value"] = *value;
    } else if (const auto* value = std::get_if<texture2d_handle>(&graph_node.value)) {
      if (const auto slot = path_of(*value)) {
        node_yaml["texture"] = *slot;
      }
    } else if (const auto* value = std::get_if<std::string>(&graph_node.value)) {
      if (graph_node.type == shader_node_type::scene_depth || graph_node.type == shader_node_type::screen_position) {
        node_yaml["mode"] = *value;
      } else {
        node_yaml["pattern"] = *value; // Swizzle's pattern is also a plain string
      }
    }

    nodes_node.push_back(node_yaml);
  }

  node["nodes"] = nodes_node;

  // Always written, even empty: a file without the key is treated as pre-property and migrated.
  auto properties_node = YAML::Node{YAML::NodeType::Sequence};

  for (const auto& property : graph->properties()) {
    auto property_yaml = YAML::Node{};

    property_yaml["id"] = property.id;
    property_yaml["name"] = property.name;
    property_yaml["reference"] = property.reference;
    property_yaml["type"] = shader_property_type_to_string(property.type);
    property_yaml["exposed"] = property.exposed;
    property_yaml[property.type == shader_property_type::texture_value ? "slot" : "offset"] = property.slot;

    if (property.type == shader_property_type::texture_value) {
      property_yaml["linear"] = property.is_linear;

      if (const auto* texture = std::get_if<texture2d_handle>(&property.value)) {
        if (const auto path = path_of(*texture)) {
          property_yaml["texture"] = *path;
        }
      }
    } else if (const auto* value = std::get_if<std::float_t>(&property.value)) {
      property_yaml["value"] = *value;
      property_yaml["slider"] = property.float_mode == shader_property_float_mode::slider;
      property_yaml["range"] = property.slider_range;
    } else if (const auto* value = std::get_if<math::vector2>(&property.value)) {
      property_yaml["value"] = *value;
    } else if (const auto* value = std::get_if<math::vector3>(&property.value)) {
      property_yaml["value"] = *value;
    } else if (const auto* value = std::get_if<math::vector4>(&property.value)) {
      property_yaml["value"] = *value;
    } else if (const auto* value = std::get_if<math::color>(&property.value)) {
      property_yaml["value"] = *value;
      property_yaml["hdr"] = property.is_hdr;
    }

    properties_node.push_back(property_yaml);
  }

  node["properties"] = properties_node;

  auto edges_node = YAML::Node{YAML::NodeType::Sequence};

  for (const auto& edge : graph->edges()) {
    auto edge_yaml = YAML::Node{};

    edge_yaml["from_node"] = edge.from_node;
    edge_yaml["from_pin"] = edge.from_pin;
    edge_yaml["to_node"] = edge.to_node;
    edge_yaml["to_pin"] = edge.to_pin;

    edges_node.push_back(edge_yaml);
  }

  node["edges"] = edges_node;

  if (!resolved_path.parent_path().empty()) {
    std::filesystem::create_directories(resolved_path.parent_path());
  }

  auto out = std::ofstream{resolved_path};
  out << node;

  const auto id = _manifest.import(resolved_path);

  graph->_id = id;

  {
    auto lock = std::lock_guard{_mutex};
    _shader_graph_files[id] = graph.shared();
  }

  auto info = shader_graph::create_info{};
  info.name = graph->name();
  info.properties = graph->properties();
  info.nodes = graph->nodes();
  info.edges = graph->edges();

  // Live edits don't re-cook, so saving is where the change starts taking effect.
  update_shader_graph(graph, info);

  utility::logger<"assets">::info("Saved shader_graph '{}'", resolved_path.generic_string());

  return id;
}

auto asset_residency::load_environment_map(const math::uuid& id) -> environment_map_handle {
  auto timer = utility::scoped_timer{[&id](const units::seconds& elapsed) {
    utility::logger<"assets">::info("Loaded environment map {} in {}", id, units::milliseconds{elapsed});
  }};

  {
    auto lock = std::lock_guard{_mutex};
    if (const auto entry = _environment_maps.find(id); entry != _environment_maps.end()) {
      return environment_map_handle{entry->second};
    }
  }

  const auto source = _manifest.path_of(id);

  if (source.empty()) {
    utility::logger<"assets">::warn("Unknown environment map uuid {}", id);
    return environment_map_handle{};
  }

  const auto cooked = _manifest.cooked_path(id, ".sbxenv");
  const auto needs_cook = _manifest.is_cooked_stale(id, source, cooked, environment_cook_version);

  auto did_cook = false;
  auto data = asset_cooker::resolve_environment(source, cooked, needs_cook, did_cook);

  if (did_cook) {
    _manifest.record_cook(id, environment_cook_version, source);
  }

  if (!data) {
    return environment_map_handle{};
  }

  auto record = std::make_shared<environment_map>();
  record->_id = id;

  // Blocks until the bake finishes, so the environment is usable when this returns. Main thread only.
  _ibl.bake_environment(*record, data->pixels, data->width, data->height);

  record->_bump_generation();

  {
    auto lock = std::lock_guard{_mutex};
    _environment_maps.emplace(id, record);
  }

  return environment_map_handle{record};
}

auto asset_residency::load_environment_map(const std::filesystem::path& path) -> environment_map_handle {
  const auto& project = core::engine::project();

  const auto assets_directory = project.assets_directory();

  return load_environment_map(_manifest.import(assets_directory / path));
}

auto asset_residency::drain_loader_results() -> void {
  _queue_font_pages();

  auto remaining = max_uploads_per_frame;

  auto textures = _loader.take_resolved_textures(remaining);
  remaining -= textures.size();

  for (auto& result : textures) {
    _finalize_texture(result);
  }

  if (remaining == 0u) {
    return;
  }

  auto meshes = _loader.take_resolved_meshes(remaining);
  remaining -= meshes.size();

  for (auto& result : meshes) {
    _finalize_mesh(result);
  }

  if (remaining == 0u) {
    return;
  }

  auto fonts = _loader.take_resolved_fonts(remaining);
  remaining -= fonts.size();

  for (auto& result : fonts) {
    _finalize_font(result);
  }

  if (remaining == 0u) {
    return;
  }

  auto audio_clips = _loader.take_resolved_audio_clips(remaining);
  remaining -= audio_clips.size();

  for (auto& result : audio_clips) {
    _finalize_audio_clip(result);
  }

  if (remaining == 0u) {
    return;
  }

  auto materials = _loader.take_resolved_materials(remaining);
  remaining -= materials.size();

  for (auto& result : materials) {
    _finalize_material(result);
  }

  if (remaining == 0u) {
    return;
  }

  auto particle_effects = _loader.take_resolved_particle_effects(remaining);
  remaining -= particle_effects.size();

  for (auto& result : particle_effects) {
    _finalize_particle_effect(result);
  }

  if (remaining == 0u) {
    return;
  }

  auto animation_graphs = _loader.take_resolved_animation_graphs(remaining);
  remaining -= animation_graphs.size();

  for (auto& result : animation_graphs) {
    _finalize_animation_graph(result);
  }

  if (remaining == 0u) {
    return;
  }

  auto shader_graphs = _loader.take_resolved_shader_graphs(remaining);
  remaining -= shader_graphs.size();

  for (auto& result : shader_graphs) {
    _finalize_shader_graph(result);
  }

  if (remaining == 0u) {
    return;
  }

  auto shaders = _loader.take_resolved_shaders(remaining);
  remaining -= shaders.size();

  for (auto& result : shaders) {
    _finalize_shader(result);
  }

  if (remaining == 0u) {
    return;
  }

  auto skeletons = _loader.take_resolved_skeletons(remaining);
  remaining -= skeletons.size();

  for (auto& result : skeletons) {
    _finalize_skeleton(result);
  }

  if (remaining == 0u) {
    return;
  }

  auto animation_clips = _loader.take_resolved_animation_clips(remaining);

  for (auto& result : animation_clips) {
    _finalize_animation_clip(result);
  }
}

auto asset_residency::_finalize_texture(asset_loader::texture_result& result) -> void {
  const auto& request = result.request;

  if (result.did_cook) {
    _manifest.record_cook(request.id, texture_cook_version, request.source);
  }

  const auto key = _texture_cache_key(request.id, request.format);

  if (!result.data) {
    utility::logger<"assets">::warn("Could not load cooked texture '{}'", request.cooked.generic_string());

    // Without pixels the record never becomes resident, and the renderer skips every draw whose material uses it, so the whole mesh vanishes.
    // A 1x1 marker keeps it drawing: magenta for color slots, a flat tangent-space normal for linear ones.
    if (request.format == graphics::format::r8g8b8a8_srgb || request.format == graphics::format::r8g8b8a8_unorm) {
      const auto is_srgb = request.format == graphics::format::r8g8b8a8_srgb;
      const auto marker = is_srgb ? std::array<std::uint8_t, 4u>{255u, 0u, 255u, 255u} : std::array<std::uint8_t, 4u>{128u, 128u, 255u, 255u};

      auto lock = std::lock_guard{_mutex};

      if (const auto entry = _textures.find(key); entry != _textures.end()) {
        auto pixels = std::vector<std::byte>{std::byte{marker[0]}, std::byte{marker[1]}, std::byte{marker[2]}, std::byte{marker[3]}};

        _pending_textures.push_back(pending_texture_upload{entry->second, std::move(pixels), 1u, 1u, request.format, false});
        entry->second->_bump_generation();
      }
    }

    return;
  }

  auto lock = std::lock_guard{_mutex};

  const auto entry = _textures.find(key);

  if (entry == _textures.end()) {
    return;
  }

  const auto codec = result.data->codec;
  const auto is_srgb = request.format == graphics::format::r8g8b8a8_srgb || request.format == graphics::format::b8g8r8a8_srgb;

  // The same bits serve sRGB and linear reads, so the view format follows what the caller asked for.
  const auto view_format = codec == texture_codec::bc1 ? (is_srgb ? graphics::format::bc1_rgba_srgb : graphics::format::bc1_rgba_unorm)
    : codec == texture_codec::bc5 ? graphics::format::bc5_unorm
    : codec == texture_codec::bc7 ? (is_srgb ? graphics::format::bc7_srgb : graphics::format::bc7_unorm)
    : request.format;

  _pending_textures.push_back(pending_texture_upload{entry->second, std::move(result.data->pixels), result.data->width, result.data->height, view_format, request.settings.generate_mipmaps, codec, result.data->level_count});

  // Means decoded and queued, not uploaded; that's is_resident().
  entry->second->_bump_generation();
}

auto asset_residency::_loaded_parts_of(const math::uuid& model) -> std::vector<math::uuid> {
  auto parts = std::vector<math::uuid>{};

  auto lock = std::lock_guard{_mutex};

  for (const auto& [id, record] : _meshes) {
    if (record->is_loaded() && _manifest.parent_of(id) == model) {
      parts.push_back(id);
    }
  }

  return parts;
}

auto asset_residency::_reload_parts_of(const math::uuid& model, const math::uuid& except) -> void {
  const auto source = _manifest.path_of(model);
  const auto options = typed_import_settings<mesh_import_options>(_manifest, model);

  // The parts were just cooked together, so these only read the blobs again.
  for (const auto& part : _loaded_parts_of(model)) {
    if (part != except) {
      _loader.submit(asset_loader::mesh_request{part, options, source, _manifest.cooked_path(part, ".sbxmsh"), false, model});
    }
  }
}

auto asset_residency::_finalize_mesh(asset_loader::mesh_result& result) -> void {
  const auto& request = result.request;

  if (request.needs_cook && request.parts_of != math::uuid::nil()) {
    auto lock = std::lock_guard{_mutex};

    _parts_cook_pending.erase(request.parts_of);
  }

  if (result.did_cook) {
    const auto is_part = request.parts_of != math::uuid::nil();

    _manifest.record_cook(is_part ? asset_cooker::derive_model_parts_uuid(request.parts_of) : request.id, mesh_cooker_version, request.source);

    // The cook rewrote every part, so the others that are already loaded are stale.
    if (is_part) {
      _reload_parts_of(request.parts_of, request.id);
      _reload_model_clips(request.parts_of);
    }
  }

  if (!result.data) {
    utility::logger<"assets">::warn("Could not load cooked mesh '{}'", request.cooked.generic_string());
    return;
  }

  auto& data = *result.data;

  auto fallback_material = material_handle{};

  auto submeshes = std::vector<mesh::submesh>{};
  submeshes.reserve(data.submeshes.size());

  for (const auto& cooked_submesh : data.submeshes) {
    auto submesh_material = material_handle{};

    if (cooked_submesh.material != math::uuid::nil()) {
      submesh_material = request.options.extract_materials
        ? _extract_gltf_material(cooked_submesh.material, request.source)
        : load_material(cooked_submesh.material);
    }

    if (!submesh_material.is_valid()) {
      if (!fallback_material.is_valid()) {
        fallback_material = create_material(material::create_info{ .albedo = _magenta });
      }
      submesh_material = fallback_material;
    }

    auto lods = std::vector<mesh::lod_level>{};
    lods.reserve(cooked_submesh.lods.size());

    for (const auto& lod : cooked_submesh.lods) {
      lods.push_back(mesh::lod_level{lod.index_offset, lod.index_count, lod.error});
    }

    submeshes.push_back(mesh::submesh{cooked_submesh.index_offset, cooked_submesh.index_count, cooked_submesh.bounds, submesh_material, std::move(lods)});
  }

  const auto vertex_count = data.vertices.size();
  const auto index_count = data.indices.size();
  const auto submesh_count = submeshes.size();
  const auto has_skin_data = !data.skin_vertices.empty();

  auto record = std::shared_ptr<mesh>{};

  {
    auto lock = std::lock_guard{_mutex};
    const auto entry = _meshes.find(request.id);
    if (entry == _meshes.end()) {
      return;
    }
    record = entry->second;
  }

  record->_finalize_content(std::move(submeshes), data.bounds, static_cast<std::uint32_t>(vertex_count));

  // Not part of the cook: re-read on every load, so an Apply (which reloads the mesh) takes effect without a recook.
  {
    const auto settings = _manifest.import_settings_of(request.id);
    const auto* options = std::get_if<mesh_import_options>(&settings);

    record->_lod_bias = options != nullptr ? std::max(options->lod_bias, 0.01f) : 1.0f;
    record->_lod_distances = options != nullptr ? options->lod_distances : std::vector<std::float_t>{};
    record->_impostor_distance = options != nullptr ? std::max(options->impostor_distance, 1.0f) : 135.0f;

    _apply_impostor(*record, options);
  }

  if (has_skin_data) {
    // A recook rewrote the derived skeleton and clip blobs; records loaded before it must re-read them, or a reimport (e.g. a new scale) never reaches live animators.
    if (result.did_cook) {
      auto lock = std::lock_guard{_mutex};

      if (_skeletons.contains(data.skeleton)) {
        _loader.submit(asset_loader::skeleton_request{data.skeleton});
      }

      for (const auto& clip_id : data.animation_clips) {
        if (_animation_clips.contains(clip_id)) {
          _loader.submit(asset_loader::animation_clip_request{clip_id});
        }
      }
    }

    auto skeleton_handle_value = load_skeleton(data.skeleton);

    auto animation_clip_handles = std::vector<animation_clip_handle>{};
    animation_clip_handles.reserve(data.animation_clips.size());

    for (const auto& clip_id : data.animation_clips) {
      animation_clip_handles.push_back(load_animation_clip(clip_id));
    }

    // Clips that already finished loading get their events now; the rest get them when they do.
    {
      auto lock = std::lock_guard{_mutex};

      for (const auto& clip_id : data.animation_clips) {
        _clip_meshes[clip_id] = request.id;

        if (const auto clip = _animation_clips.find(clip_id); clip != _animation_clips.end()) {
          _apply_clip_events(lock, *clip->second, request.id);
        }
      }
    }

    record->_set_skeletal_data(std::move(skeleton_handle_value), std::move(animation_clip_handles));
  }

  // Bumped once both content and skeletal data are set, so is_loaded() never reports a half-loaded skinned mesh.
  record->_bump_generation();

  {
    auto lock = std::lock_guard{_mutex};
    _pending_meshes.push_back(pending_mesh_upload{record, std::move(data.vertices), std::move(data.indices), std::move(data.skin_vertices)});
  }

  utility::logger<"assets">::info("Loaded mesh '{}': {} vertices, {} indices, {} submeshes{}", request.source.generic_string(), vertex_count, index_count, submesh_count, has_skin_data ? " (skinned)" : "");
}

auto asset_residency::_queue_font_pages() -> void {
  auto lock = std::lock_guard{_mutex};

  for (const auto& [id, record] : _fonts) {
    for (auto& page : record->_pages) {
      if (page.is_dirty) {
        page.is_dirty = false;
        _pending_textures.push_back(pending_texture_upload{page.texture.shared(), page.pixels, font_page_size, font_page_size, graphics::format::r8_unorm, false});
      }
    }
  }
}

auto asset_residency::_finalize_font(asset_loader::font_result& result) -> void {
  const auto& request = result.request;

  if (result.did_cook) {
    _manifest.record_cook(request.id, font_cook_version, request.source);
  }

  if (!result.data) {
    utility::logger<"assets">::warn("Could not load cooked font '{}'", request.cooked.generic_string());
    return;
  }

  auto& data = *result.data;

  // Loaded before taking the lock, which load_font takes too; a font that already exists comes back as is, so cycles end.
  auto fallbacks = std::vector<font_handle>{};

  for (const auto& fallback_id : request.settings.fallbacks) {
    if (fallback_id != request.id) {
      fallbacks.push_back(load_font(fallback_id));
    }
  }

  auto lock = std::lock_guard{_mutex};

  const auto entry = _fonts.find(request.id);

  if (entry == _fonts.end()) {
    return;
  }

  auto& record = *entry->second;

  record._fallbacks = std::move(fallbacks);
  record._finalize_content(std::move(data.glyphs), data.first_codepoint, data.line_height, data.ascent, data.descent, data.reference_size, std::move(data.font_data));

  // Text shaped while this font was missing kept the glyphs it couldn't find; a new generation of each font falling back to it reshapes that text.
  for (const auto& [id, other] : _fonts) {
    if (std::ranges::any_of(other->_fallbacks, [&](const auto& fallback) { return fallback.get() == entry->second.get(); })) {
      other->_bump_generation();
    }
  }

  _pending_textures.push_back(pending_texture_upload{record.atlas().shared(), std::move(data.atlas.pixels), data.atlas.width, data.atlas.height, graphics::format::r8_unorm, false});
}

auto asset_residency::_finalize_audio_clip(asset_loader::audio_clip_result& result) -> void {
  const auto& request = result.request;

  if (result.did_cook) {
    _manifest.record_cook(request.id, audio_clip_cook_version, request.source);
  }

  if (!result.data) {
    utility::logger<"assets">::warn("Could not load cooked audio clip '{}'", request.cooked.generic_string());
    return;
  }

  auto& data = *result.data;

  auto lock = std::lock_guard{_mutex};

  const auto entry = _audio_clips.find(request.id);

  if (entry == _audio_clips.end()) {
    return;
  }

  entry->second->_finalize_content(data.sample_rate, data.channels, data.frame_count, data.encoding, std::move(data.samples), std::move(data.encoded));
}

auto asset_residency::_finalize_material(asset_loader::material_result& result) -> void {
  const auto& request = result.request;

  if (!result.data) {
    utility::logger<"assets">::warn("Unknown material uuid {}", request.id);
    return;
  }

  const auto& description = *result.data;

  auto info = material::create_info{};
  info.name = description.name;
  info.base_color_factor = description.base_color_factor;
  info.emissive_factor = description.emissive_factor;
  info.metallic_factor = description.metallic_factor;
  info.roughness_factor = description.roughness_factor;
  info.alpha = description.alpha;
  info.shading = description.shading;
  info.alpha_cutoff = description.alpha_cutoff;
  info.is_double_sided = description.is_double_sided;
  info.casts_shadow = description.casts_shadow;
  info.receives_shadow = description.receives_shadow;
  info.use_vertex_color = description.use_vertex_color;
  info.flip_back_face_normals = description.flip_back_face_normals;
  info.specular_strength = description.specular_strength;
  info.uv1_slots = description.uv1_slots;
  info.normal_scale = description.normal_scale;
  info.occlusion_strength = description.occlusion_strength;
  info.emissive_strength = description.emissive_strength;
  info.ior = description.ior;
  info.uv0_tiling = description.uv0_tiling;
  info.uv0_offset = description.uv0_offset;
  info.uv1_tiling = description.uv1_tiling;
  info.uv1_offset = description.uv1_offset;

  const auto load_slot = [this](const std::string& path, graphics::format format) -> texture2d_handle {
    return path.empty() ? texture2d_handle{} : load_texture(std::filesystem::path{path}, format);
  };

  info.albedo = load_slot(description.albedo, graphics::format::r8g8b8a8_srgb);
  info.normal = load_slot(description.normal, graphics::format::r8g8b8a8_unorm);
  info.metallic_roughness = load_slot(description.metallic_roughness, graphics::format::r8g8b8a8_unorm);
  info.occlusion = load_slot(description.occlusion, graphics::format::r8g8b8a8_unorm);
  info.emissive = load_slot(description.emissive, graphics::format::r8g8b8a8_srgb);

  if (!description.shader.empty()) {
    const auto shader_path = std::filesystem::path{description.shader};

    if (asset_type_of(shader_path) == asset_type::shader_graph) {
      info.shader = load_shader_graph(shader_path);
    } else {
      info.shader = load_shader(shader_path);
    }
  }
  info.generic_params = description.generic_params;

  for (auto i = std::size_t{0u}; i < description.generic_texture_paths.size(); ++i) {
    info.generic_textures[i] = load_slot(description.generic_texture_paths[i], description.generic_texture_linear[i] ? graphics::format::r8g8b8a8_unorm : graphics::format::r8g8b8a8_srgb);
  }

  auto handle = material_handle{};

  {
    auto lock = std::lock_guard{_mutex};
    const auto entry = _material_files.find(request.id);
    if (entry == _material_files.end()) {
      return;
    }
    handle = material_handle{entry->second};
  }

  update_material(handle, info);

  utility::logger<"assets">::info("Loaded material '{}'", request.source.empty() ? fmt::format("{}", request.id) : request.source.generic_string());
}

auto asset_residency::_finalize_particle_effect(asset_loader::particle_effect_result& result) -> void {
  const auto& request = result.request;

  if (!result.data) {
    utility::logger<"assets">::warn("Could not parse particle_effect '{}'", request.source.generic_string());
    return;
  }

  const auto& description = *result.data;

  auto info = particle_effect::create_info{};
  info.name = description.name;
  info.emitters.reserve(description.emitters.size());

  for (const auto& emitter_description : description.emitters) {
    auto emitter = particle_emitter{};

    emitter.name = emitter_description.name;
    emitter.simulation_mode = emitter_description.simulation_mode;
    emitter.blend_mode = emitter_description.blend_mode;
    emitter.emission_rate = emitter_description.emission_rate;
    emitter.burst_count = emitter_description.burst_count;
    emitter.shape = emitter_description.shape;
    emitter.shape_extents = emitter_description.shape_extents;
    emitter.cone = emitter_description.cone;
    emitter.velocity_min = emitter_description.velocity_min;
    emitter.velocity_max = emitter_description.velocity_max;
    emitter.lifetime_min = emitter_description.lifetime_min;
    emitter.lifetime_max = emitter_description.lifetime_max;
    emitter.start_color = emitter_description.start_color;
    emitter.end_color = emitter_description.end_color;
    emitter.color_over_lifetime = emitter_description.color_over_lifetime;
    emitter.size_min = emitter_description.size_min;
    emitter.size_max = emitter_description.size_max;
    emitter.size_over_lifetime = emitter_description.size_over_lifetime;
    emitter.rotation_min = emitter_description.rotation_min;
    emitter.rotation_max = emitter_description.rotation_max;
    emitter.rotation_over_lifetime = emitter_description.rotation_over_lifetime;
    emitter.velocity_over_lifetime = emitter_description.velocity_over_lifetime;
    emitter.force_over_lifetime_min = emitter_description.force_over_lifetime_min;
    emitter.force_over_lifetime_max = emitter_description.force_over_lifetime_max;
    emitter.gravity = emitter_description.gravity;
    emitter.drag = emitter_description.drag;

    if (!emitter_description.texture.empty()) {
      emitter.texture = load_texture(std::filesystem::path{emitter_description.texture}, graphics::format::r8g8b8a8_srgb);
    }

    emitter.render_mode = emitter_description.render_mode;

    if (!emitter_description.render_mesh.empty()) {
      emitter.render_mesh = load_mesh(std::filesystem::path{emitter_description.render_mesh});
    }

    if (!emitter_description.render_material.empty()) {
      emitter.render_material = load_material(std::filesystem::path{emitter_description.render_material});
    }

    emitter.collision = emitter_description.collision;

    for (const auto& binding_description : emitter_description.sub_emitters) {
      auto binding = sub_emitter_binding{};
      binding.event = binding_description.event;

      if (!binding_description.effect.empty()) {
        binding.effect = load_particle_effect(std::filesystem::path{binding_description.effect});
      }

      binding.probability = binding_description.probability;
      binding.inherit_velocity = binding_description.inherit_velocity;

      emitter.sub_emitters.push_back(binding);
    }

    emitter.trail = emitter_description.trail;

    info.emitters.push_back(std::move(emitter));
  }

  auto handle = particle_effect_handle{};

  {
    auto lock = std::lock_guard{_mutex};
    const auto entry = _particle_effect_files.find(request.id);
    if (entry == _particle_effect_files.end()) {
      return;
    }
    handle = particle_effect_handle{entry->second};
  }

  update_particle_effect(handle, info);

  utility::logger<"assets">::info("Loaded particle_effect '{}'", request.source.generic_string());
}

auto asset_residency::_finalize_animation_graph(asset_loader::animation_graph_result& result) -> void {
  const auto& request = result.request;

  if (!result.data) {
    utility::logger<"assets">::warn("Could not parse animation_graph '{}'", request.source.generic_string());
    return;
  }

  auto handle = animation_graph_handle{};

  {
    auto lock = std::lock_guard{_mutex};
    const auto entry = _animation_graph_files.find(request.id);
    if (entry == _animation_graph_files.end()) {
      return;
    }
    handle = animation_graph_handle{entry->second};
  }

  update_animation_graph(handle, *result.data);

  utility::logger<"assets">::info("Loaded animation_graph '{}'", request.source.generic_string());
}

auto asset_residency::_finalize_shader_graph(asset_loader::shader_graph_result& result) -> void {
  const auto& request = result.request;

  if (!result.data) {
    utility::logger<"assets">::warn("Could not parse shader_graph '{}'", request.source.generic_string());
    return;
  }

  const auto& description = *result.data;

  auto info = shader_graph::create_info{};
  info.name = description.name;
  info.edges = description.edges;

  info.properties.reserve(description.properties.size());

  for (const auto& property_description : description.properties) {
    auto property = property_description.property;

    if (property.type == shader_property_type::texture_value && !property_description.texture_path.empty()) {
      property.value = load_texture(std::filesystem::path{property_description.texture_path}, property.is_linear ? graphics::format::r8g8b8a8_unorm : graphics::format::r8g8b8a8_srgb);
    }

    info.properties.push_back(std::move(property));
  }

  info.nodes.reserve(description.nodes.size());

  for (const auto& node_description : description.nodes) {
    auto node = shader_graph_node{};
    node.id = node_description.id;
    node.type = node_description.type;
    node.editor_position = node_description.editor_position;
    node.name = node_description.name;
    node.preview = node_description.preview;
    node.property_id = node_description.property_id;

    if (const auto* pattern = std::get_if<std::string>(&node_description.value); pattern && (node_description.type == shader_node_type::swizzle || node_description.type == shader_node_type::scene_depth || node_description.type == shader_node_type::screen_position)) {
      node.value = *pattern;
    } else if (const auto* path = std::get_if<std::string>(&node_description.value)) {
      node.value = path->empty() ? texture2d_handle{} : load_texture(std::filesystem::path{*path}, graphics::format::r8g8b8a8_srgb);
    } else if (const auto* value = std::get_if<std::float_t>(&node_description.value)) {
      node.value = *value;
    } else if (const auto* value = std::get_if<math::vector2>(&node_description.value)) {
      node.value = *value;
    } else if (const auto* value = std::get_if<math::vector3>(&node_description.value)) {
      node.value = *value;
    } else if (const auto* value = std::get_if<math::vector4>(&node_description.value)) {
      node.value = *value;
    } else if (const auto* value = std::get_if<math::color>(&node_description.value)) {
      node.value = *value;
    }

    info.nodes.push_back(node);
  }

  auto handle = shader_graph_handle{};

  {
    auto lock = std::lock_guard{_mutex};
    const auto entry = _shader_graph_files.find(request.id);
    if (entry == _shader_graph_files.end()) {
      return;
    }
    handle = shader_graph_handle{entry->second};
  }

  update_shader_graph(handle, info);

  utility::logger<"assets">::info("Loaded shader_graph '{}'", request.source.generic_string());
}

auto asset_residency::_finalize_skeleton(asset_loader::skeleton_result& result) -> void {
  const auto& request = result.request;

  if (!result.data) {
    utility::logger<"assets">::warn("Could not load skeleton {}", request.id);
    return;
  }

  auto lock = std::lock_guard{_mutex};

  const auto entry = _skeletons.find(request.id);

  if (entry == _skeletons.end()) {
    return;
  }

  entry->second->_finalize_content(std::move(*result.data));
}

auto asset_residency::load_model_clips(const math::uuid& model) -> std::vector<animation_clip_handle> {
  const auto clips = asset_cooker::resolve_model_clips(model);

  // The model's import settings own the clips' events, as a skinned mesh's do.
  {
    auto lock = std::lock_guard{_mutex};

    for (const auto& clip : clips) {
      _clip_meshes[clip.id] = model;
    }
  }

  auto handles = std::vector<animation_clip_handle>{};
  handles.reserve(clips.size());

  for (const auto& clip : clips) {
    handles.push_back(load_animation_clip(clip.id));
  }

  return handles;
}

auto asset_residency::_reload_model_clips(const math::uuid& model) -> void {
  const auto clips = asset_cooker::resolve_model_clips(model);

  auto lock = std::lock_guard{_mutex};

  for (const auto& clip : clips) {
    if (_animation_clips.contains(clip.id)) {
      _loader.submit(asset_loader::animation_clip_request{clip.id});
    }
  }
}

auto asset_residency::_finalize_animation_clip(asset_loader::animation_clip_result& result) -> void {
  const auto& request = result.request;

  if (!result.data) {
    utility::logger<"assets">::warn("Could not load animation clip {}", request.id);
    return;
  }

  auto& data = *result.data;

  auto lock = std::lock_guard{_mutex};

  const auto entry = _animation_clips.find(request.id);

  if (entry == _animation_clips.end()) {
    return;
  }

  entry->second->_finalize_content(std::move(data.name), data.duration, std::move(data.channels));

  if (const auto mesh = _clip_meshes.find(request.id); mesh != _clip_meshes.end()) {
    _apply_clip_events(lock, *entry->second, mesh->second);
  }
}

auto asset_residency::_apply_clip_events([[maybe_unused]] const lock_type& lock, animation_clip& clip, const math::uuid& mesh_id) -> void {
  clip._events.clear();

  if (clip.name().empty()) {
    return;
  }

  const auto settings = _manifest.import_settings_of(mesh_id);
  const auto* options = std::get_if<mesh_import_options>(&settings);

  if (options == nullptr) {
    return;
  }

  const auto entry = std::ranges::find(options->clip_events, clip.name(), &animation_clip_events::clip_name);

  if (entry == options->clip_events.end()) {
    return;
  }

  clip._events = entry->events;

  std::ranges::stable_sort(clip._events, {}, &animation_event::time);
}

auto asset_residency::reapply_clip_events(const math::uuid& mesh_id) -> void {
  auto lock = std::lock_guard{_mutex};

  for (const auto& [clip_id, owner] : _clip_meshes) {
    if (owner != mesh_id) {
      continue;
    }

    if (const auto clip = _animation_clips.find(clip_id); clip != _animation_clips.end()) {
      _apply_clip_events(lock, *clip->second, mesh_id);
    }
  }
}

auto asset_residency::process_uploads(std::uint64_t frame_index) -> void {
  SBX_PROFILE_SCOPE("asset_residency::process_uploads");

  auto pending_textures = std::vector<pending_texture_upload>{};
  auto pending_meshes = std::vector<pending_mesh_upload>{};
  auto pending_materials = std::vector<pending_material_upload>{};
  auto pending_arrays = std::vector<pending_array_upload>{};

  {
    auto lock = std::lock_guard{_mutex};

    auto budget = max_uploads_per_frame;

    while (budget > 0u && !_pending_arrays.empty()) {
      pending_arrays.push_back(std::move(_pending_arrays.front()));
      _pending_arrays.pop_front();
      --budget;
    }

    while (budget > 0u && !_pending_textures.empty()) {
      pending_textures.push_back(std::move(_pending_textures.front()));
      _pending_textures.pop_front();
      --budget;
    }

    while (budget > 0u && !_pending_meshes.empty()) {
      pending_meshes.push_back(std::move(_pending_meshes.front()));
      _pending_meshes.pop_front();
      --budget;
    }

    while (budget > 0u && !_pending_materials.empty()) {
      pending_materials.push_back(std::move(_pending_materials.front()));
      _pending_materials.pop_front();
      --budget;
    }
  }

  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  auto& registry = graphics_module.resource_registry();
  auto& upload_context = graphics_module.upload_context();
  auto& bindless_table = graphics_module.bindless_table();

  // Reimported textures whose new image has finished uploading take over from the old one now; every material re-uploads with the new index.
  if (_complete_texture_swaps(frame_index)) {
    auto lock = std::lock_guard{_mutex};

    for (const auto& record : _materials) {
      if (record) {
        pending_materials.push_back(pending_material_upload{record->index(), _material_data_of(*record)});
      }
    }
  }

  if (pending_textures.empty() && pending_meshes.empty() && pending_materials.empty() && pending_arrays.empty()) {
    return;
  }

  for (auto& request : pending_textures) {
    const auto is_prebuilt = request.codec != texture_codec::rgba8;
    const auto mip_levels = is_prebuilt ? request.level_count : request.mipmapped ? graphics::image::mip_levels_for(math::vector3u{request.width, request.height, 1u}) : 1u;

    const auto handle = registry.emplace<graphics::image>(graphics::image::create_info{
      .extent = math::vector3u{request.width, request.height, 1u},
      .format = request.format,
      .usage = graphics::image_usage::transfer_destination | graphics::image_usage::transfer_source | graphics::image_usage::sampled,
      .mip_levels = mip_levels,
      .name = "Texture"
    });

    const auto bytes = std::span<const std::byte>{request.pixels.data(), request.pixels.size()};

    if (is_prebuilt) {
      auto levels = std::vector<graphics::upload_context::image_level>{};

      for (const auto& level : texture_level_layout(request.codec, request.width, request.height, request.level_count)) {
        levels.push_back(graphics::upload_context::image_level{level.offset, level.width, level.height});
      }

      upload_context.stage_image(handle, bytes, levels, graphics::image_layout::shader_read_only_optimal);
    } else {
      upload_context.stage_image(handle, bytes, graphics::image_layout::shader_read_only_optimal);
    }

    // Main-thread readers look these up under _mutex.
    auto lock = std::lock_guard{_mutex};

    const auto current_index = request.record->index();

    // First upload: the image goes into the texture's own index.
    if (!_images.contains(current_index)) {
      bindless_table.write_sampled_image(current_index, registry.get<graphics::image>(handle).view());

      _images.insert_or_assign(current_index, handle);
      _resident_frame.insert_or_assign(current_index, frame_index);
      ++_texture_epoch;

      continue;
    }

    // A reimport: frames in flight still sample the current index, so the new image goes into a fresh one and swaps in once uploaded (_complete_texture_swaps).
    // An earlier swap for the same texture that never completed is superseded.
    std::erase_if(_texture_swaps, [&](const auto& swap) {
      if (swap.record != request.record) {
        return false;
      }

      _discard_texture_index(lock, swap.new_index, frame_index);
      return true;
    });

    const auto new_index = bindless_table.reserve_sampled_image();
    bindless_table.write_sampled_image(new_index, registry.get<graphics::image>(handle).view());

    _images.insert_or_assign(new_index, handle);
    _resident_frame.insert_or_assign(new_index, frame_index);
    ++_texture_epoch;

    _texture_swaps.push_back(pending_texture_swap{request.record, current_index, new_index, frame_index});
  }

  for (auto& request : pending_arrays) {
    const auto index = request.record->index();

    upload_context.stage_layer_copies(request.image, std::move(request.layers));
    bindless_table.write_sampled_array(index, registry.get<graphics::image>(request.image).view());

    auto lock = std::lock_guard{_mutex};
    _array_images.emplace(index, request.image);
    _array_resident_frame.emplace(index, frame_index);
    ++_texture_epoch;
  }

  for (auto& request : pending_meshes) {
    const auto vertex_bytes = graphics::buffer::size_type{request.vertices.size() * sizeof(vertex)};
    const auto index_bytes = graphics::buffer::size_type{request.indices.size() * sizeof(std::uint32_t)};

    const auto vertex_buffer = registry.emplace<graphics::buffer>(graphics::buffer::create_info{
      .size = vertex_bytes,
      .usage = graphics::buffer_usage::device_address | graphics::buffer_usage::transfer_destination,
      .memory = graphics::memory_usage::device_local,
      .name = "Mesh Vertices"
    });

    const auto index_buffer = registry.emplace<graphics::buffer>(graphics::buffer::create_info{
      .size = index_bytes,
      .usage = graphics::buffer_usage::index | graphics::buffer_usage::transfer_destination,
      .memory = graphics::memory_usage::device_local,
      .name = "Mesh Indices"
    });

    upload_context.stage_buffer(vertex_buffer, std::as_bytes(std::span{request.vertices}));
    upload_context.stage_buffer(index_buffer, std::as_bytes(std::span{request.indices}));

    const auto vertex_address = registry.get<graphics::buffer>(vertex_buffer).address();

    if (!request.skin_vertices.empty()) {
      const auto skin_vertex_bytes = graphics::buffer::size_type{request.skin_vertices.size() * sizeof(skin_vertex)};

      const auto skin_vertex_buffer = registry.emplace<graphics::buffer>(graphics::buffer::create_info{
        .size = skin_vertex_bytes,
        .usage = graphics::buffer_usage::device_address | graphics::buffer_usage::transfer_destination,
        .memory = graphics::memory_usage::device_local,
        .name = "Mesh Skin Vertices"
      });

      upload_context.stage_buffer(skin_vertex_buffer, std::as_bytes(std::span{request.skin_vertices}));

      const auto skin_vertex_address = registry.get<graphics::buffer>(skin_vertex_buffer).address();

      _retire_mesh_buffers(*request.record, frame_index);

      request.record->_finalize(vertex_buffer, index_buffer, vertex_address, frame_index, skin_vertex_buffer, skin_vertex_address);
    } else {
      _retire_mesh_buffers(*request.record, frame_index);

      request.record->_finalize(vertex_buffer, index_buffer, vertex_address, frame_index);
    }
  }

  if (!_material_buffer.is_valid()) {
    _material_buffer = registry.emplace<graphics::buffer>(graphics::buffer::create_info{
      .size = material_capacity * memory::stride_v<material_data>,
      .usage = graphics::buffer_usage::device_address | graphics::buffer_usage::storage,
      .memory = graphics::memory_usage::host_write,
      .name = "Material Data"
    });

    _material_address = registry.get<graphics::buffer>(_material_buffer).address();
  }

  auto& buffer = registry.get<graphics::buffer>(_material_buffer);

  for (const auto& request : pending_materials) {
    buffer.write(&request.data, sizeof(material_data), request.index * memory::stride_v<material_data>);
  }
}

auto asset_residency::_complete_texture_swaps(std::uint64_t frame_index) -> bool {
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();
  const auto completed_value = graphics_module.frame_context().timeline_value();

  auto lock = std::lock_guard{_mutex};

  // The new image's upload ran in frame ready_value; once that completed, its descriptor write has been flushed too.
  const auto completed = std::ranges::partition(_texture_swaps, [completed_value](const auto& swap) { return completed_value < swap.ready_value; });

  if (completed.empty()) {
    return false;
  }

  for (const auto& swap : completed) {
    swap.record->_bindless_index.store(swap.new_index, std::memory_order_release);

    // Frames up to this one may still sample the old index; both are only reused after this frame completes.
    _discard_texture_index(lock, swap.old_index, frame_index);
  }

  _texture_swaps.erase(completed.begin(), completed.end());

  return true;
}

auto asset_residency::_discard_texture_index([[maybe_unused]] const lock_type& lock, std::uint32_t index, std::uint64_t frame_index) -> void {
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  if (const auto image = _images.find(index); image != _images.end()) {
    graphics_module.resource_registry().retire(image->second, frame_index);
    _images.erase(image);
  }

  _resident_frame.erase(index);
  ++_texture_epoch;
  graphics_module.bindless_table().unregister_sampled_image(index);
}

auto asset_residency::is_resident(const texture2d_handle& texture) const -> bool {
  if (!texture.is_valid()) {
    return false;
  }

  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  auto& frame_context = graphics_module.frame_context();

  const auto completed_value = frame_context.timeline_value();

  auto lock = std::lock_guard{_mutex};

  const auto entry = _resident_frame.find(texture->index());

  return entry != _resident_frame.end() && completed_value >= entry->second;
}

auto asset_residency::is_resident(const mesh_handle& mesh) const -> bool {
  if (!mesh.is_valid() || !mesh->is_uploaded()) {
    return false;
  }

  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  const auto value = graphics_module.frame_context().timeline_value();

  return value >= mesh->resident_frame();
}

auto asset_residency::is_resident(const material_handle& material) const -> bool {
  if (!material.is_valid()) {
    return false;
  }

  // Read before checking: an upload during the check bumps the epoch again, so the next call rechecks.
  const auto epoch = _texture_epoch.load(std::memory_order_acquire);

  if (material->_resident_epoch.load(std::memory_order_relaxed) == epoch) {
    return true;
  }

  const auto is_ready = [this](const texture2d_handle& texture) -> bool {
    return !texture.is_valid() || is_resident(texture);
  };

  const auto resident = is_ready(material->albedo()) && is_ready(material->normal()) && is_ready(material->metallic_roughness()) && is_ready(material->occlusion()) && is_ready(material->emissive());

  // Only "ready" is remembered: a texture becomes resident as GPU time passes, which bumps nothing.
  if (resident) {
    material->_resident_epoch.store(epoch, std::memory_order_relaxed);
  }

  return resident;
}

auto asset_residency::is_resident(const texture2d_array_handle& array) const -> bool {
  if (!array.is_valid()) {
    return false;
  }

  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  auto& frame_context = graphics_module.frame_context();

  const auto completed_value = frame_context.timeline_value();

  auto lock = std::lock_guard{_mutex};

  const auto entry = _array_resident_frame.find(array->index());

  return entry != _array_resident_frame.end() && completed_value >= entry->second;
}

auto asset_residency::is_resident(const environment_map_handle& environment) const -> bool {
  // bake_environment blocks until done, so a valid handle is always resident.
  return environment.is_valid();
}

auto asset_residency::is_resident(const font_handle& font) const -> bool {
  return font.is_valid() && is_resident(font->atlas());
}

auto asset_residency::resident_asset_counts() const -> assets::resident_asset_counts {
  auto lock = std::lock_guard{_mutex};

  auto counts = assets::resident_asset_counts{};

  counts.textures = _textures.size();
  counts.meshes = _meshes.size();
  counts.fonts = _fonts.size();
  counts.audio_clips = _audio_clips.size();
  counts.materials = _materials.size();
  counts.environment_maps = _environment_maps.size();
  counts.particle_effects = _particle_effect_files.size();
  counts.animation_graphs = _animation_graph_files.size();
  counts.shader_graphs = _shader_graph_files.size();
  counts.shaders = _shaders.size();
  counts.skeletons = _skeletons.size();
  counts.animation_clips = _animation_clips.size();

  return counts;
}

auto asset_residency::image_view_of(const texture2d_handle& texture) const -> VkImageView {
  if (!texture.is_valid()) {
    return VK_NULL_HANDLE;
  }

  auto lock = std::lock_guard{_mutex};

  const auto entry = _images.find(texture->index());

  if (entry == _images.end()) {
    return VK_NULL_HANDLE;
  }

  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();
  auto& registry = graphics_module.resource_registry();

  return registry.get<graphics::image>(entry->second).view();
}

auto asset_residency::_create_default_texture(std::array<std::uint8_t, 4u> color) -> texture2d_handle {
  auto& graphics_module = core::engine::get_module<graphics::graphics_module>();

  auto& bindless_table = graphics_module.bindless_table();

  const auto index = bindless_table.reserve_sampled_image();

  auto record = std::make_shared<texture2d>(index);

  auto pixels = std::vector<std::byte>{
    std::byte{color[0]}, std::byte{color[1]}, std::byte{color[2]}, std::byte{color[3]}
  };

  {
    auto lock = std::lock_guard{_mutex};
    _pending_textures.push_back(pending_texture_upload{record, std::move(pixels), 1u, 1u, graphics::format::r8g8b8a8_unorm});
  }

  return texture2d_handle{record};
}

auto asset_residency::_material_data_of(const material& material) const -> material_data {
  const auto resolve = [](const texture2d_handle& texture, const texture2d_handle& fallback) {
    return texture.is_valid() ? texture->index() : fallback->index();
  };

  const auto& base_color_factor = material.base_color_factor();
  const auto& emissive_factor = material.emissive_factor();

  auto data = material_data{};
  data.base_color_factor = math::vector4{base_color_factor.r(), base_color_factor.g(), base_color_factor.b(), base_color_factor.a()};
  data.emissive_factor = math::vector4{emissive_factor.x(), emissive_factor.y(), emissive_factor.z(), 0.0f};
  data.albedo_index = resolve(material.albedo(), _white);
  data.normal_index = resolve(material.normal(), _normal);
  data.metallic_roughness_index = resolve(material.metallic_roughness(), _white);
  data.occlusion_index = resolve(material.occlusion(), _white);
  data.emissive_index = resolve(material.emissive(), _white);
  data.metallic_factor = material.metallic_factor();
  data.roughness_factor = material.roughness_factor();
  data.alpha_cutoff = material.alpha_cutoff();
  data.flags = ((material.alpha() == alpha_mode::mask) ? material_flag_masked : 0u) | (material.receives_shadow() ? material_flag_receives_shadow : 0u) | (material.use_vertex_color() ? material_flag_use_vertex_color : 0u) | (material.flip_back_face_normals() ? 0u : material_flag_keep_back_face_normals) | (material.uv1_slots().albedo ? material_flag_albedo_uv1 : 0u) | (material.uv1_slots().normal ? material_flag_normal_uv1 : 0u) | (material.uv1_slots().metallic_roughness ? material_flag_metallic_roughness_uv1 : 0u) | (material.uv1_slots().occlusion ? material_flag_occlusion_uv1 : 0u) | (material.uv1_slots().emissive ? material_flag_emissive_uv1 : 0u);
  data.normal_scale = material.normal_scale();
  data.occlusion_strength = material.occlusion_strength();
  data.emissive_strength = material.emissive_strength();
  data.ior = material.ior();
  data.uv0_tiling = material.uv0_tiling();
  data.uv0_offset = material.uv0_offset();
  data.uv1_tiling = material.uv1_tiling();
  data.uv1_offset = material.uv1_offset();
  data.specular_strength = material.specular_strength();

  const auto& generic_params = material.generic_params();
  std::ranges::copy(generic_params, data.generic_params);

  const auto& generic_textures = material.generic_textures();
  const auto& generic_texture_arrays = material.generic_texture_arrays();
  for (auto i = std::size_t{0u}; i < generic_textures.size(); ++i) {
    data.generic_textures[i] = generic_texture_arrays[i].is_valid() ? generic_texture_arrays[i]->index() : resolve(generic_textures[i], _white);
  }

  // Unconnected Sample Texture nodes read hidden slots that always hold the graph's own inline texture; update_shader_graph_data re-uploads materials when it changes.
  if (const auto& graph = material.shader_graph(); graph.is_valid()) {
    for (const auto& parameter : graph->parameters()) {
      if (parameter.property_id == shader_property_invalid_id && parameter.slot < generic_textures.size()) {
        const auto* texture = std::get_if<texture2d_handle>(&parameter.default_value);
        data.generic_textures[parameter.slot] = resolve(texture != nullptr ? *texture : texture2d_handle{}, _white);
      }
    }
  }

  return data;
}

auto asset_residency::_register_material(std::shared_ptr<material> record) -> material_handle {
  auto lock = std::lock_guard{_mutex};

  if (!_free_material_indices.empty()) {
    const auto index = _free_material_indices.back();
    _free_material_indices.pop_back();

    record->_index = index;
    _materials[index] = record;
  } else {
    utility::assert_that(_material_count < material_capacity, "Exceeded material capacity");

    record->_index = _material_count++;
    _materials.push_back(record);
  }

  _pending_materials.push_back(pending_material_upload{record->index(), _material_data_of(*record)});

  return material_handle{record};
}

auto asset_residency::release_material(const material_handle& material) -> void {
  if (!material.is_valid()) {
    return;
  }

  auto lock = std::lock_guard{_mutex};

  const auto index = material->index();

  if (index < _materials.size() && _materials[index].get() == material.get()) {
    _materials[index].reset();
    _free_material_indices.push_back(index);
  }

  _material_files.erase(material->id());
}

auto asset_residency::_extract_gltf_material(const math::uuid& cooked_material_id, const std::filesystem::path& mesh_source) -> material_handle {
  const auto description = asset_cooker::resolve_cooked_material(cooked_material_id);

  if (!description) {
    return material_handle{};
  }

  // save_material/load_material expect an assets-relative path.
  const auto source_relative = _manifest.relative(mesh_source);

  const auto directory = source_relative.parent_path() / "materials";
  const auto relative_path = directory / (sanitize_file_name(description->name.empty() ? "material" : description->name) + ".material");

  // Already extracted (possibly hand-edited since): reuse it, never overwrite.
  if (filesystem::file_exists(_manifest.absolute(relative_path))) {
    if (auto existing = load_material(relative_path); existing.is_valid()) {
      return existing;
    }
  }

  auto info = material::create_info{};
  info.name = description->name.empty() ? "material" : description->name;
  info.base_color_factor = description->base_color_factor;
  info.emissive_factor = description->emissive_factor;
  info.metallic_factor = description->metallic_factor;
  info.roughness_factor = description->roughness_factor;
  info.alpha = description->alpha;
  info.alpha_cutoff = description->alpha_cutoff;
  info.is_double_sided = description->is_double_sided;
  info.casts_shadow = description->casts_shadow;
  info.receives_shadow = description->receives_shadow;
  info.use_vertex_color = description->use_vertex_color;
  info.flip_back_face_normals = description->flip_back_face_normals;
  info.specular_strength = description->specular_strength;
  info.uv1_slots = description->uv1_slots;

  const auto load_slot = [this](const std::string& path, graphics::format format) -> texture2d_handle {
    return path.empty() ? texture2d_handle{} : load_texture(std::filesystem::path{path}, format);
  };

  info.albedo = load_slot(description->albedo, graphics::format::r8g8b8a8_srgb);
  info.normal = load_slot(description->normal, graphics::format::r8g8b8a8_unorm);
  info.metallic_roughness = load_slot(description->metallic_roughness, graphics::format::r8g8b8a8_unorm);
  info.occlusion = load_slot(description->occlusion, graphics::format::r8g8b8a8_unorm);
  info.emissive = load_slot(description->emissive, graphics::format::r8g8b8a8_srgb);

  auto handle = create_material(info);

  save_material(handle, relative_path);

  return handle;
}

} // namespace sbx::assets
