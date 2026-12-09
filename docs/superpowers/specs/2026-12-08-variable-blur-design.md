# Gradient-controlled blur (variable blur) — design

Builds on [2026-12-08-image-blur-design.md](2026-12-08-image-blur-design.md) and the `blurImage` work on this branch.

## Intent

Let a gradient decide how much blur each part of an image gets and where, for:

- **Depth of field** (tilt-shift style): sharp around a focus area, blurrier with distance. Uses a linear gradient for a focus band or a radial gradient for a focus spot.
- **Soft edges around panels:** a frosted panel whose blur fades in from its edges instead of starting abruptly. Uses a `boxGradient`, whose feather already follows a rounded rect.

The result is computed once and kept in `dst`, like `blurImage` today. The application decides when to recompute, for example when the focus point moves or on its refresh interval.

## Goals

- Blur strength varies smoothly per pixel from none (amount 0) to the full `radius` (amount 1), with no ghosted double images at in-between amounts.
- The control is a normal NanoVG gradient `Paint`, made with `linearGradient`, `radialGradient` or `boxGradient`.
- Works with all three filters (Gaussian, Kawase, Box) and on all three backends (C++ GL, C GL, Vulkan), plus the stable C API.
- Same rules as `blurImage`: any size of `dst` (downsampling), in place, premultiplied handling, `Flipy`, called outside a frame, and returns false while changing nothing.

## Non-goals

- **True depth of field from a per-pixel depth image.** With a gradient, a sharp foreground object inside a blurred area gets blurred too. A depth or mask image as the control (an image `Paint`) is a natural later extension; the design leaves room for it but does not build it.
- Bokeh shapes and highlight blooming.
- Evaluating the gradient at draw time inside the fill shader. The blur is computed into `dst` instead.

## Anti-goals

- In-between amounts that look like a crossfade of a sharp and a blurred image (ghosting).
- Blocky squares or shimmering at strong blur, as plain box-filtered mipmaps produce.

## Approaches considered

| | Approach | Trade-off | Decision |
|---|---|---|---|
| **A** | Gaussian pyramid plus per-pixel blend | About 1.3–2× one blur, plus one cheap combine pass. In-between amounts blend two blur strengths an octave apart, which reads as an in-between blur. | **Chosen by the user** |
| B | Hardware mipmaps with `textureLod` | Cheapest, but box-filtered mips are blocky and shimmer when content moves. | Rejected |
| C | Variable-stride taps per pixel, alone or on top of the pyramid | Continuous strength. Alone, it undersamples past about sigma 9; on the pyramid it costs more. | Not now |

## How it works (A)

1. **Levels.** Level 0 is the source resampled to `dst`'s size (sharp). Level k (k = 1..n) is the source blurred with sigma s_k = `radius` / 2^(n−k), so s_n = `radius` and each level halves the one above. The smallest level s_1 is about 1 dst pixel. n is capped at about 8; when `radius` is below 1 pixel, a single level is used. Each level is a normal planned blur, so it runs at a reduced resolution for large sigmas, as `blurImage` already does. Each level is computed from the source, not from the previous level, so the sigmas stay exact.
2. **Combine.** For each dst pixel the gradient gives amount a in [0, 1], and the wanted sigma is a·`radius`.
   - Below s_1, blend level 0 with level 1 by sigma / s_1.
   - Otherwise, take level position f = 1 + log2(sigma / s_1) and blend levels ⌊f⌋ and ⌈f⌉ by its fraction.
   - Levels are sampled bilinearly, so smaller levels are scaled up smoothly.
3. **Amount value.** The amount is the gradient's alpha, blending `innerColor.a` to `outerColor.a` with NanoVG's own formula (rounded box, extent, radius, feather), so it matches what that gradient would draw. RGB is ignored.

## API

- C++: `bool Context::blurImage(int src, int dst, const BlurParams& params, const Paint& amount)`, an overload next to the uniform one.
  - `amount` is in **src pixel coordinates**: (0, 0) is src's top-left texel, and one unit is one src pixel. The gradient's own transform is applied as it is.
  - Returns false (changing nothing) for an image paint, in addition to the existing cases.
- C: `int nvgBlurImageVariable(NVGcontext*, int src, int dst, const NVGblurParams*, NVGpaint amount)`.
- Backend hook: the unmerged `renderBlurImage` hook gains an optional amount argument (null = uniform), as a small struct of the gradient's inverse transform, extent, radius, feather and the two alphas, mirrored in `NVGparams`.

## Tests and examples

- **Planner unit tests:** level sigmas and count, the blend weights for given amounts, and the steps for each level.
- **API unit tests:** parameters reach the hook; an image paint is rejected.
- **GPU self-test cell** (in `--blur-test`): a linear amount from 0 to 1 across an image of vertical edges. The measured sigma must rise steadily from about 0 to about `radius` within tolerance, and the amount-0 end must equal the sharp source.
- **Demo tile:** "blurImage(amount): depth of field". A photo blurred with a radial amount around a focus spot.
- **Frosted examples** (`example_fbo`, `example_vk --frosted` and their C versions):
  - Key `E` switches the panels to soft edges, a `boxGradient` amount per panel.
  - Key `D` adds a depth-of-field backdrop that is sharp around the mouse.
  - Same refresh interval rules as now.

## Left to the builder

- How the combine pass gets its two levels on each backend: binding several textures, or additive passes into a scratch target followed by a final copy that also handles un-premultiplying and in-place.
- Exact level cap and tolerances, within the goals above.
