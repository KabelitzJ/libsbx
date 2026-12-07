// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_SCENES_PREFAB_PROTOTYPE_HPP_
#define LIBSBX_SCENES_PREFAB_PROTOTYPE_HPP_

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include <yaml-cpp/yaml.h>

#include <libsbx/math/uuid.hpp>

#include <libsbx/assets/prefab.hpp>

#include <libsbx/memory/observer_ptr.hpp>

#include <libsbx/scenes/component_registry.hpp>
#include <libsbx/scenes/components.hpp>
#include <libsbx/scenes/node.hpp>
#include <libsbx/scenes/scene.hpp>

namespace sbx::scenes {

/**
 * @brief Copies every registered component @p from has onto @p to, replacing what @p to already has (its default transform and layer).
 *
 * A node's identity (id, tag, relationship) is never copied; each instance gets its own.
 *
 * @param components The registered components.
 * @param from The prototype node.
 * @param to The new instance node.
 */
auto copy_prefab_components(const component_registry& components, const node& from, node& to) -> void;

/**
 * @brief Points the references one node holds to other nodes of the same prefab (members annotated scenes::node_reference, script fields typed Node) at their counterparts in the new instance.
 *
 * Run once every node of the instance exists; references to nodes outside the prefab are left as they are.
 *
 * @param components The registered components.
 * @param instance_node A node of the new instance, with its components already copied.
 * @param remap Prototype node id to instance node id, for every node of the prefab.
 */
auto remap_prefab_node_references(const component_registry& components, node& instance_node, const std::unordered_map<math::uuid, math::uuid>& remap) -> void;

/**
 * @brief One prefab version instantiated once from its YAML snapshot into a private scene, for instances to copy from instead of parsing the snapshot again.
 *
 * The scene is never updated, simulated or seen by any system, so its runtime-only state stays exactly what a fresh load leaves, and copies of it match what the YAML path would build.
 */
struct prefab_prototype {
  std::weak_ptr<assets::prefab> source{}; // the prefab record it was built from; expired once that record is gone
  std::uint64_t generation{0u};
  std::unique_ptr<scene> nodes_scene{};
  math::uuid root_id{math::uuid::nil()};
  std::vector<math::uuid> node_ids{}; // every node of the subtree, parents before children
}; // struct prefab_prototype

/**
 * @brief The prototypes of the prefabs instantiated so far, each rebuilt when its prefab changes (a new generation) and dropped once its prefab record is gone.
 *
 * Main thread only. Owned by scenes_module; usable without a running engine for prefabs whose snapshots need no assets.
 */
class prefab_prototype_cache {

public:

  /**
   * @brief Creates an empty cache.
   *
   * @param components The serializable components prototypes are built with; must outlive the cache.
   */
  explicit prefab_prototype_cache(const component_registry& components)
  : _components{memory::make_observer(components)} { }

  /**
   * @brief The prototype of a prefab's current version, built from its snapshot on first use and after every change.
   *
   * @param prefab The prefab.
   *
   * @return The prototype; its nodes_scene is null for an invalid prefab or an empty snapshot.
   */
  [[nodiscard]] auto prototype_of(const assets::prefab_handle& prefab) -> const prefab_prototype&;

  /** @brief Drops the prototypes whose prefab record is gone, releasing the assets they hold. */
  auto prune() -> void;

  /** @brief Drops every prototype. */
  auto clear() -> void;

  [[nodiscard]] auto size() const noexcept -> std::size_t {
    return _prototypes.size();
  }

  /**
   * @brief The registered components prototypes are built and copied with.
   *
   * @return The registry.
   */
  [[nodiscard]] auto components() const noexcept -> const component_registry& {
    return *_components;
  }

private:

  [[nodiscard]] auto _build(const assets::prefab_handle& prefab) const -> prefab_prototype;

  memory::observer_ptr<const component_registry> _components;

  // Keyed by the prefab record: unsaved prefabs have no id yet, and a record outlives every handle to it.
  std::unordered_map<const assets::prefab*, prefab_prototype> _prototypes{};

}; // class prefab_prototype_cache

/**
 * @brief Instantiates a prefab's current version into a scene by copying its prototype, without parsing its snapshot.
 *
 * Matches scene_serializer::instantiate_prefab: every node gets a fresh id (@p root_id, if given, is forced onto the root, e.g. for an undo that recreates the same instance), keeps its prefab_member, and the root gets prefab_instance{prefab, its generation}.
 * Unlike the YAML path, references between the prefab's own nodes (members annotated scenes::node_reference, script fields typed Node) point at the new instance's nodes.
 * The subtree is left under @p target's root; the caller repositions or reparents it.
 *
 * @param target The scene to instantiate into.
 * @param prefab The prefab.
 * @param cache The prototypes to copy from; the prefab's is built on first use.
 * @param root_id An id to give the root instead of a fresh one.
 *
 * @return The instance's root, or an invalid node for an invalid or empty prefab.
 */
auto instantiate_prefab_prototype(scene& target, const assets::prefab_handle& prefab, prefab_prototype_cache& cache, std::optional<math::uuid> root_id = std::nullopt) -> node;

} // namespace sbx::scenes

#endif // LIBSBX_SCENES_PREFAB_PROTOTYPE_HPP_
