#ifndef DEMO_H
#define DEMO_H

#include "nanovg.h"

#ifdef __cplusplus
extern "C" {
#endif

struct DemoData {
    int fontNormal, fontBold, fontIcons, fontEmoji;
    int images[12];
    int ninePatch;  // Procedurally generated panel image used by the nine-patch demo.
    // Blur tile: images[1] blurred once at load time by each filter (Gaussian, Kawase, Box) into half-size images.
    // When nvgBlurImage is not supported, blurred[] holds the unblurred source and blurOk is 0.
    int blurSource;
    int blurred[3];
    int blurOk;
};
typedef struct DemoData DemoData;

int loadDemoData(NVGcontext* vg, DemoData* data);
void freeDemoData(NVGcontext* vg, DemoData* data);
void renderDemo(NVGcontext* vg, float mx, float my, float width, float height, float t, int blowup, DemoData* data);

// Showcase of the Skia-style immediate draw calls (nvgDrawRect, nvgDrawArc, nvgDrawImageNine, ...) inside the given rect.
// renderDemo() calls this for the bottom part of the window.
void renderDrawCallsDemo(NVGcontext* vg, float x, float y, float width, float height, float t, DemoData* data);
// renderDemo() calls this for the top part of the window: the classic NanoVG demo, one labeled tile per feature.
void renderClassicDemo(NVGcontext* vg, float x, float y, float width, float height, float mx, float my, float t, int blowup, DemoData* data);

// Frosted-glass panels for the examples that blur a render of the window (example_stable_fbo, example_stable_vk
// --frosted). The blurred image is kept between refreshes; when to refresh is the application's decision, here a
// fixed interval. Initialize with frostedInit.
typedef struct FrostedState {
    int type;          // enum NVGblurType, cycled with B
    double interval;   // seconds between refreshes; 0 = every frame. [ and ] halve / double it.
    double lastRefresh;
    int force;         // refresh on the next frame (new images, type change)
    int blursThisWindow;
    double windowStart;
    float blursPerSecond;  // measured over the last whole second
} FrostedState;
void frostedInit(FrostedState* f);
// Nonzero when the blurred image should be recomputed this frame.
int frostedRefreshDue(const FrostedState* f, double t);
// Records a refresh done at time t.
void frostedRefreshed(FrostedState* f, double t);
// Updates blursPerSecond; call once per frame.
void frostedTick(FrostedState* f, double t);
// Handles B, [ and ] (GLFW key codes). Returns nonzero if the key was one of them.
int frostedKey(FrostedState* f, int key);
// Draws three panels filled with nvgBackdropPattern(blurred), tinted, labeled with the filter, interval and rate.
// blurred == 0 draws them untextured with "blur not supported".
void renderFrostedPanels(NVGcontext* vg, float width, float height, int blurred, const FrostedState* f);

// Reads back the current GL framebuffer (GL examples only). With compare, diffs against an existing file of the
// same name. Returns 0 on mismatch.
int saveScreenShot(int w, int h, int premult, const char* name, int compare);
// Saves top-down RGBA8 pixels (modified in place), optionally comparing like saveScreenShot.
int saveScreenShotRGBA(int w, int h, int premult, unsigned char* image, const char* name, int compare);

#ifdef __cplusplus
}
#endif

#endif  // DEMO_H
