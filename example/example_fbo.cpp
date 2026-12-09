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
#include <array>
#include <memory>
#ifdef NANOVG_GLEW
#include <GL/glew.h>
#endif
#if defined(NANOVG_USE_SDL3) && !defined(NANOVG_GLEW)
#include <SDL3/SDL_opengl.h>
#elif !defined(NANOVG_USE_SDL3)
#ifdef __APPLE__
#define GLFW_INCLUDE_GLCOREARB
#endif
#include <GLFW/glfw3.h>
#endif
#include "nvg_window.hpp"
#include "nvg_input.hpp"
#include "nanovg.hpp"
#define NANOVG_GL3_IMPLEMENTATION
#include "nanovg_gl.hpp"
#include "nanovg_gl_utils.hpp"
#include "demo.hpp"
#include "perf.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>

void renderPattern(nvg::Context& vg, GlUtilsFramebuffer* fb, float t, float pxRatio)
{
    int winWidth, winHeight;
    int fboWidth, fboHeight;
    int pw, ph, x, y;
    float s = 20.0f;
    float sr = (cosf(t) + 1) * 0.5f;
    float r = s * 0.6f * (0.2f + 0.8f * sr);

    if (fb == NULL) return;

    vg.imageSize(fb->image, fboWidth, fboHeight);
    winWidth = (int)(fboWidth / pxRatio);
    winHeight = (int)(fboHeight / pxRatio);

    // Draw some stuff to an FBO as a test
    nvgluBindFramebuffer(fb);
    glViewport(0, 0, fboWidth, fboHeight);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    vg.beginFrame(static_cast<float>(winWidth), static_cast<float>(winHeight), pxRatio);

    pw = (int)ceilf(winWidth / s);
    ph = (int)ceilf(winHeight / s);

    vg.beginPath();
    for (y = 0; y < ph; y++) {
        for (x = 0; x < pw; x++) {
            float cx = (x + 0.5f) * s;
            float cy = (y + 0.5f) * s;
            vg.circle(cx, cy, r);
        }
    }
    vg.fillColor(nvg::rgba(220, 160, 0, 200));
    vg.fill();

    vg.endFrame();
    nvgluBindFramebuffer(NULL);
}

// Frosted glass: the scene is drawn into `backdrop` and blurred into `blurred` only on refresh frames; every frame
// draws the live scene and fills the panels with the kept blur. How often to refresh is the application's call.
struct Frosted {
    GlUtilsFramebuffer* backdrop = nullptr;  // window-sized render of the scene
    int blurred = 0;                         // half-size blur of backdrop, kept between refreshes
    int width = 0, height = 0;               // framebuffer size both were made for
    int type = 0;                            // nvg::BlurType, cycled with B
    double interval = 0.2;                   // seconds between refreshes; 0 = every frame. [ and ] halve / double.
    double lastRefresh = -1e9;
    bool force = true;                       // refresh on the next frame (resize, type change)
    int blursThisWindow = 0;                 // blurs counted since windowStart
    double windowStart = 0;
    float blursPerSecond = 0;
};

static Frosted frosted;
static int screenshot = 0;
static int blowup = 0;

static const char* blurTypeName(int type)
{
    static const char* const names[3] = {"Gaussian", "Kawase", "Box"};
    return names[type % 3];
}

// What the panels sit on: the demo plus the FBO pattern stripes and rounded rect.
static void drawScene(nvg::Context& vg, GlUtilsFramebuffer* fb, float mx, float my, float winWidth, float winHeight, float t, DemoData& data)
{
    renderDemo(vg, mx, my, winWidth, winHeight, t, blowup, data);
    if (fb == NULL) return;
    nvg::Paint img = vg.imagePattern(0, 0, 100, 100, 0, fb->image, 1.0f);
    vg.save();
    for (int i = 0; i < 20; i++) {
        vg.beginPath();
        vg.rect(static_cast<float>(10 + i * 30), 10.f, 10.f, winHeight - 20);
        vg.fillColor(nvg::hsla(i / 19.0f, 0.5f, 0.5f, 128));
        vg.fill();
    }
    vg.beginPath();
    vg.roundedRect(140.f + sinf(t * 1.3f) * 100.f, 140.f + cosf(t * 1.71244f) * 100.f, 250.f, 250.f, 20.f);
    vg.fillPaint(img);
    vg.fill();
    vg.strokeColor(nvg::rgba(220, 160, 0, 255));
    vg.strokeWidth(3.0f);
    vg.stroke();
    vg.restore();
}

