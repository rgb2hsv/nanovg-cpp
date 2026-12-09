# Image Blur and Frosted Glass Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** `ctx.blurImage(src, dst, BlurParams)` (Gaussian, Kawase, box) on the GL, stable-C GL and Vulkan backends,
plus `backdropPattern` for frosted-glass panels, with per-frame use shown on GL and Vulkan.

**Architecture:** All filter math lives in one header-only C file, `src/nvg/nanovg_blur.h`. It turns
(type, sigma, passes, sizes) into a list of GPU steps: a copy/resample, a 1D linear-sampled pass, or a Kawase pass.
Each backend only executes that list with its own shaders and scratch textures, through a new optional
`Params::renderBlurImage` hook. Correctness is pinned by CPU unit tests of the planner and by a GPU self-test
(`--blur-test`) that blurs known edges and measures sigma from the read-back pixels on every backend.

**Tech Stack:** C++20 core, C99 for the stable API and C GL backend, GLSL (GL2/GL3/GLES2/GLES3 dialects), Vulkan 1.0
with SPIR-V precompiled through `external/glslang`, CMake + CTest.

**Spec:** `docs/superpowers/specs/2026-12-08-image-blur-design.md`

## Global Constraints

- Every `nvg::Params` addition is mirrored in `NVGparams` (`src/nvg/stable/nanovg.h`); the `sizeof`/`alignof`
  static_asserts in `nanovg_stable.cpp` must still hold.
- `stable/nanovg_gl.h` must keep compiling as C (it is included by `example/stable/*.c`), so shared code is C.
- `demo.cpp` and `stable/demo.c` render identical frames; `--test` screenshots of GL vs Vulkan and C vs C++ agree
  within 2/255 per channel.
- After `blurImage` returns on GL, the bound FBO, viewport, current program, active texture unit and its 2D binding,
  blend state, scissor/stencil/depth/cull enables, and VAO/array buffer are as they were.
- Blur is premultiplied; edges clamp; texel orientation is preserved (no flip).
- `radius` is the Gaussian sigma in **src** pixels; the backend scales it by dst/src per axis.
- Vulkan recording: once `beginFrameVk` selected a command buffer, every blur is recorded into it until the next
  `beginFrameVk`; before any `beginFrameVk` it is submitted on `ci.queue` and waited for. Must be outside a render pass.
