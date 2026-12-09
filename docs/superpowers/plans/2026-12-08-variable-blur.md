# Gradient-controlled blur Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: superpowers:executing-plans (the user chose Native). Steps use checkbox (`- [ ]`) syntax.

**Goal:** `blurImage(src, dst, params, amount)`: a gradient Paint picks, per pixel, a blur between none and `radius`.

**Architecture:** The shared planner (`nanovg_blur.h`) plans n blurred levels (sigma halving from `radius`), each computed from src with the existing step machinery and kept at its working size. Then a combine phase adds every level into an accumulator with additive blending, weighted per pixel by a tent over the level position derived from the gradient's alpha. Backends run the steps; a new combine shader evaluates the gradient.

**Tech Stack:** C++17/C99, GL2/GL3/GLES, Vulkan 1.0, GLSL → SPIR-V.

**Spec:** `docs/superpowers/specs/2026-12-08-variable-blur-design.md`

## Global Constraints

- Amount = gradient alpha (`innerColor.a` → `outerColor.a`) with NanoVG's gradient formula; RGB ignored. An image paint (`Paint::image != 0`) is rejected.
- `amount` is in src pixel coordinates; for a src with `Flipy`, y counts from the top of the image as drawn.
- Level k (1..n) has sigma `radius · 2^(k−n)` per axis; level 0 is the sharp source resampled to dst size; n = smallest n ≥ 1 with `smax / 2^(n−1) ≤ 1`, capped at `NVG_BLUR_MAX_LEVELS 8`.
- Level position for amount a: `t = a·2^(n−1)`, `f = t < 1 ? t : 1 + log2(t)`, clamped to [0, n]; weight of level k is `max(0, 1 − |f − k|)`.
- Same contract as `blurImage`: called outside a frame, any dst size, in place, premultiplied handling, returns false and changes nothing on bad input.

## Review Focus

1. Amount 0 everywhere: dst must equal what a radius-0 `blurImage` gives (the sharp copy), no tinting from additive rounding.
2. In place (src == dst) with an amount: levels must read the untouched src; dst written only by the final step.
3. Non-premultiplied src or dst with an amount: no colour bleed, unpremultiplied once at the end.
4. Flipy src (GL FBO backdrop): a gradient made in screen coordinates lands on the same screen area.
5. Scratch targets: n + 1 levels plus ping-pong slots coexist in one call on every backend.

---

### Task 1: Planner

**Files:** `src/nvg/nanovg_blur.h`, `tests/test_blur_plan.cpp`

**Produces:**
- `NVG_BLUR_MAX_LEVELS 8`, `NVG_BLUR_IMG_LEVEL(k)` = 2 + k, `NVG_BLUR_IMG_ACC` = 2 + NVG_BLUR_MAX_LEVELS + 1, `NVG_BLUR_PASS_COMBINE` = −2 (step.pass value; step.level = k, step.clear = 1 on the first combine step).
- `int nvg__blurVarLevels(float sigmaX, float sigmaY)` → n (0 when smax < 0.05).
- `float nvg__blurVarPosition(float amount, int n)`, `float nvg__blurVarWeight(float f, int k)`.
- `int nvg__blurMakeLevelSteps(const NVGblurPlan*, int srcW, int srcH, int dstW, int dstH, int srcPremul, int level, NVGblurStep* steps)` → count; the chain ends in `NVG_BLUR_IMG_LEVEL(level)`, at the working size when the plain chain would end in an upsampling copy; returns 0 when the level is src itself (same size, premultiplied, no passes).
- `int nvg__blurMakeCombineSteps(int n, int dstW, int dstH, int dstPremul, int inPlace, int level0IsSrc, NVGblurStep* steps)`.

- [ ] Tests: `varLevels` (smax 0.01 → 0, 1 → 1, 12 → 5, 1e6 → 8), `varWeights` (weights sum to 1 for amounts 0..1, amount 0 → only level 0, amount 1 → only level n, amount at s_k → only level k), `levelSteps` (level 0 same size premul → 0; chain ends at LEVEL(k); a level with plan.levels > 0 ends at the working size, no upsample), `combineSteps` (n + 1 combine steps, first clears; ACC + copy when in place or dst not premultiplied, unpremulOut only on the copy; DST directly otherwise; level0IsSrc reads SRC).
- [ ] Watch them fail; implement; pass; commit.

### Task 2: API and hook

**Files:** `src/nvg/nanovg.hpp`, `src/nvg/nanovg.cpp`, `src/nvg/stable/nanovg.h`, `src/nvg/nanovg_stable.cpp`, `tests/test_blur_api.cpp`, backends' hook signatures.

**Produces:** `struct BlurAmount { float invxform[6]; float extent[2]; float radius; float feather; float innerAlpha; float outerAlpha; }` (C: `NVGblurAmount`, static_assert same size); hook `renderBlurImage(..., int passes, const BlurAmount* amount)` (null = uniform); `bool Context::blurImage(int src, int dst, const BlurParams&, const Paint& amount)`; `int nvgBlurImageVariable(NVGcontext*, int src, int dst, const NVGblurParams*, NVGpaint amount)`.

- [ ] Tests: the stub hook records the amount; a linearGradient amount arrives with the inverse transform, extent, radius, feather and alphas; uniform `blurImage` passes null; image paint and a singular transform are rejected without calling the hook; the C call mirrors.
- [ ] Watch fail; implement; pass; commit.

### Task 3: C++ GL backend + GPU self-test cell 8

**Files:** `src/nvg/nanovg_gl.hpp`, `example/blur_selftest.{h,c}`, `example/blur_selftest_vg.cpp`, `example/stable/blur_selftest_vg.c`.

- [ ] Cell 8: 64×64 source of vertical 16-px stripes (8 white, 8 black, opaque), Gaussian radius 8, amount `linearGradient(16, 0, 56, 0, alpha 0 → alpha 255)`. Checks: columns 0..15 equal the source within 2; stripe contrast (max − min over each 16-px period, row 32) never rises by more than 6 from period to period; the first period ≥ 250, the last ≤ 30.
- [ ] RED on all four binaries (`--blur-test`), GL scratch cache pins the call's targets and grows (as Vulkan), combine program (additive blend into a cleared target), variable path; GREEN on `example_gl3`; commit.

### Task 4: C GL and Vulkan backends

**Files:** `src/nvg/stable/nanovg_gl.h`, `src/nvg/nanovg_vk.hpp`, `src/nvg/shaders/nanovg_vk_blur_combine.frag` (+ `.spv.inc`, CMake).

- [ ] Port; Vulkan: combine pipeline (blend ONE/ONE), a CLEAR render pass compatible with the blur framebuffers, all combine draws in one render pass instance. GREEN on all four `--blur-test`; ctest; commit.

### Task 5: Demo, examples, README

- [ ] Demo tile "blurImage(amount)" (radial focus); keys E (soft panel edges) and D (depth of field around the mouse) in the four frosted examples; README section; `--dump` screenshots looked at; commit.
