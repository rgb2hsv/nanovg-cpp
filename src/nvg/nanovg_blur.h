//
// Copyright (c) 2009-2013 Mikko Mononen memon@inside.org
//
// This software is provided 'as-is', without any express or implied
// warranty.  In no event will the authors be held liable for any damages
// arising from the use of this software.
// Permission is granted to anyone to use this software for any purpose,
// including commercial applications, and to alter it and redistribute it
// freely, subject to the following restrictions:
// 1. The origin of this software must not be misrepresented; you must not
//    claim that you wrote the original software. If you use this software
//    in a product, an acknowledgment in the product documentation would be
//    appreciated but is not required.
// 2. Altered source versions must be plainly marked as such, and must not be
//    misrepresented as being the original software.
// 3. This notice may not be removed or altered from any source distribution.
//
// Blur planner shared by the GL, stable C GL and Vulkan backends (C99 and C++). It turns a blur request
// (type, sigma, passes, image sizes) into a list of GPU steps; each backend only executes those steps with its
// own shaders. Filters follow "An investigation of fast real-time GPU-based image blur algorithms" (Intel):
// separable Gaussian and box passes use linear sampling (two texels per bilinear fetch); Kawase passes take four
// bilinear fetches at growing diagonal offsets. Every filter is calibrated so its total variance per axis equals
// sigma^2, so one strength value means the same blurriness whatever the filter.
#ifndef NANOVG_BLUR_H
#define NANOVG_BLUR_H

#include <math.h>

#if defined(_MSC_VER) && !defined(__cplusplus)
#define NVG_BLUR_INLINE static __inline
#else
#define NVG_BLUR_INLINE static inline
#endif

#define NVG_BLUR_MAX_TAPS 16 /* linear-sampled taps per side of a 1D pass (covers 32 discrete texels) */
#define NVG_BLUR_MAX_PASSES 24
#define NVG_BLUR_MAX_STEPS 48
/* Sigmas are clamped to this: at it any image fits in one working texel, so a larger one looks the same. It
   keeps plan.levels small (about 17), so shifts by it stay defined. */
#define NVG_BLUR_MAX_SIGMA 1.0e6
#define NVG_BLUR_MAX_KAWASE 16
/* Variable blur (an amount per pixel): blurred levels besides the sharp level 0, their step endpoints, the
   accumulator and the step kind that adds a level into it with the weight the amount gives it. */
#define NVG_BLUR_MAX_LEVELS 8
#define NVG_BLUR_IMG_LEVEL(k) (2 + (k))
#define NVG_BLUR_IMG_ACC (3 + NVG_BLUR_MAX_LEVELS)
#define NVG_BLUR_SLOTS (4 + NVG_BLUR_MAX_LEVELS) /* scratch endpoints: 0, 1, the levels and the accumulator */
#define NVG_BLUR_PASS_COMBINE -2 /* Kawase passes per level before the planner halves the resolution */

enum { NVG_BLURPASS_LINEAR_H = 0, NVG_BLURPASS_LINEAR_V = 1, NVG_BLURPASS_KAWASE = 2 };

typedef struct NVGblurPass {
    int kind;
    int ntaps;                        /* LINEAR_*: pairs used */
    float center;                     /* LINEAR_*: weight of the center texel */
    float offsets[NVG_BLUR_MAX_TAPS]; /* LINEAR_*: texel offsets (fractional), applied as +o and -o */
    float weights[NVG_BLUR_MAX_TAPS]; /* LINEAR_*: weight of each of +o and -o */
    float kawase;                     /* KAWASE: sample at (+-kawase, +-kawase) texels, weight 1/4 each */
} NVGblurPass;

typedef struct NVGblurPlan {
    int levels;   /* resolution halvings below the dst size the passes run at */
    int noShrink; /* axes the halvings skip because they are not blurred: 1 the width, 2 the height */
    int npasses;
    NVGblurPass passes[NVG_BLUR_MAX_PASSES];
} NVGblurPlan;

