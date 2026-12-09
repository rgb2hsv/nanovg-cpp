#pragma once
#include "nanovg.hpp"
#include <array>
#include <string>

struct DemoData {
    int fontNormal, fontBold, fontIcons, fontEmoji;
    std::array<int, 12> images{};
    int ninePatch = 0;  // Procedurally generated panel image used by the nine-patch demo.
    // Blur tile: images[1] blurred once at load time by each filter (Gaussian, Kawase, Box) into half-size images.
    // When blurImage is not supported, blurred[] holds the unblurred source and blurOk is false.
    int blurSource = 0;
    std::array<int, 3> blurred{};
    bool blurOk = false;
    // Depth-of-field tile: images[1] blurred with an amount (sharp around a focus spot), once at load time. Holds
    // the unblurred source when that is not supported (focusOk false).
    int focusBlurred = 0;
    bool focusOk = false;
};

int loadDemoData(nvg::Context& vg, DemoData& data);
void freeDemoData(nvg::Context& vg, DemoData& data);
void renderDemo(nvg::Context& vg, float mx, float my, float width, float height, float t, int blowup, DemoData& data);
// Showcase of the Skia-style immediate draw calls (drawRect, drawArc, drawImageNine, ...) inside the given rect.
// renderDemo() calls this for the bottom part of the window.
void renderDrawCallsDemo(nvg::Context& vg, float x, float y, float width, float height, float t, DemoData& data);
// renderDemo() calls this for the top part of the window: the classic NanoVG demo, one labeled tile per feature.
void renderClassicDemo(nvg::Context& vg, float x, float y, float width, float height, float mx, float my, float t, int blowup, DemoData& data);

// Frosted-glass panels for the examples that blur a render of the window (example_fbo, example_vk --frosted). The
// blurred image is kept between refreshes; when to refresh is the application's decision, here a fixed interval.
struct FrostedState {
    bool on = false;           // frosted-glass panels shown: F, or a click on the "blurImage" demo cell
    int type = 0;              // nvg::BlurType, cycled with B
    int direction = 0;         // nvg::BlurDirection, cycled with H
    double interval = 0.2;     // seconds between refreshes; 0 = every frame. [ and ] halve / double it.
    double lastRefresh = -1e9;
    bool force = true;         // refresh on the next frame (new images, type change)
    int blursThisWindow = 0;   // refreshes since windowStart
    double windowStart = 0;
    float blursPerSecond = 0;  // measured over the last whole second
    bool softEdges = false;    // E: each panel's blur fades in from its edges (a boxGradient amount per panel)
    bool depthOfField = false; // D, or a click on "blurImage(amount)": the window is blurred away from the mouse
};
// The blurs a frosted example keeps between refreshes, all of its window render.
struct FrostedImages {
    int blurred = 0;   // half size, uniform: what the panels show
    int edges[3]{};    // half size, per panel: blurred inside panel i, fading to sharp at its edges (softEdges)
    int dof = 0;       // full size: sharp around the mouse, blurrier with distance (depthOfField)
};
// Creates the images for a srcW x srcH render of the window with imageFlags (Premultiplied, and Flipy for a GL
// framebuffer). Returns false, having created none, if one fails.
bool frostedCreateImages(nvg::Context& vg, FrostedImages& img, int srcW, int srcH, int imageFlags);
void frostedDeleteImages(nvg::Context& vg, FrostedImages& img);
// Recomputes the images the current modes show from src, a render of the width x height window at `scale` src
// pixels per window unit; (mx, my) is the mouse in window units. Returns false if a blur failed.
bool frostedBlur(nvg::Context& vg, const FrostedState& f, const FrostedImages& img, int src, float width, float height, float scale, float mx, float my);
// With depthOfField, covers the window with the depth-of-field blur; call after drawing the scene.
void renderFrostedBackdrop(nvg::Context& vg, float width, float height, const FrostedImages& img, const FrostedState& f);
// True when the blurred image should be recomputed this frame.
bool frostedRefreshDue(const FrostedState& f, double t);
// Records a refresh done at time t.
void frostedRefreshed(FrostedState& f, double t);
// Updates blursPerSecond; call once per frame.
void frostedTick(FrostedState& f, double t);
// Handles F, B, H, [, ], E and D (GLFW key codes, which NVG_KEY_* share). Returns true if the key was one of them.
bool frostedKey(FrostedState& f, int key);
// Handles a click at (mx, my) in a demo window of width x height: the "blurImage" cell turns the frosted-glass panels
// on or off, the "blurImage(amount)" cell depth of field. Returns true if the click hit one of the two.
bool frostedClick(FrostedState& f, float mx, float my, float width, float height);
// True when the window must be rendered offscreen and blurred: panels or depth of field are on.
bool frostedActive(const FrostedState& f);
// Draws three panels filled with backdropPattern of their blur (img.blurred, or img.edges[i] with softEdges),
// tinted, labeled with the filter, modes, interval and rate. img == nullptr draws them untextured with "blur not
// supported".
void renderFrostedPanels(nvg::Context& vg, float width, float height, const FrostedImages* img, const FrostedState& f);

// Reads back the current GL framebuffer (GL examples only).
bool saveScreenShot(int w, int h, int premult, const std::string& name, bool compare = false);
// Saves top-down RGBA8 pixels (modified in place); with compare, diffs against an existing file of the same name.
bool saveScreenShotRGBA(int w, int h, int premult, unsigned char* image, const std::string& name, bool compare = false);
