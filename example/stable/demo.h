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
    // Depth-of-field tile: images[1] blurred with an amount (sharp around a focus spot), once at load time. Holds
    // the unblurred source when that is not supported (focusOk 0).
    int focusBlurred;
    int focusOk;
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
    int on;            // frosted-glass panels shown: F, or a click on the "blurImage" demo cell
    int type;          // enum NVGblurType, cycled with B
    int direction;     // enum NVGblurDirection, cycled with H
    double interval;   // seconds between refreshes; 0 = every frame. [ and ] halve / double it.
    double lastRefresh;
    int force;         // refresh on the next frame (new images, type change)
    int blursThisWindow;
    double windowStart;
    float blursPerSecond;  // measured over the last whole second
    int softEdges;         // E: each panel's blur fades in from its edges (an nvgBoxGradient amount per panel)
    int depthOfField;      // D, or a click on "blurImage(amount)": the window is blurred away from the mouse
} FrostedState;
// The blurs a frosted example keeps between refreshes, all of its window render.
typedef struct FrostedImages {
    int blurred;   // half size, uniform: what the panels show
    int edges[3];  // half size, per panel: blurred inside panel i, fading to sharp at its edges (softEdges)
    int dof;       // full size: sharp around the mouse, blurrier with distance (depthOfField)
} FrostedImages;
// Creates the images for a srcW x srcH render of the window with imageFlags (NVG_IMAGE_PREMULTIPLIED, and
// NVG_IMAGE_FLIPY for a GL framebuffer). Returns 0, having created none, if one fails.
int frostedCreateImages(NVGcontext* vg, FrostedImages* img, int srcW, int srcH, int imageFlags);
void frostedDeleteImages(NVGcontext* vg, FrostedImages* img);
// Recomputes the images the current modes show from src, a render of the width x height window at `scale` src
// pixels per window unit; (mx, my) is the mouse in window units. Returns 0 if a blur failed.
int frostedBlur(NVGcontext* vg, const FrostedState* f, const FrostedImages* img, int src, float width, float height, float scale, float mx, float my);
// With depthOfField, covers the window with the depth-of-field blur; call after drawing the scene.
void renderFrostedBackdrop(NVGcontext* vg, float width, float height, const FrostedImages* img, const FrostedState* f);
void frostedInit(FrostedState* f);
// Nonzero when the blurred image should be recomputed this frame.
int frostedRefreshDue(const FrostedState* f, double t);
// Records a refresh done at time t.
void frostedRefreshed(FrostedState* f, double t);
// Updates blursPerSecond; call once per frame.
void frostedTick(FrostedState* f, double t);
// Handles F, B, H, [, ], E and D (GLFW key codes). Returns nonzero if the key was one of them.
int frostedKey(FrostedState* f, int key);
// Handles a click at (mx, my) in a demo window of width x height: the "blurImage" cell turns the frosted-glass panels
// on or off, the "blurImage(amount)" cell depth of field. Returns nonzero if the click hit one of the two.
int frostedClick(FrostedState* f, float mx, float my, float width, float height);
// Nonzero when the window must be rendered offscreen and blurred: panels or depth of field are on.
int frostedActive(const FrostedState* f);
// Draws three panels filled with nvgBackdropPattern of their blur (img->blurred, or img->edges[i] with softEdges),
// tinted, labeled with the filter, modes, interval and rate. img == NULL draws them untextured with "blur not
// supported".
void renderFrostedPanels(NVGcontext* vg, float width, float height, const FrostedImages* img, const FrostedState* f);

// Reads back the current GL framebuffer (GL examples only). With compare, diffs against an existing file of the
// same name. Returns 0 on mismatch.
int saveScreenShot(int w, int h, int premult, const char* name, int compare);
// Saves top-down RGBA8 pixels (modified in place), optionally comparing like saveScreenShot.
int saveScreenShotRGBA(int w, int h, int premult, unsigned char* image, const char* name, int compare);

#ifdef __cplusplus
}
#endif

#endif  // DEMO_H