enum { NVG_BLUR_IMG_SRC = -1, NVG_BLUR_IMG_DST = -2 }; /* step endpoints; >= 0 is a scratch slot */

typedef struct NVGblurStep {
    int from, to;    /* NVG_BLUR_IMG_SRC / NVG_BLUR_IMG_DST / scratch slot (0 or 1) */
    int w, h;        /* size of `to` */
    int pass;        /* index into plan->passes, or -1 for a bilinear copy/resample */
    int premulIn;    /* multiply rgb by alpha when reading `from` */
    int unpremulOut; /* divide rgb by alpha when writing `to` */
    int level;       /* NVG_BLUR_PASS_COMBINE: the level whose weighted image this step adds; else -1 */
    int clear;       /* NVG_BLUR_PASS_COMBINE: clear `to` to transparent black before adding */
} NVGblurStep;

/* Variance per axis of one bilinear fetch at offset o (the fetch splits between floor(o) and floor(o) + 1). */
NVG_BLUR_INLINE double nvg__blurFetchVariance(double o)
{
    double f;
    o = fabs(o);
    f = o - floor(o);
    return o * o + f * (1.0 - f);
}

/* Variance (texel^2, per axis) a pass adds. */
NVG_BLUR_INLINE float nvg__blurPassVariance(const NVGblurPass* pass)
{
    double sum, m2;
    int i;
    if (pass->kind == NVG_BLURPASS_KAWASE) return (float)nvg__blurFetchVariance(pass->kawase);
    sum = pass->center;
    m2 = 0.0;
    for (i = 0; i < pass->ntaps; ++i) {
        sum += 2.0 * pass->weights[i];
        m2 += 2.0 * pass->weights[i] * nvg__blurFetchVariance(pass->offsets[i]);
    }
    return sum > 0.0 ? (float)(m2 / sum) : 0.0f;
}

/* Fills a LINEAR pass from symmetric discrete weights g[0..r] (g[0] center), normalizing them and merging
   neighbouring texels (1,2), (3,4), ... into single bilinear fetches. */
NVG_BLUR_INLINE void nvg__blurPairTaps(const double* g, int r, int kind, NVGblurPass* p)
{
    double total = g[0];
    int i, n = 0;
    for (i = 1; i <= r; ++i) total += 2.0 * g[i];
    p->kind = kind;
    p->center = (float)(g[0] / total);
    p->kawase = 0.0f;
    for (i = 1; i <= r; i += 2) {
        double w = g[i], o = (double)i;
        if (i + 1 <= r) {
            w = g[i] + g[i + 1];
            o = w > 0.0 ? (i * g[i] + (i + 1) * g[i + 1]) / w : (double)i;
        }
        p->offsets[n] = (float)o;
        p->weights[n] = (float)(w / total);
        ++n;
    }
    p->ntaps = n;
}

/* Variance of the truncated discrete Gaussian of parameter s over -r..r. */
NVG_BLUR_INLINE double nvg__blurGaussVariance(double s, int r)
{
    double sum = 1.0, m2 = 0.0;
    int i;
    for (i = 1; i <= r; ++i) {
        double g = exp(-(double)(i * i) / (2.0 * s * s));
        sum += 2.0 * g;
        m2 += 2.0 * g * i * i;
    }
    return m2 / sum;
}

/* Discrete Gaussian over -r..r whose variance is exactly sigma^2 (the parameter is solved by bisection, which
   undoes both truncation and sampling error). Returns r. */
