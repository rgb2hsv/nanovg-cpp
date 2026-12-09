//
// Copyright (c) 2013 Mikko Mononen memon@inside.org
//
// This software is provided 'as-is', without any express or implied
// warranty.  In no event will the authors be held liable for any damages
// arising from the use of this software.
// Permission is granted to anyone to use this software for any purpose,
// including commercial applications, and to alter it and redistribute it
// freely, subject to the following restrictions:
// 1. The origin of this software must not be misrepresented; you must not
//    claim that you wrote the original software. If you use this software
//    in a product, an acknowledgment in the product documentation would be
//    appreciated but is not required.
// 2. Altered source versions must be plainly marked as such, and must not be
//    misrepresented as being the original software.
// 3. This notice may not be removed or altered from any source distribution.
//

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <array>
#include <memory>
#include <string>
#ifdef NANOVG_GLEW
#include <GL/glew.h>
#endif
#if defined(NANOVG_USE_SDL3) && !defined(NANOVG_GLEW)
#include <SDL3/SDL_opengl.h>
#elif !defined(NANOVG_USE_SDL3)
#ifdef __APPLE__
#define GLFW_INCLUDE_GLCOREARB
#endif
#define GLFW_INCLUDE_GLEXT
#include <GLFW/glfw3.h>
#endif
#include "nvg_window.hpp"
#include "nvg_input.hpp"
#include "nanovg.hpp"
#define NANOVG_GL3_IMPLEMENTATION
#include "nanovg_gl.hpp"
#include "demo.hpp"
#include "perf.hpp"
#include "blur_selftest_vg.hpp"
#include <vector>

void errorcb(int error, const char* desc)
{
    printf("Window error %d: %s\n", error, desc);
}

int blowup = 0;
int screenshot = 0;
int premult = 0;

// --blur-test: blurs known sources, checks that blurImage leaves the GL state alone, draws the results, reads the
// framebuffer back and measures the blur (see blur_selftest.h). Returns the process exit code.
static int runBlurSelfTest(nvg::Context& vg, NvgWindow* window)
{
    struct GlState {
        GLint fbo, program, activeTexture, texture, vao, viewport[4];
        GLboolean blend, scissor, stencil;
        bool operator==(const GlState& o) const
        {
            return fbo == o.fbo && program == o.program && activeTexture == o.activeTexture && texture == o.texture && vao == o.vao && viewport[0] == o.viewport[0] &&
                   viewport[1] == o.viewport[1] && viewport[2] == o.viewport[2] && viewport[3] == o.viewport[3] && blend == o.blend && scissor == o.scissor && stencil == o.stencil;
        }
    };
    auto query = [] {
        GlState s{};
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &s.fbo);
        glGetIntegerv(GL_CURRENT_PROGRAM, &s.program);
        glGetIntegerv(GL_ACTIVE_TEXTURE, &s.activeTexture);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &s.texture);
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &s.vao);
        glGetIntegerv(GL_VIEWPORT, s.viewport);
        s.blend = glIsEnabled(GL_BLEND);
        s.scissor = glIsEnabled(GL_SCISSOR_TEST);
        s.stencil = glIsEnabled(GL_STENCIL_TEST);
        return s;
    };
    int winWidth, winHeight, fbWidth, fbHeight;
    nvgwin_get_window_size(window, &winWidth, &winHeight);
    nvgwin_get_framebuffer_size(window, &fbWidth, &fbHeight);
    const float pxRatio = (float)fbWidth / (float)winWidth;

    // Distinctive app state that the blur must preserve.
    glViewport(3, 5, fbWidth - 7, fbHeight - 9);
    glEnable(GL_SCISSOR_TEST);
    glScissor(0, 0, fbWidth, fbHeight);
    const GlState before = query();
    BlurSelfTest t;
    bool ok = blurSelfTestCreate(vg, t);
    const GlState after = query();
    if (!(before == after)) {
        printf("blur self-test: blurImage changed the GL state\n");
        ok = false;
    }
    glDisable(GL_SCISSOR_TEST);

    glViewport(0, 0, fbWidth, fbHeight);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    vg.beginFrame((float)winWidth, (float)winHeight, pxRatio);
    blurSelfTestDraw(vg, t, pxRatio);
    vg.endFrame();
    std::vector<unsigned char> pixels((size_t)fbWidth * fbHeight * 4);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, fbWidth, fbHeight, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    blurSelfTestFree(vg, t);

    char msg[256];
    if (ok && blurSelfTestVerify(pixels.data(), fbWidth, fbHeight, 0, msg, sizeof(msg))) {
        printf("blur self-test: PASS (%s)\n", msg);
        return 0;
    }
    if (ok) printf("blur self-test: FAIL: %s\n", msg);
    return 1;
}

