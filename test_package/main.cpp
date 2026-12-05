// Consumer smoke test: core C++ API, stable C API, GL backend headers (with GLEW) and the Vulkan backend.
#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include <cmath>
#include <cstdio>
#include <nanovg.hpp>
#include <nanovg_gl.hpp>
#include <nanovg_vk.h>

int main()
{
    const float rad = nvg::degToRad(180.0f);
    if (std::fabs(rad - 3.14159265f) > 1e-5f || std::fabs(nvgDegToRad(90.0f) - 1.57079633f) > 1e-5f) {
        std::puts("degToRad failed");
        return 1;
    }
    // Link check for the nanovg_vk component; no Vulkan device is created.
    volatile auto createVk = &nvgCreateVk;
    // GLFW component: the version query needs no display.
    int major = 0, minor = 0, rev = 0;
    glfwGetVersion(&major, &minor, &rev);
    if (major != 3) {
        std::puts("unexpected GLFW version");
        return 1;
    }
    std::printf("nanovg test_package OK (%p)\n", reinterpret_cast<void*>(createVk));
    return 0;
}
