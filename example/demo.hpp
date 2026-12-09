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
    int type = 0;              // nvg::BlurType, cycled with B
    double interval = 0.2;     // seconds between refreshes; 0 = every frame. [ and ] halve / double it.
    double lastRefresh = -1e9;
    bool force = true;         // refresh on the next frame (new images, type change)
    int blursThisWindow = 0;   // refreshes since windowStart
    double windowStart = 0;
    float blursPerSecond = 0;  // measured over the last whole second
};
// True when the blurred image should be recomputed this frame.
bool frostedRefreshDue(const FrostedState& f, double t);
// Records a refresh done at time t.
void frostedRefreshed(FrostedState& f, double t);
// Updates blursPerSecond; call once per frame.
void frostedTick(FrostedState& f, double t);
// Handles B, [ and ] (GLFW key codes, which NVG_KEY_* share). Returns true if the key was one of them.
bool frostedKey(FrostedState& f, int key);
// Draws three panels filled with backdropPattern(blurred), tinted, labeled with the filter, interval and rate.
// blurred == 0 draws them untextured with "blur not supported".
void renderFrostedPanels(nvg::Context& vg, float width, float height, int blurred, const FrostedState& f);

// Reads back the current GL framebuffer (GL examples only).
bool saveScreenShot(int w, int h, int premult, const std::string& name, bool compare = false);
// Saves top-down RGBA8 pixels (modified in place); with compare, diffs against an existing file of the same name.
bool saveScreenShotRGBA(int w, int h, int premult, unsigned char* image, const std::string& name, bool compare = false);