static void key(NvgWindow* window, int key, int scancode, int action, int mods, void* user)
{
    UNUSED(user);
    UNUSED(scancode);
    UNUSED(mods);
    if (key == NVG_KEY_ESCAPE && action == NVG_PRESS) nvgwin_set_should_close(window, 1);
    if (key == NVG_KEY_SPACE && action == NVG_PRESS) blowup = !blowup;
    if (key == NVG_KEY_S && action == NVG_PRESS) screenshot = 1;
    if (key == NVG_KEY_P && action == NVG_PRESS) premult = !premult;
}

int main(int argc, char** argv)
{
    NvgWindow* window;
    DemoData data;
    GPUtimer gpuTimer;
    PerfGraph fps, cpuGraph, gpuGraph;
    double prevt = 0, cpuTime = 0;
    int testCount = 0;
    bool testRequested = false;
    bool blurTest = false;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--blur-test")) {
            blurTest = true;
        } else if (!strcmp(argv[i], "--test")) {
            if (i + 1 >= argc) {
                printf("Missing value for --test N.\n");
                return -1;
            }
            char* endptr = NULL;
            long v = strtol(argv[i + 1], &endptr, 10);
            if (endptr == argv[i + 1] || (endptr && *endptr != '\0') || v < 0) {
                printf("Invalid --test N value.\n");
                return -1;
            }
            testCount = static_cast<int>(v);
            testRequested = true;
            i++;
        } else if (!strncmp(argv[i], "--test=", 7)) {
            char* endptr = NULL;
            long v = strtol(argv[i] + 7, &endptr, 10);
            if (endptr == argv[i] + 7 || (endptr && *endptr != '\0') || v < 0) {
                printf("Invalid --test N value.\n");
                return -1;
            }
            testCount = static_cast<int>(v);
            testRequested = true;
        }
    }
    int testRemaining = testCount;

    if (nvgwin_init() != 0) {
        printf("Failed to init window system.");
        return -1;
    }

    initGraph(fps, GRAPH_RENDER_FPS, "Frame Time");
    initGraph(cpuGraph, GRAPH_RENDER_MS, "CPU Time");
    initGraph(gpuGraph, GRAPH_RENDER_MS, "GPU Time");

    nvgwin_set_error_callback(errorcb);
#ifdef DEMO_MSAA
    const int msaa = 4;
#else
    const int msaa = 0;
#endif
    window = nvgwin_create(1200, 860, "NanoVG", NVGWIN_PROFILE_GL3, msaa, 1);
    if (!window) {
        nvgwin_shutdown();
        return -1;
    }

    nvgwin_set_key_callback(window, key, nullptr);

    nvgwin_make_current(window);
#ifdef NANOVG_GLEW
    glewExperimental = GL_TRUE;
    if (glewInit() != GLEW_OK) {
        printf("Could not init glew.\n");
        return -1;
    }
    // GLEW generates GL error because it calls glGetString(GL_EXTENSIONS), we'll consume it here.
    glGetError();
#endif

#ifdef DEMO_MSAA
    auto vgOwner = nvg::createGL(static_cast<int>(nvg::CreateFlags::StencilStrokes | nvg::CreateFlags::Debug));
#else
    auto vgOwner = nvg::createGL(static_cast<int>(nvg::CreateFlags::Antialias | nvg::CreateFlags::StencilStrokes | nvg::CreateFlags::Debug));
