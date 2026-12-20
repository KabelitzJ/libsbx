// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#include <libsbx/assets/shader_graph_codegen.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <fmt/format.h>

namespace sbx::assets {

// Which stage a graph is walked for; a few input nodes are valid in only one.
enum class codegen_context : std::uint8_t {
  vertex,
  fragment
}; // enum class codegen_context

static auto codegen_context_of(shader_node_type type) -> std::optional<codegen_context> {
  switch (type) {
    case shader_node_type::input_vertex_position:
    case shader_node_type::input_vertex_normal:
    case shader_node_type::input_vertex_tangent:
    case shader_node_type::input_vertex_color:
    case shader_node_type::input_vertex_uv1:
    case shader_node_type::input_instance_position:
    case shader_node_type::world_to_object_direction:
      return codegen_context::vertex;
    case shader_node_type::input_uv:
    case shader_node_type::input_uv1:
    case shader_node_type::input_normal:
    case shader_node_type::input_view_dir:
    // Unconnected Normal/View Dir default to fragment_main's `n`/`view_dir` locals.
    case shader_node_type::fresnel_effect:
    // Both depend on the fragment's screen position.
    case shader_node_type::scene_depth:
    case shader_node_type::screen_position:
    // Backed by a fragment_main local; the vertex stage has no world position.
    case shader_node_type::input_world_position:
      return codegen_context::fragment;
    default:
      return std::nullopt; // the rest read the global `push` pointer, available in every generated function
  }
}

// The fragment's normalized screen UV, shared by Scene Depth's default UV and Screen Position's default mode.
static constexpr auto screen_uv_expression = "(input.sv_position.xy / push.frame_data->render_target_size)";

static auto component_count(const std::string& slang_type) -> std::size_t {
  if (slang_type == "float2") return 2u;
  if (slang_type == "float3") return 3u;
  if (slang_type == "float4") return 4u;
  return 1u; // "float", or anything unrecognized
}

static auto validate_shader_graph_parameters(const shader_graph::create_info& graph) -> std::optional<std::string> {
  auto used_texture_slots = std::unordered_set<std::uint32_t>{};
  auto used_components = std::uint64_t{0u};

  // The only place the budget and packing are enforced; an out-of-range slot would index past generic_params/generic_textures on the GPU.
  for (const auto& parameter : compute_shader_graph_parameters(graph.properties, graph.nodes, graph.edges)) {
    if (parameter.type == shader_property_type::texture_value) {
      if (parameter.slot >= material_max_textures) {
        return fmt::format("graph uses more than {} textures (properties plus unconnected Sample Texture nodes)", material_max_textures);
      }

      if (!used_texture_slots.insert(parameter.slot).second) {
        return fmt::format("property '{}' shares texture slot {} with another property", parameter.name, parameter.slot);
      }

      continue;
    }

    const auto count = shader_property_component_count(parameter.type);

    if (parameter.slot + count > material_max_param_components) {
      return fmt::format("graph's properties need more than the {} floats a material holds", material_max_param_components);
    }

    if (parameter.slot % shader_graph_parameter_alignment(parameter.type) != 0u) {
      return fmt::format("property '{}' is at float offset {}, which isn't aligned for its type", parameter.name, parameter.slot);
    }

    const auto mask = shader_property_component_mask(parameter.type, parameter.slot);

    if ((used_components & mask) != 0u) {
      return fmt::format("property '{}' overlaps another property's floats", parameter.name);
    }

    used_components |= mask;
  }

  for (const auto& node : graph.nodes) {
    if (node.type == shader_node_type::property && !shader_graph_find_property(graph.properties, node.property_id)) {
      return fmt::format("node {} references a property that no longer exists", node.id);
    }
  }

  return std::nullopt;
}

// Re-validates edges, Swizzle patterns and the parameter budget: hand-edited or older .shadergraph files may not have gone through the editor's checks.
static auto validate_shader_graph_types(const shader_graph::create_info& graph) -> std::optional<std::string> {
  if (auto error = validate_shader_graph_parameters(graph)) {
    return error;
  }

  auto resolver = shader_graph_type_resolver{graph.properties, graph.nodes, graph.edges};

  for (const auto& edge : graph.edges) {
    const auto source_type = resolver.output_type(edge.from_node, edge.from_pin);

    if (!resolver.accepts(edge.to_node, edge.to_pin, source_type)) {
      return fmt::format("node {} input {} does not accept the type wired into it from node {}", edge.to_node, edge.to_pin, edge.from_node);
    }
  }

  for (const auto& node : graph.nodes) {
    if (node.type != shader_node_type::swizzle) {
      continue;
    }

    const auto pattern = std::holds_alternative<std::string>(node.value) ? std::get<std::string>(node.value) : std::string{};

    if (pattern.size() != 4u) {
      return fmt::format("node {} (Swizzle) pattern must be exactly 4 characters (r/g/b/a)", node.id);
    }

    for (const auto c : pattern) {
      if (c != 'r' && c != 'g' && c != 'b' && c != 'a') {
        return fmt::format("node {} (Swizzle) pattern may only contain r/g/b/a", node.id);
      }
    }
  }

  return std::nullopt;
}

struct emitted_value {
  std::string expression;
  std::string type; // Slang type, e.g. "float3", or "" for an intentionally-unconnected optional pin
}; // struct emitted_value

// Split and Combine have several output pins, so caches and edges are keyed by (node, pin).
static auto pin_key(std::uint32_t node_id, std::uint32_t pin) -> std::uint64_t {
  return (static_cast<std::uint64_t>(node_id) << 32u) | pin;
}

// The non-scalar operand's type (Slang broadcasts scalars); float4 vs float3 resolves to float3 by dropping alpha.
static auto binary_type(const emitted_value& a, const emitted_value& b) -> const std::string& {
  if (a.type == "float") return b.type;
  if (b.type == "float") return a.type;
  if (a.type != b.type) return a.type == "float4" ? b.type : a.type;
  return a.type;
}

// The only real coercion is float4 into a float3 slot (drops alpha); everything else is an exact match or a broadcast scalar.
static auto coerce_to(const emitted_value& value, const std::string& target_type) -> std::string {
  if (value.type == "float4" && target_type == "float3") {
    return fmt::format("{}.rgb", value.expression);
  }
  return value.expression;
}

static auto join_statements(const std::vector<std::string>& statements) -> std::string {
  auto joined = std::string{};
  for (const auto& statement : statements) {
    joined += statement;
  }
  return joined;
}

// Only graphs with noise nodes include shader_graph_noise.slang.
static auto noise_helper_source_for(const shader_graph::create_info& graph) -> std::string {
  const auto uses_noise = std::ranges::any_of(graph.nodes, [](const shader_graph_node& node) {
    return node.type == shader_node_type::simple_noise || node.type == shader_node_type::voronoi;
  });
  return uses_noise ? std::string{"#include <shader_graph_noise.slang>\n"} : std::string{};
}

// Walks a graph backward from a socket's input pin in post-order, so dependencies are emitted before their users.
// Unvisited nodes never appear (dead-code elimination) and re-entering a node still on the stack is a cycle.
//
// Each node becomes a named local (e.g. `float3 add_12 = (...);`), memoized per (node, pin), so a node feeding several sockets of one function is computed once.
// One walker is shared by all sockets of a Slang function; each vertex socket is its own function and gets its own walker.
class shader_graph_codegen_walker {

public:

  // Preview overrides: the master preview packs its sampler index and Time into spare .w components to fit 128 bytes and uses a fixed Delta Time.
  // scene_depth/screen_position_preview_value replace those nodes entirely, since no preview has a real frame_data.
  shader_graph_codegen_walker(const shader_graph::create_info& graph, codegen_context context, std::string sampler_index_expression = "push.sampler_index", std::string time_expression = "push.time", std::string delta_time_expression = "push.delta_time", std::string scene_depth_preview_value = "", std::string screen_position_preview_value = "")
  : _context{context}, _properties{memory::make_observer(graph.properties)}, _sampler_index_expression{std::move(sampler_index_expression)}, _time_expression{std::move(time_expression)}, _delta_time_expression{std::move(delta_time_expression)}, _scene_depth_preview_value{std::move(scene_depth_preview_value)}, _screen_position_preview_value{std::move(screen_position_preview_value)} {
    for (const auto& node : graph.nodes) {
      _nodes_by_id.emplace(node.id, &node);
    }

    for (const auto& edge : graph.edges) {
      _incoming.emplace(pin_key(edge.to_node, edge.to_pin), pin_key(edge.from_node, edge.from_pin));
    }

    for (const auto& parameter : compute_shader_graph_parameters(graph.properties, graph.nodes, graph.edges)) {
      if (parameter.property_id == shader_property_invalid_id) {
        _inline_texture_slot_of.emplace(parameter.node_id, parameter.slot);
      }
    }
  }