NVG_BLUR_INLINE int nvg__blurGaussKernel(double sigma, double* g)
{
    int r = (int)ceil(3.5 * sigma), i, it;
    double lo, hi, s;
    if (r < 1) r = 1;
    lo = 1e-3;
    hi = 4.0 * sigma + 4.0;
    for (it = 0; it < 60; ++it) {
        double mid = 0.5 * (lo + hi);
        if (nvg__blurGaussVariance(mid, r) < sigma * sigma)
            lo = mid;
        else
            hi = mid;
    }
    s = 0.5 * (lo + hi);
    for (i = 0; i <= r; ++i) g[i] = exp(-(double)(i * i) / (2.0 * s * s));
    return r;
}

/* Last nonzero tap of nvg__blurBoxKernel(v) without building it. */
NVG_BLUR_INLINE int nvg__blurBoxRadius(double v)
{
    /* Stops just past the tap budget: callers only compare the result with it, and a huge v must not loop for long
       (or overflow). */
    int m = 0;
    while (m <= 2 * NVG_BLUR_MAX_TAPS && (m + 1.0) * (m + 2.0) / 3.0 <= v) ++m;
    return m * (m + 1.0) / 3.0 < v ? m + 1 : m;
}

/* Box of weight 1 for |i| <= m and alpha for |i| = m + 1, with variance v. Returns r (the last nonzero tap). */
NVG_BLUR_INLINE int nvg__blurBoxKernel(double v, double* g)
{
    int m = 0, i, r;
    double a, b, alpha;
    while ((m + 1) * (m + 2) / 3.0 <= v) ++m; /* largest m with m(m+1)/3 <= v */
    /* var(m, alpha) = (A + 2 alpha (m+1)^2) / (B + 2 alpha), A = m(m+1)(2m+1)/3, B = 2m + 1 */
    a = m * (m + 1.0) * (2.0 * m + 1.0) / 3.0;
    b = 2.0 * m + 1.0;
    alpha = (v * b - a) / (2.0 * ((m + 1.0) * (m + 1.0) - v));
    if (alpha < 0.0) alpha = 0.0;
    if (alpha > 1.0) alpha = 1.0;
    for (i = 0; i <= m; ++i) g[i] = 1.0;
    r = m;
    if (alpha > 1e-6) {
        g[m + 1] = alpha;
        r = m + 1;
    }
    return r;
}

/* Kawase offsets k * (i + 0.5), i < n, whose summed variance is exactly target (k in (0, 1] by bisection). */
NVG_BLUR_INLINE void nvg__blurKawaseOffsets(int n, double target, float* out)
{
    double lo = 0.0, hi = 1.0, k;
    int it, i;
    for (it = 0; it < 60; ++it) {
        double mid = 0.5 * (lo + hi), s = 0.0;
        for (i = 0; i < n; ++i) s += nvg__blurFetchVariance(mid * (i + 0.5));
        if (s < target)
            lo = mid;
        else
            hi = mid;
    }
    k = 0.5 * (lo + hi);
    for (i = 0; i < n; ++i) out[i] = (float)(k * (i + 0.5));
}

/* type: 0 Gaussian, 1 Kawase, 2 Box (same values as nvg::BlurType). sigma in working (dst) pixels per axis.
   Returns 0 for invalid input (type out of range, sigma < 0 or not finite, passes < 0). sigma < 0.05 yields
   npasses == 0; sigma above NVG_BLUR_MAX_SIGMA is clamped to it. */