#endif
    if (!vgOwner) {
        printf("Could not init nanovg.\n");
        return -1;
    }
    nvg::Context& vg = *vgOwner;

    if (blurTest) {
        const int code = runBlurSelfTest(vg, window);
        nvg::deleteGL(vgOwner);
        nvgwin_destroy(window);
        nvgwin_shutdown();
        return code;
    }

    if (loadDemoData(vg, data) == -1) {
        printf("Could not load demo data.\n");
        return -1;
    }

    if (testRequested && testCount == 0) nvgwin_set_should_close(window, 1);

    nvgwin_swap_interval(0);

    initGPUTimer(&gpuTimer);

    nvgwin_set_time(0);
    long long frameCounter = 0;
    int sampleRate = 5;
    bool success = true;
    if (testRequested)
        prevt = 0.0f;
    else
        prevt = nvgwin_get_time();

    while (!nvgwin_should_close(window)) {
        double mx, my, t, dt;
        int winWidth, winHeight;
        int fbWidth, fbHeight;
        float pxRatio;
        std::array<float, 3> gpuTimes{};
        int i, n;

        if (testRequested)
            t = frameCounter / 30.0f;
        else
            t = nvgwin_get_time();

        dt = t - prevt;
        prevt = t;

        startGPUTimer(&gpuTimer);

        nvgwin_get_window_size(window, &winWidth, &winHeight);
        nvgwin_get_framebuffer_size(window, &fbWidth, &fbHeight);
        if (testRequested) {
            double angle = 2.0 * nvg::nvgPi * testRemaining / (double)testCount;
            mx = winWidth / 2.0f + cos(angle) * winWidth / 4.0f;
            my = winHeight / 2.0f + sin(angle) * winHeight / 4.0f;
        } else {
            nvgwin_get_cursor_pos(window, &mx, &my);
        }
        // Calculate pixel ration for hi-dpi devices.
        pxRatio = (float)fbWidth / (float)winWidth;

        // Update and render
        glViewport(0, 0, fbWidth, fbHeight);
        if (premult)
            glClearColor(0, 0, 0, 0);
        else
            glClearColor(0.3f, 0.3f, 0.32f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);

        vg.beginFrame((float)winWidth, (float)winHeight, pxRatio);

        renderDemo(vg, (float)mx, (float)my, (float)winWidth, (float)winHeight, (float)t, blowup, data);

        if (!testRequested) {
            renderGraph(vg, 5, 5, fps);
            renderGraph(vg, 5 + 200 + 5, 5, cpuGraph);
            if (gpuTimer.supported) {
                renderGraph(vg, 5 + 200 + 5 + 200 + 5, 5, gpuGraph);
            }
        }
        vg.endFrame();

        // Measure the CPU time taken excluding swap buffers (as the swap may wait for GPU)
        cpuTime = nvgwin_get_time() - t;

        updateGraph(fps, (float)dt);
        updateGraph(cpuGraph, (float)cpuTime);

        // We may get multiple results.
        n = stopGPUTimer(&gpuTimer, gpuTimes.data(), (int)gpuTimes.size());
        for (i = 0; i < n; i++) updateGraph(gpuGraph, gpuTimes[i]);

        if (testRemaining > 0 && frameCounter % sampleRate == 0) {
            std::array<char, 256> fileName{};
            printf("Capturing %d/%d at t = %0.2f sec\n", testCount - testRemaining + 1, testCount, t);
            snprintf(fileName.data(), (int)fileName.size(), "screenshot%03d.png", testCount - testRemaining + 1);
            success &= saveScreenShot(fbWidth, fbHeight, false, std::string(fileName.data()), true);
            testRemaining--;
            if (testRemaining == 0) nvgwin_set_should_close(window, 1);
        } else if (screenshot && !testRequested) {
            screenshot = 0;
            success &= saveScreenShot(fbWidth, fbHeight, premult, "dump.png");
        }
        frameCounter++;
        nvgwin_swap_buffers(window);
        nvgwin_poll_events();
    }

    freeDemoData(vg, data);

    nvg::deleteGL(vgOwner);

    if (!testRequested) {
        printf("Average Frame Time: %.2f ms\n", getGraphAverage(fps) * 1000.0f);
        printf("          CPU Time: %.2f ms\n", getGraphAverage(cpuGraph) * 1000.0f);
        printf("          GPU Time: %.2f ms\n", getGraphAverage(gpuGraph) * 1000.0f);
    } else {
        if (success)
            printf("Test passed!\n");
        else
            printf("Test failed!\n");
    }

    nvgwin_destroy(window);
    nvgwin_shutdown();
    return (success) ? EXIT_SUCCESS : EXIT_FAILURE;
}
