# Contributing to libsbx

Thanks for helping.
Open an [issue](https://github.com/KabelitzJ/sandbox/issues) for bugs and ideas.

## Setup

The [README](README.md#getting-started) lists the prerequisites and CMake options.

```bash
conan install . --build=missing -s build_type=Debug
cmake --preset x86_64-gcc-debug
cmake --build --preset x86_64-gcc-debug
ctest --preset x86_64-gcc-debug   # tests, built unless SBX_BUILD_TESTS is OFF
```

## Pull requests

1. Fork the repository and create a branch from `development`.
2. Make your change, then build and test it.
3. Open a pull request that says what changed and why.

## Architecture

- libsbx is game-agnostic. Genre-specific systems (cover grids, squads, fog-of-war rules) belong in the game project's C# scripts. The engine only gets generic capabilities, modeled on Unity/Unreal equivalents.
- `core::basic_engine<module_list<...>>` does not topologically sort modules. Every entry in a module's `dependency_list` must appear earlier in both hand-written module lists (`runtime/runtime/runtime.cpp`, `editor/editor/editor.cpp`). A violation surfaces far away as "invalid use of incomplete type basic_engine<...>" at the construction site.
- A module only used from per-frame methods doesn't need `dependency_list` at all: `get_module<T>()` in `update()` is safe because every module is constructed before any stage hook runs. Prefer that over reordering the module lists.

## Code style

- Never pass `core::module` singletons as function parameters. Fetch them in the function body with `sbx::core::engine::get_module<T>()`.
- Non-owning pointers use `sbx::memory::observer_ptr<T>` (`memory::make_observer(ref)`), never raw `T*`. It propagates const, so a pointee mutated from a const method needs a `mutable` member.
- Vulkan wrappers (`graphics::fence`, `graphics::semaphore`, ...) store only their handle. Each method fetches `core::engine::get_module<graphics_module>().logical_device()` itself. There is no `VkDevice` member and no device constructor parameter.
- No anonymous namespaces. File-local helpers are plain functions in the enclosing named namespace.
- Avoid forward declarations in headers; use real `#include`s (in the `.cpp` if the header doesn't need the complete type). A forward-declared type in a `dependency_list` silently breaks the module-ordering constraint above.

## Comments

- A summary that only restates the member name is not documentation. State units, ranges, when a call is valid and what comes back on failure where it matters.
- Delete comments that narrate what the code already says, and commented-out dead code.
- Every class, struct and namespace ends with a scope-close comment naming it (`} // namespace x`, `}; // struct y`, `}; // class z`), everywhere.
- A doc comment documents the whole interface. In C#: `<summary>`, every `<typeparam>` and `<param>`, `<returns>` on non-void members and `<exception>` for anything that can propagate. In C++: `@brief`, every `@tparam`, every `@param`, `@return` on non-void functions, `@throws` for anything that can propagate, even when a tag echoes the brief. Use a one-line `/** @brief ... */` only when there's nothing else to document. Multi-tag shape:

  ```
  /**
   * @brief Constructs a matrix with all elements set to a value.
   *
   * @tparam Other Scalar type.
   *
   * @param value Initialization value.
   */
  ```

- Never wrap lines to a fixed column, in code or comment prose. One sentence per line in comment prose, however long.
- Never use the em dash character in comments or anywhere else.
