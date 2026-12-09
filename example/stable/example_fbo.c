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
#ifdef NANOVG_GLEW
#include <GL/glew.h>
#endif
#ifdef __APPLE__
#define GLFW_INCLUDE_GLCOREARB
#endif
#include <GLFW/glfw3.h>
#include "nanovg.h"
#define NANOVG_GL3_IMPLEMENTATION
#include "nanovg_gl.h"
#include "nanovg_gl_utils.h"
#include "demo.h"
#include "perf.h"

void renderPattern(NVGcontext* vg, NVGLUframebuffer* fb, float t, float pxRatio)
{
    int winWidth, winHeight;
    int fboWidth, fboHeight;
    int pw, ph, x, y;
    float s = 20.0f;
    float sr = (cosf(t) + 1) * 0.5f;
    float r = s * 0.6f * (0.2f + 0.8f * sr);

    if (fb == NULL) return;

    nvgImageSize(vg, fb->image, &fboWidth, &fboHeight);
    winWidth = (int)(fboWidth / pxRatio);
    winHeight = (int)(fboHeight / pxRatio);

    // Draw some stuff to an FBO as a test
    nvgluBindFramebuffer(fb);
    glViewport(0, 0, fboWidth, fboHeight);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    nvgBeginFrame(vg, (float)winWidth, (float)winHeight, pxRatio);

    pw = (int)ceilf(winWidth / s);
    ph = (int)ceilf(winHeight / s);

    nvgBeginPath(vg);
    for (y = 0; y < ph; y++) {
        for (x = 0; x < pw; x++) {
            float cx = (x + 0.5f) * s;
            float cy = (y + 0.5f) * s;
            nvgCircle(vg, cx, cy, r);
        }
    }
    nvgFillColor(vg, nvgRGBA(220, 160, 0, 200));
    nvgFill(vg);

    nvgEndFrame(vg);
    nvgluBindFramebuffer(NULL);
}

// Frosted glass: the scene is drawn into `backdrop` and blurred into `blurred` only on refresh frames; every frame
// draws the live scene and fills the panels with the kept blur. How often to refresh is the application's call.
typedef struct Frosted {
    NVGLUframebuffer* backdrop;  // window-sized render of the scene
    int blurred;                 // half-size blur of backdrop, kept between refreshes
    int width, height;           // framebuffer size both were made for
    int type;                    // enum NVGblurType, cycled with B
    double interval;             // seconds between refreshes; 0 = every frame. [ and ] halve / double.
    double lastRefresh;
    int force;                   // refresh on the next frame (resize, type change)
    int blursThisWindow;         // blurs counted since windowStart
    double windowStart;
    float blursPerSecond;
} Frosted;

static Frosted frosted = {NULL, 0, 0, 0, NVG_BLUR_GAUSSIAN, 0.2, -1e9, 1, 0, 0.0, 0.0f};
static int screenshot = 0;
static int blowup = 0;

static const char* blurTypeName(int type)
{
    static const char* const names[3] = {"Gaussian", "Kawase", "Box"};
    return names[type % 3];
}

// What the panels sit on: the demo plus the FBO pattern stripes and rounded rect.
static void drawScene(NVGcontext* vg, NVGLUframebuffer* fb, float mx, float my, float winWidth, float winHeight, float t, DemoData* data)
{
    NVGpaint img;
    int i;
    renderDemo(vg, mx, my, winWidth, winHeight, t, blowup, data);
    if (fb == NULL) return;
    img = nvgImagePattern(vg, 0, 0, 100, 100, 0, fb->image, 1.0f);
    nvgSave(vg);
    for (i = 0; i < 20; i++) {
        nvgBeginPath(vg);
        nvgRect(vg, (float)(10 + i * 30), 10.0f, 10.0f, winHeight - 20);
        nvgFillColor(vg, nvgHSLA(i / 19.0f, 0.5f, 0.5f, 128));
        nvgFill(vg);
    }
    nvgBeginPath(vg);
    nvgRoundedRect(vg, 140.0f + sinf(t * 1.3f) * 100.0f, 140.0f + cosf(t * 1.71244f) * 100.0f, 250.0f, 250.0f, 20.0f);
    nvgFillPaint(vg, img);
    nvgFill(vg);
    nvgStrokeColor(vg, nvgRGBA(220, 160, 0, 255));
    nvgStrokeWidth(vg, 3.0f);
    nvgStroke(vg);
    nvgRestore(vg);
}