- Builds need the submodules: `git submodule update --init external/glew external/glfw external/SDL external/Vulkan-Headers external/stb`
  (and `external/glslang` for Task 5's shader regeneration).
- Commit messages end with `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`.

## Review Focus

1. **In-place blur (`src == dst`)**: must give the same result as blurring into a separate image. The self-test has an in-place cell (Task 3).
2. **Non-premultiplied sources with transparent pixels** (images from data without `ImageFlags::Premultiplied`): transparent texels must not bleed their color into the edges. The self-test has an "invisible red" cell (Task 3).
3. **Blurring into a smaller dst**: the result must look as blurry relative to the content as a full-size blur, with sigma scaled. Covered by a self-test cell (Task 3) and a planner test (Task 1).
4. **GL state leakage**: drawing with NanoVG or the app's own GL right after `blurImage` must be unaffected. The GL self-test compares state before and after (Task 3; Task 4 does the same for stable GL).
5. **Huge radius**: `radius` 100 on a 64 px image must neither exceed the tap budget nor crash, and the result must be a near-flat average. Planner test (Task 1) and a self-test cell (Task 3).
6. **Reusing a kept blurred image across frames**: writing `dst` on a refresh while an earlier in-flight frame still samples it must not tear or trip validation. Covered by Task 8's validation run.

---

### Task 1: Blur planner header and unit tests

**Files:**
- Create: `src/nvg/nanovg_blur.h`
- Create: `tests/test_blur_plan.cpp`
- Modify: `CMakeLists.txt` (option `NANOVG_BUILD_TESTS` default ON, `enable_testing()`, test target; add
  `nanovg_blur.h` to the `install(FILES …)` that ships the backend headers)

**Interfaces:**
- Produces (C, all `static` functions so the header can be included in C and C++ TUs, prefixed `nvg__blur`):

```c
#define NVG_BLUR_MAX_TAPS 16    /* linear-sampled taps per side of a 1D pass (covers 32 discrete texels) */
#define NVG_BLUR_MAX_PASSES 24
#define NVG_BLUR_MAX_STEPS 48
enum { NVG_BLURPASS_LINEAR_H = 0, NVG_BLURPASS_LINEAR_V = 1, NVG_BLURPASS_KAWASE = 2 };
typedef struct NVGblurPass {
    int kind;
    int ntaps;                          /* LINEAR_*: pairs used */
    float center;                       /* LINEAR_*: weight of the center texel */
    float offsets[NVG_BLUR_MAX_TAPS];   /* LINEAR_*: texel offsets (fractional), applied as +o and -o */
    float weights[NVG_BLUR_MAX_TAPS];   /* LINEAR_*: weight of each of +o and -o */
    float kawase;                       /* KAWASE: sample at (+-kawase, +-kawase) texels, weight 1/4 each */
} NVGblurPass;
typedef struct NVGblurPlan { int levels; int npasses; NVGblurPass passes[NVG_BLUR_MAX_PASSES]; } NVGblurPlan;
enum { NVG_BLUR_IMG_SRC = -1, NVG_BLUR_IMG_DST = -2 };  /* step endpoints; >= 0 is a scratch slot */
typedef struct NVGblurStep {
    int from, to;        /* NVG_BLUR_IMG_SRC / NVG_BLUR_IMG_DST / scratch slot (0 or 1) */
    int w, h;            /* size of `to` */
    int pass;            /* index into plan->passes, or -1 for a bilinear copy/resample */
    int premulIn;        /* multiply rgb by alpha when reading `from` */
    int unpremulOut;     /* divide rgb by alpha when writing `to` */
} NVGblurStep;

/* type: 0 Gaussian, 1 Kawase, 2 Box (same values as nvg::BlurType). sigma in working (dst) pixels per axis.
   Returns 0 for invalid input (type out of range, sigma < 0, passes < 0). sigma < 0.05 yields npasses == 0. */
static int nvg__blurMakePlan(int type, float sigmaX, float sigmaY, int passes, NVGblurPlan* plan);
/* Fills steps; returns the count (0 on failure). inPlace: src and dst are the same image. */
static int nvg__blurMakeSteps(const NVGblurPlan* plan, int srcW, int srcH, int dstW, int dstH,
                              int srcPremul, int dstPremul, int inPlace, NVGblurStep* steps);
/* Variance (texel^2, per axis) a pass adds; used by the planner and the tests. */
static float nvg__blurPassVariance(const NVGblurPass* pass);
```

Planner rules (the spec's mapping, made exact so the variance matches sigma² within 2%):
- **Gaussian:** R = ceil(3σ); discrete weights g(i) ∝ exp(-i²/2σ²) for |i| ≤ R, normalized; `center` = g(0);
  pairs (1,2), (3,4), … merged to offset (i·gᵢ + (i+1)·gᵢ₊₁)/(gᵢ+gᵢ₊₁), weight gᵢ+gᵢ₊₁ (a lone last tap keeps offset R).
  If R > 2·`NVG_BLUR_MAX_TAPS`, `levels`++ and σ /= 2 until it fits. Emit LINEAR_H with σx, then LINEAR_V with σy.
- **Box:** n = passes ? passes : 3 per axis; target per-pass variance v = σ²/n; kernel weight 1 for |i| ≤ m and α for
  |i| = m+1 (0 ≤ α < 1), normalized, with m, α solved so the kernel's variance equals v; then paired like Gaussian.
  Same level rule. Emit n LINEAR_H then n LINEAR_V.
- **Kawase:** σ = sqrt(σx·σy). Pass variance for offset o is o² + f(1−f), f = frac(o). If `passes` > 0, use offsets
  i + 0.5 for i < passes. Otherwise take the smallest n whose offsets i + 0.5 reach σ², then scale the offsets to
  k·i + 0.5, with k in (0, 1] found by bisection, so the sum equals σ² exactly. If n > 16, `levels`++ and σ /= 2.
- **Steps:** working size = dst size >> levels (min 1). Halve from src with copies while either axis is ≥ 2× the
  working size, resample to the working size if still different, run the passes ping-ponging slots 0/1, and finish
  with a copy to DST when levels > 0, or else let the last pass write DST. `premulIn` goes on the first step and
  `unpremulOut` on the last. In place, the first step never writes DST. With npasses == 0: a single copy SRC→DST,
  or zero steps when in place.

- [ ] **Step 1: Write the failing tests** in `tests/test_blur_plan.cpp` (plain `main`, a `CHECK(cond)` macro that prints file:line and sets a failure flag; return 1 on any failure). Helper `expand(const NVGblurPass&, std::vector<float>&)` turns a LINEAR pass into discrete weights by splitting each ±o tap bilinearly. Tests:
  - `gaussianVarianceMatches`: σ ∈ {0.5, 1, 3, 8, 15}: plan type 0, LINEAR_H pass expanded: weights sum to 1 ± 1e-4, variance = σ² ± 2%, ntaps ≤ 16.
  - `gaussianLargeSigmaDownsamples`: σ = 40 → `levels` ≥ 1, every pass ntaps ≤ 16, per-level variance × 4^levels = 1600 ± 3%.
  - `boxVarianceMatches`: σ ∈ {1, 3, 8}, passes 0 and 5: Σ variance of the H passes = σ² ± 2%, n == 3 for passes 0.
  - `kawaseVarianceMatches`: σ ∈ {1, 2.5, 4, 10}: Σ `nvg__blurPassVariance` over passes = σ² ± 2%; passes = 4 → exactly 4 passes with offsets 0.5, 1.5, 2.5, 3.5.
  - `invalidInput`: type 3, σ −1, passes −1 → returns 0; σ 0.01 → npasses 0.
  - `stepsChain`: for (src 64², dst 64²), (src 256², dst 32²), (σ 40 → levels>0): steps[0].from == SRC, last.to == DST, each step's `from` equals the previous step's `to`, premulIn only on step 0, unpremulOut only on the last.
  - `stepsInPlace`: inPlace with each type: no step except the last has `to == DST`, no step after 0 reads SRC; npasses 0 in place → 0 steps.
  - `stepsDownsampleSizes`: src 256², dst 32²: before the first pass all copy steps halve (128, 64, 32) and the passes run at 32².
- [ ] **Step 2: Run to see it fail.** `cmake -S . -B build && cmake --build build --target test_blur_plan` → fails to compile (header missing).
- [ ] **Step 3: Implement `src/nvg/nanovg_blur.h`** to the interface and rules above; add the CMake test target (`add_executable(test_blur_plan tests/test_blur_plan.cpp)`, include `src/nvg`, `add_test`).
- [ ] **Step 4: Run.** `cmake --build build --target test_blur_plan && ctest --test-dir build -R blur_plan --output-on-failure` → PASS.
- [ ] **Step 5: Commit** `Add the blur planner shared by all backends`.

### Task 2: Core and C API, hook plumbing

**Files:**
- Modify: `src/nvg/nanovg.hpp` (`BlurType`, `BlurParams`, `Params::renderBlurImage` appended last, `Context::blurImage`, `Context::backdropPattern`)
- Modify: `src/nvg/nanovg_context.hpp` (impl fields `bool inFrame`, `float frameWidth, frameHeight`)
- Modify: `src/nvg/nanovg.cpp` (set/clear `inFrame` in `beginFrame`/`endFrame`/`cancelFrame`; store frame size; implement both methods)
- Modify: `src/nvg/stable/nanovg.h`, `src/nvg/nanovg_stable.cpp` (`NVGparams::renderBlurImage`, `NVGblurType`, `NVGblurParams`, `nvgBlurImage`, `nvgBackdropPattern`)
- Create: `tests/test_blur_api.cpp`; Modify: `CMakeLists.txt` (target links the `nanovg` lib, `add_test`)

**Interfaces:**
- Consumes: nothing from Task 1 (the core does not include `nanovg_blur.h`).
- Produces:

```cpp
enum class BlurType : int { Gaussian = 0, Kawase = 1, Box = 2 };
struct BlurParams { BlurType type = BlurType::Gaussian; float radius = 8.0f; int passes = 0; };
// Params, last member:
int (*renderBlurImage)(void* uptr, int src, int dst, int type, float radius, int passes);  // radius: src pixels
// Context:
bool blurImage(int src, int dst, const BlurParams& params);
Paint backdropPattern(int image, float alpha) const;
```
```c
enum NVGblurType { NVG_BLUR_GAUSSIAN = 0, NVG_BLUR_KAWASE = 1, NVG_BLUR_BOX = 2 };
typedef struct NVGblurParams { int type; float radius; int passes; } NVGblurParams;
int nvgBlurImage(NVGcontext* ctx, int src, int dst, const NVGblurParams* params);  /* 1 on success */
NVGpaint nvgBackdropPattern(NVGcontext* ctx, int image, float alpha);
```

`blurImage` returns false without calling the hook when any of these hold: the hook is null, `inFrame` is set,
`renderGetTextureSize` fails for src or dst, `radius` < 0, `passes` < 0, or the type is out of range. Otherwise it
returns `hook(...) == 1`. The backend checks that dst is RGBA and renderable. `backdropPattern` returns
`imagePattern(0, 0, frameWidth, frameHeight, 0, image, alpha)` with its xform pre-multiplied by the inverse of the
current transform, so that after `fillPaint` the paint's xform is the identity.

- [ ] **Step 1: Write failing tests** in `tests/test_blur_api.cpp`. They use a stub `nvg::Params`: no-op render functions, `renderCreateTexture` hands out ids 1, 2, … and records sizes, `renderGetTextureSize` answers for known ids, and `renderBlurImage` records its arguments and returns 1.
  - `hookReceivesParams`: `blurImage(1, 2, {Kawase, 5, 3})` → true; the stub saw (1, 2, 1, 5.0f, 3).
  - `rejectsInsideFrame`: between `beginFrame(100,100,1)` and `endFrame()` → false and the hook is not called; true after `endFrame`.
  - `rejectsBadInput`: unknown image 99, radius −1, passes −1, `static_cast<BlurType>(7)` → false.
  - `nullHookFails`: with `renderBlurImage = nullptr` → false.
  - `backdropPatternIgnoresTransform`: in a frame of 300×200, `translate(10,20); scale(2,2); fillPaint(backdropPattern(1, 1))`, then read the state's fill paint (through `ContextImpl`'s top state, as other internal code does). Expect xform ≈ identity (1e-5), extent == {300, 200}, image == 1.
  - `stableApiMirrors`: `static_assert(sizeof(NVGparams) == sizeof(nvg::Params))` still compiles, and `nvgBlurImage` on a context built with `nvgCreateInternal` from the same stub returns 1.
- [ ] **Step 2: Run** `ctest --test-dir build -R blur_api` → compile failure (missing API).
- [ ] **Step 3: Implement** the API, impl fields and C mirror described above.
- [ ] **Step 4: Run** `cmake --build build && ctest --test-dir build --output-on-failure` → both test binaries PASS; `example_gl3` still builds.
- [ ] **Step 5: Commit** `Add blurImage, backdropPattern and the renderBlurImage hook`.

### Task 3: GPU self-test harness and the C++ GL backend

**Files:**
- Create: `example/blur_selftest.h`, `example/blur_selftest.c` (pure pixel analysis, C, `extern "C"` guarded)
- Create: `example/blur_selftest_vg.hpp`, `example/blur_selftest_vg.cpp` (C++ scene setup and draw)
- Modify: `src/nvg/nanovg_gl.hpp` (blur program, scratch textures, FBO, `glnvg__renderBlurImage`; hook set only when `NANOVG_FBO_VALID` rules allow: GL3, GLES2, GLES3, GL2 on Apple)
- Modify: `example/example_gl3.cpp` (`--blur-test` flag), `CMakeLists.txt` (add the self-test sources to `COMMON_CXX_FILES` and the C analysis file to `COMMON_STABLE_FILES`)

**Interfaces:**
- Consumes: `nanovg_blur.h` (Task 1), `Context::blurImage`, `BlurParams` (Task 2).
- Produces:

```c
/* blur_selftest.h: scene layout in device pixels; every cell is 64x64 at x = 8 + 72*k, y = 8. */
#define BLUR_SELFTEST_CELLS 7
#define BLUR_SELFTEST_WIDTH (8 + 72 * BLUR_SELFTEST_CELLS)
#define BLUR_SELFTEST_HEIGHT 80
/* Cell k: 0 Gaussian r=3, 1 Kawase r=3, 2 Box r=3, 3 Gaussian r=6 into a 32x32 dst (expected sigma 3, drawn
   in the top-left 32x32 of the cell), 4 Box r=3 in place, 5 Gaussian r=3 of the non-premultiplied
   "invisible red" source, 6 Gaussian r=100 (expect a flat field). Sources are 64x64: opaque white top-left
   quadrant (32x32), transparent elsewhere; cell 5's transparent texels are (255,0,0,0) non-premultiplied. */
int blurSelfTestVerify(const unsigned char* rgba, int width, int height, int topDown, char* msg, int msgSize);
```
```cpp
// blur_selftest_vg.hpp
struct BlurSelfTest { int src[BLUR_SELFTEST_CELLS]; int dst[BLUR_SELFTEST_CELLS]; bool ok; };
bool blurSelfTestCreate(nvg::Context& vg, BlurSelfTest& t);   // creates images and runs the 7 blurs; false if any blurImage fails
void blurSelfTestDraw(nvg::Context& vg, const BlurSelfTest& t, float pxRatio);  // black background, each dst 1:1 in device pixels
void blurSelfTestFree(nvg::Context& vg, BlurSelfTest& t);
```

Verification rules in `blurSelfTestVerify`, applied to the red channel. Measure the row profile across the
vertical edge at y = 16 within the cell, and the column profile across the horizontal edge at x = 16. Each
profile's discrete derivative is the 1D kernel: its sum must be 255 ± 6 and its standard deviation must equal the
expected sigma ± 10% (cells 0–5). The profiles must not increase moving away from the white quadrant (±2 allowed).
Cell 5 must also have |r − g| ≤ 3 everywhere, so no red bleeds. Cell 6 must have max − min ≤ 24 over the
cell. On failure it writes the cell and the measured value into `msg`. Image flags: sources use `Premultiplied`
(except cell 5) and dsts use `Premultiplied | Nearest`.

- [ ] **Step 1: Write the self-test** (all four files) and the `--blur-test` path in `example_gl3.cpp`: open the window at least `BLUR_SELFTEST_WIDTH`×`BLUR_SELFTEST_HEIGHT` device pixels. Record `GL_FRAMEBUFFER_BINDING`, `GL_VIEWPORT`, `GL_CURRENT_PROGRAM`, `GL_ACTIVE_TEXTURE`, `GL_TEXTURE_BINDING_2D`, `GL_BLEND`, `GL_SCISSOR_TEST`, `GL_STENCIL_TEST`, `GL_VERTEX_ARRAY_BINDING`. Then call `blurSelfTestCreate`, assert those values are unchanged, draw one frame, `glReadPixels` (bottom-up, so `topDown = 0`), verify, print `blur self-test: PASS` or the message, and return 0 or 1.
- [ ] **Step 2: Run** `cmake --build build --target example_gl3 && (cd build && ./example_gl3 --blur-test)` → exit 1, "blurImage failed" (no hook yet).
- [ ] **Step 3: Implement the GL backend blur** in `nanovg_gl.hpp`:
  - One program, compiled with the existing GL2/GL3/GLES header conventions. Uniforms: `tex`, `texelSize` (vec2, of `from`), `mode` (0 copy, 1 linear H, 2 linear V, 3 kawase), `center`, `ntaps`, `taps[16]` (vec2 offset, weight), `kawase`, `premulIn`, `unpremulOut`.
  - A full-screen triangle; one internal FBO.
  - Scratch textures keyed by (slot, w, h), RGBA8, linear, clamp, reused across calls and freed in `renderDelete`.
  - Execute `nvg__blurMakeSteps` in order. Sigma per axis = radius·dstW/srcW and radius·dstH/srcH.
  - Temporarily set src to `GL_CLAMP_TO_EDGE`/`GL_LINEAR` and restore its own parameters afterwards.
  - Save and restore the state list in Global Constraints.
  - Return 0 if dst is not RGBA or the FBO is incomplete (e.g. GLES2 rules).
- [ ] **Step 4: Run** `./example_gl3 --blur-test` → `blur self-test: PASS`, exit 0; `./example_gl3 --test 4` → exit 0.
- [ ] **Step 5: Commit** `Implement blurImage on the C++ GL backend with a GPU self-test`.

### Task 4: Stable C GL backend

**Files:**
- Modify: `src/nvg/stable/nanovg_gl.h` (port of Task 3's backend code, `glnvg__` names, C99)
- Create: `example/stable/blur_selftest_vg.c`, `example/stable/blur_selftest_vg.h` (C mirror of `blur_selftest_vg.*` on the `nvg*` API)
- Modify: `example/stable/example_gl3.c` (`--blur-test`, same state checks)

**Interfaces:**
- Consumes: `nanovg_blur.h` (Task 1); `nvgBlurImage`, `NVGblurParams`, `NVGparams::renderBlurImage` (Task 2); `blurSelfTestVerify` and the cell layout (Task 3).
- Produces: `NVGblurSelfTest` struct + `nvgBlurSelfTestCreate/Draw/Free(NVGcontext*, …)`, same behavior as Task 3's C++ functions.

- [ ] **Step 1: Write** the C self-test files and the `--blur-test` path.
- [ ] **Step 2: Run** `./example_stable_gl3 --blur-test` → exit 1 (hook null).
- [ ] **Step 3: Port the backend** so the shader text and step execution match `nanovg_gl.hpp` (the two files are kept in step, as with `renderStrokeEffect`).
- [ ] **Step 4: Run** `./example_stable_gl3 --blur-test` → PASS; `./example_stable_gl3 --test 4` → exit 0.
- [ ] **Step 5: Commit** `Implement blurImage on the stable C GL backend`.

### Task 5: Vulkan backend

**Files:**
- Create: `src/nvg/shaders/nanovg_vk_blur.vert`, `nanovg_vk_blur.frag`, and the generated `nanovg_vk_blur_vert.spv.inc`, `nanovg_vk_blur_frag.spv.inc`
- Modify: `CMakeLists.txt` (`nanovg_vk_shaders` target compiles the two new shaders; install the `.inc`s)
- Modify: `src/nvg/nanovg_vk.hpp`
- Modify: `example/example_vk.cpp`, `example/stable/example_vk.c` (`--blur-test`)

**Interfaces:**
- Consumes: Tasks 1–3 (planner, hook, self-test harness, and `blurSelfTestVerify` with `topDown = 1` on the existing Vulkan screenshot read-back).
- Produces: `renderBlurImage` on Vulkan. Internally: `TextureVk::blurFramebuffer` (`VkFramebuffer`, lazily created, retired through `Garbage`, which gains `framebuffers`), and a scratch cache keyed like GL.

Decisions for this backend:
- RGBA textures from `renderCreateTexture` add `VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT`. External textures (`createImageFromHandle`) cannot be dst; the hook returns 0 for them.
- Blur render pass: one `R8G8B8A8_UNORM` color attachment with `loadOp DONT_CARE`, `storeOp STORE`, `initialLayout UNDEFINED` and `finalLayout SHADER_READ_ONLY_OPTIMAL`. Subpass dependencies run EXTERNAL→0 (fragment-shader read and color write → color write) and 0→EXTERNAL (color write → fragment-shader read), so the chained passes and later NanoVG draws are ordered.
- Per-step parameters live in a per-frame-slot host-visible storage buffer of std430 structs, indexed by a push constant, following the existing `FrameData::uniforms` pattern (`reserveFrameBuffer`). The struct is `{ vec2 texelSize; int mode, ntaps; float center, kawase; int premulIn, unpremulOut; vec4 taps[16] /* xy = offset, weight */ }`.
- Command buffer choice: if `currentFrame(vk).cmd` is set, record into it. Otherwise use `beginUploads`, record into `uploadCmd`, call `submitUploads`, then wait on `uploadFence`. Always call `submitUploads` first, so pending texture writes to src land before the blur.
- Document in the header comment that blurs must be recorded outside a render pass, and that after submitting a frame's command buffer the next blur must come after the next `beginFrameVk`.

- [ ] **Step 1: Add `--blur-test`** to `example_vk.cpp` and `stable/example_vk.c`. After `beginFrameVk` and before `vkCmdBeginRenderPass`, create the self-test and run its blurs, draw it in the render pass, read back through the existing screenshot path, verify, and exit 0 or 1.
- [ ] **Step 2: Run** `./example_vk --blur-test` → exit 1.
- [ ] **Step 3: Write the shaders** (same math as GL), regenerate the SPIR-V with `cmake --build build --target nanovg_vk_shaders` (needs `external/glslang`), then implement the backend per the decisions above.
- [ ] **Step 4: Run** `./example_vk --blur-test` and `./example_stable_vk --blur-test` → PASS. Run `./example_gl3 --test 4` and then `./example_vk --test 4` from the same directory → both exit 0.
- [ ] **Step 5: Commit** `Implement blurImage on the Vulkan backend`.

### Task 6: Demo tile

**Files:**
- Modify: `example/demo.hpp` (`DemoData` gains `int blurSource = 0; std::array<int, 3> blurred{}; bool blurOk = false;`), `example/demo.cpp`
- Modify: `example/stable/demo.h`, `example/stable/demo.c` (same fields and drawing)

**Interfaces:**
- Consumes: `blurImage`, `backdropPattern` / `nvgBlurImage`, `nvgBackdropPattern`.
- Produces: tile 23 of the bottom panel, titled `"blurImage: Gaussian / Kawase / Box"`.

`loadDemoData` takes `images[1]` as the source, `blurSource` = that image id, and blurs it once per type with radius 6 into three half-size dsts created with `Premultiplied`. If any call returns false, `blurOk` = false and `blurred[i]` = the source id. The tile draws the photo across the cell and a rounded-rect "frosted" panel over its middle third: the Gaussian result via `imagePattern` mapped to the photo's rect, a 30%-alpha white tint and a 1 px light border. Below the photo it draws three labeled swatches ("Gaussian", "Kawase", "Box"). When `!blurOk` the caption reads "blur not supported". `freeDemoData` deletes the three images.

- [ ] **Step 1: Implement** the tile in both demos.
- [ ] **Step 2: Run** from one directory: `./example_gl3 --test 4`, `./example_vk --test 4`, `./example_stable_gl3 --test 4`, `./example_stable_vk --test 4` → all exit 0. These are the cross-comparisons, within 2/255.
- [ ] **Step 3: Commit** `Add a blur tile to the demo`.

### Task 7: Per-frame frosted glass on GL (`example_fbo`)

**Files:** Modify `example/example_fbo.cpp`, `example/stable/example_fbo.c`.

The blurred image is kept between refreshes. A refresh is due when `blurInterval` seconds have passed since the last one; `blurInterval` defaults to 0.2 (5 per second), can be set with `--blur-interval S` (0 = every frame), and keys `[` / `]` halve or double it. On refresh frames only, render the existing animated pattern plus the `renderDemo` content into a window-sized `nvgluCreateFramebuffer`, then blur it into a half-size image created with `Flipy | Premultiplied`, using the type cycled by key `B` (default Gaussian, radius 12). Every frame, draw the live content directly to the window, then three rounded frosted panels: a `backdropPattern(blurred, 1)` fill, a 25% white tint, and a label with the current type, the interval, and how many blurs ran in the last second. Recreate both images and force a refresh on resize or a type change.

- [ ] **Step 1: Implement** in both files.
- [ ] **Step 2: Run** `./example_fbo` and `./example_stable_fbo`. Check by screenshot (key `S` in the C++ example writes `dump.png`):
  - panels are blurred, aligned with the content behind them, and not flipped
  - `B` cycles the type
  - the label shows about 5 blurs per second at the default interval, and one per frame with `--blur-interval 0`
- [ ] **Step 3: Commit** `Show per-frame frosted glass in the FBO examples`.

### Task 8: Per-frame frosted glass on Vulkan (`example_vk --frosted`)

**Files:** Modify `example/example_vk.cpp`, `example/stable/example_vk.c`.

Add an offscreen color image (swapchain format, `COLOR_ATTACHMENT | SAMPLED`) and a stencil image (the app's stencil format). Add a second render pass with the same attachments whose color `finalLayout` is `SHADER_READ_ONLY_OPTIMAL`; it is compatible with NanoVG's pass. Wrap the color view with `createImageFromHandleVk(…, SHADER_READ_ONLY_OPTIMAL, …)`, and create a half-size `Premultiplied` blur dst. With `--frosted` (toggled by key `F`), each frame records into one command buffer:

1. `beginFrameVk`
2. Refresh frames only (same interval rule, flag and keys as Task 7): the offscreen pass, containing `beginFrame`/`renderDemo`/`endFrame`, followed by `blurImage(backdrop, blurred, {type, 12})`
3. The main pass, containing the live `renderDemo` content and the same three frosted panels as Task 7, drawn over the kept `blurred` image

Recreate the images and force a refresh on swapchain resize. Without `--frosted`, the output is unchanged, so `--test` is unaffected.

- [ ] **Step 1: Implement** in both files.
- [ ] **Step 2: Run** `./example_vk --frosted` with validation layers on, if installed (`VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation`). Run it at the default interval and again with `--blur-interval 0`. Check:
  - there are no validation errors, including on frames where a refresh writes `blurred` while the previous frame in flight still samples it
  - the panels show the animated content blurred
  - about 5 blurs per second at the default interval
  - resize works
- [ ] **Step 3: Run** `./example_gl3 --test 4 && ./example_vk --test 4` → exit 0.
- [ ] **Step 4: Commit** `Show per-frame frosted glass in the Vulkan examples`.

### Task 9: Docs and final verification

**Files:** Modify `README.md` and regenerate `docs/demo.png` (from `./example_gl3`'s screenshot at 1200×1000, as before).

README additions:
- A "Blur and frosted glass" section: the API; how `radius` relates across filters, with a cost/quality note per filter; downsampling through a smaller dst; premultiplied output and `Flipy`.
- The GL and Vulkan frame sequences, and the Vulkan offscreen-target compatibility rule.
- Keeping the blurred image: it is a normal image that persists until the next `blurImage`. Refresh it at the rate you need (the examples use 5 per second), and skip the offscreen pass on frames in between.
- The handle-image rule: your app must finish writing it and move it to its registered layout before the blur.
- `nvgBlurImage` and `nvgBackdropPattern` in the stable C API list.
- `--blur-test` in "Headless check".

- [ ] **Step 1: Write** the README changes and regenerate the screenshot.
- [ ] **Step 2: Full verification:** a clean configure and build of all targets, then `ctest --test-dir build --output-on-failure`. Run `--blur-test` on `example_gl3`, `example_stable_gl3`, `example_vk` and `example_stable_vk`, and `--test 4` on all four from one directory. Every command must exit 0.
- [ ] **Step 3: Commit** `Document image blur and frosted glass`.
