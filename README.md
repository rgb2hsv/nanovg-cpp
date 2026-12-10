NanoVG++
==========

NanoVG++ is small antialiased vector graphics rendering library for OpenGL and Vulkan. It has lean API modeled after HTML5 canvas API. It is aimed to be a practical and fun toolset for building scalable user interfaces and visualizations.

This repository’s **`modernize-cpp`** branch extends upstream NanoVG with a C++20 implementation while keeping a stable C API that mirrors it for C programs and bindings. The notes below under **Changes since upstream** summarize what differs from the merge-base with [memononen/nanovg](https://github.com/memononen/nanovg) `master` (commit `6a8a2e7`).

## Changes since upstream

- **C++20 core** — Drawing logic lives under [`src/nvg/`](src/nvg/): [`nanovg.hpp`](src/nvg/nanovg.hpp) is the primary C++ API; implementation is split across `nanovg.cpp`, `nanovg_context.*`, `nanovg_detail.*`, and related translation units instead of a single `nanovg.c`.
- **Stable C API** — The `nvg*` entry points in [`nanovg.h`](src/nvg/stable/nanovg.h) are implemented in [`nanovg_stable.cpp`](src/nvg/nanovg_stable.cpp) on top of `nvg::Context` and mirror the C++ API, including the Skia-style draw calls (`nvgDrawRect`, `nvgClear`, …) and the Vulkan backend ([`nanovg_vk.h`](src/nvg/stable/nanovg_vk.h)). C headers live in [`src/nvg/stable/`](src/nvg/stable/) (`nanovg.h`, `nanovg_gl.h`, `nanovg_gl_utils.h`, `nanovg_vk.h`). See [Stable C API](#stable-c-api) below.
- **OpenGL backends** — C++ headers: [`nanovg_gl.hpp`](src/nvg/nanovg_gl.hpp), [`nanovg_gl_utils.hpp`](src/nvg/nanovg_gl_utils.hpp). The C API uses the `.h` variants in `stable/`.
- **Vulkan backend** — Header-only [`nanovg_vk.hpp`](src/nvg/nanovg_vk.hpp) (`nvg::createVk`), a port of the GL3 renderer including this fork's dashed/dotted/glow line styles. It resolves all Vulkan functions through the `vkGetInstanceProcAddr` you pass in, so it does not link against the Vulkan loader. Shaders live in [`src/nvg/shaders/`](src/nvg/shaders/) and are embedded as precompiled SPIR-V. See [Vulkan](#vulkan) below.
- **Skia-style draw calls** — `nvg::Context` adds one-call methods modeled after `SkCanvas` (`drawRect`, `drawRoundRect`, `drawArc`, `drawImageRect`, `drawImageNine`, `drawVertices`, …) plus the `Rect`, `PaintStyle` and `PointMode` types. See [Skia-style draw calls](#skia-style-draw-calls-c-only) below.
- **Image blur** — `blurImage` blurs one image into another on the GPU with a Gaussian, Kawase or box filter, and `backdropPattern` fills a shape with a blurred render of the window behind it, for frosted-glass panels. With a gradient as the amount, how much each pixel is blurred varies, for depth of field and panels whose blur fades in from their edges. GL (both APIs) and Vulkan. See [Blur and frosted glass](#blur-and-frosted-glass) below.
- **Third-party headers** — `fontstash.h` is under [`src/thirdParty/`](src/thirdParty/). `stb_image.h`, `stb_image_write.h` and `stb_truetype.h` come from the upstream [nothings/stb](https://github.com/nothings/stb) repository via the `external/stb` submodule (`git submodule update --init external/stb`).
- **Build** — **CMake** is the supported route; **GLEW** is required via `find_package` or the `external/glew` submodule. **GLFW** is required for the stable C API examples (`example_stable_*`) and for C++ examples when SDL3 is not used (`external/glfw` submodule or system package). C++ example targets: `example_gl2`, `example_gl3`, `example_fbo`, **`example_vk`** (Vulkan). The stable C API equivalents are `example_stable_gl2`, `example_stable_gl3`, `example_stable_fbo`, **`example_stable_vk`**. The Vulkan targets, and the **`nanovg_vk`** library that implements the Vulkan C API, need only the Vulkan headers, taken from the pinned `external/Vulkan-Headers` submodule (never a system install), plus a Vulkan driver at runtime. Turn them off with `-DNANOVG_BUILD_VULKAN=OFF`.
- **SDL3 (optional)** — C++ examples can use **SDL3** instead of GLFW: `-DNANOVG_USE_SDL3=ON`, with SDL3 from `find_package(SDL3)` or the **`external/SDL`** git submodule. Window creation is wrapped in [`example/nvg_window_sdl3.cpp`](example/nvg_window_sdl3.cpp) / [`nvg_window_glfw.cpp`](example/nvg_window_glfw.cpp). CMake option **`NVG_FAST_SQRT`** toggles the fast inverse-sqrt path in the core (`NANOVG_FAST_SQRT`).
- **Example layout** — C++ sources and shared `demo.cpp` / `perf.cpp` stay in [`example/`](example/). The stable C API examples and their `demo.c` / `perf.c` are under [`example/stable/`](example/stable/). `demo.c` is kept in step with `demo.cpp`, including both tiled panels, so the C and C++ examples render the same frames.
- **Removed** — Monolithic `src/nanovg.c` and the old split `obsolete/nanovg_gl2.h` / `obsolete/nanovg_gl3.h` tree; legacy Premake build files are gone in favor of CMake.

### Headless check

The `example_gl3`, `example_vk`, `example_stable_gl3` and `example_stable_vk` binaries accept `--test N` (and `--test=N`) to run a fixed-frame capture path useful for CI (see `.cursor/skills/verify` in this repo). Each run writes `screenshotNNN.png` to the working directory and compares it against an existing file of the same name, so running two of them from the same directory checks one against the other (Vulkan against GL, or the stable C API against C++). The two agree to within 2/255 per channel, apart from occasional single rows where an edge falls exactly on a pixel center (GL and Vulkan resolve that tie differently).

The same four binaries accept `--blur-test`: it blurs nine known images (each filter, a large radius, in place, a non-premultiplied source, a smaller target, a long downsampling chain, and a blur whose amount ramps across the image) on the first frame, draws the results, reads the window back and measures them: the spread must be within 10% of the requested radius and the total color must be preserved. It prints `blur self-test: PASS` and exits 0, or names the failing cell and exits 1. The GL versions also check that `blurImage` leaves the OpenGL state as it found it.

## Screenshot
<img width="1200" height="860" alt="NanoVG++ demo: classic NanoVG demo tiles on top, Skia-style draw calls panel below" src="docs/demo.png" />

The demo is split into labeled tiles. The top panel is the classic NanoVG demo (widgets, eyes, color wheel, graph, text paragraph, line joins and caps, scissor, …), one tile per feature, each naming the draw calls it exercises; the bottom panel has one tile per Skia-style draw call and newer feature.

### Example controls

Every example shows the demo above and these keys: `Esc` quits, `Space` blows up the widget panel, `S` saves the window to `dump.png`, and `P` (not in `example_fbo`) switches to premultiplied alpha.

`example_fbo` and `example_vk` (with their `example_stable_*` versions) also have effects that start off and are turned on or off by clicking a cell of the draw-call grid at the bottom of the window. Each cell toggles an effect built on the draw call it shows:

| Click the cell | Toggles | Examples | Key or flag |
|---|---|---|---|
| "drawLine" | the translucent rainbow bars down the left side | `example_fbo` | |
| "drawGrid" | the moving orange-bordered square, filled with a grid of dots rendered into an offscreen framebuffer | `example_fbo` | |
| "blurImage: Gaussian / Kawase / Box" | frosted-glass panels filled with a blurred render of the window | `example_fbo`, `example_vk` | `F`, `--frosted` |
| "blurImage(amount): depth of field" | depth of field: the whole window blurred by a gradient amount, sharp around the mouse and blurrier with distance | `example_fbo`, `example_vk` | `D`, `--dof` |

`B` cycles the blur filter (Gaussian, Kawase, box), `H` cycles its direction (both axes, horizontal only, vertical only; `--horizontal`, `--vertical`), and `[` and `]` halve or double how often the blurs are recomputed (`--blur-interval S`, 0 = every frame). With the panels on, `E` (`--edges`, which also turns the panels on) fades each panel's blur in from its edges, and the panels show how many blur refreshes ran in the last second. See [Blur and frosted glass](#blur-and-frosted-glass) for how they are made.

Usage
=====

The NanoVG API is modeled loosely on HTML5 canvas API. If you know canvas, you're up to speed with NanoVG in no time.

## Creating drawing context

### C++ (default in this branch)

Use the OpenGL backend define matching your API, then `nvg::createGL` with `nvg::CreateFlags` (declared in [`nanovg_gl.hpp`](src/nvg/nanovg_gl.hpp)):

```cpp
#define NANOVG_GL3_IMPLEMENTATION
#include "nanovg_gl.hpp"
// After GL context is current:
auto vgOwner = nvg::createGL(static_cast<int>(
    nvg::CreateFlags::Antialias | nvg::CreateFlags::StencilStrokes));
if (!vgOwner) { /* error */ }
nvg::Context& vg = *vgOwner;
```

Flags correspond to the old C names: **Antialias** ≈ `NVG_ANTIALIAS`, **StencilStrokes** ≈ `NVG_STENCIL_STROKES`, **Debug** ≈ `NVG_DEBUG`. `nvg::CreateFlags` is declared in [`nanovg.hpp`](src/nvg/nanovg.hpp) and shared by both backends.

### Vulkan

Include [`nanovg_vk.hpp`](src/nvg/nanovg_vk.hpp) wherever you need it and define `NANOVG_VK_IMPLEMENTATION` in exactly one translation unit. The context records its draws into your command buffer, inside a render pass you own that has a color attachment and a **stencil** attachment cleared to 0:

```cpp
#define NANOVG_VK_IMPLEMENTATION
#include "nanovg_vk.hpp"

nvg::VkCreateInfo ci;
ci.instance = instance;
ci.physicalDevice = gpu;
ci.device = device;
ci.queue = queue;                       // the queue your frames are submitted to
ci.queueFamilyIndex = queueFamily;
ci.renderPass = renderPass;             // subpass 0 by default
ci.framesInFlight = 2;
ci.getInstanceProcAddr = vkGetInstanceProcAddr;
auto vgOwner = nvg::createVk(ci, static_cast<int>(nvg::CreateFlags::Antialias | nvg::CreateFlags::StencilStrokes));
nvg::Context& vg = *vgOwner;

// Every frame, after waiting on the fence for frame slot `frame`:
vkCmdBeginRenderPass(cmd, ...);
nvg::beginFrameVk(vg, cmd, frame);      // which command buffer and frame slot to record into
vg.beginFrame(winWidth, winHeight, pxRatio);
// ... draw ...
vg.endFrame();                          // records the draw calls into cmd
vkCmdEndRenderPass(cmd);
// submit cmd on ci.queue, present
```

Texture uploads (images, font glyphs) go into a command buffer owned by the backend. It is submitted on the same queue ahead of your frame, so you don't need extra synchronization. Deleted images and outgrown buffers are released once their frame slot comes around again, which is why `beginFrameVk` must only be called after that slot's previous frame has finished on the GPU. `nvg::createImageFromHandleVk` wraps an application-owned `VkImageView`, and `nvg::imageHandleVk` returns the view behind an image handle. [`example/example_vk.cpp`](example/example_vk.cpp) is a complete SDL3/GLFW program with swapchain handling and screenshot readback.

After editing the shaders in [`src/nvg/shaders/`](src/nvg/shaders/), regenerate the embedded SPIR-V with `cmake --build build --target nanovg_vk_shaders`. That target builds glslang from the pinned `external/glslang` submodule (16.2.0) and only runs when you ask for it. The generated `.inc` files are committed, so normal builds and header-only users never need glslang.

### Stable C API

The stable C API in [`src/nvg/stable/`](src/nvg/stable/) mirrors the C++ one: every `nvg::Context` method has an `nvg*` function, and the C++ types have `NVG*` counterparts (`nvg::Rect` → `NVGrect`, `nvg::PaintStyle` → `NVG_PAINT_*`, `nvg::PointMode` → `NVG_POINTS_*`, `nvg::CreateFlags` → `NVG_ANTIALIAS` / `NVG_STENCIL_STROKES` / `NVG_DEBUG`). C has no default arguments, so parameters like the paint style or image alpha are always passed explicitly. The examples in [`example/stable/`](example/stable/) use it.

OpenGL, with the header-only C backend selected by the same `NANOVG_GL2_IMPLEMENTATION` / `NANOVG_GL3_IMPLEMENTATION` / GLES defines as upstream:

```C
#include "nanovg.h"
#define NANOVG_GL3_IMPLEMENTATION
#include "nanovg_gl.h"
NVGcontext* vg = nvgCreateGL3(NVG_ANTIALIAS | NVG_STENCIL_STROKES);
```

The image blur is `nvgBlurImage(vg, src, dst, &params)` with an `NVGblurParams {type, radius, passes}` (`NVG_BLUR_GAUSSIAN`, `NVG_BLUR_KAWASE`, `NVG_BLUR_BOX`) and returns 0 when nothing was done, and `nvgBackdropPattern(vg, image, alpha)` makes the full-window pattern; `nvgBlurImageVariable(vg, src, dst, &params, amount)` takes a gradient amount; see [Blur and frosted glass](#blur-and-frosted-glass).

Vulkan, linking the `nanovg_vk` library (which compiles `nanovg_vk.hpp` once for C callers). The setup and frame protocol are the same as in [Vulkan](#vulkan) above:

```C
#include "nanovg.h"
#include "nanovg_vk.h"
NVGvkCreateInfo ci = {0};
ci.instance = instance;  /* ... physicalDevice, device, queue, queueFamilyIndex, renderPass, framesInFlight, getInstanceProcAddr */
NVGcontext* vg = nvgCreateVk(&ci, NVG_ANTIALIAS | NVG_STENCIL_STROKES);
/* per frame: */ nvgBeginFrameVk(vg, cmd, frame); nvgBeginFrame(vg, w, h, pxRatio); /* ... */ nvgEndFrame(vg);
```

The Skia-style draw calls look like this in C:

```C
NVGrect r = {20, 20, 100, 60};
nvgDrawRoundRect(vg, r, 12, NVG_PAINT_FILL_AND_STROKE);
nvgDrawArc(vg, 200, 50, 30, 0, NVG_PI * 1.5f, 1 /* useCenter */, NVG_PAINT_FILL);
nvgDrawImageRect(vg, image, NULL /* whole image */, r, 1.0f);
```

See [`example/stable/example_gl3.c`](example/stable/example_gl3.c) and [`example/stable/example_vk.c`](example/stable/example_vk.c) for complete programs. 

*NOTE:* The render target you're rendering to must have stencil buffer.

## Drawing shapes with NanoVG

Drawing a simple shape using NanoVG consists of four steps: 1) begin a new shape, 2) define the path to draw, 3) set fill or stroke, 4) and finally fill or stroke the path.

```C
nvgBeginPath(vg);
nvgRect(vg, 100,100, 120,30);
nvgFillColor(vg, nvgRGBA(255,192,0,255));
nvgFill(vg);
```

Calling `nvgBeginPath()` will clear any existing paths and start drawing from blank slate. There are number of number of functions to define the path to draw, such as rectangle, rounded rectangle and ellipse, or you can use the common moveTo, lineTo, bezierTo and arcTo API to compose the paths step by step.

In the C++ API, the same operations are methods on `nvg::Context` (for example `vg.beginPath()`, `vg.rect(...)`, `vg.fill()`).

Beyond the upstream path calls, this fork adds SVG-style elliptical geometry:

```cpp
vg.moveTo(10, 50);
vg.ellipticalArcTo(40, 25, /*xAxisRotation (radians)*/ 0.3f, /*largeArc*/ false, /*sweep*/ true, 90, 40);  // SVG "A" command
vg.ellipticalArc(150, 50, 40, 25, /*rotation*/ 0.3f, /*a0*/ 0, /*a1*/ nvg::nvgPi, static_cast<int>(nvg::Winding::CW));
vg.roundedRect(200, 20, 120, 60, /*rx*/ 30, /*ry*/ 12);   // elliptical corners, like <rect rx ry>
vg.roundedRectVarying(340, 20, 120, 60, 30, 12, 8, 8, 20, 30, 4, 4);  // (rx, ry) per corner, clockwise from top left
```

`ellipticalArcTo` follows SVG's rules: radii too small to reach the endpoint are scaled up, a zero radius gives a straight line, and an endpoint equal to the current point draws nothing. The C API names are `nvgEllipticalArcTo`, `nvgEllipticalArc`, `nvgRoundedRectElliptic` and `nvgRoundedRectEllipticVarying`.

Strokes can carry SVG-style markers: `markerStart`, `markerMid` and `markerEnd` (or `markers` for all three) place a shape at the path's first vertex, its inner vertices and its last vertex, oriented along the path. Built-in shapes are `Arrow`, `Circle`, `Square`, `Diamond` and `Bar`, sized in stroke widths and filled with the stroke paint. `MarkerShape::Custom` runs your own drawing code in the marker's frame:

```cpp
vg.markerStart(nvg::Marker{nvg::MarkerShape::Circle, 3});
vg.markerEnd(nvg::Marker{nvg::MarkerShape::Arrow, 4});             // size in stroke widths
vg.markers(nvg::Marker{nvg::MarkerShape::Arrow, 4, nvg::MarkerOrient::AutoStartReverse});  // double-headed
nvg::Marker ring{nvg::MarkerShape::Custom, 1};
ring.draw = [](nvg::Context& c) { c.beginPath(); c.circle(0, 0, 3); c.stroke(); };
vg.markerMid(ring);
vg.markers(nvg::Marker{});                                          // off
```

Vertices are the end points of the path commands, as in SVG: a Bézier, arc or ellipse is one segment, and zero-length segments add no vertex. Markers are part of the state (saved and restored), and the Skia-style calls that stroke (`drawLine`, `drawRect`, …) draw them too; `drawArrow` and `drawGrid` don't. In C, use `nvgMarkerStart(vg, nvgMarker(NVG_MARKER_ARROW, 4))` and so on, with `NVGmarker.draw` / `uptr` for custom markers.

Text can have soft outer and inner shadows. `textOuterShadow` works like CSS `text-shadow`: it draws an offset, blurred copy of the glyphs under everything `text()` and `textBox()` render, and with no offset and a colored shadow it works as a glow. `textInnerShadow` shades the inside of the glyphs wherever an offset, blurred copy of them doesn't cover them, so an offset down and to the right darkens the top-left inner edges:

```cpp
vg.textOuterShadow(/*offsetX*/ 2, /*offsetY*/ 3, /*blur*/ 4, nvg::rgba(0, 0, 0, 200));
vg.textInnerShadow(/*offsetX*/ 1, /*offsetY*/ 2, /*blur*/ 2, nvg::rgba(0, 0, 0, 160));
vg.text(x, y, "Shadowed", nullptr);
vg.textOuterShadow(0, 0, 6, nvg::rgba(80, 200, 255, 255));   // glow
vg.textOuterShadow(0, 0, 0, nvg::rgba(0, 0, 0, 0));         // off (zero alpha)
```

The outer shadow reuses the font atlas blur, so it is capped at 20 device pixels, and each distinct blur value caches its own glyphs (avoid animating it continuously). The inner shadow is built per `text()` call on the CPU: it rasterizes the string's coverage from the atlas, blurs it (the same filter, with fractional radii up to 64 device pixels, so it can be animated), shifts it by the whole-string offset, and draws the result as one textured quad. It works on every backend, and its cost grows with the text's pixel area. C: `nvgTextOuterShadow`, `nvgTextInnerShadow`.

Text can follow any path, like SVG `<textPath>`. Build a path as usual and call `textOnPath` instead of `fill()` or `stroke()`: each glyph is placed at its advance midpoint's distance along the path and rotated to the path's direction there, so the text turns as the curve turns. The path isn't drawn and stays current, so you can still stroke it afterwards:

```cpp
vg.beginPath();
vg.moveTo(20, 120);
vg.bezierTo(100, 40, 200, 200, 280, 120);
vg.textAlign(static_cast<int>(nvg::Align::Center | nvg::Align::Baseline));
nvg::TextPathOptions opts;
opts.startOffset = 50;                           // SVG startOffset="50%"
opts.startOffsetPercent = true;
vg.textOnPath("Text that follows the curve", nullptr, opts);
vg.stroke();                                     // optional: show the path too

vg.beginPath();
vg.circle(cx, cy, r);
opts = {};
opts.method = nvg::TextPathMethod::Stretch;      // bend each glyph along the curve
opts.side = nvg::TextPathSide::Right;            // run the other way, on the other side
vg.textOnPath("round and round ", nullptr, opts);
```

The attributes mirror SVG: the horizontal part of `textAlign` is `text-anchor` around `startOffset` (left = start, center = middle, right = end) and the vertical part places the glyphs on the path (`Baseline` sits them on it, `Middle` centers them). `startOffset` is in local units, or a percentage with `startOffsetPercent`; `baselineShift` moves the glyphs off the path along its normal. `TextPathMethod::Align` (the default) keeps glyphs rigid, while `Stretch` cuts each glyph into slices that bend with the path. `TextPathSide::Right` follows the path in reverse. Glyphs whose midpoint falls off either end of the path are dropped, as in SVG, except on a path made of a single closed subpath (a circle, a rounded rect), where positions wrap around so the start offset can be animated freely. Subpaths are followed one after the other. Font, size, letter spacing, blur, the fill paint and `textOuterShadow` apply as for `text()`; `textInnerShadow` does not. It returns the distance along the path just past the last glyph. C: `nvgTextOnPath(vg, string, end, startOffset, baselineShift, flags)` with `NVG_TEXTPATH_PERCENT`, `NVG_TEXTPATH_RIGHT` and `NVG_TEXTPATH_STRETCH`.

Text can be filled with gradients. By default glyphs take only the fill paint's inner color, as in classic NanoVG; `textFill(nvg::TextFill::Paint)` makes `text()`, `textBox()` and `textOnPath()` show the whole fill paint instead, so a linear, radial or box gradient runs across the glyphs exactly as it would across a rect filled under them. Build the gradient from the text's bounds to span the string:

```cpp
float b[4];
vg.textBounds(x, y, "Gradient", nullptr, b);
vg.fillPaint(vg.linearGradient(b[0], 0, b[2], 0, nvg::rgba(255, 60, 120, 255), nvg::rgba(80, 200, 255, 255)));
vg.textFill(nvg::TextFill::Paint);
vg.text(x, y, "Gradient", nullptr);
```

The option is saved with the state. Backends draw it through the optional `Params::renderMaskedPaint` hook (the GL, stable GL and Vulkan backends implement it), which evaluates the gradient per pixel and multiplies it by the glyph coverage from the font atlas; without the hook, or with an image-pattern paint, text keeps its inner color. C: `nvgTextFill(vg, NVG_TEXT_FILL_PAINT)`.

Strokes get the same effects as text. `strokeOuterShadow` draws a soft, offset copy of the stroke under it (with no offset and a bright color it is a glow), `strokeInnerShadow` shades the inside of the stroke along the edges facing away from the offset, `strokeOutline` draws a band of the given width around the stroke underneath it, and `strokeBlur` softens the stroke's own edges, like `fontBlur`:

```cpp
vg.strokeOuterShadow(/*offsetX*/ 3, /*offsetY*/ 4, /*blur*/ 4, nvg::rgba(0, 0, 0, 200));
vg.strokeOuterShadow(0, 0, 6, nvg::rgba(80, 200, 255, 255));    // glow
vg.strokeInnerShadow(/*offsetX*/ 2, /*offsetY*/ 2, /*blur*/ 2, nvg::rgba(90, 20, 60, 255));
vg.strokeOutline(/*width*/ 2.5f, nvg::rgba(255, 255, 255, 255));
vg.strokeBlur(1.0f);
vg.stroke();                                                    // or drawLine, drawRect(..., Stroke), ...
```

All of them are in local units, follow the transform, are saved with the state and apply to every `stroke()` (including dashed strokes and the Skia-style calls that stroke), but not to markers or to the shader-drawn `drawArrow` / `drawGrid`. Zero alpha (or width) turns each one off. Shadows, outlines and blur are extra stroke passes and need an antialiased context. Blurs are Gaussian (the same sigma as the font atlas blur) and measured from the true distance to the stroke: for blurred passes the stroke's vertices carry distance coordinates (across the center line, and along from the start and to the end) that interpolate exactly across triangles, so the shader sees a capsule at round caps and joins and a blurred box at butt and square caps, and the glow around a round end stays round. The inner shadow is computed per pixel from the stroke's across coordinate and its screen-space derivative. Both go through the optional `Params::renderStrokeEffect` hook (GL, stable GL and Vulkan implement it; GLES2 needs `GL_OES_standard_derivatives` for the inner shadow); without it, blurs fall back to a wide linear antialiasing ramp and the inner shadow is skipped. C: `nvgStrokeOuterShadow`, `nvgStrokeInnerShadow`, `nvgStrokeOutline`, `nvgStrokeBlur`.

### Skia-style draw calls (C++ only)

`nvg::Context` also offers one-call draw methods modeled after `SkCanvas`. Each builds its own path and renders it with the current state, using an optional `nvg::PaintStyle` (`Fill`, `Stroke`, `FillAndStroke`). Because they replace the current path, don't call them in the middle of a `beginPath()` … `fill()` sequence.

```cpp
vg.clear(nvg::rgba(40, 40, 48, 255));
vg.drawRoundRect(nvg::Rect{20, 20, 100, 60}, 12, nvg::PaintStyle::FillAndStroke);
vg.drawRoundRect(nvg::Rect{140, 20, 100, 60}, /*rx*/ 30, /*ry*/ 12);  // elliptical corners
vg.drawArc(200, 50, 30, 0, nvg::nvgPi * 1.5f, /*useCenter*/ true);
vg.drawLine(20, 120, 220, 160);
vg.drawArrow(20, 200, 220, 200, /*stalkWidth*/ 4, /*headWidth*/ 18, /*headLength*/ 14);
vg.drawGrid(nvg::Rect{20, 220, 200, 100}, /*cols*/ 8, /*rows*/ 4, nvg::GridShape::Circles, /*radius*/ 5);
vg.drawImageRect(image, nvg::Rect{0, 0, 64, 64}, nvg::Rect{240, 20, 128, 128});
```

Available: `drawPaint`, `drawColor`, `clear`, `drawLine`, `drawArrow`, `drawGrid` (`GridShape::Lines/Circles/Squares`, with tunable line thickness or element radius), `drawPoints` (`PointMode::Points/Lines/Polygon`), `drawPoint`, `drawPolygon`, `drawRect`, `drawRoundRect` (one radius, or `rx, ry`), `drawRoundRectVarying`, `drawDRRect`, `drawCircle`, `drawOval`, `drawArc`, `drawImage`, `drawImageRect`, `drawImageNine`, `drawVertices`.

Strokes (including `drawLine`, `drawArc`, … with `PaintStyle::Stroke`) can be dashed SVG-style with `strokeDashArray` / `strokeDashOffset`, mirroring `stroke-dasharray` / `stroke-dashoffset`: alternating dash and gap lengths in local units, an odd-length list repeated, the pattern restarting on each subpath, and caps on every dash. The array can be given as floats or as an SVG string:

```cpp
vg.strokeDashArray("6 3");                 // or: const float d[] = {6, 3}; vg.strokeDashArray(d, 2);
vg.strokeDashOffset(phase);                // animate for marching ants
vg.lineCap(static_cast<int>(nvg::LineCap::Round));
vg.strokeDashArray("0 8");                 // zero-length dashes with round caps draw dots
vg.strokeDashArray("none");                // back to solid
```

`drawGrid` and `drawArrow` don't tessellate: each call (and each fill or stroke pass) is a single quad, and the fragment shader computes the shape's antialiased coverage analytically and multiplies it into the current paint (colors, gradients and image patterns all work), so a 1000×1000 grid costs the same geometry as a 2×2 one. This needs the backend's optional `renderShape` hook (`Params::renderShape` / `NVGparams.renderShape`), which the bundled GL (both APIs) and Vulkan backends implement. Calls that the shader can't reproduce exactly fall back to tessellated geometry: no hook, dashed or `lineStyle` strokes, strokes thinner than a pixel, grid circles/squares that reach into a neighboring cell, square/line strokes without miter joins, and arrow strokes without round joins.

`drawPaint`, `drawColor` and `clear` fill only the current scissor area, so a `Copy` composite does not wipe pixels outside it. `drawVertices` accepts triangles in either winding order. The calls work the same on the OpenGL and Vulkan backends.

The stable C API offers the same calls as `nvgDraw*` / `nvgClear` (see [Stable C API](#stable-c-api)). The example apps (`example_gl2`, `example_gl3`, `example_vk` and their `example_stable_*` counterparts) show every one of these in the "Skia-style draw calls" panel along the bottom of the window (`renderDrawCallsDemo` in [`example/demo.cpp`](example/demo.cpp)).

## Blur and frosted glass

`blurImage` blurs image `src` into image `dst` on the GPU, overwriting all of `dst`:

```cpp
nvg::BlurParams params;
params.type = nvg::BlurType::Gaussian;  // or Kawase, Box
params.radius = 12;                     // strength, in src pixels
params.direction = nvg::BlurDirection::Both;  // or Horizontal, Vertical
int blurred = vg.createImageRGBA(w / 2, h / 2, static_cast<int>(nvg::ImageFlags::Premultiplied), nullptr);
if (!vg.blurImage(src, blurred, params)) { /* no backend support, bad input, or called inside a frame */ }
```

- **radius** is the standard deviation of a Gaussian (like CSS `blur()`), and the box and Kawase filters are tuned to spread colors by the same amount, so switching filters keeps the strength. They differ in cost and look. **Gaussian** is the smoothest: two passes with up to 16 bilinear taps per side, run at a halved resolution for each doubling above a radius of about 9. **Kawase** is the cheapest for large radii: passes of 4 taps at growing offsets, a looser approximation of the Gaussian shape. **Box** runs `passes` (3 by default) separable box passes per axis; three are close to a Gaussian, fewer give a squarer falloff. `passes` also lets you fix the Kawase pass count.
- **direction** limits the blur to one axis: `Horizontal` smears along x and leaves every column sharp, `Vertical` the reverse, for motion blur, light streaks or a backdrop that only softens one way. One axis runs half the passes of both (one Gaussian pass instead of two, `passes` box passes instead of twice that), and when a large radius makes the blur work at a reduced size, it shrinks the image along the blurred axis only, so the other axis keeps its full resolution. Kawase samples diagonally and has no one-axis form, so a one-axis Kawase blur is computed as a Gaussian. It applies to the variable blur below too. In C, `NVGblurParams.direction` takes `NVG_BLUR_BOTH` (0), `NVG_BLUR_HORIZONTAL` or `NVG_BLUR_VERTICAL`; zero-initialize the struct so older code keeps blurring both axes.
- **Downsampling:** `dst` may be smaller than `src`. The source is resampled to `dst`'s size and the radius scaled to match, so blurring into a half- or quarter-size image is much cheaper and, for a strong blur, looks the same once drawn back at full size.
- **Colors** are blurred premultiplied, so transparent pixels don't darken their neighbors. Each image's `Premultiplied` flag says how it is stored, and the blur converts as needed. Give `dst` the `Premultiplied` flag unless you need straight alpha.
- **Orientation:** texels keep their order. When `src` is stored bottom-up, as a GL framebuffer is, create `dst` with `Flipy` so it is drawn the right way up. Vulkan images are top-down.
- `src == dst` blurs in place. Edges clamp. `dst` must be an RGBA image (on Vulkan, one created by NanoVG without `GenerateMipmaps`); `src` can be any image, including a GL framebuffer (`nvgluCreateFramebuffer`) or a wrapped Vulkan view (`createImageFromHandleVk`). The GL backends support it where framebuffer objects are core (GL3, GLES2, GLES3, and GL2 on Apple); elsewhere `blurImage` returns false.

**Keeping the result.** The blurred image is an ordinary image: it keeps its pixels until the next `blurImage` into it, and drawing it costs the same as drawing any other image. `blurImage` is the only call that computes a blur, so you decide how often to pay for it. Refresh it at the rate your content needs (the examples default to 5 times a second) and on the frames in between skip both the offscreen render and the blur, drawing the panels from the kept image:

```cpp
if (now - lastBlur >= interval) {          // the policy is yours
    renderBackdropInto(fb);                // offscreen pass, see below
    vg.blurImage(fb->image, blurred, params);
    lastBlur = now;
}
vg.beginFrame(w, h, pxRatio);
drawContent();                             // the live content, every frame
vg.beginPath();
vg.roundedRect(x, y, pw, ph, 12);
vg.fillPaint(vg.backdropPattern(blurred, 1.0f));  // the blur, aligned with the window
vg.fill();
vg.fillColor(nvg::rgba(255, 255, 255, 64));       // tint
vg.fill();
vg.endFrame();
```

`backdropPattern(image, alpha)` is an image pattern that stretches `image` over the whole `beginFrame` window, (0, 0) to (width, height), in screen space whatever the current transform, so a panel filled with it shows the blurred window exactly behind it.

**GL frame sequence.** `blurImage` must be called outside `beginFrame()`/`endFrame()`. It saves and restores the OpenGL state it changes (framebuffer, program, textures, buffers, viewport, blend enable, function and equation, clear color, scissor/stencil/depth/cull and color mask):

1. `nvgluBindFramebuffer(fb)`, clear, `beginFrame` … draw the backdrop … `endFrame`, `nvgluBindFramebuffer(NULL)`.
2. `blurImage(fb->image, blurred, params)` with `blurred` created `Flipy | Premultiplied`.
3. Render the window: `beginFrame`, draw the content and the panels with `backdropPattern(blurred, 1)`, `endFrame`.

**Vulkan frame sequence.** The blur runs render passes of its own, so it is recorded outside any render pass. After `beginFrameVk` it goes into that frame's command buffer; before the first `beginFrameVk` (at load time) it uses a command buffer of its own and waits for it. **Don't call it between submitting a frame and the next `beginFrameVk`** (for example from an input handler): it would record into the command buffer you already submitted. Blur at the start of the next frame instead, after `beginFrameVk`.

1. `beginFrameVk(vg, cmd, frame)`.
2. On refresh frames: begin your offscreen render pass, `beginFrame` … draw the backdrop … `endFrame`, end the pass; then `blurImage(backdrop, blurred, params)`, where `backdrop` wraps your offscreen image with `createImageFromHandleVk(…, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, …)`.
3. Begin your main render pass, `beginFrame`, draw the content and the panels, `endFrame`, end the pass, submit.

NanoVG draws with pipelines built for the render pass in `VkCreateInfo`, so the offscreen pass must be *compatible* with it: same color and stencil formats and sample count, the same single subpass. Load and store ops and layouts may differ; give the color attachment the final layout `SHADER_READ_ONLY_OPTIMAL` so the blur can sample it. Since the previous frame may still be reading the offscreen image or `blurred`, the offscreen pass's incoming dependency must include `VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT` (the blur's own passes already wait for earlier reads of `blurred`).

**Images you own (handles).** NanoVG does not track the layout or contents of an image wrapped with `createImageFromHandleVk` or `nvglCreateImageFromHandleGL3` (and the other GL variants). Before calling `blurImage` on one, finish writing it and leave it in the layout you registered (on Vulkan, `SHADER_READ_ONLY_OPTIMAL`), recorded earlier in the same command buffer or queue. On Vulkan a handle image cannot be the `dst`, since NanoVG cannot render into an image it did not create; on GL it can.

**Varying the blur with a gradient.** Pass a gradient as a fourth argument and its alpha decides how much of `radius` each pixel gets: transparent is sharp, opaque is the full radius, RGB is ignored. Make it with `linearGradient`, `radialGradient` or `boxGradient` in `src` pixel coordinates, with (0, 0) the top-left of `src` as drawn (a GL framebuffer is flagged `Flipy`, so window coordinates times the pixel ratio work there too):

```cpp
// Depth of field: sharp within 80 px of the focus, the full radius from 400 px on.
nvg::Paint focus = vg.radialGradient(fx, fy, 80, 400, nvg::rgba(0, 0, 0, 0), nvg::rgba(0, 0, 0, 255));
vg.blurImage(src, dofImage, params, focus);

// A panel whose blur fades in over `fade` px from its edges (sharp at the edge, full inside).
nvg::Paint edges = vg.boxGradient(x + fade / 2, y + fade / 2, w - fade, h - fade, cornerRadius, fade, nvg::rgba(0, 0, 0, 255), nvg::rgba(0, 0, 0, 0));
vg.blurImage(src, panelImage, params, edges);
```

It blurs `src` several times, each an octave stronger up to `radius`, at the reduced sizes the uniform blur would use, then blends the two blurs around each pixel's amount, so in-between amounts look like in-between blurs rather than a crossfade. There is one blur per octave of `radius` in `dst` pixels (at most 8) plus the sharp copy, each computed from `src`, so it costs several uniform blurs: a radius of 12 `dst` pixels means six (five blurs and the copy) plus a cheap blending pass per level. It is computed into `dst` like any other blur, so the same refresh rules apply: recompute it when the gradient or the content moves. The gradient has no notion of depth, so a sharp object standing in a blurred area is blurred too. Kawase derives its passes from the radius here; an image paint is rejected.

The demo's "blurImage" tile blurs a photo once at load time, and its "blurImage(amount)" tile blurs it with a radial focus. `example_fbo` (GL) and `example_vk` (Vulkan), with their `example_stable_*` versions, show per-frame frosted glass, soft panel edges and depth of field over the animated demo, recomputing the blurs 5 times a second; see [Example controls](#example-controls) for how to turn them on.

## Understanding Composite Paths

Because of the way the rendering backend is build in NanoVG, drawing a composite path, that is path consisting from multiple paths defining holes and fills, is a bit more involved. NanoVG uses even-odd filling rule and by default the paths are wound in counter clockwise order. Keep that in mind when drawing using the low level draw API. In order to wind one of the predefined shapes as a hole, you should call `nvgPathWinding(vg, NVG_HOLE)`, or `nvgPathWinding(vg, NVG_CW)` _after_ defining the path.

``` C
nvgBeginPath(vg);
nvgRect(vg, 100,100, 120,30);
nvgCircle(vg, 120,120, 5);
nvgPathWinding(vg, NVG_HOLE);	// Mark circle as a hole.
nvgFillColor(vg, nvgRGBA(255,192,0,255));
nvgFill(vg);
```

## Rendering is wrong, what to do?

- make sure you have created NanoVG context using one of the `nvgCreatexxx()` calls (C, including `nvgCreateVk`) or `nvg::createGL` / `nvg::createVk` (C++)
- make sure you have initialised OpenGL with *stencil buffer* (Vulkan: the render pass has a stencil attachment)
- make sure you have cleared stencil buffer (Vulkan: `stencilLoadOp = CLEAR` with a clear value of 0)
- Vulkan: call `nvg::beginFrameVk` (C: `nvgBeginFrameVk`) before `beginFrame` each frame, and run with `VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation` to catch API misuse
- make sure all rendering calls happen between `nvgBeginFrame()` and `nvgEndFrame()`
- to enable more checks for OpenGL errors, add `NVG_DEBUG` flag to `nvgCreatexxx()`
- if the problem still persists, please report an issue!

## OpenGL state touched by the backend

The OpenGL back-end touches following states:

When textures are uploaded or updated, the following pixel store is set to defaults: `GL_UNPACK_ALIGNMENT`, `GL_UNPACK_ROW_LENGTH`, `GL_UNPACK_SKIP_PIXELS`, `GL_UNPACK_SKIP_ROWS`. Texture binding is also affected. Texture updates can happen when the user loads images, or when new font glyphs are added. Glyphs are added as needed between calls to  `nvgBeginFrame()` and `nvgEndFrame()`.

The data for the whole frame is buffered and flushed in `nvgEndFrame()`. The following code illustrates the OpenGL state touched by the rendering code:
```C
	glUseProgram(prog);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	glEnable(GL_CULL_FACE);
	glCullFace(GL_BACK);
	glFrontFace(GL_CCW);
	glEnable(GL_BLEND);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_SCISSOR_TEST);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	glStencilMask(0xffffffff);
	glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
	glStencilFunc(GL_ALWAYS, 0, 0xffffffff);
	glActiveTexture(GL_TEXTURE0);
	glBindBuffer(GL_UNIFORM_BUFFER, buf);
	glBindVertexArray(arr);
	glBindBuffer(GL_ARRAY_BUFFER, buf);
	glBindTexture(GL_TEXTURE_2D, tex);
	glUniformBlockBinding(... , GLNVG_FRAG_BINDING);
```

## Vulkan state touched by the backend

Draws are recorded between your `vkCmdBeginRenderPass` and `vkCmdEndRenderPass`. `blurImage` records its own render passes outside yours (see [Blur and frosted glass](#blur-and-frosted-glass)) and leaves `dst` in `SHADER_READ_ONLY_OPTIMAL`. During `endFrame()` the backend binds its own pipelines, vertex buffer, descriptor sets (sets 0–1) and push constants, and it sets the dynamic viewport and scissor to cover the whole `beginFrame` size × device pixel ratio. Rebind your own state after `endFrame()` if you keep recording in the same pass.

## API Reference

See the header file [nanovg.hpp](src/nvg/nanovg.hpp) for the C++ API. The stable C API is declared in [nanovg.h](src/nvg/stable/nanovg.h), with backends in [nanovg_gl.h](src/nvg/stable/nanovg_gl.h) and [nanovg_vk.h](src/nvg/stable/nanovg_vk.h).

## Ports

- [DX11 port](https://github.com/cmaughan/nanovg) by [Chris Maughan](https://github.com/cmaughan)
- [Metal port](https://github.com/ollix/MetalNanoVG) by [Olli Wang](https://github.com/olliwang)
- [bgfx port](https://github.com/bkaradzic/bgfx/tree/master/examples/20-nanovg) by [Branimir Karadžić](https://github.com/bkaradzic)

## Projects using NanoVG

- [Processing API simulation by vinjn](https://github.com/island-org/island/blob/master/include/sketch2d.h)
- [NanoVG for .NET, C# P/Invoke binding](https://github.com/sbarisic/nanovg_dotnet)

## License
The library is licensed under [zlib license](LICENSE.txt)
Fonts used in examples:
- Roboto licensed under [Apache license](http://www.apache.org/licenses/LICENSE-2.0)
- Entypo licensed under CC BY-SA 4.0.
- Noto Emoji licensed under [SIL Open Font License, Version 1.1](http://scripts.sil.org/cms/scripts/page.php?site_id=nrsi&id=OFL)

## Discussions
[NanoVG mailing list](https://groups.google.com/forum/#!forum/nanovg)

## Links
Uses [stb_truetype](http://nothings.org) (or, optionally, [freetype](http://freetype.org)) for font rendering.
Uses [stb_image](http://nothings.org) for image loading.
