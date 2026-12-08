// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz

#include <algorithm>
#include <cmath>
#include <map>
#include <utility>

#include <gtest/gtest.h>

#include <yaml-cpp/yaml.h>

#include <libsbx/input/input_map.hpp>
#include <libsbx/input/action_tracker.hpp>

using namespace sbx::input;

struct fake_devices {
  std::map<sbx::platform::key, event_sample> keys;
  std::float_t left_x{};
  sbx::platform::input_mod held{};

  auto sampler() -> action_tracker::sampler {
    return [this](const input_event& event, bool is_exact) {
      if (const auto* key = std::get_if<key_event>(&event)) {
        const auto held_bits = std::to_underlying(held);
        const auto bound_bits = std::to_underlying(key->modifiers);
        const auto matches = is_exact ? held_bits == bound_bits : (held_bits & bound_bits) == bound_bits;
        const auto entry = keys.find(key->key);

        return matches && entry != keys.end() ? entry->second : event_sample{};
      }

      if (const auto* axis = std::get_if<gamepad_axis_event>(&event)) {
        return event_sample{std::max(left_x * axis->direction, 0.0f), false};
      }

      return event_sample{};
    };
  }
}; // struct fake_devices

auto movement_map() -> input_map {
  auto map = input_map{};

  map.add_action("left");
  map.add_action("right");
  map.add_action("up");
  map.add_action("down");
  map.add_event("left", key_event{sbx::platform::key::a});
  map.add_event("left", gamepad_axis_event{any_device, sbx::platform::gamepad_axis::left_x, -1.0f});
  map.add_event("right", key_event{sbx::platform::key::d});
  map.add_event("right", gamepad_axis_event{any_device, sbx::platform::gamepad_axis::left_x, 1.0f});
  map.add_event("up", key_event{sbx::platform::key::w});
  map.add_event("down", key_event{sbx::platform::key::s});

  return map;
}

TEST(input_map_test, strength_rescales_past_the_deadzone) {
  const auto map = movement_map();
  auto devices = fake_devices{};
  auto tracker = action_tracker{};

  devices.left_x = 0.1f;
  tracker.update(map, devices.sampler());

  EXPECT_FALSE(tracker.is_action_pressed("right"));
  EXPECT_FLOAT_EQ(tracker.get_action_strength("right"), 0.0f);
  EXPECT_FLOAT_EQ(tracker.get_action_raw_strength("right"), 0.1f);

  devices.left_x = 0.6f;
  tracker.update(map, devices.sampler());

  EXPECT_TRUE(tracker.is_action_pressed("right"));
  EXPECT_FLOAT_EQ(tracker.get_action_strength("right"), 0.5f);
  EXPECT_FLOAT_EQ(tracker.get_axis("left", "right"), 0.5f);
  EXPECT_FALSE(tracker.is_action_pressed("unknown"));
}

TEST(input_map_test, get_vector_is_circular_and_capped) {
  const auto map = movement_map();
  auto devices = fake_devices{};
  auto tracker = action_tracker{};

  devices.keys[sbx::platform::key::d] = event_sample{1.0f, true};
  devices.keys[sbx::platform::key::s] = event_sample{1.0f, true};
  tracker.update(map, devices.sampler());

  const auto diagonal = tracker.get_vector("left", "right", "up", "down");

  EXPECT_NEAR(std::sqrt(diagonal.x() * diagonal.x() + diagonal.y() * diagonal.y()), 1.0f, 1e-5f);
  EXPECT_NEAR(diagonal.x(), diagonal.y(), 1e-5f);

  devices.keys.clear();
  devices.left_x = 0.15f;
  tracker.update(map, devices.sampler());

  const auto inside = tracker.get_vector("left", "right", "up", "down");

  EXPECT_FLOAT_EQ(inside.x(), 0.0f);
  EXPECT_FLOAT_EQ(inside.y(), 0.0f);
}