NVG_BLUR_INLINE int nvg__blurMakePlan(int type, float sigmaX, float sigmaY, int passes, NVGblurPlan* plan)
{
    double sx = sigmaX, sy = sigmaY, smax;
    double g[2 * NVG_BLUR_MAX_TAPS + 64];
    int i;
    if (plan == 0) return 0;
    plan->levels = 0;
    plan->noShrink = 0;
    plan->npasses = 0;
    /* The comparisons are false for NaN, and the upper bound rejects infinity. */
    if (type < 0 || type > 2 || !(sigmaX >= 0.0f && sigmaX <= 3.4e38f) || !(sigmaY >= 0.0f && sigmaY <= 3.4e38f) || passes < 0) return 0;
    if (sx > NVG_BLUR_MAX_SIGMA) sx = NVG_BLUR_MAX_SIGMA;
    if (sy > NVG_BLUR_MAX_SIGMA) sy = NVG_BLUR_MAX_SIGMA;
    smax = sx > sy ? sx : sy;
    if (smax < 0.05) return 1;
    if (type != 1) plan->noShrink = (sx < 0.05 ? 1 : 0) | (sy < 0.05 ? 2 : 0);

    if (type == 0) {
        while (ceil(3.5 * smax) > 2 * NVG_BLUR_MAX_TAPS) {
            ++plan->levels;
            sx *= 0.5;
            sy *= 0.5;
            smax *= 0.5;
        }
        if (sx >= 0.05) nvg__blurPairTaps(g, nvg__blurGaussKernel(sx, g), NVG_BLURPASS_LINEAR_H, &plan->passes[plan->npasses++]);
        if (sy >= 0.05) nvg__blurPairTaps(g, nvg__blurGaussKernel(sy, g), NVG_BLURPASS_LINEAR_V, &plan->passes[plan->npasses++]);
    } else if (type == 2) {
        int n = passes ? passes : 3;
        if (n > NVG_BLUR_MAX_PASSES / 2) n = NVG_BLUR_MAX_PASSES / 2;
        for (;;) {
            if (nvg__blurBoxRadius(smax * smax / n) <= 2 * NVG_BLUR_MAX_TAPS) break;
            ++plan->levels;
            sx *= 0.5;
            sy *= 0.5;
            smax *= 0.5;
        }
        if (sx >= 0.05) {
            NVGblurPass p;
            nvg__blurPairTaps(g, nvg__blurBoxKernel(sx * sx / n, g), NVG_BLURPASS_LINEAR_H, &p);
            for (i = 0; i < n; ++i) plan->passes[plan->npasses++] = p;
        }
        if (sy >= 0.05) {
            NVGblurPass p;
            nvg__blurPairTaps(g, nvg__blurBoxKernel(sy * sy / n, g), NVG_BLURPASS_LINEAR_V, &p);
            for (i = 0; i < n; ++i) plan->passes[plan->npasses++] = p;
        }
    } else {
        double s = sqrt(sx * sy);
        float offs[NVG_BLUR_MAX_PASSES];
        int n;
        if (s < 0.05) s = smax; /* one axis zero: Kawase is isotropic, blur by the other */
        if (passes > 0) {
            n = passes > NVG_BLUR_MAX_PASSES ? NVG_BLUR_MAX_PASSES : passes;
            for (i = 0; i < n; ++i) offs[i] = (float)i + 0.5f;
        } else {
            for (;;) {
                double acc = 0.0;
                n = 0;
                while (acc < s * s && n <= NVG_BLUR_MAX_KAWASE) acc += nvg__blurFetchVariance(n++ + 0.5);
                if (n <= NVG_BLUR_MAX_KAWASE) break;
                ++plan->levels;
                s *= 0.5;
            }
            nvg__blurKawaseOffsets(n, s * s, offs);
        }
        for (i = 0; i < n; ++i) {
            NVGblurPass* p = &plan->passes[plan->npasses++];
            p->kind = NVG_BLURPASS_KAWASE;
            p->ntaps = 0;
            p->center = 0.0f;
            p->kawase = offs[i];
        }
    }
    return 1;
}

/* Restricts a blur to one axis. direction: 0 both, 1 horizontal only, 2 vertical only (as nvg::BlurDirection).
   Zeroes the other axis's sigma; Kawase samples diagonally, so a one-axis Kawase blur becomes Gaussian (type 0).
   Returns 0 for a direction out of range. */
NVG_BLUR_INLINE int nvg__blurApplyDirection(int direction, int* type, float* sigmaX, float* sigmaY)
{
    if (direction < 0 || direction > 2) return 0;
    if (direction == 0) return 1;
    if (direction == 1) *sigmaY = 0.0f;
    else *sigmaX = 0.0f;
    if (*type == 1) *type = 0;
    return 1;
}