  // nullopt if the pin is unconnected (the caller decides whether that's allowed) or if error() is set; check error() after every call.
  [[nodiscard]] auto visit_pin(std::uint32_t target_node, std::uint32_t pin) -> std::optional<emitted_value> {
    const auto entry = _incoming.find(pin_key(target_node, pin));

    if (entry == _incoming.end()) {
      return std::nullopt;
    }

    return _visit(static_cast<std::uint32_t>(entry->second >> 32u), static_cast<std::uint32_t>(entry->second));
  }

  [[nodiscard]] auto error() const -> const std::string& {
    return _error;
  }

  // Every emitted local's declaration, in dependency order, to prepend before the function body.
  [[nodiscard]] auto statements() const -> const std::vector<std::string>& {
    return _statements;
  }

private:

  // Pins that may stay unconnected and fall back to a default (Unity Shader Graph's defaults where it has one).
  [[nodiscard]] static auto _allows_unconnected(shader_node_type type, std::uint32_t pin) -> bool {
    if (type == shader_node_type::texture_sample) return true; // UV defaults to the mesh UV, Texture to the node's inline texture
    if (type == shader_node_type::combine) return true;
    if (type == shader_node_type::remap && pin != 0u) return true;
    if (type == shader_node_type::fresnel_effect) return true;
    if (type == shader_node_type::simple_noise) return true;
    if (type == shader_node_type::voronoi) return true;
    if (type == shader_node_type::scene_depth) return true; // UV defaults to the fragment's screen position
    return false;
  }

  [[nodiscard]] auto _visit(std::uint32_t node_id, std::uint32_t pin) -> std::optional<emitted_value> {
    if (!_error.empty()) {
      return std::nullopt;
    }

    const auto key = pin_key(node_id, pin);

    if (const auto cached = _emitted.find(key); cached != _emitted.end()) {
      return cached->second;
    }

    if (_visiting.contains(key)) {
      _error = fmt::format("cycle detected at node {}", node_id);
      return std::nullopt;
    }

    const auto entry = _nodes_by_id.find(node_id);

    if (entry == _nodes_by_id.end()) {
      _error = fmt::format("edge references unknown node {}", node_id);
      return std::nullopt;
    }

    const auto& node = *entry->second;

    if (const auto required = codegen_context_of(node.type); required && *required != _context) {
      _error = fmt::format(
        "node {} ({}) is only valid in the {} stage",
        node_id, shader_node_type_to_string(node.type), *required == codegen_context::vertex ? "Vertex" : "Fragment"
      );
      return std::nullopt;
    }

    _visiting.insert(key);

    const auto input_count = shader_node_input_count(node.type);
    auto inputs = std::vector<emitted_value>{};
    inputs.reserve(input_count);

    for (auto input_pin = std::uint32_t{0u}; input_pin < input_count; ++input_pin) {
      const auto source = _incoming.find(pin_key(node_id, input_pin));

      if (source == _incoming.end()) {
        if (_allows_unconnected(node.type, input_pin)) {
          inputs.push_back(emitted_value{"", ""});
          continue;
        }

        _error = fmt::format("node {} ({}) input {} is not connected", node_id, shader_node_type_to_string(node.type), input_pin);
        return std::nullopt;
      }

      const auto value = _visit(static_cast<std::uint32_t>(source->second >> 32u), static_cast<std::uint32_t>(source->second));

      if (!value) {
        return std::nullopt;
      }

      inputs.push_back(*value);
    }

    _visiting.erase(key);

    const auto result = _emit(node, pin, inputs);

    if (!_error.empty()) {
      return std::nullopt;
    }

    // Named after type + id (+ pin for multi-output nodes) so the generated Slang is debuggable.
    const auto var_name = pin == 0u
      ? fmt::format("{}_{}", shader_node_type_to_string(node.type), node_id)
      : fmt::format("{}_{}_{}", shader_node_type_to_string(node.type), node_id, pin);

    // A texture travels as its bindless index.
    const auto declared_type = result.type == "texture2d" ? std::string{"uint"} : result.type;

    _statements.push_back(fmt::format("  {} {} = {};\n", declared_type, var_name, result.expression));

    const auto materialized = emitted_value{var_name, result.type};

    _emitted.emplace(key, materialized);

    return materialized;
  }

