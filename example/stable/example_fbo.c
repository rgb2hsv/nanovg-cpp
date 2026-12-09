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
#include "../demo_layout.h"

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

// Frosted glass: the scene is drawn into `backdrop` and blurred into `images` only on refresh frames; every frame
// draws the live scene and fills the panels with the kept blurs. How often to refresh is the application's call.
typedef struct Frosted {
    NVGLUframebuffer* backdrop;  // window-sized render of the scene
    FrostedImages images;        // blurs of backdrop, kept between refreshes (demo.h)
    int width, height;           // framebuffer size both were made for
    FrostedState state;          // filter, refresh interval and rate (demo.h)
} Frosted;

static Frosted frosted;
static int screenshot = 0;
static int blowup = 0;
static int overlay[DEMO_OVERLAY_COUNT];  // the FBO overlay's parts (demo_layout.h), toggled by clicking their draw call's grid cell

// What the panels sit on: the demo plus the FBO pattern stripes and rounded rect.
static void drawScene(NVGcontext* vg, NVGLUframebuffer* fb, float mx, float my, float winWidth, float winHeight, float t, DemoData* data)
{
    NVGpaint img;
    int i;
    renderDemo(vg, mx, my, winWidth, winHeight, t, blowup, data);
    if (fb == NULL) return;
    img = nvgImagePattern(vg, 0, 0, 100, 100, 0, fb->image, 1.0f);
    nvgSave(vg);
    for (i = 0; overlay[DEMO_OVERLAY_BARS] && i < 20; i++) {
        nvgBeginPath(vg);
        nvgRect(vg, (float)(10 + i * 30), 10.0f, 10.0f, winHeight - 20);
        nvgFillColor(vg, nvgHSLA(i / 19.0f, 0.5f, 0.5f, 128));
        nvgFill(vg);
    }
    if (!overlay[DEMO_OVERLAY_SQUARE]) {
        nvgRestore(vg);
        return;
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
    frostedDeleteImages(vg, &frosted.images);
    frosted.backdrop = NULL;
    frosted.width = frosted.height = 0;
}

// Re-renders the backdrop and re-blurs it when a refresh is due. Returns 0 if blurring is not available.
static int refreshFrosted(NVGcontext* vg, NVGLUframebuffer* fb, float mx, float my, int winWidth, int winHeight, int fbWidth, int fbHeight, float pxRatio, double t, DemoData* data)
{
    if (frosted.width != fbWidth || frosted.height != fbHeight) {
        freeFrosted(vg);
        frosted.backdrop = nvgluCreateFramebuffer(vg, fbWidth, fbHeight, NVG_IMAGE_PREMULTIPLIED);
        // The backdrop's texels are bottom-up (a GL render target); the blur keeps their order, hence FLIPY.
        frostedCreateImages(vg, &frosted.images, fbWidth, fbHeight, NVG_IMAGE_FLIPY | NVG_IMAGE_PREMULTIPLIED);
        frosted.width = fbWidth;
        frosted.height = fbHeight;
        frosted.state.force = 1;
    }
    if (frosted.backdrop == NULL || frosted.images.blurred == 0) return 0;
    if (!frostedRefreshDue(&frosted.state, t)) return 1;

    nvgluBindFramebuffer(frosted.backdrop);
    glViewport(0, 0, fbWidth, fbHeight);
    glClearColor(0.3f, 0.3f, 0.32f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    nvgBeginFrame(vg, (float)winWidth, (float)winHeight, pxRatio);
    drawScene(vg, fb, mx, my, (float)winWidth, (float)winHeight, (float)t, data);
    nvgEndFrame(vg);
    nvgluBindFramebuffer(NULL);

    // The backdrop is a GL render target, flagged FLIPY, so amounts made in window coordinates land right.
    if (!frostedBlur(vg, &frosted.state, &frosted.images, frosted.backdrop->image, (float)winWidth, (float)winHeight, pxRatio, mx, my)) return 0;
    frostedRefreshed(&frosted.state, t);
    return 1;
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
    frostedKey(&frosted.state, key);
}

// A left click on the demo's "drawLine" cell shows or hides the rainbow bars, on "drawGrid" the orange square; on
// "blurImage", the frosted-glass panels; on "blurImage(amount)", depth of field.
static void mouseButton(GLFWwindow* window, int button, int action, int mods)
{
    double mx, my;
    int w, h, toggle;
    NVG_NOTUSED(mods);
    if (button != GLFW_MOUSE_BUTTON_LEFT || action != GLFW_PRESS) return;
    glfwGetCursorPos(window, &mx, &my);
    glfwGetWindowSize(window, &w, &h);
    toggle = demoOverlayForTile(demoTileAt((float)mx, (float)my, (float)w, (float)h));
    if (toggle >= 0) {
        overlay[toggle] = !overlay[toggle];
        frosted.state.force = 1;  // the blurred backdrop shows the overlay too
        return;
    }
    frostedClick(&frosted.state, (float)mx, (float)my, (float)w, (float)h);
}

// Usage: example_stable_fbo [--frosted] [--blur-interval S] [--edges] [--dof] [--horizontal | --vertical] [--dump S]
// The FBO overlay (rainbow bars, orange square) starts hidden: click the "drawLine" and "drawGrid" cells of the
// demo grid to show it. Frosted glass starts off: click the "blurImage" cell (or press F)
// for the panels, and the "blurImage(amount)" cell (or press D) for depth of field; E fades the panels' edges.
// H cycles the blur direction: both axes, horizontal only, vertical only.
//   --frosted          start with frosted glass on
//   --blur-interval S  seconds between blur refreshes (default 0.2; 0 = every frame)
//   --edges            start with the panels on, their blur fading in from their edges
//   --dof              start with depth of field at the mouse on
//   --horizontal       start blurring along x only (--vertical: along y only)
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

    frostedInit(&frosted.state);
    for (a = 1; a < argc; a++) {
        if (!strcmp(argv[a], "--frosted")) {
            frosted.state.on = 1;
        } else if (!strcmp(argv[a], "--blur-interval") && a + 1 < argc) {
            frosted.state.interval = atof(argv[++a]);
            if (frosted.state.interval < 0) frosted.state.interval = 0;
        } else if (!strcmp(argv[a], "--dump") && a + 1 < argc) {
            dumpAt = atof(argv[++a]);
        } else if (!strcmp(argv[a], "--edges")) {
            frosted.state.on = frosted.state.softEdges = 1;
        } else if (!strcmp(argv[a], "--dof")) {
            frosted.state.depthOfField = 1;
        } else if (!strcmp(argv[a], "--horizontal")) {
            frosted.state.direction = 1;
        } else if (!strcmp(argv[a], "--vertical")) {
            frosted.state.direction = 2;
        } else {
            printf("Usage: example_stable_fbo [--frosted] [--blur-interval S] [--edges] [--dof] [--horizontal | --vertical] [--dump S]\n");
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
    glfwSetMouseButtonCallback(window, mouseButton);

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
        blurOk = frostedActive(&frosted.state) && refreshFrosted(vg, fb, (float)mx, (float)my, winWidth, winHeight, fbWidth, fbHeight, pxRatio, t, &data);
        frostedTick(&frosted.state, t);

        // Update and render
        glViewport(0, 0, fbWidth, fbHeight);
        glClearColor(0.3f, 0.3f, 0.32f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);

        nvgBeginFrame(vg, (float)winWidth, (float)winHeight, pxRatio);
        drawScene(vg, fb, (float)mx, (float)my, (float)winWidth, (float)winHeight, (float)t, &data);
        if (blurOk) renderFrostedBackdrop(vg, (float)winWidth, (float)winHeight, &frosted.images, &frosted.state);
        if (frosted.state.on) renderFrostedPanels(vg, (float)winWidth, (float)winHeight, blurOk ? &frosted.images : NULL, &frosted.state);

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
            printf("blur type %d, %.1f blurs in the last second\n", blurOk ? frosted.state.type : -1, frosted.state.blursPerSecond);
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