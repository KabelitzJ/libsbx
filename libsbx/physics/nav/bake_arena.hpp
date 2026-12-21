// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_PHYSICS_NAV_BAKE_ARENA_HPP_
#define LIBSBX_PHYSICS_NAV_BAKE_ARENA_HPP_

#include <cstddef>
#include <memory_resource>
#include <optional>
#include <vector>

namespace sbx::physics {

/**
 * @brief Two monotonic memory pools for one bake: one for results that outlive the bake step and one for scratch data.
 *
 * The first bake grows the pools through the default allocator.
 * Calling reset_all() between bakes sizes the initial buffers so that a bake of the same size afterwards makes no allocator calls.
 */
class bake_arena {

public:

  inline static constexpr auto default_permanent_bytes = std::size_t{1u << 20};
  inline static constexpr auto default_temp_bytes = std::size_t{1u << 18};

  explicit bake_arena(std::size_t initial_permanent_bytes = default_permanent_bytes, std::size_t initial_temp_bytes = default_temp_bytes);

  bake_arena(const bake_arena&) = delete;
  bake_arena(bake_arena&&) = delete;

  auto operator=(const bake_arena&) -> bake_arena& = delete;
  auto operator=(bake_arena&&) -> bake_arena& = delete;

  /** @brief The pool for results. Valid until reset_all(). */
  [[nodiscard]] auto permanent() noexcept -> std::pmr::memory_resource* {
    return &*_permanent;
  }

  /** @brief The pool for scratch data. Valid until the next reset_temp() or reset_all(). */
  [[nodiscard]] auto temp() noexcept -> std::pmr::memory_resource* {
    return &*_temp;
  }

  /** @brief Invalidates everything allocated from temp(). */
  auto reset_temp() -> void;

  /**
   * @brief Invalidates everything allocated from either pool and grows the initial buffers to the largest use seen since construction.
   *
   * Call it when a bake is finished and its results are no longer referenced.
   */
  auto reset_all() -> void;

private:

  class counting_resource final : public std::pmr::memory_resource {

  public:

    [[nodiscard]] auto bytes() const noexcept -> std::size_t {
      return _bytes;
    }

    auto clear() noexcept -> void {
      _bytes = 0u;
    }

  private:

    auto do_allocate(std::size_t bytes, std::size_t alignment) -> void* override {
      _bytes += bytes;

      return std::pmr::new_delete_resource()->allocate(bytes, alignment);
    }

    auto do_deallocate(void* pointer, std::size_t bytes, std::size_t alignment) -> void override {
      std::pmr::new_delete_resource()->deallocate(pointer, bytes, alignment);
    }

    auto do_is_equal(const std::pmr::memory_resource& other) const noexcept -> bool override {
      return this == &other;
    }

    std::size_t _bytes{0u};

  }; // class counting_resource

  counting_resource _permanent_upstream;
  counting_resource _temp_upstream;

  std::vector<std::byte> _permanent_buffer;
  std::optional<std::pmr::monotonic_buffer_resource> _permanent;

  std::vector<std::byte> _temp_buffer;
  std::optional<std::pmr::monotonic_buffer_resource> _temp;

  std::size_t _temp_peak_upstream{0u};

}; // class bake_arena

} // namespace sbx::physics

#endif // LIBSBX_PHYSICS_NAV_BAKE_ARENA_HPP_
