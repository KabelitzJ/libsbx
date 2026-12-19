import os

from conan import ConanFile
from conan.tools.files import copy
from conan.tools.cmake import CMake, CMakeDeps, CMakeToolchain, cmake_layout


class LibsbxConan(ConanFile):

    name = "libsbx"
    description = "A modular, Vulkan-based game engine built with modern C++26"
    license = "MIT"
    url = "https://github.com/KabelitzJ/libsbx"
    homepage = "https://kabelitzj.github.io/libsbx/"
    topics = ("graphics", "3D", "vulkan")

    package_type = "library"
    settings = "os", "arch", "compiler", "build_type"
    options = {
        "shared": [True, False],
        "fPIC": [True, False],
        "runtime": [True, False],
        "editor": [True, False],
        "launcher": [True, False],
        "tests": [True, False],
        "profiling": ["auto", True, False],
        "track_memory": [True, False],
        "prefer_cpu_device": [True, False],
    }
    default_options = {
        "shared": False,
        "fPIC": True,
        "runtime": True,
        "editor": True,
        "launcher": True,
        "tests": True,
        "profiling": "auto",
        "track_memory": False,
        "prefer_cpu_device": False,
    }

    def _profiling(self):
        if self.options.profiling == "auto":
            return self.settings.build_type == "Debug"

        return self.options.profiling == True

    def config_options(self):
        if self.settings.os == "Windows":
            del self.options.fPIC

    def configure(self):
        if self.options.shared:
            self.options.rm_safe("fPIC")
            
        self.options["imgui/*"].use_wchar32 = True
        self.options["tracy/*"].on_demand = True

    def layout(self):
        is_multi_config = self.settings.compiler == "msvc"

        self.folders.build_folder_vars = ["settings.arch", "settings.compiler"]

        cmake_layout(self)

        self.folders.build = os.path.join("build", str(self.settings.arch), str(self.settings.compiler))

        if not is_multi_config:
            self.folders.build = os.path.join(self.folders.build, str(self.settings.build_type).lower())

        self.folders.generators = os.path.join(self.folders.build, "dependencies")

    def requirements(self):
        self.requires("bc7enc_rdo/cci.20260731")
        self.requires("dr_libs/cci.20230529")
        self.requires("fastgltf/0.9.0")
        self.requires("fmt/12.1.0", transitive_headers=True)
        self.requires("glfw/3.4", transitive_headers=True)
        self.requires("imgui-node-editor/0.9.2-docking")
        self.requires("imgui/1.92.9b-docking", transitive_headers=True)
        self.requires("imguizmo/1.10-docking", transitive_headers=True)
        self.requires("implot/0.17-docking", transitive_headers=True)
        self.requires("lz4/1.10.0")
        self.requires("meshoptimizer/1.0")
        self.requires("openal-soft/1.24.3")
        self.requires("spdlog/1.17.0", transitive_headers=True)
        self.requires("stb/cci.20240531")
        self.requires("vulkan-memory-allocator/3.3.0", transitive_headers=True)
        self.requires("yaml-cpp/0.7.0", transitive_headers=True)
        self.requires("zstd/1.5.7")

        if self._profiling():
            self.requires("tracy/0.14.1", transitive_headers=True)

    def build_requirements(self):
        if self.options.tests:
            self.test_requires("gtest/1.17.0")

    def generate(self):
        toolchain = CMakeToolchain(self)
        toolchain.presets_prefix = ""
        toolchain.cache_variables["SBX_BUILD_RUNTIME"] = bool(self.options.runtime)
        toolchain.cache_variables["SBX_BUILD_EDITOR"] = bool(self.options.editor)
        toolchain.cache_variables["SBX_BUILD_LAUNCHER"] = bool(self.options.launcher)
        toolchain.cache_variables["SBX_BUILD_TESTS"] = bool(self.options.tests)
        toolchain.cache_variables["SBX_ENABLE_PROFILING"] = self._profiling()
        toolchain.cache_variables["SBX_TRACK_MEMORY"] = bool(self.options.track_memory)
        toolchain.cache_variables["SBX_PREFER_CPU_DEVICE"] = bool(self.options.prefer_cpu_device)
        toolchain.generate()

        deps = CMakeDeps(self)
        deps.generate()

    def build(self):
        cmake = CMake(self)
        cmake.configure()
        cmake.build()

