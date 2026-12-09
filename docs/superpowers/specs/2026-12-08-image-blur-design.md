# Image blur for frosted-glass panels — design

Date: 2026-12-08 · Status: draft for approval

## Intent

Add a GPU blur that takes an nvg image, either one made from pixel data (`createImageRGBA`, `createImage…`) or one
that wraps a framebuffer (`nvgluCreateFramebuffer`'s `fb->image` on GL, `createImageFromHandleVk` on Vulkan), and
writes the blurred result into another nvg image. The motivating use is **frosted-glass UI panels**: the app renders
the content behind its panels offscreen, blurs it once, then fills each panel shape with the blurred image aligned
to the screen plus a tint. The filter is selectable: **Gaussian**, **Kawase**, or **box**, following the techniques
in Intel's "An investigation of fast real-time GPU-based image blur algorithms" (linear-sampling Gaussian, Kawase
passes, iterated box).

## Goals

- One call, `ctx.blurImage(src, dst, params)`, on every bundled backend that can render to a texture: GL3, GLES2,
  GLES3, GL2 where FBOs exist (same rule as `nanovg_gl_utils.hpp`: Apple only), and Vulkan.
- The same feature through the stable C API (`nvgBlurImage`) and the C GL backend in `stable/nanovg_gl.h`.
- One strength knob that means the same thing for every filter, so switching filter type changes quality/cost,
  not how blurry the result is.
- Downsampling for free: blurring into a smaller `dst` runs the blur at `dst`'s resolution.
- A helper that fills shapes with an image laid over the whole viewport, regardless of the current transform, so a
  frosted panel lines up with the content behind it.
- Demo + example coverage, and the existing `--test` screenshot comparison keeps passing across GL/Vulkan/C/C++.

## Non-goals

- In-frame backdrop blur (CSS `backdrop-filter` style, blurring what was already drawn this frame). Rejected as
  approach B below.
- Panels blurring other panels drawn in the same frame.
- CPU blur fallback. Backends without render-to-texture report failure.
- Dual-filter (downsample/upsample) Kawase, bloom, or other effects from the article. Possible later.

## Anti-goals

- Changing how the frame batch is recorded or flushed, or how the app's Vulkan render pass is used.
- Leaking GL state: after `blurImage` returns, the GL state NanoVG and the app rely on (bound FBO, viewport,
  program, texture unit 0 binding, blend, scissor/stencil enables, VAO/buffers) is as it was.
- Results that visibly differ between GL and Vulkan (the screenshot comparison must still hold to 2/255).

## Approaches considered

- **A. Offscreen, then blur, then draw (picked).** App renders the backdrop into an image, calls `blurImage` between
  frames (or, on Vulkan, before its render pass), then draws panels filled with the blurred image. Same on all
  backends, blur cost paid once per frame regardless of panel count, no batching changes. Cost: the app draws in
  two steps, and panels cannot blur each other.
- **B. In-frame backdrop blur.** `ctx.backdropBlur(rect)` mid-frame; NanoVG would split the batch, copy the
  framebuffer and blur. Easiest to use and stacks, but a full blur per panel, much more state complexity, and on
  Vulkan it requires NanoVG to end and restart the app-owned render pass, which changes the Vulkan API. Rejected.
- **C. CPU blur on pixel data.** Works for data images only, needs readback for framebuffers, far too slow per
  frame. Rejected.

## Decided

