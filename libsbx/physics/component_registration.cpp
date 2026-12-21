// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/physics/component_registration.hpp>

#include <cmath>
#include <string>
#include <string_view>
#include <variant>

#include <yaml-cpp/yaml.h>

#include <libsbx/utility/logger.hpp>
#include <libsbx/utility/overload.hpp>

#include <libsbx/core/engine.hpp>

#include <libsbx/assets/assets_module.hpp>

#include <libsbx/physics/character_controller.hpp>
#include <libsbx/physics/collider.hpp>
#include <libsbx/physics/convex_hull_cache.hpp>
#include <libsbx/physics/nav/nav_agent.hpp>
#include <libsbx/physics/nav/nav_area.hpp>
#include <libsbx/physics/nav/nav_area_volume.hpp>
#include <libsbx/physics/rigidbody.hpp>
#include <libsbx/physics/shapes.hpp>

namespace sbx::physics {

// local_inverse_inertia isn't saved and needs both mass and shape, so whichever of body and collider is read second computes it.
auto update_local_inverse_inertia(scenes::node& target) -> void {
  if (!target.has_component<rigidbody>()) {
    return;
  }

  auto& body = target.get_component<rigidbody>();
  const auto mass = (body.inverse_mass > 0.0f) ? (1.0f / body.inverse_mass) : 0.0f;

  if (target.has_component<shape_collider>()) {
    body.local_inverse_inertia = local_inverse_inertia(target.get_component<shape_collider>().shape, mass);
  }

  // Convex mesh colliders are the only kind a dynamic body can carry.
  if (target.has_component<mesh_collider>()) {
    const auto& collider = target.get_component<mesh_collider>();

    if (collider.is_convex && collider.mesh.is_valid()) {
      auto hull_cache = convex_hull_cache{};
      const auto& hull_data = hull_cache.get_or_build(collider.mesh->id());

      body.local_inverse_inertia = local_inverse_inertia(convex_shape{convex_hull{hull_data.points, hull_data.faces}}, mass);
    }
  }
}

auto read_rigidbody(scenes::node& target, const YAML::Node& entry, const scenes::deserialization_context& context) -> void {
  scenes::read_component<rigidbody>(target, entry, context);
  update_local_inverse_inertia(target);
}

auto read_mesh_collider(scenes::node& target, const YAML::Node& entry, const scenes::deserialization_context& context) -> void {
  scenes::read_component<mesh_collider>(target, entry, context);
  update_local_inverse_inertia(target);
}

// The shape is a variant, written as its kind and that kind's dimensions.
auto write_shape_collider(std::string_view key, ecs::registry& registry, ecs::entity entity, [[maybe_unused]] scenes::serialization_context& context, YAML::Node& components) -> void {
  if (!registry.all_of<shape_collider>(entity)) {
    return;
  }

  const auto& collider = registry.get<shape_collider>(entity);

  auto component = YAML::Node{};
  component["type"] = std::string{key};
  component["offset"] = collider.offset;
  component["rotation"] = collider.rotation;
  component["friction"] = collider.friction;
  component["restitution"] = collider.restitution;
  component["is_trigger"] = collider.is_trigger;

  // Triangles and convex hulls are internal mesh collider shapes with nothing to write.
  std::visit(utility::overload(
    [&](const sphere& shape) {
      component["shape"] = "sphere";
      component["radius"] = shape.radius;
    },
    [&](const cylinder& shape) {
      component["shape"] = "cylinder";
      component["radius"] = shape.radius;
      component["half_height"] = shape.half_height;
    },
    [&](const capsule& shape) {
      component["shape"] = "capsule";
      component["radius"] = shape.radius;
      component["half_height"] = shape.half_height;
    },
    [&](const box& shape) {
      component["shape"] = "box";
      component["half_extents"] = shape.half_extents;
    },
    [&]([[maybe_unused]] const triangle& shape) { },
    [&]([[maybe_unused]] const convex_hull& shape) { }
  ), collider.shape);

  components.push_back(component);
}

auto read_shape_collider(scenes::node& target, const YAML::Node& component, [[maybe_unused]] const scenes::deserialization_context& context) -> void {
  auto& collider = target.get_or_add_component<shape_collider>();

  const auto shape_kind = component["shape"].as<std::string>();

  if (shape_kind == "sphere") {
    collider.shape = sphere{component["radius"].as<std::float_t>()};
  } else if (shape_kind == "cylinder") {
    collider.shape = cylinder{component["radius"].as<std::float_t>(), component["half_height"].as<std::float_t>()};
  } else if (shape_kind == "capsule") {
    collider.shape = capsule{component["radius"].as<std::float_t>(), component["half_height"].as<std::float_t>()};
  } else if (shape_kind == "box") {
    collider.shape = box{component["half_extents"].as<math::vector3>()};
  } else {
    utility::logger<"physics">::warn("Unknown shape_collider shape '{}'", shape_kind);
  }

  collider.offset = component["offset"].as<math::vector3>();
  collider.rotation = component["rotation"].as<math::quaternion>();
  collider.friction = component["friction"].as<std::float_t>();
  collider.restitution = component["restitution"].as<std::float_t>();
  collider.is_trigger = component["is_trigger"].as<bool>(false);

  update_local_inverse_inertia(target);
}

auto register_components(scenes::component_registry& registry) -> void {
  registry.add<rigidbody>("rigidbody", &scenes::write_component<rigidbody>, &read_rigidbody);
  registry.add<character_controller>("character_controller");
  registry.add<nav_agent>("nav_agent");
  registry.add<nav_area>("nav_area");
  registry.add<nav_area_volume>("nav_area_volume");
  registry.add<shape_collider>("shape_collider", &write_shape_collider, &read_shape_collider);
  registry.add<mesh_collider>("mesh_collider", &scenes::write_component<mesh_collider>, &read_mesh_collider);
}

} // namespace sbx::physics