NVG_BLUR_INLINE void nvg__blurPushStep(NVGblurStep* steps, int* n, int from, int to, int w, int h, int pass)
{
    NVGblurStep* s = &steps[(*n)++];
    s->from = from;
    s->to = to;
    s->w = w;
    s->h = h;
    s->pass = pass;
    s->premulIn = 0;
    s->unpremulOut = 0;
    s->level = -1;
    s->clear = 0;
}

/* Fills steps; returns the count (0 on failure, or when nothing needs doing: no passes and inPlace).
   inPlace: src and dst are the same image, so no step but the last may write DST. */
NVG_BLUR_INLINE int nvg__blurMakeSteps(const NVGblurPlan* plan, int srcW, int srcH, int dstW, int dstH, int srcPremul, int dstPremul, int inPlace, NVGblurStep* steps)
{
    int n = 0, from = NVG_BLUR_IMG_SRC, slot = 0, curW = srcW, curH = srcH, workW, workH, i;
    if (plan == 0 || steps == 0 || srcW < 1 || srcH < 1 || dstW < 1 || dstH < 1) return 0;
    workW = (plan->noShrink & 1) ? dstW : dstW >> plan->levels;
    workH = (plan->noShrink & 2) ? dstH : dstH >> plan->levels;
    if (workW < 1) workW = 1;
    if (workH < 1) workH = 1;

    if (plan->npasses > 0 || curW != dstW || curH != dstH) {
        if (!srcPremul) {
            /* Premultiplying after a bilinear fetch would still mix in the color of transparent texels, so a
               source that is not premultiplied gets a texel-exact premultiplying copy at its own size first. */
            nvg__blurPushStep(steps, &n, from, slot, curW, curH, -1);
            from = slot;
            slot ^= 1;
        }
        /* Halve towards the working size so no bilinear fetch skips texels, then resample to it exactly. */
        while (curW >= 2 * workW || curH >= 2 * workH) {
            if (curW >= 2 * workW) curW /= 2;
            if (curH >= 2 * workH) curH /= 2;
            nvg__blurPushStep(steps, &n, from, slot, curW, curH, -1);
            from = slot;
            slot ^= 1;
        }
        if (curW != workW || curH != workH) {
            nvg__blurPushStep(steps, &n, from, slot, workW, workH, -1);
            from = slot;
            slot ^= 1;
        }
        for (i = 0; i < plan->npasses; ++i) {
            nvg__blurPushStep(steps, &n, from, slot, workW, workH, i);
            from = slot;
            slot ^= 1;
        }
    }

    if (n == 0) {
        if (inPlace) return 0;
        nvg__blurPushStep(steps, &n, NVG_BLUR_IMG_SRC, NVG_BLUR_IMG_DST, dstW, dstH, -1);
    } else if (plan->levels > 0 || workW != dstW || workH != dstH || (inPlace && steps[n - 1].from == NVG_BLUR_IMG_SRC)) {
        nvg__blurPushStep(steps, &n, from, NVG_BLUR_IMG_DST, dstW, dstH, -1);
    } else {
        steps[n - 1].to = NVG_BLUR_IMG_DST;
    }
    steps[0].premulIn = !srcPremul;
    steps[n - 1].unpremulOut = !dstPremul;
    return n;
}

/*
   Variable blur. Level k (1..n) is src blurred by sigma * 2^(k - n) per axis, level 0 is src resampled to dst's
   size; a pixel with amount a in [0, 1] (wanting sigma a * sigma) blends the two levels around it.
*/

/* The number of blurred levels for a full-amount sigma (dst pixels): the smallest n with smax / 2^(n-1) <= 1,
   so level 1 blurs by at most a pixel, capped at NVG_BLUR_MAX_LEVELS. 0 when smax < 0.05 (nothing to blur). */
