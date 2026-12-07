// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/scenes/component_registry.hpp>

#include <cmath>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include <libsbx/utility/base64.hpp>
#include <libsbx/utility/compression.hpp>
#include <libsbx/utility/logger.hpp>
#include <libsbx/utility/overload.hpp>

#include <libsbx/canvas/components.hpp>

#include <libsbx/physics/character_controller.hpp>
#include <libsbx/physics/collider.hpp>
#include <libsbx/physics/nav/nav_agent.hpp>
#include <libsbx/physics/rigidbody.hpp>
#include <libsbx/physics/shapes.hpp>

#include <libsbx/scenes/components.hpp>
#include <libsbx/scenes/instance_buffer.hpp>

namespace sbx::scenes {

// The raw 80-byte instance records, compressed and base64-encoded: exact, compact, and the same text for the same instances.
auto encode_instances(std::span<const instance_data> instances) -> std::string {
  const auto compressed = utility::compress(instances);

  return utility::base64_encode(compressed);
}

auto decode_instances(std::string_view text, std::size_t count) -> std::vector<instance_data> {
  const auto compressed = utility::base64_decode(text);

  if (!compressed) {
    utility::logger<"scenes">::error("instanced_mesh_renderer: instances aren't valid base64, dropping them");
    return {};
  }

  return utility::decompress<instance_data>(*compressed, count);
}

// Material slots are written by index and only where a saved material is set; the mesh's own materials fill the rest on load.
auto write_mesh_renderer(std::string_view key, ecs::registry& registry, ecs::entity entity, serialization_context& context, YAML::Node& components) -> void {
  if (!registry.all_of<mesh_renderer>(entity)) {
    return;
  }

  const auto& renderer = registry.get<mesh_renderer>(entity);

  if (!renderer.mesh.is_valid()) {
    return;
  }

  auto component = YAML::Node{};
  component["type"] = std::string{key};
  component["mesh"] = context.key_of(renderer.mesh);

  auto submeshes = YAML::Node{YAML::NodeType::Sequence};

  for (auto index = std::size_t{0u}; index < renderer.materials.size(); ++index) {
    const auto& material = renderer.materials[index];

    if (material.is_valid() && material->id() != math::uuid::nil()) {
      auto submesh = YAML::Node{};
      submesh["index"] = index;
      submesh["material"] = context.key_of(material);

      submeshes.push_back(submesh);
    }
  }

  if (submeshes.size() > 0u) {
    component["submeshes"] = submeshes;
  }

  if (renderer.lod_bias != 1.0f) {
    component["lod_bias"] = renderer.lod_bias;
  }

  components.push_back(component);
}

auto read_mesh_renderer(node& target, const YAML::Node& entry, const deserialization_context& context) -> void {
  auto& renderer = target.get_or_add_component<mesh_renderer>();
  renderer.mesh = context.load<assets::mesh>(entry["mesh"]);

  sync_materials_with_mesh(renderer);

  // Derived from the mesh, never read from the file.
  if (renderer.mesh.is_valid() && renderer.mesh->skeleton().is_valid()) {
    target.get_or_add_component<skeleton_pose>().skeleton = renderer.mesh->skeleton();
  }

  if (entry["lod_bias"]) {
    renderer.lod_bias = entry["lod_bias"].as<std::float_t>();
  }

  if (const auto submeshes = entry["submeshes"]) {
    for (const auto submesh : submeshes) {
      const auto index = submesh["index"].as<std::size_t>();

      if (renderer.materials.size() <= index) {
        renderer.materials.resize(index + 1u);
      }

      renderer.materials[index] = context.load<assets::material>(submesh["material"]);
    }
  }
}

// skeleton_pose isn't written: it's derived from the mesh's skeleton on load. Parameter values aren't persisted either; loads start from the graph's defaults.
auto write_animator(std::string_view key, ecs::registry& registry, ecs::entity entity, serialization_context& context, YAML::Node& components) -> void {
  if (!registry.all_of<animator>(entity)) {
    return;
  }

  const auto& anim = registry.get<animator>(entity);

  if (!anim.graph.is_valid()) {
    return;
  }

  if (anim.graph->id() == math::uuid::nil()) {
    utility::logger<"scenes">::warn("Skipping a transient animation_graph override (no file asset — save it first)");
    return;
  }

  auto component = YAML::Node{};
  component["type"] = std::string{key};
  component["graph"] = context.key_of(anim.graph);
  component["playing"] = anim.playing;

  // Written only when changed: the editor finds unsaved changes by comparing a fresh serialization with the file, so scenes saved before these existed must serialize unchanged.
  const auto defaults = animator{};

  if (anim.apply_root_motion != defaults.apply_root_motion) component["apply_root_motion"] = anim.apply_root_motion;
  if (anim.root_motion_joint != defaults.root_motion_joint) component["root_motion_joint"] = anim.root_motion_joint;
  if (anim.bake_vertical_root_motion != defaults.bake_vertical_root_motion) component["bake_vertical_root_motion"] = anim.bake_vertical_root_motion;
  if (anim.bake_root_rotation != defaults.bake_root_rotation) component["bake_root_rotation"] = anim.bake_root_rotation;

  if (!anim.ik_chains.empty()) {
    auto chains = YAML::Node{YAML::NodeType::Sequence};

    for (const auto& chain : anim.ik_chains) {
      auto chain_node = YAML::Node{};
      chain_node["name"] = chain.name;
      chain_node["end_joint"] = chain.end_joint;
      chain_node["foot_placement"] = chain.foot_placement;
      chains.push_back(chain_node);
    }

    component["ik_chains"] = chains;
  }

  if (anim.look_at_joint != defaults.look_at_joint) component["look_at_joint"] = anim.look_at_joint;
  if (anim.look_at_spine_joints != defaults.look_at_spine_joints) component["look_at_spine_joints"] = anim.look_at_spine_joints;
  if (anim.look_at_clamp != defaults.look_at_clamp) component["look_at_clamp"] = anim.look_at_clamp;
  if (anim.foot_reach != defaults.foot_reach) component["foot_reach"] = anim.foot_reach;
  if (anim.foot_ground_layers.bits != defaults.foot_ground_layers.bits) component["foot_ground_layers"] = anim.foot_ground_layers.bits;

  components.push_back(component);
}

auto read_animator(node& target, const YAML::Node& entry, const deserialization_context& context) -> void {
  auto& anim = target.get_or_add_component<animator>();

  if (entry["graph"]) {
    anim.set_graph(context.load<assets::animation_graph>(entry["graph"]));
  }

  anim.playing = entry["playing"] ? entry["playing"].as<bool>() : true;

  if (entry["apply_root_motion"]) anim.apply_root_motion = entry["apply_root_motion"].as<bool>();
  if (entry["root_motion_joint"]) anim.root_motion_joint = entry["root_motion_joint"].as<std::string>();
  if (entry["bake_vertical_root_motion"]) anim.bake_vertical_root_motion = entry["bake_vertical_root_motion"].as<bool>();
  if (entry["bake_root_rotation"]) anim.bake_root_rotation = entry["bake_root_rotation"].as<bool>();

  if (const auto chains = entry["ik_chains"]) {
    for (const auto chain_node : chains) {
      auto& chain = anim.ik_chains.emplace_back();
      chain.name = chain_node["name"].as<std::string>("");
      chain.end_joint = chain_node["end_joint"].as<std::string>("");
      chain.foot_placement = chain_node["foot_placement"].as<bool>(false);
    }
  }

  if (entry["look_at_joint"]) anim.look_at_joint = entry["look_at_joint"].as<std::string>();
  if (entry["look_at_spine_joints"]) anim.look_at_spine_joints = entry["look_at_spine_joints"].as<std::uint32_t>();
  if (entry["look_at_clamp"]) anim.look_at_clamp = entry["look_at_clamp"].as<std::float_t>();
  if (entry["foot_reach"]) anim.foot_reach = entry["foot_reach"].as<std::float_t>();
  if (entry["foot_ground_layers"]) anim.foot_ground_layers.bits = entry["foot_ground_layers"].as<std::uint32_t>();
}

// A mesh built by a script (owns_mesh) has no file to reference; the instances are written as encode_instances() text.
auto write_instanced_mesh_renderer(std::string_view key, ecs::registry& registry, ecs::entity entity, serialization_context& context, YAML::Node& components) -> void {
  if (!registry.all_of<instanced_mesh_renderer>(entity)) {
    return;
  }

  const auto& renderer = registry.get<instanced_mesh_renderer>(entity);

  auto component = YAML::Node{};
  component["type"] = std::string{key};

  if (renderer.mesh.is_valid() && !renderer.owns_mesh && renderer.mesh->id() != math::uuid::nil()) {
    component["mesh"] = context.key_of(renderer.mesh);
  }

  if (renderer.material.is_valid() && renderer.material->id() != math::uuid::nil()) {
    component["material"] = context.key_of(renderer.material);
  }

  if (renderer.lod_bias != 1.0f) {
    component["lod_bias"] = renderer.lod_bias;
  }

  if (renderer.data && !renderer.data->empty()) {
    component["instance_count"] = renderer.data->size();
    component["instances"] = encode_instances(*renderer.data);
  }

  components.push_back(component);
}

auto read_instanced_mesh_renderer(node& target, const YAML::Node& entry, const deserialization_context& context) -> void {
  auto& renderer = target.get_or_add_component<instanced_mesh_renderer>();

  // assets_module only when an asset is referenced, so asset-free scenes load without an engine.
  renderer.mesh = entry["mesh"] ? context.load<assets::mesh>(entry["mesh"]) : assets::mesh_handle{};
  renderer.material = entry["material"] ? context.load<assets::material>(entry["material"]) : assets::material_handle{};
  renderer.lod_bias = entry["lod_bias"].as<std::float_t>(1.0f);
  renderer.owns_mesh = false;

  const auto count = entry["instance_count"].as<std::size_t>(0u);
  auto instances = (count > 0u && entry["instances"]) ? decode_instances(entry["instances"].as<std::string>(), count) : std::vector<instance_data>{};
  renderer.data = instances.empty() ? nullptr : std::make_shared<const std::vector<instance_data>>(std::move(instances));
}

// One entry per script, each with its overridden fields tagged by kind.
auto write_scripts(std::string_view key, ecs::registry& registry, ecs::entity entity, [[maybe_unused]] serialization_context& context, YAML::Node& components) -> void {
  if (!registry.all_of<script_component>(entity)) {
    return;
  }

  for (const auto& entry : registry.get<script_component>(entity).scripts) {
    auto component = YAML::Node{};
    component["type"] = std::string{key};
    component["class_name"] = entry.class_name;

    if (entry.script != math::uuid::nil()) {
      component["script"] = entry.script.value();
    }

    auto fields = YAML::Node{YAML::NodeType::Sequence};

    for (const auto& field : entry.field_overrides) {
      auto field_node = YAML::Node{};
      field_node["name"] = field.name;

      switch (field.type) {
        case script_field_type::float32: field_node["kind"] = "float"; field_node["value"] = field.float_value; break;
        case script_field_type::int32: field_node["kind"] = "int"; field_node["value"] = field.int_value; break;
        case script_field_type::boolean: field_node["kind"] = "bool"; field_node["value"] = field.bool_value; break;
        case script_field_type::string: field_node["kind"] = "string"; field_node["value"] = field.string_value; break;
        case script_field_type::vector2: field_node["kind"] = "vector2"; field_node["value"] = field.vector2_value; break;
        case script_field_type::vector3: field_node["kind"] = "vector3"; field_node["value"] = field.vector3_value; break;
        case script_field_type::node: field_node["kind"] = "node"; field_node["value"] = field.node_value.value(); break;
        case script_field_type::layer_mask: field_node["kind"] = "layer_mask"; field_node["value"] = field.layer_mask_value; break;
        case script_field_type::material: field_node["kind"] = "material"; field_node["value"] = field.material_value.value(); break;
        case script_field_type::color: field_node["kind"] = "color"; field_node["value"] = field.color_value; break;
        case script_field_type::enumeration: field_node["kind"] = "enum"; field_node["value"] = field.int_value; break;
        case script_field_type::texture: field_node["kind"] = "texture"; field_node["value"] = field.texture_value.value(); break;
        case script_field_type::audio_clip: field_node["kind"] = "audio_clip"; field_node["value"] = field.audio_clip_value.value(); break;
        case script_field_type::mesh: field_node["kind"] = "mesh"; field_node["value"] = field.mesh_value.value(); break;
      }

      fields.push_back(field_node);
    }

    component["fields"] = fields;
    components.push_back(component);
  }
}

auto read_script(node& target, const YAML::Node& component, [[maybe_unused]] const deserialization_context& context) -> void {
  auto& scripts = target.get_or_add_component<script_component>();

  auto entry = script_entry{};
  entry.class_name = component["class_name"].as<std::string>();
  entry.script = component["script"].as<math::uuid>(math::uuid::nil());

  if (const auto fields = component["fields"]) {
    for (const auto field_yaml : fields) {
      auto field = script_field_override{};
      field.name = field_yaml["name"].as<std::string>();

      const auto kind = field_yaml["kind"].as<std::string>();

      if (kind == "float") {
        field.type = script_field_type::float32;
        field.float_value = field_yaml["value"].as<std::float_t>();
      } else if (kind == "int") {
        field.type = script_field_type::int32;
        field.int_value = field_yaml["value"].as<std::int64_t>();
      } else if (kind == "bool") {
        field.type = script_field_type::boolean;
        field.bool_value = field_yaml["value"].as<bool>();
      } else if (kind == "string") {
        field.type = script_field_type::string;
        field.string_value = field_yaml["value"].as<std::string>();
      } else if (kind == "vector2") {
        field.type = script_field_type::vector2;
        field.vector2_value = field_yaml["value"].as<math::vector2>();
      } else if (kind == "vector3") {
        field.type = script_field_type::vector3;
        field.vector3_value = field_yaml["value"].as<math::vector3>();
      } else if (kind == "node") {
        field.type = script_field_type::node;
        field.node_value = field_yaml["value"].as<math::uuid>();
      } else if (kind == "layer_mask") {
        field.type = script_field_type::layer_mask;
        field.layer_mask_value = field_yaml["value"].as<std::uint32_t>();
      } else if (kind == "material") {
        field.type = script_field_type::material;
        field.material_value = field_yaml["value"].as<math::uuid>();
      } else if (kind == "color") {
        field.type = script_field_type::color;
        field.color_value = field_yaml["value"].as<math::color>();
      } else if (kind == "enum") {
        field.type = script_field_type::enumeration;
        field.int_value = field_yaml["value"].as<std::int64_t>();
      } else if (kind == "texture") {
        field.type = script_field_type::texture;
        field.texture_value = field_yaml["value"].as<math::uuid>();
      } else if (kind == "audio_clip") {
        field.type = script_field_type::audio_clip;
        field.audio_clip_value = field_yaml["value"].as<math::uuid>();
      } else if (kind == "mesh") {
        field.type = script_field_type::mesh;
        field.mesh_value = field_yaml["value"].as<math::uuid>();
      }

      entry.field_overrides.push_back(std::move(field));
    }
  }

  scripts.scripts.push_back(std::move(entry));
}

// The shape variant is flattened into the entry: a `shape` name and that shape's own keys.
auto write_shape_collider(std::string_view key, ecs::registry& registry, ecs::entity entity, [[maybe_unused]] serialization_context& context, YAML::Node& components) -> void {
  if (!registry.all_of<physics::shape_collider>(entity)) {
    return;
  }

  const auto& collider = registry.get<physics::shape_collider>(entity);

  auto component = YAML::Node{};
  component["type"] = std::string{key};
  component["offset"] = collider.offset;
  component["rotation"] = collider.rotation;
  component["friction"] = collider.friction;
  component["restitution"] = collider.restitution;
  component["is_trigger"] = collider.is_trigger;

  // Triangles and convex hulls are internal mesh collider shapes with nothing to write.
  std::visit(utility::overload(
    [&](const physics::sphere& shape) {
      component["shape"] = "sphere";
      component["radius"] = shape.radius;
    },
    [&](const physics::cylinder& shape) {
      component["shape"] = "cylinder";
      component["radius"] = shape.radius;
      component["half_height"] = shape.half_height;
    },
    [&](const physics::capsule& shape) {
      component["shape"] = "capsule";
      component["radius"] = shape.radius;
      component["half_height"] = shape.half_height;
    },
    [&](const physics::box& shape) {
      component["shape"] = "box";
      component["half_extents"] = shape.half_extents;
    },
    [&]([[maybe_unused]] const physics::triangle& shape) { },
    [&]([[maybe_unused]] const physics::convex_hull& shape) { }
  ), collider.shape);

  components.push_back(component);
}

auto read_shape_collider(node& target, const YAML::Node& component, [[maybe_unused]] const deserialization_context& context) -> void {
  auto& collider = target.get_or_add_component<physics::shape_collider>();

  const auto shape_kind = component["shape"].as<std::string>();

  if (shape_kind == "sphere") {
    collider.shape = physics::sphere{component["radius"].as<std::float_t>()};
  } else if (shape_kind == "cylinder") {
    collider.shape = physics::cylinder{component["radius"].as<std::float_t>(), component["half_height"].as<std::float_t>()};
  } else if (shape_kind == "capsule") {
    collider.shape = physics::capsule{component["radius"].as<std::float_t>(), component["half_height"].as<std::float_t>()};
  } else if (shape_kind == "box") {
    collider.shape = physics::box{component["half_extents"].as<math::vector3>()};
  } else {
    utility::logger<"scenes">::warn("Unknown shape_collider shape '{}'", shape_kind);
  }

  collider.offset = component["offset"].as<math::vector3>();
  collider.rotation = component["rotation"].as<math::quaternion>();
  collider.friction = component["friction"].as<std::float_t>();
  collider.restitution = component["restitution"].as<std::float_t>();
  collider.is_trigger = component["is_trigger"].as<bool>(false);
}

auto write_prefab_instance(std::string_view key, ecs::registry& registry, ecs::entity entity, serialization_context& context, YAML::Node& components) -> void {
  if (!registry.all_of<prefab_instance>(entity)) {
    return;
  }

  const auto& instance = registry.get<prefab_instance>(entity);

  if (!instance.source.is_valid()) {
    return;
  }

  if (instance.source->id() == math::uuid::nil()) {
    utility::logger<"scenes">::warn("Skipping a transient prefab_instance override (no file asset — save it first)");
    return;
  }

  auto component = YAML::Node{};
  component["type"] = std::string{key};
  component["prefab"] = context.key_of(instance.source);
  component["applied_generation"] = instance.applied_generation;

  if (!instance.overrides.empty()) {
    auto overrides = YAML::Node{YAML::NodeType::Sequence};

    for (const auto& override_entry : instance.overrides) {
      auto override_yaml = YAML::Node{};
      override_yaml["member_id"] = override_entry.member_id.value();
      override_yaml["component_key"] = override_entry.component_key;
      override_yaml["kind"] = (override_entry.kind == prefab_override_kind::component_removed) ? "component_removed" : (override_entry.kind == prefab_override_kind::node_removed) ? "node_removed" : "component_value";

      if (!override_entry.fields.empty()) {
        override_yaml["fields"] = override_entry.fields;
      }

      overrides.push_back(override_yaml);
    }

    component["overrides"] = overrides;
  }

  components.push_back(component);
}

auto read_prefab_instance(node& target, const YAML::Node& component, const deserialization_context& context) -> void {
  auto& instance = target.get_or_add_component<prefab_instance>();

  instance.source = context.load<assets::prefab>(component["prefab"]);
  instance.applied_generation = component["applied_generation"] ? component["applied_generation"].as<std::uint64_t>() : 0u;
  instance.overrides.clear();

  if (const auto overrides = component["overrides"]) {
    for (const auto override_yaml : overrides) {
      auto override_entry = prefab_override{};
      override_entry.member_id = override_yaml["member_id"].as<math::uuid>();
      override_entry.component_key = override_yaml["component_key"].as<std::string>();

      const auto kind = override_yaml["kind"].as<std::string>();
      override_entry.kind = (kind == "component_removed") ? prefab_override_kind::component_removed : (kind == "node_removed") ? prefab_override_kind::node_removed : prefab_override_kind::component_value;

      if (const auto fields = override_yaml["fields"]) {
        override_entry.fields = fields.as<std::vector<std::string>>();
      }

      instance.overrides.push_back(std::move(override_entry));
    }
  }
}

auto register_components(component_registry& registry) -> void {
  registry.add<local_transform>("transform");
  registry.add<layer>("layer");
  registry.add<inactive>("inactive");
  registry.add<mesh_renderer>("static_mesh", &write_mesh_renderer, &read_mesh_renderer);
  registry.add<animator>("animator", &write_animator, &read_animator);
  registry.add<camera>("camera");
  registry.add<directional_light>("directional_light");
  registry.add<point_light>("point_light");
  registry.add<spot_light>("spot_light");
  registry.add<decal>("decal");
  registry.add<reflection_probe>("reflection_probe");
  registry.add<skybox>("skybox");
  registry.add<audio_source>("audio_source");
  registry.add<audio_listener>("audio_listener");
  registry.add<instanced_mesh_renderer>("instanced_mesh_renderer", &write_instanced_mesh_renderer, &read_instanced_mesh_renderer);
  registry.add<particle_effect>("particle_effect");
  registry.add<canvas::canvas>("canvas");
  registry.add<canvas::canvas_scaler>("canvas_scaler");
  registry.add<canvas::rect_transform>("rect_transform");
  registry.add<canvas::canvas_group>("canvas_group");
  registry.add<canvas::ui_image>("ui_image");
  registry.add<canvas::ui_text>("ui_text");
  registry.add<canvas::ui_button>("ui_button");
  registry.add<canvas::ui_toggle>("ui_toggle");
  registry.add<canvas::ui_slider>("ui_slider");
  registry.add<canvas::ui_scrollbar>("ui_scrollbar");
  registry.add<canvas::ui_scroll_rect>("ui_scroll_rect");
  registry.add<canvas::layout_element>("layout_element");
  registry.add<canvas::content_size_fitter>("content_size_fitter");
  registry.add<canvas::horizontal_layout_group>("horizontal_layout_group");
  registry.add<canvas::vertical_layout_group>("vertical_layout_group");
  registry.add<canvas::grid_layout_group>("grid_layout_group");
  registry.add<canvas::ui_mask>("ui_mask");
  registry.add<script_component>("script", &write_scripts, &read_script);
  registry.add<physics::rigidbody>("rigidbody");
  registry.add<physics::character_controller>("character_controller");
  registry.add<physics::nav_agent>("nav_agent");
  registry.add<physics::shape_collider>("shape_collider", &write_shape_collider, &read_shape_collider);
  registry.add<physics::mesh_collider>("mesh_collider");
  registry.add<prefab_member>("prefab_member");
  registry.add<prefab_instance>("prefab_instance", &write_prefab_instance, &read_prefab_instance);
}

} // namespace sbx::scenes
