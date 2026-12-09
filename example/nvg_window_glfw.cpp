#include "nvg_window.hpp"
#include <stdlib.h>
#ifdef NANOVG_GLEW
#include <GL/glew.h>
#endif
#ifdef NANOVG_VULKAN
#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include "nvg_window_vk.hpp"
#else
#define GLFW_INCLUDE_GLEXT
#include <GLFW/glfw3.h>
#endif

struct NvgWindow {
    GLFWwindow* glfw;
    bool hasGLContext;
    NvgwinKeyFn key_cb;
    void* key_user;
    NvgwinMouseButtonFn button_cb;
    void* button_user;
};

static NvgwinErrorFn g_error_fn = nullptr;

static void glfw_error_cb(int code, const char* desc)
{
    if (g_error_fn) g_error_fn(code, desc);
}

static void glfw_key_cb(GLFWwindow* w, int key, int scancode, int action, int mods)
{
    NvgWindow* nw = static_cast<NvgWindow*>(glfwGetWindowUserPointer(w));
    if (nw && nw->key_cb) nw->key_cb(nw, key, scancode, action, mods, nw->key_user);
}

static void glfw_button_cb(GLFWwindow* w, int button, int action, int mods)
{
    NvgWindow* nw = static_cast<NvgWindow*>(glfwGetWindowUserPointer(w));
    if (nw && nw->button_cb) nw->button_cb(nw, button, action, mods, nw->button_user);
}

int nvgwin_init(void)
{
    return glfwInit() ? 0 : -1;
}

void nvgwin_shutdown(void)
{
    glfwTerminate();
}

void nvgwin_set_error_callback(NvgwinErrorFn fn)
{
    g_error_fn = fn;
    glfwSetErrorCallback(glfw_error_cb);
}

NvgWindow* nvgwin_create(int w, int h, const char* title, NvgwinProfile profile, int msaa_samples, int debug_context)
{
    glfwDefaultWindowHints();
    switch (profile) {
        case NVGWIN_PROFILE_GL2:
            glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 2);
            glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
            if (msaa_samples > 0) glfwWindowHint(GLFW_SAMPLES, msaa_samples);
            break;
        case NVGWIN_PROFILE_GL3:
#ifndef _WIN32
            glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
            glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 2);
            glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
            glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#endif
            glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, debug_context ? GLFW_TRUE : GLFW_FALSE);
            if (msaa_samples > 0) glfwWindowHint(GLFW_SAMPLES, msaa_samples);
            break;
        case NVGWIN_PROFILE_GLES2:
            glfwWindowHint(GLFW_CLIENT_API, GLFW_OPENGL_ES_API);
            glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 2);
            glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
            break;
        case NVGWIN_PROFILE_GLES3:
            glfwWindowHint(GLFW_CLIENT_API, GLFW_OPENGL_ES_API);
            glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
            glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
            break;
        case NVGWIN_PROFILE_VULKAN:
            glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
            break;
    }

    GLFWwindow* gw = glfwCreateWindow(w, h, title, NULL, NULL);
    if (!gw) return nullptr;
    NvgWindow* nw = new NvgWindow{};
    nw->glfw = gw;
    nw->hasGLContext = profile != NVGWIN_PROFILE_VULKAN;
    nw->key_cb = nullptr;
    nw->key_user = nullptr;
    nw->button_cb = nullptr;
    nw->button_user = nullptr;
    glfwSetWindowUserPointer(gw, nw);
    return nw;
}

void nvgwin_destroy(NvgWindow* win)
{
    if (!win) return;
    glfwDestroyWindow(win->glfw);
    delete win;
}

void nvgwin_make_current(NvgWindow* win)
{
    if (win->hasGLContext) glfwMakeContextCurrent(win->glfw);
}

void nvgwin_swap_buffers(NvgWindow* win)
{
    if (win->hasGLContext) glfwSwapBuffers(win->glfw);
}

void nvgwin_poll_events(void)
{
    glfwPollEvents();
}

int nvgwin_should_close(const NvgWindow* win)
{
    return glfwWindowShouldClose(win->glfw) ? 1 : 0;
}

void nvgwin_set_should_close(NvgWindow* win, int close)
{
    glfwSetWindowShouldClose(win->glfw, close ? GLFW_TRUE : GLFW_FALSE);
}

double nvgwin_get_time(void)
{
    return glfwGetTime();
}

void nvgwin_set_time(double seconds)
{
    glfwSetTime(seconds);
}

void nvgwin_get_cursor_pos(NvgWindow* win, double* x, double* y)
{
    glfwGetCursorPos(win->glfw, x, y);
}

void nvgwin_get_window_size(NvgWindow* win, int* width, int* height)
{
    glfwGetWindowSize(win->glfw, width, height);
}

void nvgwin_get_framebuffer_size(NvgWindow* win, int* width, int* height)
{
    glfwGetFramebufferSize(win->glfw, width, height);
}

void nvgwin_swap_interval(int interval)
{
    glfwSwapInterval(interval);
}

void nvgwin_set_key_callback(NvgWindow* win, NvgwinKeyFn fn, void* user)
{
    win->key_cb = fn;
    win->key_user = user;
    glfwSetKeyCallback(win->glfw, glfw_key_cb);
}

void nvgwin_set_mouse_button_callback(NvgWindow* win, NvgwinMouseButtonFn fn, void* user)
{
    win->button_cb = fn;
    win->button_user = user;
    glfwSetMouseButtonCallback(win->glfw, glfw_button_cb);
}

#ifdef NANOVG_VULKAN
PFN_vkGetInstanceProcAddr nvgwin_vk_get_instance_proc_addr(void)
{
    if (!glfwVulkanSupported()) return nullptr;
    return reinterpret_cast<PFN_vkGetInstanceProcAddr>(glfwGetInstanceProcAddress(nullptr, "vkGetInstanceProcAddr"));
}

const char* const* nvgwin_vk_instance_extensions(uint32_t* count)
{
    return glfwGetRequiredInstanceExtensions(count);
}

int nvgwin_vk_create_surface(NvgWindow* win, VkInstance instance, VkSurfaceKHR* surface)
{
    return glfwCreateWindowSurface(instance, win->glfw, nullptr, surface) == VK_SUCCESS ? 0 : -1;
}
#endif