NVG_BLUR_INLINE int nvg__blurVarLevels(float sigmaX, float sigmaY)
{
    double smax = sigmaX > sigmaY ? sigmaX : sigmaY;
    int n = 1;
    if (!(smax >= 0.05)) return 0;
    while (n < NVG_BLUR_MAX_LEVELS && smax > 1.0) {
        smax *= 0.5;
        ++n;
    }
    return n;
}

/* Level position f in [0, n] of amount a: linear between the sharp level and level 1, then one level per
   doubling of sigma. Must match the combine shaders. */
NVG_BLUR_INLINE float nvg__blurVarPosition(float amount, int n)
{
    const float t = (amount > 0.0f ? (amount < 1.0f ? amount : 1.0f) : 0.0f) * (float)ldexp(1.0, n - 1);
    const float f = t < 1.0f ? t : 1.0f + (float)(log(t) / log(2.0));
    return f < (float)n ? f : (float)n;
}

/* Weight of level k at position f (a tent; the weights at any f sum to 1). */
NVG_BLUR_INLINE float nvg__blurVarWeight(float f, int k)
{
    const float d = f > (float)k ? f - (float)k : (float)k - f;
    return d < 1.0f ? 1.0f - d : 0.0f;
}

/* Steps computing level `level` (planned by `plan`) from src into NVG_BLUR_IMG_LEVEL(level), premultiplied.
   A level computed at a reduced working size stays at it (the combine samples it bilinearly). Returns the
   count; 0 when the level is src itself (a premultiplied src of dst's size and nothing to blur). */
NVG_BLUR_INLINE int nvg__blurMakeLevelSteps(const NVGblurPlan* plan, int srcW, int srcH, int dstW, int dstH, int srcPremul, int level, NVGblurStep* steps)
{
    int n = nvg__blurMakeSteps(plan, srcW, srcH, dstW, dstH, srcPremul, 1, 0, steps);
    if (n == 1 && steps[0].from == NVG_BLUR_IMG_SRC && steps[0].pass == -1 && !steps[0].premulIn && srcW == dstW && srcH == dstH) return 0;
    if (n >= 2 && plan->levels > 0 && steps[n - 1].pass == -1 && steps[n - 1].from >= 0) --n; /* drop the upsample */
    if (n > 0) steps[n - 1].to = NVG_BLUR_IMG_LEVEL(level);
    return n;
}

/* Steps adding levels 0..n weighted per pixel into dst: straight into dst when it is premultiplied and not
   src, else into the accumulator followed by a copy into dst (un-premultiplying if dst is stored so).
   level0IsSrc: level 0 is src itself (nvg__blurMakeLevelSteps returned 0 for it). Returns the count. */
NVG_BLUR_INLINE int nvg__blurMakeCombineSteps(int n, int dstW, int dstH, int dstPremul, int inPlace, int level0IsSrc, NVGblurStep* steps)
{
    const int to = (inPlace || !dstPremul) ? NVG_BLUR_IMG_ACC : NVG_BLUR_IMG_DST;
    int count = 0, k;
    for (k = 0; k <= n; ++k) {
        nvg__blurPushStep(steps, &count, k == 0 ? (level0IsSrc ? NVG_BLUR_IMG_SRC : NVG_BLUR_IMG_LEVEL(0)) : NVG_BLUR_IMG_LEVEL(k), to, dstW, dstH, NVG_BLUR_PASS_COMBINE);
        steps[count - 1].level = k;
        steps[count - 1].clear = k == 0;
    }
    if (to == NVG_BLUR_IMG_ACC) {
        nvg__blurPushStep(steps, &count, NVG_BLUR_IMG_ACC, NVG_BLUR_IMG_DST, dstW, dstH, -1);
        steps[count - 1].unpremulOut = !dstPremul;
    }
    return count;
}

#endif /* NANOVG_BLUR_H */