- Approach **A** (user's choice).
- Filters: Gaussian, Kawase, box (user's request).
- Sources: images from data and framebuffer images (user's request).
- Per-frame frosted glass with a NanoVG-drawn backdrop works on Vulkan too, in this change (user's decision).
- **The blurred image is kept, not recomputed per draw (user's decision).** `dst` is an ordinary persistent image:
  drawing it (any number of panels, any number of frames) never re-runs the blur. The blur runs only when the app
  calls `blurImage`, so the app chooses the refresh rate, e.g. 5 times per second. The examples refresh at a
  configurable interval (default 0.2 s, 0 = every frame) and, on frames between refreshes, skip both the
  offscreen backdrop pass and the blur: the main pass draws the live content directly and the panels reuse the
  last blurred image. *(Reading "every 5 fps" as 5 refreshes per second; the interval makes either reading a
  one-number change.)* No library-side timer or cache object: refresh timing is app policy. *(My call.)*

## Design

### C++ API (`nanovg.hpp`)

```cpp
enum class BlurType : int { Gaussian = 0, Kawase = 1, Box = 2 };

struct BlurParams {
    BlurType type = BlurType::Gaussian;
    float radius = 8.0f;   // strength: Gaussian standard deviation, in src pixels (as CSS blur())
    int passes = 0;        // Box: number of box passes (0 = 3). Gaussian: ignored. Kawase: 0 = derived from radius,
                           // otherwise this many passes with offsets 0, 1, 2, ... (overrides radius).
};

// Context:
// Blurs image src into image dst on the GPU. Call outside beginFrame()/endFrame() (Vulkan: see blurImageVk notes).
// dst may be smaller than src to blur at reduced resolution; src is resampled bilinearly into dst's size and the
// radius is scaled to match, so the result looks the same apart from detail. src == dst is allowed (in place).
// Edges clamp (the blur never wraps), whatever src's repeat flags. Returns false, changing nothing, when the
// backend has no blur support, an image is unknown, dst is not RGBA, dst cannot be rendered to, or the call is
// made inside a frame.
bool blurImage(int src, int dst, const BlurParams& params);

// A pattern that maps image over the whole viewport (0,0)-(windowWidth, windowHeight) in screen space,
// independent of the current transform. For frosted panels: fillPaint(backdropPattern(blurred, 1)) and fill a shape.
Paint backdropPattern(int image, float alpha) const;
```

How each filter maps `radius` (sigma, in dst pixels after scaling by dst/src):

- **Gaussian:** separable, two passes (horizontal into a scratch texture, vertical into dst). Weights from a true
  Gaussian of that sigma, truncated at 3·sigma, using the linear-sampling trick (pairs of taps merged into one
  bilinear fetch) so a kernel of N taps costs about N/2 fetches. If the kernel would exceed a fixed tap budget
  (builder's call, e.g. 3·sigma > 32 px), the backend first halves resolution into scratch textures until it fits,
  then upsamples bilinearly into dst.
- **Kawase:** repeated 4-tap passes; pass i samples at (±(dᵢ+0.5), ±(dᵢ+0.5)) texels with bilinear filtering, with
  dᵢ = 0, 1, 2, 3, … Each pass adds about (dᵢ+0.5)² + 0.25 variance per axis; the backend runs passes until the sum
  reaches sigma². `passes > 0` overrides this.
- **Box:** n = passes (default 3) separable box passes of width w, with w chosen so n iterated boxes match the
  Gaussian variance: w = sqrt(12·sigma²/n + 1), rounded to an odd integer ≥ 1. Each 1D pass uses the
  linear-sampling trick too.

Colors are blurred premultiplied. If src lacks `ImageFlags::Premultiplied` the first pass premultiplies; if dst
lacks it the last pass un-premultiplies. Texel orientation is kept as is (no flip), so dst should be created with
the same `Flipy` flag as src to draw the same way; this is documented, not enforced.

### Renderer interface

A new optional hook appended to the end of `nvg::Params` (and mirrored in `NVGparams`, whose `sizeof`/`alignof`
static_asserts must still hold):

```cpp
// Optional (may be null): blurs image src into dst (see Context::blurImage). Returns 1 on success.
int (*renderBlurImage)(void* uptr, int src, int dst, int type, float radius, int passes);
```

`Context::blurImage` validates (not in a frame, hook present, images exist, dst is RGBA via
`renderGetTextureSize`/texture type), scales nothing itself, and forwards. Backends own their scratch textures:
created lazily at the needed sizes, reused across calls, freed on context delete.

### GL backends (`nanovg_gl.hpp` and `stable/nanovg_gl.h`, kept in step)

- One small blur program (full-screen triangle, uniforms: texel size, direction/offsets, weights/offsets arrays,
  mode: gaussian-1D / kawase / box-1D / copy, premultiply-in / unpremultiply-out flags). Shader text follows the
  existing GL2/GL3/GLES header conventions.
- An internal FBO; ping-pong between scratch textures; last pass renders into dst's texture.
- Saves and restores the state listed under anti-goals. Scissor, stencil and blending are off during passes.
- Sampling of src uses `GL_CLAMP_TO_EDGE` and linear filtering for the duration of the call, then restores
  src's own parameters.
- GLES2: dst must satisfy GLES2 FBO rules (NPOT without mipmaps is fine); otherwise false.
- GL2 without FBO support: hook left null.

### Vulkan backend (`nanovg_vk.hpp`, C API in `stable/nanovg_vk.cpp`)

- RGBA textures NanoVG creates get `VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT` so they can be dst.
  `createImageFromHandleVk` images can be src only (no VkImage known); as dst, false.
- Own render pass (single color attachment, no stencil) and pipeline(s) for the blur shaders (new
  `shaders/nanovg_vk_blur.frag` + a full-screen vertex shader, precompiled to `.spv.inc` like the existing ones).
- Recording: once `beginFrameVk` has selected a command buffer, every `blurImage` call is recorded into it, until
  the next `beginFrameVk` (also after that frame's `endFrame`, so a backdrop drawn by NanoVG earlier in the same
  command buffer is what gets blurred). Before any `beginFrameVk` (e.g. at load time) the backend records into a
  one-time command buffer, submits it on `ci.queue` and waits, as texture uploads do.
- **Per-frame frosted glass on Vulkan is in scope (user's decision).** Supported sequence, all in one command
  buffer: `beginFrameVk` → begin offscreen render pass → `beginFrame/draw/endFrame` (backdrop) → end pass →
  `blurImage` → begin main pass → `beginFrame/draw/endFrame` (backdrop image + frosted panels) → end pass. The
  Vulkan backend already supports several flushes per frame slot; the plan must confirm per-frame storage (vertex
  and uniform ranges) is not reused between the two flushes.
- Offscreen targets NanoVG draws into must be render-pass compatible with `VkCreateInfo::renderPass` (same color
  and stencil formats, same sample count), since NanoVG's pipelines are built for that one pass. Documented in the
  README with the attachment setup.
- Image layout transitions and barriers for NanoVG's own textures are the backend's job: dst ends in
  SHADER_READ_ONLY_OPTIMAL. A `createImageFromHandleVk` src is read in the layout it was registered with; the backend
  has no VkImage for it, so **the app** must have finished writing it and moved it to that layout before the blur is
  recorded (a render pass whose final layout is that layout does both). Documented, as for drawing with such
  images today. *(Builder check; my call.)*
- The blur must be recorded outside any render pass. The backend cannot detect that, so it is documented: call
  `blurImage` after the offscreen pass's `vkCmdEndRenderPass` and before the main pass's `vkCmdBeginRenderPass`.
  The existing frame order (render pass, then `beginFrameVk`) stays valid for drawing. *(Builder check; my call.)*
- Per-pass uniforms via push constants (no per-frame storage growth).

### Stable C API (`stable/nanovg.h`, `nanovg_stable.cpp`)

```c
enum NVGblurType { NVG_BLUR_GAUSSIAN = 0, NVG_BLUR_KAWASE = 1, NVG_BLUR_BOX = 2 };
typedef struct NVGblurParams { int type; float radius; int passes; } NVGblurParams;
int nvgBlurImage(NVGcontext* ctx, int src, int dst, const NVGblurParams* params);  // 1 on success
NVGpaint nvgBackdropPattern(NVGcontext* ctx, int image, float alpha);
```

### Demo and examples

- New tile in the bottom (newer features) panel of `demo.cpp` and `demo.c`, kept identical: one of the bundled
  photos with a frosted rounded panel over part of it, and three small swatches showing the photo blurred by each
  filter at the same radius, labeled. The blurred images are made once in `loadDemoData` (images-from-data path),
  so the screenshot test stays deterministic and needs no per-frame hook. On backends without blur support
  (`blurImage` returns false, e.g. GL2 off Apple) the tile shows the unblurred photo in the same layout, with a
  "blur not supported" caption, so layout never differs between backends. *(Builder check; my call.)*
- `example_fbo.cpp` (and `stable/example_fbo.c`) exercise the framebuffer path: on refresh frames (see the cached
  blur decision) render the animated content into an FBO and `blurImage` it into a half-size image; every frame,
  draw the live content, then frosted panels with `backdropPattern` over the kept blurred image.
- `example_vk.cpp` (and `stable/example_vk.c`) gets an offscreen color + stencil target compatible with its main
  render pass and an option (e.g. `--frosted`, also a key toggle) that runs the per-frame Vulkan sequence above:
  animated backdrop offscreen, blurred at half size, frosted panels over it. Off by default so `--test` screenshots
  stay comparable with GL; `example_fbo` is the GL counterpart.

The calling pattern, with the refresh decision left entirely to the app:

```cpp
if (appWantsFreshBlur) {               // app policy: timer, frame count, "content changed", ...
    renderBackdropInto(fb);            // offscreen pass
    vg.blurImage(fb->image, blurred, params);   // recompute: the only call that runs the blur
}
vg.beginFrame(w, h, px);
drawLiveContent(vg);
vg.fillPaint(vg.backdropPattern(blurred, 1.0f));   // use cached: drawing never re-blurs
vg.beginPath(); vg.roundedRect(...); vg.fill();
vg.endFrame();
```

Reusing a kept `dst` safely: on Vulkan a refresh may write `dst` while an earlier frame still in flight samples
it; the blur render pass's EXTERNAL→0 dependency (fragment-shader read → color write) orders that on the one
queue, so no extra fencing is needed. On GL the driver orders it.

### Docs

README: a "Blur and frosted glass" section (API, the Vulkan ordering rule, filter cost/quality notes), and the
stable C API list. Regenerate `docs/demo.png` if the demo layout changes.

## Verification

- Build all example targets (GL2/GL3/FBO/Vulkan, C++ and stable).
- `example_gl3 --test 4` exits 0 (repo verify skill); run `example_vk`, `example_stable_gl3`, `example_stable_vk`
  from the same directory so GL vs Vulkan and C vs C++ screenshots are compared, all within the existing tolerance.
- Run `example_fbo` and check the frosted panels visually; check GL state is intact by drawing after the blur.
- Spot check: Gaussian, Kawase and box at the same radius look similarly blurry.

## Left to the builder

- Exact tap budget and scratch-texture cache policy.
- Shader structure (one program with a mode uniform vs. several programs).
- Exact demo tile layout and which bundled photo it uses.
