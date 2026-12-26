// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <editor/build_pipeline.hpp>

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <ranges>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <unordered_map>

#include <fmt/chrono.h>
#include <fmt/format.h>

#include <yaml-cpp/yaml.h>

#include <libsbx/utility/logger.hpp>
#include <libsbx/utility/target.hpp>

#include <libsbx/reflection/enum.hpp>

#include <libsbx/core/engine.hpp>
#include <libsbx/core/executable_directory.hpp>
#include <libsbx/core/project.hpp>
#include <libsbx/core/user_data_directory.hpp>

#include <libsbx/filesystem/filesystem_module.hpp>
#include <libsbx/filesystem/pack.hpp>
#include <libsbx/filesystem/packed_files.hpp>

#include <libsbx/assets/asset_cooker.hpp>
#include <libsbx/assets/asset_type.hpp>
#include <libsbx/assets/assets_module.hpp>
#include <libsbx/assets/primitive_meshes.hpp>

#include <libsbx/scripting/scripting_module.hpp>

namespace editor {

auto templates_directory() -> std::filesystem::path {
  return sbx::filesystem::engine_data_directory() / "templates";
}

auto is_windows_platform(std::string_view platform) -> bool {
  return platform.starts_with("windows");
}

auto template_executable_name(std::string_view platform) -> std::string_view {
  return is_windows_platform(platform) ? "runtime.exe" : "runtime";
}

// The engine reads these straight from content/, in the same form as in assets/.
auto is_shipped_as_is(sbx::assets::asset_type type) -> bool {
  switch (type) {
    case sbx::assets::asset_type::scene:
    case sbx::assets::asset_type::prefab:
    case sbx::assets::asset_type::material:
    case sbx::assets::asset_type::particle_effect:
    case sbx::assets::asset_type::animation_graph:
    case sbx::assets::asset_type::shader_graph:
    case sbx::assets::asset_type::shader:
    case sbx::assets::asset_type::render_texture: {
      return true;
    }
    default: {
      return false;
    }
  }
}

auto copy_file_into(const std::filesystem::path& from, const std::filesystem::path& to) -> void {
  std::filesystem::create_directories(to.parent_path());
  std::filesystem::copy_file(from, to, std::filesystem::copy_options::overwrite_existing);
}

// Without a trailing separator, so the staging folder is a sibling and not a child.
auto normalized_output(const std::filesystem::path& output) -> std::filesystem::path {
  const auto normal = std::filesystem::absolute(output).lexically_normal();

  return normal.has_filename() ? normal : normal.parent_path();
}

auto staging_directory_of(const std::filesystem::path& output) -> std::filesystem::path {
  return output.parent_path() / (output.filename().string() + ".tmp");
}

// Nothing, an empty folder or a previous build may be replaced; anything else might be someone's files.
auto is_replaceable(const std::filesystem::path& directory) -> bool {
  auto error = std::error_code{};

  if (!std::filesystem::exists(directory, error)) {
    return true;
  }

  if (std::filesystem::exists(directory / "data" / sbx::core::packaged_build_file_name, error)) {
    return true;
  }

  return std::filesystem::is_directory(directory, error) && std::filesystem::is_empty(directory, error);
}

// Content splits into content_000.sbxpak, content_001.sbxpak, ... at about this size, so one changed asset never means re-downloading one huge file.
inline constexpr auto pack_split_size = std::uint64_t{1u} << 30u;

// `<data>/engine` becomes engine.sbxpak; `<data>/content` becomes content_000.sbxpak and up.
auto write_packs(const std::filesystem::path& folder, const std::map<std::string, std::filesystem::path>& files) -> void {
  const auto name = folder.filename().string();
  const auto is_split = name == "content";

  auto chunk = std::size_t{0u};

  const auto pack_path = [&] {
    return folder.parent_path() / (is_split ? fmt::format("{}_{:03}{}", name, chunk, sbx::filesystem::pack_extension) : fmt::format("{}{}", name, sbx::filesystem::pack_extension));
  };

  auto writer = std::make_unique<sbx::filesystem::pack_writer>(pack_path());

  for (const auto& [key, source] : files) {
    if (is_split && writer->size() >= pack_split_size) {
      writer->finish();
      ++chunk;
      writer = std::make_unique<sbx::filesystem::pack_writer>(pack_path());
    }

    const auto bytes = sbx::filesystem::read_file(source);

    if (!bytes) {
      throw std::runtime_error{fmt::format("Could not read '{}'", source.generic_string())};
    }

    writer->add(key, *bytes);
  }

  writer->finish();
}

auto build_pipeline::available_platforms() -> std::vector<std::string> {
  auto platforms = std::vector<std::string>{};
  auto error = std::error_code{};

  for (const auto& entry : std::filesystem::directory_iterator{templates_directory(), error}) {
    if (entry.is_directory() && std::filesystem::exists(entry.path() / template_executable_name(entry.path().filename().string()))) {
      platforms.push_back(entry.path().filename().string());
    }
  }

  std::ranges::sort(platforms);

  return platforms;
}

auto build_pipeline::host_platform() -> std::string {
#if defined(SBX_PLATFORM_WIN32)
  return "windows-x86_64";
#else
  return "linux-x86_64";
#endif
}

auto build_pipeline::start(build_settings settings) -> void {
  _settings = std::move(settings);
  _settings.output_directory = normalized_output(_settings.output_directory);
  _assets.clear();
  _next_asset = 0u;
  _error.reset();
  _stage = stage::idle;

  const auto template_directory = templates_directory() / _settings.platform;

  if (!std::filesystem::exists(template_directory / template_executable_name(_settings.platform))) {
    _fail(fmt::format("There is no runtime template for '{}' in '{}'; build the runtime for that platform first", _settings.platform, templates_directory().generic_string()));
    return;
  }

  if (_settings.executable_name.empty()) {
    _fail("The executable needs a name");
    return;
  }

  if (!is_replaceable(_settings.output_directory)) {
    _fail(fmt::format("'{}' isn't empty and isn't a previous build; pick another output folder", _settings.output_directory.generic_string()));
    return;
  }

  auto& scripting_module = sbx::core::engine::get_module<sbx::scripting::scripting_module>();

  scripting_module.recompile_scripts();

  // A game always ships optimized scripts, whatever the editor runs.
  if (!scripting_module.last_compile_succeeded() || !scripting_module.compile_scripts(sbx::core::script_build_type::release)) {
    _fail("The scripts don't compile; fix the errors in the Console first");
    return;
  }

  auto& assets_module = sbx::core::engine::get_module<sbx::assets::assets_module>();

  constexpr auto types = sbx::reflection::enum_values<sbx::assets::asset_type>();

  for (const auto type : types) {
    if (type != sbx::assets::asset_type::unknown) {
      std::ranges::move(assets_module.assets_of(type), std::back_inserter(_assets));
    }
  }

  _stage = stage::cooking;
  _status = "Cooking assets";

  sbx::utility::logger<"editor">::info("Building {} for {} into '{}'", sbx::core::engine::project().name(), _settings.platform, _settings.output_directory.generic_string());
}

auto build_pipeline::step() -> void {
  if (_stage == stage::cooking) {
    auto& assets_module = sbx::core::engine::get_module<sbx::assets::assets_module>();

    // At least one asset per step, however long it takes, then as many as fit in a frame.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds{16};

    while (_next_asset < _assets.size() && std::chrono::steady_clock::now() < deadline) {
      const auto& [id, path] = _assets[_next_asset];

      _status = fmt::format("Cooking {}", path.generic_string());

      if (!assets_module.cook(id)) {
        _fail(fmt::format("Could not cook '{}'; see the Console for why", path.generic_string()));
        return;
      }

      ++_next_asset;
    }

    if (_next_asset == _assets.size()) {
      _stage = stage::writing;
      _status = "Writing the build";
    }

    return;
  }

  if (_stage == stage::writing) {
    try {
      _write();
    } catch (const std::exception& exception) {
      _fail(fmt::format("Could not write the build: {}", exception.what()));
      return;
    }

    _stage = stage::done;
    _status = fmt::format("Built '{}'", executable_path().generic_string());

    sbx::utility::logger<"editor">::info("{}", _status);
  }
}

auto build_pipeline::progress() const noexcept -> std::float_t {
  switch (_stage) {
    case stage::cooking: {
      return _assets.empty() ? 0.9f : 0.9f * static_cast<std::float_t>(_next_asset) / static_cast<std::float_t>(_assets.size());
    }
    case stage::writing: {
      return 0.9f;
    }
    case stage::done: {
      return 1.0f;
    }
    default: {
      return 0.0f;
    }
  }
}

auto build_pipeline::executable_path() const -> std::filesystem::path {
  return _settings.output_directory / _executable_file_name();
}

auto build_pipeline::_executable_file_name() const -> std::string {
  return sbx::core::file_name_safe(_settings.executable_name) + (is_windows_platform(_settings.platform) ? ".exe" : "");
}

auto build_pipeline::_fail(std::string message) -> void {
  sbx::utility::logger<"editor">::error("Build failed: {}", message);

  _stage = stage::failed;
  _status = message;
  _error = std::move(message);

  if (!_settings.output_directory.empty()) {
    auto error = std::error_code{};
    std::filesystem::remove_all(staging_directory_of(_settings.output_directory), error);
  }
}

auto build_pipeline::_write() -> void {
  const auto& project = sbx::core::engine::project();

  auto& scripting_module = sbx::core::engine::get_module<sbx::scripting::scripting_module>();

  const auto output = _settings.output_directory;
  const auto staging = staging_directory_of(output);
  const auto data = staging / "data";

  std::filesystem::remove_all(staging);
  std::filesystem::create_directories(data);

  // What goes into the packs, by key (the path under data/), sorted so an unchanged file keeps its place in the pack.
  auto engine_files = std::map<std::string, std::filesystem::path>{};
  auto content_files = std::map<std::string, std::filesystem::path>{};

  const auto pack_content = [&](const std::filesystem::path& source, const std::filesystem::path& relative) {
    content_files.insert_or_assign((std::filesystem::path{"content"} / relative).generic_string(), source);
  };

  // The runtime template: the executable renamed, its libraries and licenses at the top, its engine data packed and the .NET runtime under data/.
  for (const auto& entry : std::filesystem::directory_iterator{templates_directory() / _settings.platform}) {
    const auto name = entry.path().filename().string();

    if (name == template_executable_name(_settings.platform)) {
      const auto executable = staging / _executable_file_name();

      std::filesystem::copy_file(entry.path(), executable);
      std::filesystem::permissions(executable, std::filesystem::perms::owner_exec | std::filesystem::perms::group_exec | std::filesystem::perms::others_exec, std::filesystem::perm_options::add);
    } else if (name == "engine") {
      // hostfxr opens the managed engine assemblies by path, so they stay loose files.
      std::filesystem::create_directories(data / "engine");
      std::filesystem::copy(entry.path() / "dotnet", data / "engine" / "dotnet", std::filesystem::copy_options::recursive);

      for (const auto& file : std::filesystem::recursive_directory_iterator{entry.path()}) {
        const auto relative = file.path().lexically_relative(entry.path());

        if (file.is_regular_file() && *relative.begin() != "dotnet") {
          engine_files.emplace((std::filesystem::path{"engine"} / relative).generic_string(), file.path());
        }
      }
    } else if (name == "dotnet") {
      std::filesystem::copy(entry.path(), data / name, std::filesystem::copy_options::recursive);
    } else {
      std::filesystem::copy(entry.path(), staging / name, std::filesystem::copy_options::recursive);
    }
  }

  // Built-in blobs have no manifest entry, so make sure they exist before the library is listed.
  constexpr auto primitive_kinds = sbx::reflection::enum_values<sbx::assets::primitive_mesh_kind>();

  for (const auto kind : primitive_kinds) {
    sbx::assets::ensure_primitive_mesh_cooked(kind);
  }

  // Every cooked blob in the library by the uuid it's named after: an asset's own blob, its collision caches, and what a mesh cook derives.
  auto blobs = std::unordered_map<std::string, std::vector<std::filesystem::path>>{};

  for (const auto& entry : std::filesystem::directory_iterator{project.library_directory()}) {
    if (entry.is_regular_file()) {
      blobs[entry.path().stem().string()].push_back(entry.path());
    }
  }

  const auto pack_blobs_of = [&](const sbx::math::uuid& id) -> bool {
    const auto entry = blobs.find(fmt::format("{}", id.value()));

    if (entry == blobs.end()) {
      return false;
    }

    for (const auto& blob : entry->second) {
      pack_content(blob, blob.filename());
    }

    return true;
  };

  for (const auto kind : primitive_kinds) {
    pack_blobs_of(sbx::assets::primitive_mesh_uuid(kind));
  }

  pack_blobs_of(sbx::assets::default_material_uuid());

  const auto assets_directory = project.assets_directory();

  auto index = YAML::Emitter{};

  index << YAML::BeginMap;
  index << YAML::Key << "version" << YAML::Value << 1u;
  index << YAML::Key << "assets" << YAML::Value << YAML::BeginSeq;

  auto has_scripts = false;

  auto& assets_module = sbx::core::engine::get_module<sbx::assets::assets_module>();

  for (const auto& [id, relative] : _assets) {
    const auto source = assets_directory / relative;
    const auto type = sbx::assets::asset_type_of(relative);

    if (is_shipped_as_is(type)) {
      pack_content(source, relative);
    }

    if (type == sbx::assets::asset_type::scene) {
      auto navmesh_source = source;
      navmesh_source.replace_extension(".sbxnav");

      if (std::filesystem::exists(navmesh_source)) {
        auto navmesh_relative = relative;
        navmesh_relative.replace_extension(".sbxnav");

        pack_content(navmesh_source, navmesh_relative);
      }
    }

    auto meta = source;
    meta += ".meta";

    if (std::filesystem::exists(meta)) {
      auto shipped_meta = relative;
      shipped_meta += ".meta";

      pack_content(meta, shipped_meta);
    }

    pack_blobs_of(id);

    // A mesh cook derives its materials, skeleton and clips under uuids of their own, numbered from 0 without gaps.
    if (type == sbx::assets::asset_type::mesh) {
      pack_blobs_of(sbx::assets::asset_cooker::derive_skeleton_uuid(id));

      for (auto material = std::size_t{0u}; pack_blobs_of(sbx::assets::asset_cooker::derive_material_uuid(id, material)); ++material) { }

      for (auto clip = std::size_t{0u}; pack_blobs_of(sbx::assets::asset_cooker::derive_animation_clip_uuid(id, clip)); ++clip) { }
    }

    has_scripts = has_scripts || type == sbx::assets::asset_type::script;

    index << YAML::BeginMap;
    index << YAML::Key << "uuid" << YAML::Value << id.value();
    index << YAML::Key << "path" << YAML::Value << relative.generic_string();
    index << YAML::EndMap;

    // A model's part meshes are listed under the model's path with it as their parent, so they resolve in the build.
    if (type == sbx::assets::asset_type::mesh) {
      // Node clips are found by uuid from the parts record, so they are only packed, not listed.
      for (const auto& clip : assets_module.model_clips_of(id)) {
        pack_blobs_of(clip.id);
      }

      for (const auto& derived : assets_module.derived_assets_of(id)) {
        pack_blobs_of(derived);

        index << YAML::BeginMap;
        index << YAML::Key << "uuid" << YAML::Value << derived.value();
        index << YAML::Key << "path" << YAML::Value << relative.generic_string();
        index << YAML::Key << "parent" << YAML::Value << id.value();

        if (const auto name = assets_module.derived_name_of(derived); !name.empty()) {
          index << YAML::Key << "name" << YAML::Value << name;
        }

        index << YAML::EndMap;
      }
    }
  }

  index << YAML::EndSeq;
  index << YAML::EndMap;

  // Written next to the packs only long enough to be packed itself.
  const auto content_index = staging / "content.yaml";

  {
    auto out = std::ofstream{content_index};
    out << index.c_str();
  }

  pack_content(content_index, "content.yaml");

  write_packs(data / "engine", engine_files);
  write_packs(data / "content", content_files);

  std::filesystem::remove(content_index);

  // Files scripts read raw by path (heightmaps, data files) stay loose, like Unity's StreamingAssets.
  if (const auto streaming = assets_directory / "StreamingAssets"; std::filesystem::exists(streaming)) {
    std::filesystem::create_directories(data / "content");
    std::filesystem::copy(streaming, data / "content" / "StreamingAssets", std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing);
  }

  // A project that once had scripts keeps its old Game.dll in the library, so only ship one when there are scripts now.
  if (const auto game = scripting_module.compiled_assembly_path(sbx::core::script_build_type::release); has_scripts && std::filesystem::exists(game)) {
    copy_file_into(game, data / "managed" / "Game.dll");
  }

  auto build = project;
  build.set_assets_directory("content");
  build.set_library_directory("content");
  build.save(data / sbx::core::packaged_build_file_name);

  {
    auto info = YAML::Emitter{};

    info << YAML::BeginMap;
    info << YAML::Key << "build" << YAML::Value << YAML::BeginMap;
    info << YAML::Key << "platform" << YAML::Value << _settings.platform;
    info << YAML::Key << "time" << YAML::Value << fmt::format("{:%Y-%m-%dT%H:%M:%SZ}", std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now()));
    info << YAML::EndMap;
    info << YAML::EndMap;

    auto out = std::ofstream{data / sbx::core::packaged_build_file_name, std::ios::app};
    out << "\n" << info.c_str() << "\n";
  }

  // Checked again: the folder may have changed while the assets cooked.
  if (!is_replaceable(output)) {
    throw std::runtime_error{fmt::format("'{}' isn't empty and isn't a previous build", output.generic_string())};
  }

  std::filesystem::remove_all(output);
  std::filesystem::rename(staging, output);
}

auto run_build(build_settings settings) -> bool {
  auto pipeline = build_pipeline{};

  pipeline.start(std::move(settings));

  while (pipeline.is_running()) {
    pipeline.step();
  }

  return pipeline.succeeded();
}

} // namespace editor