TEST(input_map_test, exact_match_requires_exactly_the_bound_modifiers) {
  auto map = input_map{};

  map.add_action("select_group");
  map.add_action("assign_group");
  map.add_event("select_group", key_event{sbx::platform::key::one});
  map.add_event("assign_group", key_event{sbx::platform::key::one, sbx::platform::input_mod::control});

  auto devices = fake_devices{};
  auto tracker = action_tracker{};

  devices.keys[sbx::platform::key::one] = event_sample{1.0f, true};
  devices.held = sbx::platform::input_mod::control;
  tracker.update(map, devices.sampler());

  EXPECT_TRUE(tracker.is_action_pressed("select_group"));
  EXPECT_FALSE(tracker.is_action_pressed("select_group", true));
  EXPECT_TRUE(tracker.is_action_pressed("assign_group", true));

  devices.held = sbx::platform::input_mod{};
  tracker.update(map, devices.sampler());

  EXPECT_TRUE(tracker.is_action_pressed("select_group", true));
  EXPECT_FALSE(tracker.is_action_pressed("assign_group"));
}

TEST(input_map_test, edges_are_seen_once_per_frame_and_once_per_fixed_step) {
  const auto map = movement_map();
  auto devices = fake_devices{};
  auto tracker = action_tracker{};

  devices.keys[sbx::platform::key::w] = event_sample{1.0f, true};
  tracker.update(map, devices.sampler());

  EXPECT_TRUE(tracker.is_action_just_pressed("up"));

  tracker.begin_fixed_step();
  EXPECT_TRUE(tracker.is_action_just_pressed("up"));
  tracker.begin_fixed_step();
  EXPECT_FALSE(tracker.is_action_just_pressed("up"));
  tracker.end_fixed_steps();

  devices.keys[sbx::platform::key::w] = event_sample{1.0f, false};
  tracker.update(map, devices.sampler());

  EXPECT_FALSE(tracker.is_action_just_pressed("up"));
  EXPECT_TRUE(tracker.is_action_pressed("up"));

  devices.keys.clear();
  tracker.update(map, devices.sampler());

  EXPECT_TRUE(tracker.is_action_just_released("up"));

  devices.keys[sbx::platform::key::s] = event_sample{1.0f, true};
  tracker.update(map, devices.sampler());

  devices.keys.clear();
  tracker.update(map, devices.sampler());

  tracker.begin_fixed_step();
  EXPECT_TRUE(tracker.is_action_just_pressed("down"));
  EXPECT_TRUE(tracker.is_action_just_released("down"));
  tracker.end_fixed_steps();
}

TEST(input_map_test, a_tap_within_one_frame_reports_both_edges) {
  const auto map = movement_map();
  auto devices = fake_devices{};
  auto tracker = action_tracker{};

  devices.keys[sbx::platform::key::w] = event_sample{0.0f, true};
  tracker.update(map, devices.sampler());

  EXPECT_FALSE(tracker.is_action_pressed("up"));
  EXPECT_TRUE(tracker.is_action_just_pressed("up"));
  EXPECT_TRUE(tracker.is_action_just_released("up"));
}

TEST(input_map_test, yaml_round_trip_and_merge) {
  auto map = input_map::defaults();

  map.add_action("zoom_in", 0.3f);
  map.add_event("zoom_in", mouse_wheel_event{mouse_wheel::up, sbx::platform::input_mod::control});
  map.add_event("zoom_in", gamepad_button_event{1, sbx::platform::gamepad_button::right_shoulder});

  auto emitter = YAML::Emitter{};
  map.write(emitter);

  const auto read = input_map::read(YAML::Load(emitter.c_str()));

  EXPECT_EQ(read, map);

  auto overrides = input_map{};
  overrides.add_action("ui_accept");
  overrides.add_event("ui_accept", key_event{sbx::platform::key::e});

  auto merged = input_map::defaults();
  merged.merge(overrides);

  ASSERT_TRUE(merged.find("ui_accept"));
  EXPECT_EQ(merged.find("ui_accept")->events.size(), 1u);
  EXPECT_TRUE(merged.has_action("ui_cancel"));
}
