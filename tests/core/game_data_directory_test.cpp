// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz

#include <filesystem>
#include <fstream>

#include <gtest/gtest.h>

#include <libsbx/core/project.hpp>
#include <libsbx/core/user_data_directory.hpp>

using namespace sbx::core;

TEST(game_data_directory_test, company_and_product_round_trip_and_product_falls_back_to_the_name) {
  const auto directory = std::filesystem::temp_directory_path() / "libsbx_game_data_directory_test";
  std::filesystem::create_directories(directory);

  const auto file = directory / project::file_name;

  {
    auto out = std::ofstream{file};
    out << "project:\n  format_version: 8\n  name: Frontline\n";
  }

  auto loaded = project::load(file);

  EXPECT_EQ(loaded.company(), project::default_company);
  EXPECT_EQ(loaded.product(), "Frontline");

  loaded.set_company("Kabelitz");
  loaded.set_product("Frontline Remastered");
  loaded.save(file);

  const auto reloaded = project::load(file);

  EXPECT_EQ(reloaded.company(), "Kabelitz");
  EXPECT_EQ(reloaded.product(), "Frontline Remastered");

  std::filesystem::remove_all(directory);
}

TEST(game_data_directory_test, ends_in_company_and_product_with_invalid_characters_replaced) {
  const auto path = game_data_directory("A<B>:C", "Game?.");

  EXPECT_EQ(path.filename(), "Game__");
  EXPECT_EQ(path.parent_path().filename(), "A_B__C");
  const auto fallback = game_data_directory("", "x");

  EXPECT_EQ(fallback.parent_path().filename(), "_");
}