static void freeFrosted(NVGcontext* vg)
{
    if (frosted.backdrop != NULL) nvgluDeleteFramebuffer(frosted.backdrop);
    if (frosted.blurred != 0) nvgDeleteImage(vg, frosted.blurred);
    frosted.backdrop = NULL;
    frosted.blurred = 0;
    frosted.width = frosted.height = 0;
}

// Re-renders the backdrop and re-blurs it when a refresh is due. Returns 0 if blurring is not available.
static int refreshFrosted(NVGcontext* vg, NVGLUframebuffer* fb, float mx, float my, int winWidth, int winHeight, int fbWidth, int fbHeight, float pxRatio, double t, DemoData* data)
{
    NVGblurParams params;
    if (frosted.width != fbWidth || frosted.height != fbHeight) {
        freeFrosted(vg);
        frosted.backdrop = nvgluCreateFramebuffer(vg, fbWidth, fbHeight, NVG_IMAGE_PREMULTIPLIED);
        // The backdrop's texels are bottom-up (a GL render target); the blur keeps their order, hence FLIPY.
        frosted.blurred = nvgCreateImageRGBA(vg, fbWidth / 2 > 1 ? fbWidth / 2 : 1, fbHeight / 2 > 1 ? fbHeight / 2 : 1, NVG_IMAGE_FLIPY | NVG_IMAGE_PREMULTIPLIED, NULL);
        frosted.width = fbWidth;
        frosted.height = fbHeight;
        frosted.force = 1;
    }
    if (frosted.backdrop == NULL || frosted.blurred == 0) return 0;
    if (!frosted.force && t - frosted.lastRefresh < frosted.interval) return 1;

    nvgluBindFramebuffer(frosted.backdrop);
    glViewport(0, 0, fbWidth, fbHeight);
    glClearColor(0.3f, 0.3f, 0.32f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    nvgBeginFrame(vg, (float)winWidth, (float)winHeight, pxRatio);
    drawScene(vg, fb, mx, my, (float)winWidth, (float)winHeight, (float)t, data);
    nvgEndFrame(vg);
    nvgluBindFramebuffer(NULL);

    params.type = (enum NVGblurType)frosted.type;
    params.radius = 12.0f * pxRatio;  // in backdrop pixels
    params.passes = 0;
    if (!nvgBlurImage(vg, frosted.backdrop->image, frosted.blurred, &params)) return 0;
    frosted.lastRefresh = t;
    frosted.force = 0;
    frosted.blursThisWindow++;
    return 1;
}

static void drawFrostedPanels(NVGcontext* vg, float winWidth, float winHeight, int blurOk)
{
    const float pw = winWidth * 0.26f, ph = winHeight * 0.22f, gap = (winWidth - 3 * pw) / 4;
    char interval[32], rate[48];
    const char* lines[3];
    int i;
    if (frosted.interval > 0)
        snprintf(interval, sizeof(interval), "refresh every %.3g s", frosted.interval);
    else
        snprintf(interval, sizeof(interval), "refresh every frame");
    snprintf(rate, sizeof(rate), "%.1f blurs in the last second", frosted.blursPerSecond);
    lines[0] = blurOk ? blurTypeName(frosted.type) : "blur not supported";
    lines[1] = interval;
    lines[2] = rate;
    for (i = 0; i < 3; i++) {
        const float x = gap + i * (pw + gap), y = winHeight * 0.30f + (i - 1) * winHeight * 0.06f;
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x, y, pw, ph, 14.0f);
        if (blurOk) {
            nvgFillPaint(vg, nvgBackdropPattern(vg, frosted.blurred, 1.0f));
            nvgFill(vg);
        }
        nvgFillColor(vg, nvgRGBA(255, 255, 255, 64));
        nvgFill(vg);
        nvgStrokeColor(vg, nvgRGBA(255, 255, 255, 140));
        nvgStrokeWidth(vg, 1.0f);
        nvgStroke(vg);
        nvgFontFace(vg, "sans-bold");
        nvgFontSize(vg, 20.0f);
        nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_TOP);
        nvgFillColor(vg, nvgRGBA(20, 20, 30, 230));
        nvgText(vg, x + 16, y + 14, lines[i], NULL);
        if (i == 0) {
            nvgFontFace(vg, "sans");
            nvgFontSize(vg, 15.0f);
            nvgText(vg, x + 16, y + 44, "B: filter   [ / ]: refresh interval", NULL);
        }
    }
}

