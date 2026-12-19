// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/scenes/scene_serializer.hpp>

#include <algorithm>
#include <fstream>
#include <sstream>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <yaml-cpp/yaml.h>

#include <libsbx/utility/logger.hpp>
#include <libsbx/utility/profiler.hpp>

#include <libsbx/core/engine.hpp>

#include <libsbx/assets/assets_module.hpp>

#include <libsbx/scenes/component_codec.hpp>
#include <libsbx/scenes/scenes_module.hpp>
#include <libsbx/filesystem/packed_files.hpp>

namespace sbx::scenes {

auto engine_components() -> const component_registry& {
  return core::engine::get_module<scenes_module>().components();
}

// Keys every mesh and material a renderer references before any node is written, so keys don't depend on which node is written first.
auto collect_mesh_material_keys(ecs::registry& registry, const std::vector<ecs::entity>& entities, serialization_context& context) -> void {
  for (const auto entity : entities) {
    if (!registry.all_of<mesh_renderer>(entity)) {
      continue;
    }

    const auto& renderer = registry.get<mesh_renderer>(entity);

    if (renderer.mesh.is_valid() && !context.has_key(renderer.mesh->id())) {
      context.key_of("static_meshes", renderer.mesh->id(), mesh_asset_name(renderer.mesh->id()));
    }

    for (const auto& material : renderer.materials) {
      if (!material.is_valid()) {
        continue;
      }

      if (material->id() == math::uuid::nil()) {
        utility::logger<"scenes">::warn("Skipping a transient material override (no file asset — extract it first)");
        continue;
      }

      if (!context.has_key(material->id())) {
        context.key_of("materials", material->id(), material->name());
      }
    }
  }

  // A mesh built by a script (owns_mesh) has no file to reference.
  for (const auto entity : entities) {
    if (!registry.all_of<instanced_mesh_renderer>(entity)) {
      continue;
    }

    const auto& renderer = registry.get<instanced_mesh_renderer>(entity);

    if (renderer.mesh.is_valid() && !renderer.owns_mesh && renderer.mesh->id() != math::uuid::nil() && !context.has_key(renderer.mesh->id())) {
      context.key_of("static_meshes", renderer.mesh->id(), mesh_asset_name(renderer.mesh->id()));
    }

    if (renderer.material.is_valid() && renderer.material->id() != math::uuid::nil() && !context.has_key(renderer.material->id())) {
      context.key_of("materials", renderer.material->id(), renderer.material->name());
    }
  }
}

// Writes one node's tag, id, parent and components. A subtree snapshot's root omits its parent, so it loads under scene::root() for the caller to reposition.
auto write_node(const component_registry& components, YAML::Node& node_yaml, ecs::registry& registry, ecs::entity entity, serialization_context& context, bool write_parent_key) -> void {
  node_yaml["tag"] = registry.get<tag>(entity).str();
  node_yaml["id"] = registry.get<id>(entity).value();

  const auto& relationship_component = registry.get<relationship>(entity);

  // Top-level nodes have the root sentinel as parent and write no parent key.
  if (write_parent_key && relationship_component.parent != ecs::null_entity && registry.all_of<id>(relationship_component.parent)) {
    node_yaml["parent"] = registry.get<id>(relationship_component.parent).value();
  }

  auto entries = YAML::Node{YAML::NodeType::Sequence};

  for (const auto& descriptor : components.descriptors()) {
    if (descriptor.write) {
      descriptor.write(descriptor.key, registry, entity, context, entries);
    }
  }

  node_yaml["components"] = entries;
}

auto read_node_components(const component_registry& components, node& target_node, const YAML::Node& node_yaml, const deserialization_context& context) -> void {
  for (const auto entry : node_yaml["components"]) {
    const auto type = entry["type"].as<std::string>();

    if (const auto descriptor = components.find(type)) {
      descriptor->read(target_node, entry, context);
    } else {
      utility::logger<"scenes">::warn("Unknown component type '{}'", type);
    }
  }
}

auto scene_serializer::build(scene& target, std::optional<std::uint32_t> membership) -> YAML::Node {
  return build(engine_components(), target, membership);
}

auto scene_serializer::build(const component_registry& components, scene& target, std::optional<std::uint32_t> membership) -> YAML::Node {
  auto& registry = target._registry;
  // Registry order is unspecified, so order-sensitive passes walk the hierarchy depth-first from the root.
  auto ordered_nodes = std::vector<ecs::entity>{};

  const auto collect = [&](this const auto& self, ecs::entity entity) -> void {
    ordered_nodes.push_back(entity);

    for (const auto child : registry.get<relationship>(entity).children) {
      self(child);
    }
  };

  const auto in_scope = [&](ecs::entity entity) {
    return !membership || target.scene_of(target.node_of(entity)) == *membership;
  };

  for (const auto entity : registry.get<relationship>(target._root).children) {
    if (in_scope(entity)) {
      collect(entity);
    }
  }

  auto context = serialization_context{};
  collect_mesh_material_keys(registry, ordered_nodes, context);

  auto nodes_node = YAML::Node{YAML::NodeType::Sequence};

  for (const auto entity : ordered_nodes) {
    auto node_yaml = YAML::Node{};
    write_node(components, node_yaml, registry, entity, context, true);

    // Scene handles are runtime-only, so only whole-world snapshots record them.
    if (!membership && registry.get<relationship>(entity).parent == target._root) {
      node_yaml["scene"] = target.scene_of(target.node_of(entity));
    }

    nodes_node.push_back(node_yaml);
  }

  auto metadata = YAML::Node{};

  metadata["name"] = target.name();

  if (target._active_camera != ecs::null_entity && in_scope(target._active_camera)) {
    metadata["camera"] = registry.get<id>(target._active_camera).value();
  }

  if (target._primary_light != ecs::null_entity && in_scope(target._primary_light)) {
    metadata["primary_light"] = registry.get<id>(target._primary_light).value();
  }

  const auto assets_node = context.assets();

  auto root = YAML::Node{};
  root["metadata"] = metadata;
  root["assets"] = assets_node;
  root["nodes"] = nodes_node;

  return root;
}

auto scene_serializer::serialize(scene& target, std::optional<std::uint32_t> membership) -> std::string {
  return serialize(engine_components(), target, membership);
}

auto scene_serializer::serialize(const component_registry& components, scene& target, std::optional<std::uint32_t> membership) -> std::string {
  auto stream = std::ostringstream{};
  stream << build(components, target, membership);
  return stream.str();
}

auto scene_serializer::save(scene& target, const std::filesystem::path& path) -> void {
  auto& project = core::engine::project();

  // Absolute paths (e.g. the play-mode snapshot under .sbx/) are already resolved.
  const auto resolved_path = path.is_absolute() ? path : project.assets_directory() / path;
  const auto content = serialize(target);

  if (!resolved_path.parent_path().empty()) {
    std::filesystem::create_directories(resolved_path.parent_path());
  }

  auto out = std::ofstream{resolved_path};
  out << content;

  utility::logger<"scenes">::info("Saved scene '{}'", resolved_path.generic_string());
}

auto scene_serializer::load(scene& target, const std::filesystem::path& path) -> void {
  auto& project = core::engine::project();

  const auto assets_directory = project.assets_directory();

  // Absolute paths are already resolved.
  const auto resolved_path = path.is_absolute() ? path : assets_directory / path;

  if (!filesystem::file_exists(resolved_path)) {
    utility::logger<"scenes">::warn("Scene '{}' does not exist", resolved_path.generic_string());
    return;
  }

  const auto root = filesystem::load_yaml(resolved_path);

  load(target, root);

  utility::logger<"scenes">::info("Loaded scene '{}'", resolved_path.generic_string());
}

auto scene_serializer::load(scene& target, const YAML::Node& root) -> void {
  load(engine_components(), target, root);
}

auto scene_serializer::load(const component_registry& components, scene& target, const YAML::Node& root) -> void {
  target._registry.clear(); // also destroys target._root, recreated next
  target._root = target._registry.create();
  target._registry.emplace<relationship>(target._root);
  target._entities_by_id.clear();
  target._active_camera = ecs::null_entity;
  target._primary_light = ecs::null_entity;

  if (const auto metadata = root["metadata"]; metadata && metadata["name"]) {
    target.set_name(metadata["name"].as<std::string>());
  }

  load_into(components, target, root, target._active_membership, true);
}

auto scene_serializer::load_into(scene& target, const YAML::Node& source, std::uint32_t membership, bool take_camera) -> void {
  load_into(engine_components(), target, source, membership, take_camera);
}

auto scene_serializer::load_into(const component_registry& components, scene& target, const YAML::Node& source, std::uint32_t membership, bool take_camera) -> void {
  const auto collides = [&] {
    for (const auto node_yaml : source["nodes"]) {
      if (target.contains(node_yaml["id"].as<math::uuid>())) {
        return true;
      }
    }

    return false;
  }();

  // The same scene loaded twice: a fresh id per node, with references inside the scene remapped. The metadata camera/light then no longer resolve, and are skipped below.
  const auto root = collides ? with_fresh_ids(source) : source;

  const auto context = deserialization_context{root};

  const auto nodes_node = root["nodes"];

  // Pass 1: create every node with its id, so references resolve.
  for (const auto node_yaml : nodes_node) {
    auto created = target._create_node(node_yaml["tag"].as<std::string>(), local_transform{}, node_yaml["id"].as<math::uuid>());

    const auto recorded = node_yaml["scene"];

    target._registry.emplace_or_replace<scene_membership>(created._entity, recorded ? recorded.as<std::uint32_t>() : membership);
  }

  // Pass 2: tag, parent and components.
  for (const auto node_yaml : nodes_node) {
    auto node = target.find(node_yaml["id"].as<math::uuid>());

    if (const auto parent = node_yaml["parent"]) {
      auto parent_node = target.find(parent.as<math::uuid>());

      node.set_parent(parent_node);
    }

    read_node_components(components, node, node_yaml, context);
  }

  if (const auto metadata = root["metadata"]) {
    if (const auto camera = metadata["camera"]; camera && (take_camera || !target.has_active_camera())) {
      if (const auto found = target.find(camera.as<math::uuid>()); found.is_valid()) {
        target.set_active_camera(found);
      }
    }

    if (const auto primary_light = metadata["primary_light"]; primary_light && (take_camera || !target.has_primary_light())) {
      if (const auto found = target.find(primary_light.as<math::uuid>()); found.is_valid()) {
        target.set_primary_light(found);
      }
    }
  }

  // Prefabs may have changed since the scene was saved; resync now.
  sync_prefab_instances(components, target);
}

auto scene_serializer::serialize_subtree(scene& target, node subtree_root) -> YAML::Node {
  return serialize_subtree(engine_components(), target, subtree_root);
}

auto scene_serializer::serialize_subtree(const component_registry& components, scene& target, node subtree_root) -> YAML::Node {
  auto& registry = target._registry;
  auto ordered_nodes = std::vector<ecs::entity>{};

  const auto collect = [&](this const auto& self, ecs::entity entity) -> void {
    ordered_nodes.push_back(entity);

    for (const auto child : registry.get<relationship>(entity).children) {
      self(child);
    }
  };

  collect(subtree_root._entity);

  auto context = serialization_context{};
  collect_mesh_material_keys(registry, ordered_nodes, context);

  auto nodes_node = YAML::Node{YAML::NodeType::Sequence};

  for (const auto entity : ordered_nodes) {
    auto node_yaml = YAML::Node{};
    write_node(components, node_yaml, registry, entity, context, entity != subtree_root._entity);
    nodes_node.push_back(node_yaml);
  }

  const auto assets_node = context.assets();

  auto root = YAML::Node{};
  root["assets"] = assets_node;
  root["nodes"] = nodes_node;

  return root;
}

auto scene_serializer::deserialize_subtree(scene& target, const YAML::Node& snapshot) -> node {
  return deserialize_subtree(engine_components(), target, snapshot);
}

auto scene_serializer::deserialize_subtree(const component_registry& components, scene& target, const YAML::Node& snapshot) -> node {
  const auto context = deserialization_context{snapshot};
  const auto nodes_node = snapshot["nodes"];

  // Pass 1: create every node with its id; index 0 is always the subtree root.
  for (const auto node_yaml : nodes_node) {
    target._create_node(node_yaml["tag"].as<std::string>(), local_transform{}, node_yaml["id"].as<math::uuid>());
  }

  const auto root_id = nodes_node[0]["id"].as<math::uuid>();

  // Pass 2: tag, parent and components; the root has no parent key and stays under the scene root for the caller to reposition.
  for (const auto node_yaml : nodes_node) {
    auto node = target.find(node_yaml["id"].as<math::uuid>());

    if (const auto parent = node_yaml["parent"]) {
      auto parent_node = target.find(parent.as<math::uuid>());

      node.set_parent(parent_node);
    }

    read_node_components(components, node, node_yaml, context);
  }

  return target.find(root_id);
}

// Rewrites every node id in a snapshot, and every reference between its nodes, through id_remap; ids it doesn't hold stay.
auto remap_snapshot_ids(YAML::Node& snapshot, const std::unordered_map<math::uuid, math::uuid>& id_remap) -> void {
  const auto remap = [&](YAML::Node value) {
    if (!value) {
      return;
    }

    if (const auto entry = id_remap.find(value.as<math::uuid>()); entry != id_remap.end()) {
      value = entry->second;
    }
  };

  for (auto node_yaml : snapshot["nodes"]) {
    remap(node_yaml["id"]);
    remap(node_yaml["parent"]);

    for (auto component : node_yaml["components"]) {
      const auto type = component["type"].as<std::string>();

      if (type == "canvas") {
        remap(component["camera"]);
      } else if (type == "ui_toggle") {
        remap(component["group"]);
      } else if (type == "ui_scroll_rect") {
        remap(component["content"]);
      } else if (type == "script") {
        for (auto field : component["fields"]) {
          if (field["kind"].as<std::string>() == "node") {
            remap(field["value"]);
          }
        }
      }
    }
  }
}

auto scene_serializer::with_fresh_ids(const YAML::Node& snapshot) -> YAML::Node {
  auto copy = YAML::Clone(snapshot);
  auto id_remap = std::unordered_map<math::uuid, math::uuid>{};

  for (const auto node_yaml : copy["nodes"]) {
    id_remap.emplace(node_yaml["id"].as<math::uuid>(), math::uuid::create());
  }

  remap_snapshot_ids(copy, id_remap);

  return copy;
}

auto find_node_entry(const YAML::Node& nodes_sequence, const math::uuid& member_id) -> YAML::Node {
  for (const auto entry : nodes_sequence) {
    if (entry["id"].as<math::uuid>() == member_id) {
      return entry;
    }
  }

  return YAML::Node{};
}

// Replaces every component_key entry in target_components with source_components' entries of that type (0, 1, or several for "script").
auto replace_component_entries(YAML::Node target_components, const YAML::Node& source_components, std::string_view component_key) -> void {
  for (auto index = target_components.size(); index-- > 0u;) {
    if (target_components[index]["type"].as<std::string>() == component_key) {
      target_components.remove(index);
    }
  }

  if (!source_components) {
    return;
  }

  for (const auto entry : source_components) {
    if (entry["type"].as<std::string>() == component_key) {
      target_components.push_back(entry);
    }
  }
}

// Applies only node_entry's component_key components onto target_node; the merge step behind prefab sync and revert. Scripts can repeat, so their component is cleared first.
auto apply_component_key(const component_registry& components, node target_node, const YAML::Node& node_entry, const deserialization_context& context, std::string_view component_key) -> void {
  if (component_key == "script") {
    target_node.remove_component<script_component>();
  }

  auto matches = YAML::Node{YAML::NodeType::Sequence};

  if (const auto entries = node_entry["components"]) {
    for (const auto entry : entries) {
      if (entry["type"].as<std::string>() == component_key) {
        matches.push_back(entry);
      }
    }
  }

  auto scratch = YAML::Node{};
  scratch["components"] = matches;

  read_node_components(components, target_node, scratch, context);
}

auto find_component_entry(const YAML::Node& node_entry, std::string_view component_key) -> YAML::Node {
  if (const auto components = node_entry["components"]) {
    for (const auto entry : components) {
      if (entry["type"].as<std::string>() == component_key) {
        return entry;
      }
    }
  }

  return YAML::Node{};
}

// The entity's component_key entry as write_node emits it; seed keys from the prefab's snapshot so asset keys match.
auto live_component_entry(const component_registry& components, ecs::registry& registry, ecs::entity entity, serialization_context& context, std::string_view component_key) -> YAML::Node {
  collect_mesh_material_keys(registry, {entity}, context);

  auto scratch = YAML::Node{};
  write_node(components, scratch, registry, entity, context, false);

  return find_component_entry(scratch, component_key);
}

// The fields of live that differ from prefab ("type" excluded); both must be keyed against the same table.
auto differing_fields(const YAML::Node& live, const YAML::Node& prefab) -> std::vector<std::string> {
  auto fields = std::vector<std::string>{};

  for (const auto entry : live) {
    const auto field = entry.first.as<std::string>();

    if (field == "type") {
      continue;
    }

    if (!prefab[field] || YAML::Dump(prefab[field]) != YAML::Dump(entry.second)) {
      fields.push_back(field);
    }
  }

  return fields;
}

// base with `fields` taken from `from` (fields `from` lacks are dropped).
auto with_fields_from(const YAML::Node& base, const YAML::Node& from, const std::vector<std::string>& fields) -> YAML::Node {
  auto merged = YAML::Clone(base);

  for (const auto& field : fields) {
    if (from[field]) {
      merged[field] = YAML::Clone(from[field]);
    } else {
      merged.remove(field);
    }
  }

  return merged;
}

auto apply_component_entry(const component_registry& components, node target_node, const YAML::Node& entry, const serialization_context& keys, std::string_view component_key) -> void {
  auto assets_document = YAML::Node{};
  assets_document["assets"] = keys.assets();

  auto node_entry = YAML::Node{};
  node_entry["components"].push_back(entry);

  apply_component_key(components, target_node, node_entry, deserialization_context{assets_document}, component_key);
}

// The prefab instance root above a member node; only the root carries prefab_instance. Invalid if the node isn't in an instance.
auto find_prefab_instance_root(scene& target, node member_node) -> node {
  if (!member_node.has_component<prefab_member>()) {
    return node{};
  }

  auto current = member_node;

  while (current.is_valid() && !current.has_component<prefab_instance>()) {
    auto parent = target.node_of(current.get_component<relationship>().parent);
    current = parent;
  }

  return (current.is_valid() && current.has_component<prefab_instance>()) ? current : node{};
}

// A subtree snapshot as prefab content: instancing adds every prefab_member and the root's prefab_instance itself, so the source instance's own markers are dropped (a nested instance's prefab_instance stays).
auto strip_instance_markers(YAML::Node& snapshot) -> void {
  auto is_root = true;

  for (auto node_yaml : snapshot["nodes"]) {
    auto kept = YAML::Node{YAML::NodeType::Sequence};

    for (const auto entry : node_yaml["components"]) {
      const auto type = entry["type"].as<std::string>();

      if (type != "prefab_member" && !(is_root && type == "prefab_instance")) {
        kept.push_back(entry);
      }
    }

    node_yaml["components"] = kept;
    is_root = false;
  }
}

// Commits a snapshot as the prefab's content and saves it if the prefab is a saved asset.
auto save_prefab_snapshot(assets::prefab_handle& prefab, YAML::Node snapshot) -> void {
  auto& assets_module = core::engine::get_module<assets::assets_module>();

  // Generated from a model and rewritten whenever it is reimported, so an edit here would be lost.
  if (prefab->generated_from() != math::uuid::nil()) {
    utility::logger<"scenes">::warn("Prefab '{}' is generated from a model and read-only; create a prefab from the node to customise it", prefab->name());
    return;
  }

  assets_module.update_prefab(prefab, std::move(snapshot));

  if (const auto path = assets_module.path_of(prefab->id()); !path.empty()) {
    assets_module.save_prefab(prefab, path);
  }
}

auto scene_serializer::create_prefab_from_node(scene& source, node subtree_root, std::string name) -> assets::prefab_handle {
  auto snapshot = serialize_subtree(source, subtree_root);
  strip_instance_markers(snapshot);

  return core::engine::get_module<assets::assets_module>().create_prefab(std::move(snapshot), std::move(name));
}

auto scene_serializer::attach_prefab_instance(scene& target, node subtree_root, assets::prefab_handle prefab) -> void {
  const auto tag_member = [&](this const auto& self, node current) -> void {
    current.get_or_add_component<prefab_member>() = prefab_member{current.id()};

    for (const auto child : current.get_component<relationship>().children) {
      auto child_node = target.node_of(child);
      self(child_node);
    }
  };

  tag_member(subtree_root);

  // A node that was already an instance (of this or another prefab) becomes a fresh instance of the new one.
  subtree_root.get_or_add_component<prefab_instance>() = prefab_instance{prefab, prefab.generation()};
}

auto scene_serializer::instantiate_prefab(scene& target, const assets::prefab_handle& prefab, std::optional<math::uuid> root_id, memory::observer_ptr<std::unordered_map<math::uuid, math::uuid>> out_id_remap) -> node {
  return instantiate_prefab(engine_components(), target, prefab, root_id, out_id_remap);
}

auto scene_serializer::instantiate_prefab(const component_registry& components, scene& target, const assets::prefab_handle& prefab, std::optional<math::uuid> root_id, memory::observer_ptr<std::unordered_map<math::uuid, math::uuid>> out_id_remap) -> node {
  SBX_PROFILE_SCOPE("scene_serializer::instantiate_prefab");

  if (!prefab.is_valid()) {
    return node{};
  }

  const auto& snapshot = prefab->snapshot();
  const auto context = deserialization_context{snapshot};
  const auto nodes_node = snapshot["nodes"];

  // Fresh ids per node, since instances can't share ids, except the root when root_id is given.
  auto id_remap = std::unordered_map<math::uuid, math::uuid>{};
  auto is_first = true;

  for (const auto node_yaml : nodes_node) {
    const auto old_id = node_yaml["id"].as<math::uuid>();
    const auto new_id = (is_first && root_id) ? *root_id : math::uuid::create();

    id_remap.emplace(old_id, new_id);
    is_first = false;
  }

  // Pass 1: create every node under its remapped id, tagged with its prefab-local id.
  for (const auto node_yaml : nodes_node) {
    const auto old_id = node_yaml["id"].as<math::uuid>();

    auto fresh = target._create_node(node_yaml["tag"].as<std::string>(), local_transform{}, id_remap.at(old_id));
    fresh.add_component<prefab_member>(old_id);
  }

  // Pass 2: parent and components.
  for (const auto node_yaml : nodes_node) {
    const auto old_id = node_yaml["id"].as<math::uuid>();
    auto instance_node = target.find(id_remap.at(old_id));

    if (const auto parent = node_yaml["parent"]) {
      auto parent_node = target.find(id_remap.at(parent.as<math::uuid>()));

      instance_node.set_parent(parent_node);
    }

    read_node_components(components, instance_node, node_yaml, context);
  }

  const auto root_old_id = nodes_node[0]["id"].as<math::uuid>();
  auto root = target.find(id_remap.at(root_old_id));

  root.add_component<prefab_instance>(prefab, prefab.generation());

  if (out_id_remap != nullptr) {
    *out_id_remap = std::move(id_remap);
  }

  return root;
}

auto scene_serializer::sync_prefab_instances(scene& target) -> void {
  sync_prefab_instances(engine_components(), target);
}

auto scene_serializer::sync_prefab_instances(const component_registry& components, scene& target) -> void {
  auto stale_roots = std::vector<ecs::entity>{};

  for (auto&& [entity, instance] : target.query<prefab_instance>().each()) {
    if (instance.source.is_valid() && instance.source.generation() != instance.applied_generation) {
      stale_roots.push_back(entity);
    }
  }

  // Many instances of one edited prefab share its asset-key table, built once per sync.
  auto key_tables = std::unordered_map<const assets::prefab*, deserialization_context>{};

  for (const auto root_entity : stale_roots) {
    auto root = target.node_of(root_entity);

    if (!root.is_valid()) {
      continue;
    }

    auto& instance = root.get_component<prefab_instance>();
    const auto& snapshot = instance.source->snapshot();

    auto key_table = key_tables.find(instance.source.get());

    if (key_table == key_tables.end()) {
      key_table = key_tables.emplace(instance.source.get(), deserialization_context{snapshot}).first;
    }

    const auto& context = key_table->second;
    const auto nodes_node = snapshot["nodes"];

    // The instance's nodes by member id.
    auto by_member = std::unordered_map<math::uuid, ecs::entity>{};

    const auto collect = [&](this const auto& self, ecs::entity current) -> void {
      auto current_node = target.node_of(current);

      if (const auto member = current_node.try_get_component<prefab_member>()) {
        by_member.emplace(member->member_id, current);
      }

      for (const auto child : current_node.get_component<relationship>().children) {
        self(child);
      }
    };

    collect(root_entity);

    const auto find_override = [&](const math::uuid& member_id, std::string_view key) -> const prefab_override* {
      const auto entry = std::ranges::find_if(instance.overrides, [&](const prefab_override& override_entry) {
        return override_entry.member_id == member_id && override_entry.component_key == key;
      });

      return (entry != instance.overrides.end()) ? &*entry : nullptr;
    };

    const auto is_node_removed = [&](const math::uuid& member_id) {
      return std::ranges::any_of(instance.overrides, [&](const prefab_override& override_entry) {
        return override_entry.member_id == member_id && override_entry.kind == prefab_override_kind::node_removed;
      });
    };

    for (const auto node_yaml : nodes_node) {
      const auto member_id = node_yaml["id"].as<math::uuid>();
      const auto existing = by_member.find(member_id);

      if (existing == by_member.end()) {
        if (is_node_removed(member_id)) {
          // Deleted from this instance on purpose; stays gone across resyncs.
          continue;
        }

        // A node added to the prefab since the last sync; parents precede children, so nested additions resolve in one pass.
        const auto parent_member = node_yaml["parent"] ? node_yaml["parent"].as<math::uuid>() : math::uuid::nil();
        const auto parent_entity = by_member.contains(parent_member) ? by_member.at(parent_member) : root_entity;

        auto fresh = target._create_node(node_yaml["tag"].as<std::string>(), local_transform{}, math::uuid::create());
        fresh.add_component<prefab_member>(member_id);
        read_node_components(components, fresh, node_yaml, context);

        auto parent_node = target.node_of(parent_entity);
        fresh.set_parent(parent_node);

        by_member.emplace(member_id, fresh._entity);

        continue;
      }

      auto live_node = target.node_of(existing->second);

      if (const auto entries = node_yaml["components"]) {
        auto seen_keys = std::unordered_set<std::string>{};

        for (const auto component : entries) {
          const auto key = component["type"].as<std::string>();

          if (!seen_keys.insert(key).second) {
            continue; // apply_component_key already applied every "script" entry
          }

          // The instance root's own placement is never prefab content.
          if (key == "transform" && existing->second == root_entity) {
            continue;
          }

          if (const auto* override_entry = find_override(member_id, key)) {
            // Whole-component overrides and removals keep the instance's value.
            if (override_entry->kind != prefab_override_kind::component_value || override_entry->fields.empty()) {
              continue;
            }

            // Per-field: the prefab's new entry with the overridden fields kept.
            auto keys = serialization_context{snapshot};
            const auto live = live_component_entry(components, target._registry, existing->second, keys, key);

            apply_component_entry(components, live_node, with_fields_from(component, live, override_entry->fields), keys, key);

            continue;
          }

          apply_component_key(components, live_node, node_yaml, context, key);
        }
      }
    }

    instance.applied_generation = instance.source.generation();
  }
}

auto scene_serializer::apply_prefab_override(scene& target, node source_node, std::string_view component_key) -> void {
  auto root = find_prefab_instance_root(target, source_node);

  if (!root.is_valid()) {
    return;
  }

  // mark_prefab_override never records a root transform override; this guards other callers.
  if (component_key == "transform" && source_node == root) {
    return;
  }

  auto& instance = root.get_component<prefab_instance>();

  if (!instance.source.is_valid()) {
    return;
  }

  auto snapshot = YAML::Clone(instance.source->snapshot());
  auto keys = serialization_context{snapshot};

  // write_node expects mesh keys to be registered already, as in serialize_subtree.
  collect_mesh_material_keys(target._registry, {source_node._entity}, keys);

  const auto member_id = source_node.get_component<prefab_member>().member_id;
  auto node_entry = find_node_entry(snapshot["nodes"], member_id);

  if (!node_entry) {
    return; // member_id came from this instance, so this shouldn't happen
  }

  auto scratch = YAML::Node{};
  write_node(engine_components(), scratch, target._registry, source_node._entity, keys, false);

  replace_component_entries(node_entry["components"], scratch["components"], component_key);

  snapshot["assets"] = keys.assets();

  save_prefab_snapshot(instance.source, snapshot);

  std::erase_if(instance.overrides, [&](const prefab_override& override_entry) {
    return override_entry.member_id == member_id && override_entry.component_key == component_key;
  });
}

auto scene_serializer::revert_prefab_override(scene& target, node target_node, std::string_view component_key) -> void {
  revert_prefab_override(engine_components(), target, target_node, component_key);
}

auto scene_serializer::revert_prefab_override(const component_registry& components, scene& target, node target_node, std::string_view component_key) -> void {
  auto root = find_prefab_instance_root(target, target_node);

  if (!root.is_valid()) {
    return;
  }

  // Same guard as apply_prefab_override.
  if (component_key == "transform" && target_node == root) {
    return;
  }

  auto& instance = root.get_component<prefab_instance>();

  if (!instance.source.is_valid()) {
    return;
  }

  const auto& snapshot = instance.source->snapshot();

  const auto member_id = target_node.get_component<prefab_member>().member_id;
  const auto node_entry = find_node_entry(snapshot["nodes"], member_id);

  if (node_entry) {
    apply_component_key(components, target_node, node_entry, deserialization_context{snapshot}, component_key);
  }

  std::erase_if(instance.overrides, [&](const prefab_override& override_entry) {
    return override_entry.member_id == member_id && override_entry.component_key == component_key;
  });
}

auto scene_serializer::mark_prefab_override(scene& target, node member_node, std::string_view component_key, prefab_override_kind kind) -> void {
  mark_prefab_override(engine_components(), target, member_node, component_key, kind);
}

auto scene_serializer::mark_prefab_override(const component_registry& components, scene& target, node member_node, std::string_view component_key, prefab_override_kind kind) -> void {
  auto root = find_prefab_instance_root(target, member_node);

  if (!root.is_valid()) {
    return;
  }

  // The instance root's placement is never prefab content.
  if (component_key == "transform" && member_node == root) {
    return;
  }

  auto& instance = root.get_component<prefab_instance>();
  const auto member_id = member_node.get_component<prefab_member>().member_id;

  const auto matches = [&](const prefab_override& override_entry) {
    return override_entry.member_id == member_id && override_entry.component_key == component_key;
  };

  // Records exactly the fields that differ from the prefab, and none means no override. Scripts and components the prefab lacks stay whole-component.
  auto fields = std::vector<std::string>{};

  if (kind == prefab_override_kind::component_value && component_key != "script" && instance.source.is_valid()) {
    const auto& snapshot = instance.source->snapshot();

    if (const auto prefab_entry = find_component_entry(find_node_entry(snapshot["nodes"], member_id), component_key)) {
      auto keys = serialization_context{snapshot};
      fields = differing_fields(live_component_entry(components, target._registry, member_node._entity, keys, component_key), prefab_entry);

      if (fields.empty()) {
        std::erase_if(instance.overrides, matches);
        return;
      }
    }
  }

  if (const auto existing = std::ranges::find_if(instance.overrides, matches); existing != instance.overrides.end()) {
    existing->kind = kind;
    existing->fields = std::move(fields);
    return;
  }

  instance.overrides.push_back(prefab_override{member_id, std::string{component_key}, kind, std::move(fields)});
}

auto scene_serializer::revert_prefab_override_field(scene& target, node target_node, std::string_view component_key, std::string_view field) -> void {
  auto root = find_prefab_instance_root(target, target_node);

  if (!root.is_valid()) {
    return;
  }

  auto& instance = root.get_component<prefab_instance>();

  if (!instance.source.is_valid()) {
    return;
  }

  const auto member_id = target_node.get_component<prefab_member>().member_id;
  const auto& snapshot = instance.source->snapshot();
  const auto prefab_entry = find_component_entry(find_node_entry(snapshot["nodes"], member_id), component_key);

  if (!prefab_entry) {
    return;
  }

  const auto& components = engine_components();

  auto keys = serialization_context{snapshot};
  const auto live = live_component_entry(components, target._registry, target_node._entity, keys, component_key);

  apply_component_entry(components, target_node, with_fields_from(live, prefab_entry, {std::string{field}}), keys, component_key);

  // Re-diffs against the prefab, dropping resolved fields and converting legacy whole-component overrides to per-field.
  mark_prefab_override(components, target, target_node, component_key, prefab_override_kind::component_value);
}

auto scene_serializer::prefab_overrides_of(scene& target, node member_node) -> std::vector<prefab_override> {
  auto root = find_prefab_instance_root(target, member_node);

  if (!root.is_valid()) {
    return {};
  }

  const auto member_id = member_node.get_component<prefab_member>().member_id;
  const auto& instance = root.get_component<prefab_instance>();

  auto result = std::vector<prefab_override>{};

  for (const auto& override_entry : instance.overrides) {
    if (override_entry.member_id == member_id && override_entry.kind != prefab_override_kind::node_removed) {
      result.push_back(override_entry);
    }
  }

  return result;
}

auto scene_serializer::update_prefab_from_node(scene& source, node instance_root) -> void {
  if (!instance_root.has_component<prefab_instance>()) {
    return;
  }

  auto& instance = instance_root.get_component<prefab_instance>();

  if (!instance.source.is_valid()) {
    return;
  }

  // The prefab keeps its own node ids, which every instance matches its nodes by, not this instance's ids.
  auto snapshot = serialize_subtree(source, instance_root);
  auto to_member = std::unordered_map<math::uuid, math::uuid>{};

  for (const auto node_yaml : snapshot["nodes"]) {
    const auto id = node_yaml["id"].as<math::uuid>();
    auto entity = source.find(id);

    if (const auto member = entity.try_get_component<prefab_member>()) {
      to_member.emplace(id, member->member_id);
    } else {
      // Added to this instance; from now on a member under its own id.
      entity.add_component<prefab_member>(id);
    }
  }

  remap_snapshot_ids(snapshot, to_member);
  strip_instance_markers(snapshot);

  save_prefab_snapshot(instance.source, snapshot);

  instance.overrides.clear();
  instance.applied_generation = instance.source.generation();
}

} // namespace sbx::scenes