static void freeFrosted(nvg::Context& vg)
{
    if (frosted.backdrop != nullptr) nvgluDeleteFramebuffer(frosted.backdrop);
    if (frosted.blurred != 0) vg.deleteImage(frosted.blurred);
    frosted.backdrop = nullptr;
    frosted.blurred = 0;
    frosted.width = frosted.height = 0;
}

// Re-renders the backdrop and re-blurs it when a refresh is due. Returns false if blurring is not available.
static bool refreshFrosted(nvg::Context& vg, GlUtilsFramebuffer* fb, float mx, float my, int winWidth, int winHeight, int fbWidth, int fbHeight, float pxRatio, double t, DemoData& data)
{
    if (frosted.width != fbWidth || frosted.height != fbHeight) {
        freeFrosted(vg);
        frosted.backdrop = nvgluCreateFramebuffer(vg, fbWidth, fbHeight, static_cast<int>(nvg::ImageFlags::Premultiplied));
        // The backdrop's texels are bottom-up (a GL render target); the blur keeps their order, hence Flipy.
        frosted.blurred = vg.createImageRGBA(std::max(1, fbWidth / 2), std::max(1, fbHeight / 2), static_cast<int>(nvg::ImageFlags::Flipy | nvg::ImageFlags::Premultiplied), nullptr);
        frosted.width = fbWidth;
        frosted.height = fbHeight;
        frosted.force = true;
    }
    if (frosted.backdrop == nullptr || frosted.blurred == 0) return false;
    if (!frosted.force && t - frosted.lastRefresh < frosted.interval) return true;

    nvgluBindFramebuffer(frosted.backdrop);
    glViewport(0, 0, fbWidth, fbHeight);
    glClearColor(0.3f, 0.3f, 0.32f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    vg.beginFrame(static_cast<float>(winWidth), static_cast<float>(winHeight), pxRatio);
    drawScene(vg, fb, mx, my, static_cast<float>(winWidth), static_cast<float>(winHeight), static_cast<float>(t), data);
    vg.endFrame();
    nvgluBindFramebuffer(NULL);

    nvg::BlurParams params;
    params.type = static_cast<nvg::BlurType>(frosted.type);
    params.radius = 12.0f * pxRatio;  // in backdrop pixels
    if (!vg.blurImage(frosted.backdrop->image, frosted.blurred, params)) return false;
    frosted.lastRefresh = t;
    frosted.force = false;
    frosted.blursThisWindow++;
    return true;
}

static void drawFrostedPanels(nvg::Context& vg, float winWidth, float winHeight, bool blurOk)
{
    const float pw = winWidth * 0.26f, ph = winHeight * 0.22f, gap = (winWidth - 3 * pw) / 4;
    char interval[32], rate[48];
    if (frosted.interval > 0)
        snprintf(interval, sizeof(interval), "refresh every %.3g s", frosted.interval);
    else
        snprintf(interval, sizeof(interval), "refresh every frame");
    snprintf(rate, sizeof(rate), "%.1f blurs in the last second", frosted.blursPerSecond);
    const char* lines[3] = {blurOk ? blurTypeName(frosted.type) : "blur not supported", interval, rate};
    for (int i = 0; i < 3; i++) {
        const float x = gap + i * (pw + gap), y = winHeight * 0.30f + (i - 1) * winHeight * 0.06f;
        vg.beginPath();
        vg.roundedRect(x, y, pw, ph, 14.0f);
        if (blurOk) {
            vg.fillPaint(vg.backdropPattern(frosted.blurred, 1.0f));
            vg.fill();
        }
        vg.fillColor(nvg::rgba(255, 255, 255, 64));
        vg.fill();
        vg.strokeColor(nvg::rgba(255, 255, 255, 140));
        vg.strokeWidth(1.0f);
        vg.stroke();
        vg.fontFace("sans-bold");
        vg.fontSize(20.0f);
        vg.textAlign(static_cast<int>(nvg::Align::Left | nvg::Align::Top));
        vg.fillColor(nvg::rgba(20, 20, 30, 230));
        vg.text(x + 16, y + 14, lines[i], nullptr);
        if (i == 0) {
            vg.fontFace("sans");
            vg.fontSize(15.0f);
            vg.text(x + 16, y + 44, "B: filter   [ / ]: refresh interval", nullptr);
        }
    }
}

void errorcb(int error, const char* desc)
{
    printf("Window error %d: %s\n", error, desc);
}

static void key(NvgWindow* window, int key, int scancode, int action, int mods, void* user)
{
    UNUSED(user);
    UNUSED(scancode);
    UNUSED(mods);
    if (key == NVG_KEY_ESCAPE && action == NVG_PRESS) nvgwin_set_should_close(window, 1);
    if (action != NVG_PRESS) return;
    if (key == NVG_KEY_S) screenshot = 1;
    if (key == NVG_KEY_SPACE) blowup = !blowup;
    if (key == NVG_KEY_B) {
        frosted.type = (frosted.type + 1) % 3;
        frosted.force = true;
    }
    if (key == NVG_KEY_LEFT_BRACKET) frosted.interval = frosted.interval > 1.0 / 60.0 ? frosted.interval * 0.5 : 0.0;
    if (key == NVG_KEY_RIGHT_BRACKET) frosted.interval = frosted.interval > 0.0 ? std::min(frosted.interval * 2.0, 8.0) : 1.0 / 60.0;
}

// Usage: example_fbo [--blur-interval S] [--dump S]
//   --blur-interval S  seconds between blur refreshes (default 0.2; 0 = every frame)
//   --dump S           at S seconds, save the window to dump.png, print the blur rate and exit
int main(int argc, char** argv)
{
    NvgWindow* window;
    std::unique_ptr<nvg::Context> vgOwner;
    GPUtimer gpuTimer;
    PerfGraph fps, cpuGraph, gpuGraph;
    double prevt = 0, cpuTime = 0;
    GlUtilsFramebuffer* fb = NULL;
    int winWidth, winHeight;
    int fbWidth, fbHeight;
    float pxRatio;
    DemoData data;
    double dumpAt = -1;
    bool success = true;

    for (int a = 1; a < argc; a++) {
        if (!strcmp(argv[a], "--blur-interval") && a + 1 < argc) {
            frosted.interval = std::max(0.0, atof(argv[++a]));
        } else if (!strcmp(argv[a], "--dump") && a + 1 < argc) {
            dumpAt = atof(argv[++a]);
        } else {
            printf("Usage: example_fbo [--blur-interval S] [--dump S]\n");
            return -1;
        }
    }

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
    window = nvgwin_create(1200, 800, "NanoVG", NVGWIN_PROFILE_GL3, msaa, 1);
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
    vgOwner = nvg::createGL(static_cast<int>(nvg::CreateFlags::StencilStrokes | nvg::CreateFlags::Debug));
#else
    vgOwner = nvg::createGL(static_cast<int>(nvg::CreateFlags::Antialias | nvg::CreateFlags::StencilStrokes | nvg::CreateFlags::Debug));
#endif
    if (!vgOwner) {
        printf("Could not init nanovg.\n");
        return -1;
    }
    nvg::Context& vg = *vgOwner;

    // Create hi-dpi FBO for hi-dpi screens.
    nvgwin_get_window_size(window, &winWidth, &winHeight);
    nvgwin_get_framebuffer_size(window, &fbWidth, &fbHeight);
    // Calculate pixel ration for hi-dpi devices.
    pxRatio = (float)fbWidth / (float)winWidth;

    // The image pattern is tiled, set repeat on x and y.
    fb = nvgluCreateFramebuffer(vg, (int)(100 * pxRatio), (int)(100 * pxRatio), static_cast<int>(nvg::ImageFlags::RepeatX | nvg::ImageFlags::RepeatY));
    if (fb == NULL) {
        printf("Could not create FBO.\n");
        return -1;
    }

    if (loadDemoData(vg, data) == -1) return -1;

    nvgwin_swap_interval(0);

    initGPUTimer(&gpuTimer);

    nvgwin_set_time(0);
    prevt = nvgwin_get_time();

    while (!nvgwin_should_close(window)) {
        double mx, my, t, dt;
        std::array<float, 3> gpuTimes{};
        int i, n;

        t = nvgwin_get_time();
        dt = t - prevt;
        prevt = t;

        startGPUTimer(&gpuTimer);

        nvgwin_get_cursor_pos(window, &mx, &my);
        nvgwin_get_window_size(window, &winWidth, &winHeight);
        nvgwin_get_framebuffer_size(window, &fbWidth, &fbHeight);
        // Calculate pixel ration for hi-dpi devices.
        pxRatio = (float)fbWidth / (float)winWidth;

        renderPattern(vg, fb, static_cast<float>(t), pxRatio);
        const bool blurOk = refreshFrosted(vg, fb, (float)mx, (float)my, winWidth, winHeight, fbWidth, fbHeight, pxRatio, t, data);
        if (t - frosted.windowStart >= 1.0) {
            frosted.blursPerSecond = static_cast<float>(frosted.blursThisWindow / (t - frosted.windowStart));
            frosted.blursThisWindow = 0;
            frosted.windowStart = t;
        }

        // Update and render
        glViewport(0, 0, fbWidth, fbHeight);
        glClearColor(0.3f, 0.3f, 0.32f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);

        vg.beginFrame(static_cast<float>(winWidth), static_cast<float>(winHeight), pxRatio);
        drawScene(vg, fb, (float)mx, (float)my, static_cast<float>(winWidth), static_cast<float>(winHeight), static_cast<float>(t), data);
        drawFrostedPanels(vg, static_cast<float>(winWidth), static_cast<float>(winHeight), blurOk);

        renderGraph(vg, 5, 5, fps);
        renderGraph(vg, 5 + 200 + 5, 5, cpuGraph);
        if (gpuTimer.supported) renderGraph(vg, 5 + 200 + 5 + 200 + 5, 5, gpuGraph);

        vg.endFrame();

        // Measure the CPU time taken excluding swap buffers (as the swap may wait for GPU)
        cpuTime = nvgwin_get_time() - t;

        updateGraph(fps, static_cast<float>(dt));
        updateGraph(cpuGraph, static_cast<float>(cpuTime));

        // We may get multiple results.
        n = stopGPUTimer(&gpuTimer, gpuTimes.data(), (int)gpuTimes.size());
        for (i = 0; i < n; i++) updateGraph(gpuGraph, gpuTimes[i]);

        if (dumpAt >= 0 && t >= dumpAt) {
            printf("%s, %.1f blurs in the last second\n", blurOk ? blurTypeName(frosted.type) : "blur not supported", frosted.blursPerSecond);
            screenshot = 1;
            nvgwin_set_should_close(window, 1);
        }
        if (screenshot) {
            screenshot = 0;
            success &= saveScreenShot(fbWidth, fbHeight, 0, "dump.png");
        }

        nvgwin_swap_buffers(window);
        nvgwin_poll_events();
    }

    freeFrosted(vg);
    freeDemoData(vg, data);
    nvgluDeleteFramebuffer(fb);

    nvg::deleteGL(vgOwner);

    printf("Average Frame Time: %.2f ms\n", getGraphAverage(fps) * 1000.0f);
    printf("          CPU Time: %.2f ms\n", getGraphAverage(cpuGraph) * 1000.0f);
    printf("          GPU Time: %.2f ms\n", getGraphAverage(gpuGraph) * 1000.0f);

    nvgwin_destroy(window);
    nvgwin_shutdown();
    return success ? 0 : 1;
}