void errorcb(int error, const char* desc)
{
    printf("GLFW error %d: %s\n", error, desc);
}

static void key(GLFWwindow* window, int key, int scancode, int action, int mods)
{
    NVG_NOTUSED(scancode);
    NVG_NOTUSED(mods);
    if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS) glfwSetWindowShouldClose(window, GL_TRUE);
    if (action != GLFW_PRESS) return;
    if (key == GLFW_KEY_S) screenshot = 1;
    if (key == GLFW_KEY_SPACE) blowup = !blowup;
    if (key == GLFW_KEY_B) {
        frosted.type = (frosted.type + 1) % 3;
        frosted.force = 1;
    }
    if (key == GLFW_KEY_LEFT_BRACKET) frosted.interval = frosted.interval > 1.0 / 60.0 ? frosted.interval * 0.5 : 0.0;
    if (key == GLFW_KEY_RIGHT_BRACKET) frosted.interval = frosted.interval > 0.0 ? (frosted.interval * 2.0 < 8.0 ? frosted.interval * 2.0 : 8.0) : 1.0 / 60.0;
}

// Usage: example_stable_fbo [--blur-interval S] [--dump S]
//   --blur-interval S  seconds between blur refreshes (default 0.2; 0 = every frame)
//   --dump S           at S seconds, save the window to dump.png, print the blur rate and exit
int main(int argc, char** argv)
{
    GLFWwindow* window;
    NVGcontext* vg = NULL;
    GPUtimer gpuTimer;
    PerfGraph fps, cpuGraph, gpuGraph;
    double prevt = 0, cpuTime = 0;
    NVGLUframebuffer* fb = NULL;
    int winWidth, winHeight;
    int fbWidth, fbHeight;
    float pxRatio;
    DemoData data;
    double dumpAt = -1;
    int success = 1, a;

    for (a = 1; a < argc; a++) {
        if (!strcmp(argv[a], "--blur-interval") && a + 1 < argc) {
            frosted.interval = atof(argv[++a]);
            if (frosted.interval < 0) frosted.interval = 0;
        } else if (!strcmp(argv[a], "--dump") && a + 1 < argc) {
            dumpAt = atof(argv[++a]);
        } else {
            printf("Usage: example_stable_fbo [--blur-interval S] [--dump S]\n");
            return -1;
        }
    }

    if (!glfwInit()) {
        printf("Failed to init GLFW.");
        return -1;
    }

    initGraph(&fps, GRAPH_RENDER_FPS, "Frame Time");
    initGraph(&cpuGraph, GRAPH_RENDER_MS, "CPU Time");
    initGraph(&gpuGraph, GRAPH_RENDER_MS, "GPU Time");

    glfwSetErrorCallback(errorcb);
#ifndef _WIN32  // don't require this on win32, and works with more cards
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 2);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#endif
    glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, 1);

#ifdef DEMO_MSAA
    glfwWindowHint(GLFW_SAMPLES, 4);
#endif
    window = glfwCreateWindow(1200, 800, "NanoVG", NULL, NULL);
    //	window = glfwCreateWindow(1000, 600, "NanoVG", glfwGetPrimaryMonitor(), NULL);
    if (!window) {
        glfwTerminate();
        return -1;
    }

    glfwSetKeyCallback(window, key);

    glfwMakeContextCurrent(window);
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
    vg = nvgCreateGL3(NVG_STENCIL_STROKES | NVG_DEBUG);
#else
    vg = nvgCreateGL3(NVG_ANTIALIAS | NVG_STENCIL_STROKES | NVG_DEBUG);