  [[nodiscard]] auto _emit(const shader_graph_node& node, std::uint32_t output_pin, const std::vector<emitted_value>& inputs) -> emitted_value {
    switch (node.type) {
      case shader_node_type::input_uv: return {"uv", "float2"};
      case shader_node_type::input_uv1: return {"uv1", "float2"};
      case shader_node_type::input_normal: return {"n", "float3"};
      case shader_node_type::input_view_dir: return {"view_dir", "float3"};
      case shader_node_type::input_world_position: return {"world_position", "float3"};
      case shader_node_type::input_vertex_position: return {"v.position", "float3"};
      case shader_node_type::input_vertex_normal: return {"v.normal", "float3"};
      case shader_node_type::input_vertex_tangent: return {"v.tangent.xyz", "float3"};
      case shader_node_type::input_vertex_color: return {"v.color", "float4"};
      case shader_node_type::input_vertex_uv1: return {"apply_uv1_transform(material, v.uv1)", "float2"};
      case shader_node_type::input_instance_position: return {"mul(instance.model, float4(0.0, 0.0, 0.0, 1.0)).xyz", "float3"};
      case shader_node_type::wind_direction: return {"push.frame_data->wind.xyz", "float3"};
      case shader_node_type::wind_speed: return {"push.frame_data->wind.w", "float"};
      case shader_node_type::wind_turbulence: return {"push.frame_data->wind_gust.x", "float"};
      case shader_node_type::wind_gust_frequency: return {"push.frame_data->wind_gust.y", "float"};
      case shader_node_type::unpack_normal: return {fmt::format("unpack_tangent_normal({})", inputs[0].expression), "float3"};
      case shader_node_type::world_to_object_direction: return {fmt::format("mul(float4({}, 0.0), instance.normal).xyz", inputs[0].expression), "float3"};

      case shader_node_type::camera_position: return {"push.frame_data->camera_position.xyz", "float3"};

        // Directional light 0 is the main light, as in evaluate_lit_surface. This is the light's travel direction (light -> surface), like Unity's Main Light Direction node.
        // Falls back to (0,-1,0) when the scene has no directional light.
      case shader_node_type::main_light_direction:
        return {"(push.frame_data->directional_light_count > 0u ? normalize(push.frame_data->lights[0].direction.xyz) : float3(0.0, -1.0, 0.0))", "float3"};
      case shader_node_type::main_light_color:
        return {"(push.frame_data->directional_light_count > 0u ? push.frame_data->lights[0].color.rgb * push.frame_data->lights[0].color.a : float3(0.0, 0.0, 0.0))", "float3"};

      case shader_node_type::time: return {_time_expression, "float"};
      case shader_node_type::delta_time: return {_delta_time_expression, "float"};

      case shader_node_type::scene_depth: {
        if (!_scene_depth_preview_value.empty()) {
          return {_scene_depth_preview_value, "float"};
        }

        const auto& uv = inputs[0].expression.empty() ? std::string{screen_uv_expression} : inputs[0].expression;
        const auto raw = fmt::format("textures[push.frame_data->scene_depth_index].Sample(samplers[{}], {}).r", _sampler_index_expression, uv);

        const auto mode = shader_node_scene_depth_mode(node);

        if (mode == "raw") {
          return {raw, "float"};
        }

        // [0,1] depth linearization for the engine's non-reversed-Z perspective projection.
        const auto eye = fmt::format("((push.frame_data->near_plane * push.frame_data->far_plane) / (push.frame_data->far_plane - ({}) * (push.frame_data->far_plane - push.frame_data->near_plane)))", raw);

        if (mode == "eye") {
          return {eye, "float"};
        }

        return {fmt::format("(({}) / push.frame_data->far_plane)", eye), "float"}; // linear01
      }

      case shader_node_type::screen_position: {
        if (!_screen_position_preview_value.empty()) {
          return {_screen_position_preview_value, "float4"};
        }

        const auto mode = shader_node_screen_position_mode(node);

        if (mode == "raw") {
          return {"input.sv_position", "float4"}; // window-space xy, hardware depth z, 1/clip-w in w
        }

        return {fmt::format("float4({}, input.sv_position.z, input.sv_position.w)", screen_uv_expression), "float4"};
      }

      case shader_node_type::constant_float: {
        const auto value = std::holds_alternative<std::float_t>(node.value) ? std::get<std::float_t>(node.value) : 0.0f;
        return {fmt::format("float({})", value), "float"};
      }

      case shader_node_type::constant_vector2: {
        const auto value = std::holds_alternative<math::vector2>(node.value) ? std::get<math::vector2>(node.value) : math::vector2{};
        return {fmt::format("float2({}, {})", value.x(), value.y()), "float2"};
      }

      case shader_node_type::constant_vector3: {
        const auto value = std::holds_alternative<math::vector3>(node.value) ? std::get<math::vector3>(node.value) : math::vector3{};
        return {fmt::format("float3({}, {}, {})", value.x(), value.y(), value.z()), "float3"};
      }

      case shader_node_type::constant_vector4: {
        const auto value = std::holds_alternative<math::vector4>(node.value) ? std::get<math::vector4>(node.value) : math::vector4{};
        return {fmt::format("float4({}, {}, {}, {})", value.x(), value.y(), value.z(), value.w()), "float4"};
      }

      case shader_node_type::constant_color: {
        const auto value = std::holds_alternative<math::color>(node.value) ? std::get<math::color>(node.value) : math::color{};
        return {fmt::format("float4({}, {}, {}, {})", value.r(), value.g(), value.b(), value.a()), "float4"};
      }

      case shader_node_type::property: {
        const auto property = shader_graph_find_property(*_properties, node.property_id);

        if (!property) {
          _error = fmt::format("node {} references a property that no longer exists", node.id);
          return {"0.0", "float"};
        }

        if (property->type == shader_property_type::texture_value) {
          return {fmt::format("material.generic_textures[{}]", property->slot), "texture2d"};
        }

        return {shader_graph_parameter_expression(property->type, property->slot), shader_value_type_to_slang(shader_graph_parameter_value_type(property->type))};
      }

      case shader_node_type::texture_sample: {
        // All 5 output pins swizzle one shared sample, emitted the first time any pin is visited, so wiring RGB and A doesn't sample twice.
        // Unconnected Texture samples the node's inline texture, through a hidden slot asset_residency fills from the graph.
        const auto texture_index = inputs[1].expression.empty() ? fmt::format("material.generic_textures[{}]", _inline_texture_slot_of.at(node.id)) : inputs[1].expression;
        const auto default_uv = _context == codegen_context::fragment ? std::string{"uv"} : std::string{"v.uv0"};
        const auto& uv = inputs[0].expression.empty() ? default_uv : inputs[0].expression;

        const auto cached = _texture_sample_variable.find(node.id);
        auto rgba_variable = std::string{};

        if (cached != _texture_sample_variable.end()) {
          rgba_variable = cached->second;
        } else {
          rgba_variable = fmt::format("texture_sample_{}_rgba", node.id);
          _statements.push_back(fmt::format("  float4 {} = textures[{}].Sample(samplers[{}], {});\n", rgba_variable, texture_index, _sampler_index_expression, uv));
          _texture_sample_variable.emplace(node.id, rgba_variable);
        }

        if (output_pin == 0u) {
          return {rgba_variable, "float4"};
        }

        static constexpr auto swizzles = std::array<const char*, 4u>{"r", "g", "b", "a"};
        return {fmt::format("{}.{}", rgba_variable, swizzles[output_pin - 1u]), "float"};
      }

      case shader_node_type::add:
      case shader_node_type::subtract:
      case shader_node_type::multiply:
      case shader_node_type::divide: {
        const auto& t = binary_type(inputs[0], inputs[1]);
        const auto* op = node.type == shader_node_type::add ? "+" : node.type == shader_node_type::subtract ? "-" : node.type == shader_node_type::multiply ? "*" : "/";
        return {fmt::format("({} {} {})", coerce_to(inputs[0], t), op, coerce_to(inputs[1], t)), t};
      }

      case shader_node_type::lerp: {
        const auto& t = binary_type(inputs[0], inputs[1]);
        return {fmt::format("lerp({}, {}, {})", coerce_to(inputs[0], t), coerce_to(inputs[1], t), coerce_to(inputs[2], t)), t};
      }

      case shader_node_type::dot: {
        const auto& t = binary_type(inputs[0], inputs[1]);
        return {fmt::format("dot({}, {})", coerce_to(inputs[0], t), coerce_to(inputs[1], t)), "float"};
      }

      case shader_node_type::cross:
        return {fmt::format("cross({}, {})", coerce_to(inputs[0], "float3"), coerce_to(inputs[1], "float3")), "float3"};

      case shader_node_type::normalize: return {fmt::format("normalize({})", inputs[0].expression), inputs[0].type};
      case shader_node_type::saturate: return {fmt::format("saturate({})", inputs[0].expression), inputs[0].type};

      case shader_node_type::pow: {
        const auto& t = inputs[0].type; // base alone drives the type (matches the resolver's dominant_pins={0} rule)
        return {fmt::format("pow({}, {})", inputs[0].expression, coerce_to(inputs[1], t)), t};
      }

      case shader_node_type::step: {
        const auto& t = binary_type(inputs[0], inputs[1]);
        return {fmt::format("step({}, {})", coerce_to(inputs[0], t), coerce_to(inputs[1], t)), t};
      }

      case shader_node_type::smoothstep: {
        const auto& t = binary_type(inputs[0], inputs[1]);
        return {fmt::format("smoothstep({}, {}, {})", coerce_to(inputs[0], t), coerce_to(inputs[1], t), coerce_to(inputs[2], t)), t};
      }

      case shader_node_type::negate: return {fmt::format("(-{})", inputs[0].expression), inputs[0].type};
      case shader_node_type::one_minus: return {fmt::format("(1.0 - {})", inputs[0].expression), inputs[0].type};
      case shader_node_type::absolute: return {fmt::format("abs({})", inputs[0].expression), inputs[0].type};
      case shader_node_type::floor: return {fmt::format("floor({})", inputs[0].expression), inputs[0].type};
      case shader_node_type::ceiling: return {fmt::format("ceil({})", inputs[0].expression), inputs[0].type};
      case shader_node_type::round: return {fmt::format("round({})", inputs[0].expression), inputs[0].type};
      case shader_node_type::fraction: return {fmt::format("frac({})", inputs[0].expression), inputs[0].type};
      case shader_node_type::sign: return {fmt::format("sign({})", inputs[0].expression), inputs[0].type};
      case shader_node_type::sine: return {fmt::format("sin({})", inputs[0].expression), inputs[0].type};
      case shader_node_type::cosine: return {fmt::format("cos({})", inputs[0].expression), inputs[0].type};

      case shader_node_type::minimum: {
        const auto& t = binary_type(inputs[0], inputs[1]);
        return {fmt::format("min({}, {})", coerce_to(inputs[0], t), coerce_to(inputs[1], t)), t};
      }

      case shader_node_type::maximum: {
        const auto& t = binary_type(inputs[0], inputs[1]);
        return {fmt::format("max({}, {})", coerce_to(inputs[0], t), coerce_to(inputs[1], t)), t};
      }

      case shader_node_type::clamp: {
        const auto& t = inputs[0].type; // In alone drives the type (dominant_pins={0}, same as Pow)
        return {fmt::format("clamp({}, {}, {})", inputs[0].expression, coerce_to(inputs[1], t), coerce_to(inputs[2], t)), t};
      }

      case shader_node_type::length:
        return {fmt::format("length({})", inputs[0].expression), "float"};

      case shader_node_type::distance: {
        const auto& t = binary_type(inputs[0], inputs[1]);
        return {fmt::format("distance({}, {})", coerce_to(inputs[0], t), coerce_to(inputs[1], t)), "float"};
      }

      case shader_node_type::reflect:
        return {fmt::format("reflect({}, {})", inputs[0].expression, inputs[1].expression), "float3"};

      case shader_node_type::remap: {
        // In/Out Min Max are float2 ranges defaulting to (0,1). No divide-by-zero guard, like Unity's Remap.
        const auto& t = inputs[0].type; // In alone drives the type (dominant_pins={0})
        const auto in_range = inputs[1].expression.empty() ? std::string{"float2(0.0, 1.0)"} : inputs[1].expression;
        const auto out_range = inputs[2].expression.empty() ? std::string{"float2(0.0, 1.0)"} : inputs[2].expression;
        return {fmt::format("({0}.x + ({1} - {2}.x) * ({0}.y - {0}.x) / ({2}.y - {2}.x))", out_range, inputs[0].expression, in_range), t};
      }

      case shader_node_type::fresnel_effect: {
        // Unconnected Normal/View Dir default to the fragment's N/V, Power to 1, like Unity's Fresnel node.
        const auto normal = inputs[0].expression.empty() ? std::string{"n"} : inputs[0].expression;
        const auto view_dir = inputs[1].expression.empty() ? std::string{"view_dir"} : inputs[1].expression;
        const auto power = inputs[2].expression.empty() ? std::string{"1.0"} : inputs[2].expression;
        return {fmt::format("pow(saturate(1.0 - dot(normalize({}), normalize({}))), {})", normal, view_dir, power), "float"};
      }

      case shader_node_type::simple_noise: {
        const auto default_uv = _context == codegen_context::fragment ? std::string{"uv"} : std::string{"v.uv0"};
        const auto& uv = inputs[0].expression.empty() ? default_uv : inputs[0].expression;
        const auto scale = inputs[1].expression.empty() ? std::string{"500.0"} : inputs[1].expression;
        return {fmt::format("shader_graph_simple_noise({}, {})", uv, scale), "float"};
      }

      case shader_node_type::voronoi: {
        // Out and Cells each repeat the 9-tap search if both are wired; rare enough not to matter.
        const auto default_uv = _context == codegen_context::fragment ? std::string{"uv"} : std::string{"v.uv0"};
        const auto& uv = inputs[0].expression.empty() ? default_uv : inputs[0].expression;
        const auto angle_offset = inputs[1].expression.empty() ? std::string{"2.0"} : inputs[1].expression;
        const auto cell_density = inputs[2].expression.empty() ? std::string{"5.0"} : inputs[2].expression;
        const auto call = fmt::format("shader_graph_voronoi({}, {}, {})", uv, angle_offset, cell_density);
        return {fmt::format("{}.{}", call, output_pin == 0u ? "x" : "y"), "float"};
      }

      case shader_node_type::swizzle: {
        const auto pattern = shader_node_swizzle_pattern(node);
        const auto width = component_count(inputs[0].type);
        return {fmt::format("{}.{}", inputs[0].expression, pattern.substr(0u, width)), std::array<const char*, 4u>{"float", "float2", "float3", "float4"}[width - 1u]};
      }

      case shader_node_type::split: {
        // Always 4 outputs; components beyond the input's width read 0, like Unity's Split node.
        static constexpr auto swizzles = std::array<const char*, 4u>{"r", "g", "b", "a"};
        const auto width = component_count(inputs[0].type);
        if (output_pin >= width) {
          return {"0.0", "float"};
        }
        return {fmt::format("{}.{}", inputs[0].expression, swizzles[output_pin]), "float"};
      }

      case shader_node_type::combine: {
        // Every input defaults to 0 and every output is always available, like Unity's Combine node.
        const auto component = [&](std::size_t i) { return inputs[i].expression.empty() ? std::string{"0.0"} : inputs[i].expression; };
        if (output_pin == 0u) return {fmt::format("float2({}, {})", component(0u), component(1u)), "float2"};
        if (output_pin == 1u) return {fmt::format("float3({}, {}, {})", component(0u), component(1u), component(2u)), "float3"};
        return {fmt::format("float4({}, {}, {}, {})", component(0u), component(1u), component(2u), component(3u)), "float4"};
      }

      case shader_node_type::output_vertex:
      case shader_node_type::output_fragment_lit:
      case shader_node_type::output_fragment_unlit:
        return inputs[0]; // sinks are never reached here -- visit_pin() reads their inputs directly
    }

    return {"float3(0.0, 0.0, 0.0)", "float3"};
  }

