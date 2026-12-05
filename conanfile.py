from conan import ConanFile
from conan.tools.build import check_min_cppstd
from conan.tools.cmake import CMake, CMakeDeps, CMakeToolchain, cmake_layout


class NanovgCppConan(ConanFile):
    name = "nanovg-cpp"
    version = "0.1.0"
    description = "C++20 port of NanoVG with OpenGL and Vulkan backends"
    license = "Zlib"
    url = "https://github.com/rgb2hsv/nanovg-cpp"
    package_type = "static-library"
    settings = "os", "arch", "compiler", "build_type"
    options = {"fPIC": [True, False], "fast_sqrt": [True, False], "with_vulkan": [True, False], "with_glfw": [True, False]}
    default_options = {"fPIC": True, "fast_sqrt": True, "with_vulkan": True, "with_glfw": True}
    exports_sources = "CMakeLists.txt", "src/*", "LICENSE.txt", "external/glew/src/glew.c", "external/glew/include/*", "external/glew/LICENSE.txt", "external/glfw/*"

    def config_options(self):
        if self.settings.os == "Windows":
            del self.options.fPIC

    def validate(self):
        check_min_cppstd(self, 20)

    def requirements(self):
        self.requires("stb/cci.20240531", transitive_headers=True)
        # GLEW itself is built from external/glew and shipped as the nanovg::glew component.
        self.requires("opengl/system", transitive_headers=True, transitive_libs=True)
        if self.options.with_vulkan:
            self.requires("vulkan-headers/1.4.350.0", transitive_headers=True)

    def layout(self):
        cmake_layout(self)

    def generate(self):
        tc = CMakeToolchain(self)
        tc.cache_variables["NANOVG_USE_CONAN"] = True
        tc.cache_variables["NANOVG_BUILD_VULKAN"] = bool(self.options.with_vulkan)
        tc.cache_variables["NVG_FAST_SQRT"] = bool(self.options.fast_sqrt)
        tc.cache_variables["NANOVG_PACKAGE_GLFW"] = bool(self.options.with_glfw)
        tc.generate()
        CMakeDeps(self).generate()

    def build(self):
        cmake = CMake(self)
        cmake.configure()
        cmake.build()

    def package(self):
        CMake(self).install()

    def package_info(self):
        self.cpp_info.set_property("cmake_file_name", "nanovg")
        core = self.cpp_info.components["nanovg"]
        core.set_property("cmake_target_name", "nanovg::nanovg")
        core.libs = ["nanovg"]
        core.includedirs = ["include/nanovg"]
        core.requires = ["stb::stb", "glew"]
        if self.settings.os == "Windows":
            core.defines = ["NOMINMAX", "_CRT_SECURE_NO_WARNINGS", "NANOVG_GLEW"]
        elif self.settings.os in ("Linux", "FreeBSD"):
            core.system_libs = ["m"]
        # GLEW 2.3.1 (static). The GL backend headers (nanovg_gl.hpp / nanovg_gl.h) are compiled by consumers.
        glew = self.cpp_info.components["glew"]
        glew.set_property("cmake_target_name", "nanovg::glew")
        glew.set_property("cmake_target_aliases", ["GLEW::glew_s"])
        glew.libs = ["nanovg_glew"]
        glew.defines = ["GLEW_STATIC"]
        glew.requires = ["opengl::opengl"]

        if self.options.with_glfw:
            # GLFW (static) from external/glfw, X11 backend on Linux.
            glfw = self.cpp_info.components["glfw"]
            glfw.set_property("cmake_target_name", "nanovg::glfw")
            glfw.set_property("cmake_target_aliases", ["glfw"])
            glfw.libs = ["glfw3"]
            glfw.requires = ["opengl::opengl"]
            if self.settings.os in ("Linux", "FreeBSD"):
                glfw.system_libs = ["X11", "Xrandr", "Xinerama", "Xcursor", "Xi", "Xext", "dl", "pthread", "m", "rt"]
            elif self.settings.os == "Macos":
                glfw.frameworks = ["Cocoa", "IOKit", "CoreFoundation", "CoreVideo", "QuartzCore"]
            elif self.settings.os == "Windows":
                glfw.system_libs = ["gdi32", "user32", "shell32"]

        if self.options.with_vulkan:
            vk = self.cpp_info.components["nanovg_vk"]
            vk.set_property("cmake_target_name", "nanovg::nanovg_vk")
            vk.libs = ["nanovg_vk"]
            vk.includedirs = ["include/nanovg"]
            vk.requires = ["nanovg", "vulkan-headers::vulkan-headers"]