#endif
    if (vg == NULL) {
        printf("Could not init nanovg.\n");
        return -1;
    }

    // Create hi-dpi FBO for hi-dpi screens.
    glfwGetWindowSize(window, &winWidth, &winHeight);
    glfwGetFramebufferSize(window, &fbWidth, &fbHeight);
    // Calculate pixel ration for hi-dpi devices.
    pxRatio = (float)fbWidth / (float)winWidth;

    // The image pattern is tiled, set repeat on x and y.
    fb = nvgluCreateFramebuffer(vg, (int)(100 * pxRatio), (int)(100 * pxRatio), NVG_IMAGE_REPEATX | NVG_IMAGE_REPEATY);
    if (fb == NULL) {
        printf("Could not create FBO.\n");
        return -1;
    }

    memset(&data, 0, sizeof(data));
    if (loadDemoData(vg, &data) == -1) return -1;

    glfwSwapInterval(0);

    initGPUTimer(&gpuTimer);

    glfwSetTime(0);
    prevt = glfwGetTime();

    while (!glfwWindowShouldClose(window)) {
        double mx, my, t, dt;
        float gpuTimes[3];
        int i, n, blurOk;

        t = glfwGetTime();
        dt = t - prevt;
        prevt = t;

        startGPUTimer(&gpuTimer);

        glfwGetCursorPos(window, &mx, &my);
        glfwGetWindowSize(window, &winWidth, &winHeight);
        glfwGetFramebufferSize(window, &fbWidth, &fbHeight);
        // Calculate pixel ration for hi-dpi devices.
        pxRatio = (float)fbWidth / (float)winWidth;

        renderPattern(vg, fb, (float)t, pxRatio);
        blurOk = refreshFrosted(vg, fb, (float)mx, (float)my, winWidth, winHeight, fbWidth, fbHeight, pxRatio, t, &data);
        if (t - frosted.windowStart >= 1.0) {
            frosted.blursPerSecond = (float)(frosted.blursThisWindow / (t - frosted.windowStart));
            frosted.blursThisWindow = 0;
            frosted.windowStart = t;
        }

        // Update and render
        glViewport(0, 0, fbWidth, fbHeight);
        glClearColor(0.3f, 0.3f, 0.32f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);

        nvgBeginFrame(vg, (float)winWidth, (float)winHeight, pxRatio);
        drawScene(vg, fb, (float)mx, (float)my, (float)winWidth, (float)winHeight, (float)t, &data);
        drawFrostedPanels(vg, (float)winWidth, (float)winHeight, blurOk);

        renderGraph(vg, 5, 5, &fps);
        renderGraph(vg, 5 + 200 + 5, 5, &cpuGraph);
        if (gpuTimer.supported) renderGraph(vg, 5 + 200 + 5 + 200 + 5, 5, &gpuGraph);

        nvgEndFrame(vg);

        // Measure the CPU time taken excluding swap buffers (as the swap may wait for GPU)
        cpuTime = glfwGetTime() - t;

        updateGraph(&fps, (float)dt);
        updateGraph(&cpuGraph, (float)cpuTime);

        // We may get multiple results.
        n = stopGPUTimer(&gpuTimer, gpuTimes, 3);
        for (i = 0; i < n; i++) updateGraph(&gpuGraph, gpuTimes[i]);

        if (dumpAt >= 0 && t >= dumpAt) {
            printf("%s, %.1f blurs in the last second\n", blurOk ? blurTypeName(frosted.type) : "blur not supported", frosted.blursPerSecond);
            screenshot = 1;
            glfwSetWindowShouldClose(window, GL_TRUE);
        }
        if (screenshot) {
            screenshot = 0;
            success &= saveScreenShot(fbWidth, fbHeight, 0, "dump.png", 0);
        }

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    freeFrosted(vg);
    freeDemoData(vg, &data);
    nvgluDeleteFramebuffer(fb);

    nvgDeleteGL3(vg);

    printf("Average Frame Time: %.2f ms\n", getGraphAverage(&fps) * 1000.0f);
    printf("          CPU Time: %.2f ms\n", getGraphAverage(&cpuGraph) * 1000.0f);
    printf("          GPU Time: %.2f ms\n", getGraphAverage(&gpuGraph) * 1000.0f);

    glfwTerminate();
    return success ? 0 : 1;
}