  codegen_context _context;
  memory::observer_ptr<const std::vector<shader_property>> _properties;
  std::string _sampler_index_expression;
  std::string _time_expression;
  std::string _delta_time_expression;
  std::string _scene_depth_preview_value;
  std::string _screen_position_preview_value;
  std::unordered_map<std::uint32_t, const shader_graph_node*> _nodes_by_id{};
  std::unordered_map<std::uint64_t, std::uint64_t> _incoming{}; // pin_key(to) -> pin_key(from)
  std::unordered_map<std::uint32_t, std::uint32_t> _inline_texture_slot_of{};
  std::unordered_map<std::uint64_t, emitted_value> _emitted{};
  std::unordered_set<std::uint64_t> _visiting{};
  std::vector<std::string> _statements{};
  std::unordered_map<std::uint32_t, std::string> _texture_sample_variable{}; // node id -> its shared RGBA sample variable
  std::string _error{};

}; // class shader_graph_codegen_walker

// One Vertex block socket (Position/Normal/Tangent), always its own function; an unconnected pin passes the attribute through unchanged.
// Each socket gets a fresh walker, so a node feeding several sockets is emitted once per function — this keeps depth/shadow from computing Normal/Tangent.
// `material_declaration` declares the `material` local differently for the real path and the preview.
static auto emit_vertex_component(const shader_graph_node* vertex_node, std::uint32_t pin, shader_graph_codegen_walker& walker, const std::string& fn_name, const std::string& default_expression, const std::string& material_declaration) -> std::expected<std::string, std::string> {
  if (vertex_node == nullptr) {
    return fmt::format("float3 {}(vertex v, transform_data instance) {{\n  return {};\n}}\n", fn_name, default_expression);
  }

  const auto value = walker.visit_pin(vertex_node->id, pin);

  if (!walker.error().empty()) {
    return std::unexpected{walker.error()};
  }

  if (!value) {
    return fmt::format("float3 {}(vertex v, transform_data instance) {{\n  return {};\n}}\n", fn_name, default_expression);
  }

  // Position/Normal/Tangent are fixed float3; only a float4 source needs its alpha dropped.
  return fmt::format(
    "float3 {}(vertex v, transform_data instance) {{\n"
    "{}"
    "{}"
    "  return {};\n"
    "}}\n",
    fn_name, material_declaration, join_statements(walker.statements()), coerce_to(*value, "float3")
  );
}

// One Fragment block socket, evaluated in fragment_main where `material`/`uv`/`n`/`view_dir` are in scope.
// Unconnected falls back to `default_expression`; an empty default makes the socket required. The walker is shared across all fragment sockets.
static auto emit_fragment_socket(std::uint32_t sink_node_id, std::uint32_t pin, shader_graph_codegen_walker& walker, const std::string& required_type, const std::string& default_expression) -> std::expected<std::string, std::string> {
  const auto value = walker.visit_pin(sink_node_id, pin);

  if (!walker.error().empty()) {
    return std::unexpected{walker.error()};
  }

  if (!value) {
    if (default_expression.empty()) {
      return std::unexpected{fmt::format("node {} input {} is not connected", sink_node_id, pin)};
    }
    return default_expression;
  }

  return coerce_to(*value, required_type);
}

// Prefixes an error with its socket label, e.g. "Fragment (Lit) Albedo: ...".
static auto labeled(std::expected<std::string, std::string> emitted, std::string_view label) -> std::expected<std::string, std::string> {
  if (!emitted) {
    return std::unexpected{fmt::format("{}: {}", label, emitted.error())};
  }
  return emitted;
}

auto generate_shader_graph_source(const std::string& graph_name, const shader_graph::create_info& graph) -> std::expected<std::string, std::string> {
  const auto lit_it = std::ranges::find_if(graph.nodes, [](const shader_graph_node& node) { return node.type == shader_node_type::output_fragment_lit; });
  const auto unlit_it = std::ranges::find_if(graph.nodes, [](const shader_graph_node& node) { return node.type == shader_node_type::output_fragment_unlit; });
  const auto has_lit = lit_it != graph.nodes.end();
  const auto has_unlit = unlit_it != graph.nodes.end();

  if (!has_lit && !has_unlit) {
    return std::unexpected{"graph has no Fragment output -- add a Fragment (Lit) or Fragment (Unlit) node"};
  }

  if (has_lit && has_unlit) {
    return std::unexpected{"graph has both a Fragment (Lit) and a Fragment (Unlit) output -- exactly one is required"};
  }

  if (const auto error = validate_shader_graph_types(graph)) {
    return std::unexpected{*error};
  }

  const auto vertex_it = std::ranges::find_if(graph.nodes, [](const shader_graph_node& node) { return node.type == shader_node_type::output_vertex; });
  const auto* vertex_node = vertex_it != graph.nodes.end() ? &*vertex_it : nullptr;

  static constexpr auto real_material_declaration = "  material_data material = push.frame_data->materials[push.material_index];\n";

  auto vertex_position_walker = shader_graph_codegen_walker{graph, codegen_context::vertex};
  const auto vertex_position_fn = labeled(emit_vertex_component(vertex_node, 0u, vertex_position_walker, "graph_vertex_position", "v.position", real_material_declaration), "Vertex Position");
  if (!vertex_position_fn) return std::unexpected{vertex_position_fn.error()};

  auto vertex_normal_walker = shader_graph_codegen_walker{graph, codegen_context::vertex};
  const auto vertex_normal_fn = labeled(emit_vertex_component(vertex_node, 1u, vertex_normal_walker, "graph_vertex_normal", "v.normal", real_material_declaration), "Vertex Normal");
  if (!vertex_normal_fn) return std::unexpected{vertex_normal_fn.error()};

  auto vertex_tangent_walker = shader_graph_codegen_walker{graph, codegen_context::vertex};
  const auto vertex_tangent_fn = labeled(emit_vertex_component(vertex_node, 2u, vertex_tangent_walker, "graph_vertex_tangent", "v.tangent.xyz", real_material_declaration), "Vertex Tangent");
  if (!vertex_tangent_fn) return std::unexpected{vertex_tangent_fn.error()};

  auto fragment_walker = shader_graph_codegen_walker{graph, codegen_context::fragment};
  auto fragment_body = std::string{};

  // depth_fragment_main needs Alpha/Alpha Clip Threshold to clip the same silhouette; it's a separate function, so it needs its own walker.
  auto depth_fragment_walker = shader_graph_codegen_walker{graph, codegen_context::fragment};
  auto depth_alpha = std::string{};
  auto depth_alpha_clip_threshold = std::string{};

  if (has_lit) {
    const auto id = lit_it->id;

    const auto albedo = labeled(emit_fragment_socket(id, 0u, fragment_walker, "float3", "float3(1.0, 1.0, 1.0)"), "Fragment (Lit) Albedo");
    if (!albedo) return std::unexpected{albedo.error()};

    const auto normal = labeled(emit_fragment_socket(id, 1u, fragment_walker, "float3", "float3(0.0, 0.0, 1.0)"), "Fragment (Lit) Normal");
    if (!normal) return std::unexpected{normal.error()};

    const auto metallic = labeled(emit_fragment_socket(id, 2u, fragment_walker, "float", "0.0"), "Fragment (Lit) Metallic");
    if (!metallic) return std::unexpected{metallic.error()};

    const auto roughness = labeled(emit_fragment_socket(id, 3u, fragment_walker, "float", "0.5"), "Fragment (Lit) Roughness");
    if (!roughness) return std::unexpected{roughness.error()};

    const auto emission = labeled(emit_fragment_socket(id, 4u, fragment_walker, "float3", "float3(0.0, 0.0, 0.0)"), "Fragment (Lit) Emission");
    if (!emission) return std::unexpected{emission.error()};

    const auto occlusion = labeled(emit_fragment_socket(id, 5u, fragment_walker, "float", "1.0"), "Fragment (Lit) Occlusion");
    if (!occlusion) return std::unexpected{occlusion.error()};

    const auto alpha = labeled(emit_fragment_socket(id, 6u, fragment_walker, "float", "1.0"), "Fragment (Lit) Alpha");
    if (!alpha) return std::unexpected{alpha.error()};

    const auto alpha_clip_threshold = labeled(emit_fragment_socket(id, 7u, fragment_walker, "float", "material.alpha_cutoff"), "Fragment (Lit) Alpha Clip Threshold");
    if (!alpha_clip_threshold) return std::unexpected{alpha_clip_threshold.error()};

    fragment_body = join_statements(fragment_walker.statements()) + fmt::format(
      "  lit_surface surf;\n"
      "  surf.albedo = {0};\n"
      "  surf.tangent_space_normal = {1};\n"
      "  surf.metallic = {2};\n"
      "  surf.roughness = {3};\n"
      "  surf.emissive = {4};\n"
      "  surf.ao = {5};\n"
      "  surf.alpha = {6};\n"
      "  surf.dielectric_f0 = 0.04;\n"
      "  surf.receives_shadow = true;\n"
      "\n"
      "  lighting_output lighting_output = evaluate_lit_surface<Policy::receives_shadows>(lighting_input, surf);\n"
      "\n"
      "  uint is_alpha_masked = (material.flags & material_flags::alpha_masked) != 0u;\n"
      "  clip(is_alpha_masked * ({6} - {7}));\n",
      *albedo, *normal, *metallic, *roughness, *emission, *occlusion, *alpha, *alpha_clip_threshold
    );

    const auto depth_alpha_result = labeled(emit_fragment_socket(id, 6u, depth_fragment_walker, "float", "1.0"), "Fragment (Lit) Alpha");
    if (!depth_alpha_result) return std::unexpected{depth_alpha_result.error()};
    depth_alpha = *depth_alpha_result;

    const auto depth_alpha_clip_result = labeled(emit_fragment_socket(id, 7u, depth_fragment_walker, "float", "material.alpha_cutoff"), "Fragment (Lit) Alpha Clip Threshold");
    if (!depth_alpha_clip_result) return std::unexpected{depth_alpha_clip_result.error()};
    depth_alpha_clip_threshold = *depth_alpha_clip_result;
  } else {
    const auto id = unlit_it->id;

    const auto color = labeled(emit_fragment_socket(id, 0u, fragment_walker, "float3", ""), "Fragment (Unlit) Color");
    if (!color) return std::unexpected{color.error()};

    const auto alpha = labeled(emit_fragment_socket(id, 1u, fragment_walker, "float", "1.0"), "Fragment (Unlit) Alpha");
    if (!alpha) return std::unexpected{alpha.error()};

    const auto alpha_clip_threshold = labeled(emit_fragment_socket(id, 2u, fragment_walker, "float", "material.alpha_cutoff"), "Fragment (Unlit) Alpha Clip Threshold");
    if (!alpha_clip_threshold) return std::unexpected{alpha_clip_threshold.error()};

    fragment_body = join_statements(fragment_walker.statements()) + fmt::format(
      "  lighting_output lighting_output;\n"
      "  lighting_output.color = apply_fog(*push.frame_data, {0}, input.sv_position);\n"
      "  lighting_output.alpha = {1};\n"
      "\n"
      "  uint is_alpha_masked = (material.flags & material_flags::alpha_masked) != 0u;\n"
      "  clip(is_alpha_masked * ({1} - {2}));\n",
      *color, *alpha, *alpha_clip_threshold
    );

    const auto depth_alpha_result = labeled(emit_fragment_socket(id, 1u, depth_fragment_walker, "float", "1.0"), "Fragment (Unlit) Alpha");
    if (!depth_alpha_result) return std::unexpected{depth_alpha_result.error()};
    depth_alpha = *depth_alpha_result;

    const auto depth_alpha_clip_result = labeled(emit_fragment_socket(id, 2u, depth_fragment_walker, "float", "material.alpha_cutoff"), "Fragment (Unlit) Alpha Clip Threshold");
    if (!depth_alpha_clip_result) return std::unexpected{depth_alpha_clip_result.error()};
    depth_alpha_clip_threshold = *depth_alpha_clip_result;
  }

  const auto depth_fragment_body = join_statements(depth_fragment_walker.statements());

  auto source = fmt::format(
    "// AUTO-GENERATED by shader graph codegen (shader_graph: {0}). Do not hand-edit -- edit the .shadergraph source and re-cook.\n"
    // Root-relative: shaders/ is always a search path, shaders/generated/ doesn't cover shaders/pbr/.
    "#include <pbr/geometry_common.slang>\n"
    "\n"
    "{5}"
    "{1}"
    "\n"
    "{2}"
    "\n"
    "{3}"
    "\n"
    "[shader(\"vertex\")]\n"
    "vertex_output vertex_main(vertex_input input) {{\n"
    "  vertex v = push.vertices[input.vertex_id];\n"
    "  frame_data frame_data = *push.frame_data;\n"
    "\n"
    "  transform_data instance = push.transforms[push.transform_offset + input.instance_id];\n"
    "\n"
    "  float3 object_position = graph_vertex_position(v, instance);\n"
    "  float3 object_normal = graph_vertex_normal(v, instance);\n"
    "  float3 object_tangent = graph_vertex_tangent(v, instance);\n"
    "\n"
    "  float4 world_position = mul(instance.model, float4(object_position, 1.0));\n"
    "\n"
    "  vertex_output output;\n"
    "  output.position = world_position.xyz;\n"
    "  output.normal = normalize(mul(instance.normal, float4(object_normal, 0.0)).xyz);\n"
    "  output.tangent = float4(normalize(mul(instance.normal, float4(object_tangent, 0.0)).xyz), v.tangent.w);\n"
    "  output.uv = v.uv0;\n"
    "  output.uv1 = v.uv1;\n"
    "  output.lod_fade = lod_fade_of(instance);\n"
    "  output.sv_position = mul(frame_data.projection, mul(frame_data.view, world_position));\n"
    "\n"
    "  return output;\n"
    "}}\n"
    "\n"
    // Depth pre-pass/shadow entry points, always emitted so both passes can use this graph's pipeline (see depth_pre.slang/shadow.slang).
    // depth_fragment_main clips with the graph's own alpha: opaque_pass tests less_or_equal against this depth, so a mismatch renders masked pixels as holes.
    // `n`/`view_dir` are placeholders; fine for alpha driven by textures or constants.
    "struct depth_vertex_output {{\n"
    "  float2 uv : TEXCOORD;\n"
    "  float2 uv1 : TEXCOORD1;\n"
    "  nointerpolation float lod_fade : LOD_FADE;\n"
    "  float4 sv_position : SV_Position;\n"
    "}}; // struct depth_vertex_output\n"
    "\n"
    "struct depth_fragment_input {{\n"
    "  float2 uv : TEXCOORD;\n"
    "  float2 uv1 : TEXCOORD1;\n"
    "  nointerpolation float lod_fade : LOD_FADE;\n"
    "  float4 sv_position : SV_Position;\n"
    "}}; // struct depth_fragment_input\n"
    "\n"
    "[shader(\"vertex\")]\n"
    "depth_vertex_output depth_vertex_main(vertex_input input) {{\n"
    "  vertex v = push.vertices[input.vertex_id];\n"
    "  frame_data frame_data = *push.frame_data;\n"
    "\n"
    "  transform_data instance = push.transforms[push.transform_offset + input.instance_id];\n"
    "\n"
    "  float4 world_position = mul(instance.model, float4(graph_vertex_position(v, instance), 1.0));\n"
    "\n"
    "  depth_vertex_output output;\n"
    "  output.uv = v.uv0;\n"
    "  output.uv1 = v.uv1;\n"
    "  output.lod_fade = lod_fade_of(instance);\n"
    "\n"
    // depth_pre_pass uses camera space, the shadow passes their shadow view's light-space view-projection; cascade_index 0xFFFFFFFF marks the depth pre-pass.
    "  if (push.cascade_index == 0xFFFFFFFFu) {{\n"
    "    output.sv_position = mul(frame_data.projection, mul(frame_data.view, world_position));\n"
    "  }} else {{\n"
    "    output.sv_position = mul(shadow_view_projection(frame_data, push.cascade_index), world_position);\n"
    "  }}\n"
    "\n"
    "  return output;\n"
    "}}\n"
    "\n"
    "[shader(\"fragment\")]\n"
    "void depth_fragment_main(depth_fragment_input input) {{\n"
    "  apply_lod_fade(input.lod_fade, input.sv_position);\n"
    "\n"
    "  material_data material = push.frame_data->materials[push.material_index];\n"
    "\n"
    "  float2 uv = apply_uv_transform(material, input.uv);\n"
    "  float2 uv1 = apply_uv1_transform(material, input.uv1);\n"
    "  float3 n = float3(0.0, 0.0, 1.0);\n"
    "  float3 view_dir = float3(0.0, 0.0, 1.0);\n"
    "  float3 world_position = float3(0.0, 0.0, 0.0);\n" // depth_fragment_input carries no real position -- same dummy-fallback reasoning as n/view_dir above
    "\n"
    "{6}"
    "  uint is_alpha_masked = (material.flags & material_flags::alpha_masked) != 0u;\n"
    "  clip(is_alpha_masked * ({7} - {8}));\n"
    "}}\n"
    "\n"
    "[shader(\"fragment\")]\n"
    "Policy::Output fragment_main<Policy : shading_policy>(fragment_input input) {{\n"
    "  apply_lod_fade(input.lod_fade, input.sv_position);\n"
    "\n"
    "  lighting_input lighting_input = build_lighting_input(input);\n"
    "  material_data material = push.frame_data->materials[push.material_index];\n"
    "\n"
    "  float2 uv = apply_uv_transform(material, input.uv);\n"
    "  float2 uv1 = apply_uv1_transform(material, input.uv1);\n"
    "  float3 n = normalize(lighting_input.normal);\n"
    "  if (!lighting_input.is_front_face) n = -n;\n" // match evaluate_lit_surface, or back faces of double-sided materials see n facing away (Fresnel = 1)
    "  float3 view_dir = normalize(lighting_input.frame_data.camera_position.xyz - lighting_input.position);\n"
    "  float3 world_position = lighting_input.position;\n"
    "\n"
    "{4}"
    "\n"
    "  shading_input shading_input;\n"
    "  shading_input.lighting = lighting_output;\n"
    "  shading_input.depth = input.sv_position.z;\n"
    "\n"
    "  return Policy::shade(shading_input);\n"
    "}}\n",
    graph_name, *vertex_position_fn, *vertex_normal_fn, *vertex_tangent_fn, fragment_body, noise_helper_source_for(graph),
    depth_fragment_body, depth_alpha, depth_alpha_clip_threshold
  );

  return source;
}

auto generate_shader_graph_preview_source(const std::string& graph_name, const shader_graph::create_info& graph) -> std::expected<std::string, std::string> {
  const auto lit_it = std::ranges::find_if(graph.nodes, [](const shader_graph_node& node) { return node.type == shader_node_type::output_fragment_lit; });
  const auto unlit_it = std::ranges::find_if(graph.nodes, [](const shader_graph_node& node) { return node.type == shader_node_type::output_fragment_unlit; });
  const auto has_lit = lit_it != graph.nodes.end();
  const auto has_unlit = unlit_it != graph.nodes.end();

  if (!has_lit && !has_unlit) {
    return std::unexpected{"graph has no Fragment output -- add a Fragment (Lit) or Fragment (Unlit) node"};
  }

  if (has_lit && has_unlit) {
    return std::unexpected{"graph has both a Fragment (Lit) and a Fragment (Unlit) output -- exactly one is required"};
  }

  if (const auto error = validate_shader_graph_types(graph)) {
    return std::unexpected{*error};
  }

  const auto vertex_it = std::ranges::find_if(graph.nodes, [](const shader_graph_node& node) { return node.type == shader_node_type::output_vertex; });
  const auto* vertex_node = vertex_it != graph.nodes.end() ? &*vertex_it : nullptr;

  // Delta Time is a fixed literal in the preview; Time is packed into camera_position.w.
  static constexpr auto preview_delta_time_expression = "(1.0 / 60.0)";

  static constexpr auto preview_material_declaration = "  material_data material = *push.material;\n";

  auto vertex_position_walker = shader_graph_codegen_walker{graph, codegen_context::vertex, "uint(push.light_direction.w)", "push.camera_position.w", preview_delta_time_expression};
  const auto vertex_position_fn = labeled(emit_vertex_component(vertex_node, 0u, vertex_position_walker, "graph_vertex_position", "v.position", preview_material_declaration), "Vertex Position");
  if (!vertex_position_fn) return std::unexpected{vertex_position_fn.error()};

  auto vertex_normal_walker = shader_graph_codegen_walker{graph, codegen_context::vertex, "uint(push.light_direction.w)", "push.camera_position.w", preview_delta_time_expression};
  const auto vertex_normal_fn = labeled(emit_vertex_component(vertex_node, 1u, vertex_normal_walker, "graph_vertex_normal", "v.normal", preview_material_declaration), "Vertex Normal");
  if (!vertex_normal_fn) return std::unexpected{vertex_normal_fn.error()};

  auto vertex_tangent_walker = shader_graph_codegen_walker{graph, codegen_context::vertex, "uint(push.light_direction.w)", "push.camera_position.w", preview_delta_time_expression};
  const auto vertex_tangent_fn = labeled(emit_vertex_component(vertex_node, 2u, vertex_tangent_walker, "graph_vertex_tangent", "v.tangent.xyz", preview_material_declaration), "Vertex Tangent");
  if (!vertex_tangent_fn) return std::unexpected{vertex_tangent_fn.error()};

  auto fragment_walker = shader_graph_codegen_walker{graph, codegen_context::fragment, "uint(push.light_direction.w)", "push.camera_position.w", preview_delta_time_expression, "0.5", "float4(0.5, 0.5, 0.0, 1.0)"};
  auto fragment_body = std::string{};

  if (has_lit) {
    const auto id = lit_it->id;

    // The preview has no full frame_data for the engine's BRDF, so a light stand-in: Lambert plus normalized Blinn-Phong with Schlick Fresnel, enough to read Metallic and Roughness.
    const auto albedo = labeled(emit_fragment_socket(id, 0u, fragment_walker, "float3", "float3(1.0, 1.0, 1.0)"), "Fragment (Lit) Albedo");
    if (!albedo) return std::unexpected{albedo.error()};

    const auto normal = labeled(emit_fragment_socket(id, 1u, fragment_walker, "float3", "float3(0.0, 0.0, 1.0)"), "Fragment (Lit) Normal");
    if (!normal) return std::unexpected{normal.error()};

    const auto metallic = labeled(emit_fragment_socket(id, 2u, fragment_walker, "float", "0.0"), "Fragment (Lit) Metallic");
    if (!metallic) return std::unexpected{metallic.error()};

    const auto roughness = labeled(emit_fragment_socket(id, 3u, fragment_walker, "float", "0.5"), "Fragment (Lit) Roughness");
    if (!roughness) return std::unexpected{roughness.error()};

    const auto emission = labeled(emit_fragment_socket(id, 4u, fragment_walker, "float3", "float3(0.0, 0.0, 0.0)"), "Fragment (Lit) Emission");
    if (!emission) return std::unexpected{emission.error()};

    const auto occlusion = labeled(emit_fragment_socket(id, 5u, fragment_walker, "float", "1.0"), "Fragment (Lit) Occlusion");
    if (!occlusion) return std::unexpected{occlusion.error()};

    const auto alpha = labeled(emit_fragment_socket(id, 6u, fragment_walker, "float", "1.0"), "Fragment (Lit) Alpha");
    if (!alpha) return std::unexpected{alpha.error()};

    const auto alpha_clip_threshold = labeled(emit_fragment_socket(id, 7u, fragment_walker, "float", "material.alpha_cutoff"), "Fragment (Lit) Alpha Clip Threshold");
    if (!alpha_clip_threshold) return std::unexpected{alpha_clip_threshold.error()};

    fragment_body = join_statements(fragment_walker.statements()) + fmt::format(
      "  float3 tangent_space_normal = {0};\n"
      "  float3 bitangent = cross(n, input.tangent.xyz) * input.tangent.w;\n"
      "  float3 world_normal = normalize(mul(tangent_space_normal, float3x3(input.tangent.xyz, bitangent, n)));\n"
      "\n"
      "  float3 light_dir = normalize(-push.light_direction.xyz);\n"
      "  float3 half_dir = normalize(light_dir + view_dir);\n"
      "  float n_dot_l = max(dot(world_normal, light_dir), 0.0);\n"
      "  float n_dot_h = max(dot(world_normal, half_dir), 0.0);\n"
      "  float3 light = push.light_color.rgb * push.light_color.a;\n"
      "\n"
      "  float3 albedo = {1};\n"
      "  float metallic = saturate({2});\n"
      "  float roughness = clamp({3}, 0.045, 1.0);\n"
      "  float occlusion = saturate({5});\n"
      "\n"
      // Roughness to a Blinn-Phong exponent (alpha^2 mapping), energy-normalized so rough highlights spread instead of just dimming.
      "  float shininess = max(2.0 / (roughness * roughness * roughness * roughness) - 2.0, 1.0);\n"
      "  float3 f0 = lerp(float3(0.04, 0.04, 0.04), albedo, metallic);\n"
      "  float3 fresnel = f0 + (1.0 - f0) * pow(1.0 - max(dot(half_dir, view_dir), 0.0), 5.0);\n"
      "  float3 specular = fresnel * pow(n_dot_h, shininess) * (shininess + 8.0) / (8.0 * 3.14159265);\n"
      "  float3 diffuse = albedo * (1.0 - metallic) * (1.0 - fresnel);\n"
      "\n"
      "  float3 color = (albedo * (1.0 - metallic) + f0 * metallic) * 0.15 * occlusion + (diffuse + specular) * light * n_dot_l + {4};\n"
      "  float alpha = {6};\n"
      "\n"
      "  uint is_alpha_masked = (material.flags & material_flags::alpha_masked) != 0u;\n"
      "  clip(is_alpha_masked * (alpha - {7}));\n",
      *normal, *albedo, *metallic, *roughness, *emission, *occlusion, *alpha, *alpha_clip_threshold
    );
  } else {
    const auto id = unlit_it->id;

    const auto color = labeled(emit_fragment_socket(id, 0u, fragment_walker, "float3", ""), "Fragment (Unlit) Color");
    if (!color) return std::unexpected{color.error()};

    const auto alpha = labeled(emit_fragment_socket(id, 1u, fragment_walker, "float", "1.0"), "Fragment (Unlit) Alpha");
    if (!alpha) return std::unexpected{alpha.error()};

    const auto alpha_clip_threshold = labeled(emit_fragment_socket(id, 2u, fragment_walker, "float", "material.alpha_cutoff"), "Fragment (Unlit) Alpha Clip Threshold");
    if (!alpha_clip_threshold) return std::unexpected{alpha_clip_threshold.error()};

    fragment_body = join_statements(fragment_walker.statements()) + fmt::format(
      "  float3 color = {0};\n"
      "  float alpha = {1};\n"
      "\n"
      "  uint is_alpha_masked = (material.flags & material_flags::alpha_masked) != 0u;\n"
      "  clip(is_alpha_masked * (alpha - {2}));\n",
      *color, *alpha, *alpha_clip_threshold
    );
  }

  auto source = fmt::format(
    "// AUTO-GENERATED shader graph preview (shader_graph: {0}). Do not hand-edit.\n"
    "#include <frame_data.slang>\n"
    "\n"
    // Declared before the graph functions: their material declaration already references `push.material`.
    "struct push_data {{\n"
    "  float4x4 model_view_projection;\n"
    "  float4 light_direction; // xyz = direction, w = float(sampler_index)\n"
    "  float4 light_color;     // rgb = color, a = intensity\n"
    "  float4 camera_position; // xyz used; w = time (Delta Time is a fixed literal, see below)\n"
    "  vertex* vertices;\n"
    "  material_data* material;\n"
    "}}; // struct push_data\n"
    "\n"
    "[[vk::push_constant]] ConstantBuffer<push_data> push;\n"
    "\n"
    "{5}"
    "{1}"
    "\n"
    "{2}"
    "\n"
    "{3}"
    "\n"
    "struct vertex_input {{\n"
    "  [[vk::location(0)]] uint vertex_id : SV_VertexID;\n"
    "}}; // struct vertex_input\n"
    "\n"
    "struct vertex_output {{\n"
    "  [[vk::location(0)]] float3 position : POSITION;\n"
    "  [[vk::location(1)]] float3 normal : NORMAL;\n"
    "  [[vk::location(2)]] float2 uv : TEXCOORD;\n"
    "  [[vk::location(3)]] float4 tangent : TANGENT;\n"
    "  [[vk::location(4)]] float2 uv1 : TEXCOORD1;\n"
    "  float4 sv_position : SV_Position;\n"
    "}}; // struct vertex_output\n"
    "\n"
    "[shader(\"vertex\")]\n"
    "vertex_output vertex_main(vertex_input input) {{\n"
    "  vertex v = push.vertices[input.vertex_id];\n"
    "\n"
    // The preview mesh sits at the origin, unscaled.
    "  transform_data instance;\n"
    "  instance.model = float4x4(1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0);\n"
    "  instance.normal = instance.model;\n"
    "  instance.color = float4(1.0, 1.0, 1.0, 1.0);\n"
    "  instance.custom_data = float4(0.0, 0.0, 0.0, 0.0);\n"
    "\n"
    "  float3 object_position = graph_vertex_position(v, instance);\n"
    "  float3 object_normal = graph_vertex_normal(v, instance);\n"
    "  float3 object_tangent = graph_vertex_tangent(v, instance);\n"
    "\n"
    "  vertex_output output;\n"
    "  output.position = object_position;\n" // preview mesh sits at the origin, unscaled -- no model matrix needed
    "  output.normal = normalize(object_normal);\n"
    "  output.tangent = float4(normalize(object_tangent), v.tangent.w);\n"
    "  output.uv = v.uv0;\n"
    "  output.uv1 = v.uv1;\n"
    "  output.sv_position = mul(push.model_view_projection, float4(object_position, 1.0));\n"
    "\n"
    "  return output;\n"
    "}}\n"
    "\n"
    "struct fragment_input {{\n"
    "  [[vk::location(0)]] float3 position : POSITION;\n"
    "  [[vk::location(1)]] float3 normal : NORMAL;\n"
    "  [[vk::location(2)]] float2 uv : TEXCOORD;\n"
    "  [[vk::location(3)]] float4 tangent : TANGENT;\n"
    "  [[vk::location(4)]] float2 uv1 : TEXCOORD1;\n"
    "  float4 sv_position : SV_Position;\n"
    "}}; // struct fragment_input\n"
    "\n"
    "[shader(\"fragment\")]\n"
    "float4 fragment_main(fragment_input input) : SV_Target0 {{\n"
    "  material_data material = *push.material;\n"
    "\n"
    "  float2 uv = apply_uv_transform(material, input.uv);\n"
    "  float2 uv1 = apply_uv1_transform(material, input.uv1);\n"
    "  float3 n = normalize(input.normal);\n"
    "  float3 view_dir = normalize(push.camera_position.xyz - input.position);\n"
    "  float3 world_position = input.position;\n" // preview mesh sits at the origin unscaled -- object position doubles as "world" position here
    "\n"
    "{4}"
    "\n"
    // The panel draws the image alpha-blended, so a transparent graph shows the panel through it.
    "  return float4(color, saturate(alpha));\n"
    "}}\n",
    graph_name, *vertex_position_fn, *vertex_normal_fn, *vertex_tangent_fn, fragment_body, noise_helper_source_for(graph)
  );

  return source;
}

auto generate_node_preview_source(const std::string& graph_name, const shader_graph::create_info& graph, std::uint32_t node_id, std::uint32_t output_pin) -> std::expected<std::string, std::string> {
  if (const auto error = validate_shader_graph_types(graph)) {
    return std::unexpected{*error};
  }

  auto walker = shader_graph_codegen_walker{graph, codegen_context::fragment, "uint(push.sampler_index)", "push.time", "push.delta_time", "0.5", "float4(0.5, 0.5, 0.0, 1.0)"};

  const auto value = walker.visit_pin(node_id, output_pin);

  if (!walker.error().empty()) {
    return std::unexpected{walker.error()};
  }

  if (!value) {
    return std::unexpected{fmt::format("node {} pin {} has nothing connected", node_id, output_pin)};
  }

  // Scalars preview as grayscale, float2 as (x,y,0,1), float3 as (x,y,z,1), float4 as-is.
  const auto color_expression = [&]() -> std::string {
    if (value->type == "texture2d") return fmt::format("textures[{}].Sample(samplers[uint(push.sampler_index)], uv)", value->expression);
    if (value->type == "float") return fmt::format("float4({0}, {0}, {0}, 1.0)", value->expression);
    if (value->type == "float2") return fmt::format("float4(({0}).x, ({0}).y, 0.0, 1.0)", value->expression);
    if (value->type == "float3") return fmt::format("float4({0}, 1.0)", value->expression);
    return value->expression; // float4
  }();

  auto source = fmt::format(
    "// AUTO-GENERATED shader graph node preview (shader_graph: {0}, node: {1}, pin: {2}). Do not hand-edit.\n"
    "#include <frame_data.slang>\n"
    "\n"
    "struct push_data {{\n"
    "  material_data* material;\n"
    "  float sampler_index; // small non-negative index, stored as a plain float (see push_data's C++ mirror)\n"
    "  float time;\n"
    "  float delta_time;\n"
    "}}; // struct push_data\n"
    "\n"
    "[[vk::push_constant]] ConstantBuffer<push_data> push;\n"
    "\n"
    "{5}"
    "struct vertex_output {{\n"
    "  [[vk::location(0)]] float2 uv : TEXCOORD;\n"
    "  float4 sv_position : SV_Position;\n"
    "}}; // struct vertex_output\n"
    "\n"
    // Fullscreen triangle from vertex_id, no vertex buffer.
    "[shader(\"vertex\")]\n"
    "vertex_output vertex_main(uint vertex_id : SV_VertexID) {{\n"
    "  float2 position = float2(float((vertex_id << 1) & 2), float(vertex_id & 2));\n"
    "\n"
    "  vertex_output output;\n"
    "  output.uv = position;\n"
    "  output.sv_position = float4(position * 2.0 - 1.0, 0.0, 1.0);\n"
    "\n"
    "  return output;\n"
    "}}\n"
    "\n"
    "struct fragment_input {{\n"
    "  [[vk::location(0)]] float2 uv : TEXCOORD;\n"
    "  float4 sv_position : SV_Position;\n"
    "}}; // struct fragment_input\n"
    "\n"
    "[shader(\"fragment\")]\n"
    "float4 fragment_main(fragment_input input) : SV_Target0 {{\n"
    "  material_data material = *push.material;\n"
    "  float2 uv = input.uv;\n"
    "  float2 uv1 = input.uv;\n"
    "  float3 n = float3(0.0, 0.0, 1.0);\n"
    "  float3 view_dir = float3(0.0, 0.0, 1.0);\n"
    "\n"
    "{3}"
    "  return {4};\n"
    "}}\n",
    graph_name, node_id, output_pin, join_statements(walker.statements()), color_expression, noise_helper_source_for(graph)
  );

  return source;
}

} // namespace sbx::assets
