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

// Reads back the current GL framebuffer (GL examples only). With compare, diffs against an existing file of the
// same name. Returns 0 on mismatch.
int saveScreenShot(int w, int h, int premult, const char* name, int compare);
// Saves top-down RGBA8 pixels (modified in place), optionally comparing like saveScreenShot.
int saveScreenShotRGBA(int w, int h, int premult, unsigned char* image, const char* name, int compare);

#ifdef __cplusplus
}
#endif

#endif  // DEMO_H
