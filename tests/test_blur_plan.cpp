// Unit tests for the blur planner in nanovg_blur.h (CPU only, no GPU).
#include "nanovg_blur.h"

#include <cmath>
#include <cstdio>
#include <vector>

static int gFailures = 0;
#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            std::printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            ++gFailures;                                                     \
        }                                                                    \
    } while (0)

static bool near(double a, double b, double relTol) { return std::fabs(a - b) <= relTol * std::fabs(b); }

// Expands a LINEAR pass into discrete weights w[i + n] for offsets -n..n by splitting each +-o tap bilinearly.
static void expand(const NVGblurPass& p, std::vector<double>& w, int& n)
{
    n = 0;
    for (int i = 0; i < p.ntaps; ++i) n = std::max(n, static_cast<int>(std::floor(p.offsets[i])) + 1);
    w.assign(2 * n + 1, 0.0);
    w[n] += p.center;
    for (int i = 0; i < p.ntaps; ++i) {
        const double o = p.offsets[i];
        const int lo = static_cast<int>(std::floor(o));
        const double f = o - lo;
        for (int s : {-1, 1}) {
            w[n + s * lo] += p.weights[i] * (1.0 - f);
            w[n + s * (lo + 1)] += p.weights[i] * f;
        }
    }
}

static void moments(const std::vector<double>& w, int n, double& sum, double& var)
{
    sum = 0.0;
    var = 0.0;
    for (int i = -n; i <= n; ++i) {
        sum += w[i + n];
        var += w[i + n] * i * i;
    }
    var /= sum;
}

static double linearVariance(const NVGblurPass& p)
{
    std::vector<double> w;
    int n;
    expand(p, w, n);
    double sum, var;
    moments(w, n, sum, var);
    return var;
}

static void gaussianVarianceMatches()
{
    for (float sigma : {0.5f, 1.0f, 3.0f, 8.0f, 15.0f}) {
        NVGblurPlan plan;
        CHECK(nvg__blurMakePlan(0, sigma, sigma, 0, &plan) == 1);
        CHECK(plan.levels == (sigma > 10.0f ? 1 : 0));
        const double s = sigma / std::pow(2.0, plan.levels);
        CHECK(plan.npasses == 2);
        CHECK(plan.passes[0].kind == NVG_BLURPASS_LINEAR_H);
        CHECK(plan.passes[1].kind == NVG_BLURPASS_LINEAR_V);
        CHECK(plan.passes[0].ntaps <= NVG_BLUR_MAX_TAPS);
        std::vector<double> w;
        int n;
        expand(plan.passes[0], w, n);
        double sum, var;
        moments(w, n, sum, var);
        CHECK(std::fabs(sum - 1.0) < 1e-4);
        CHECK(near(var, s * s, 0.02));
        CHECK(std::fabs(nvg__blurPassVariance(&plan.passes[0]) - var) < 1e-3 * (1.0 + var));
    }
}

static void gaussianLargeSigmaDownsamples()
{
    NVGblurPlan plan;
    CHECK(nvg__blurMakePlan(0, 40.0f, 40.0f, 0, &plan) == 1);
    CHECK(plan.levels >= 1);
    for (int i = 0; i < plan.npasses; ++i) CHECK(plan.passes[i].ntaps <= NVG_BLUR_MAX_TAPS);
    const double scaled = linearVariance(plan.passes[0]) * std::pow(4.0, plan.levels);
    CHECK(near(scaled, 1600.0, 0.03));
}

static void boxVarianceMatches()
{
    for (float sigma : {1.0f, 3.0f, 8.0f}) {
        for (int passes : {0, 5}) {
            NVGblurPlan plan;
            CHECK(nvg__blurMakePlan(2, sigma, sigma, passes, &plan) == 1);
            const int n = passes ? passes : 3;
            CHECK(plan.npasses == 2 * n);
            double total = 0.0;
            int h = 0;
            for (int i = 0; i < plan.npasses; ++i) {
                if (plan.passes[i].kind != NVG_BLURPASS_LINEAR_H) continue;
                ++h;
                total += linearVariance(plan.passes[i]);
            }
            CHECK(h == n);
            CHECK(near(total * std::pow(4.0, plan.levels), sigma * sigma, 0.02));
        }
    }
}

static void kawaseVarianceMatches()
{
    for (float sigma : {1.0f, 2.5f, 4.0f, 10.0f}) {
        NVGblurPlan plan;
        CHECK(nvg__blurMakePlan(1, sigma, sigma, 0, &plan) == 1);
        CHECK(plan.npasses >= 1);
        double total = 0.0;
        for (int i = 0; i < plan.npasses; ++i) {
            CHECK(plan.passes[i].kind == NVG_BLURPASS_KAWASE);
            total += nvg__blurPassVariance(&plan.passes[i]);
        }
        CHECK(near(total * std::pow(4.0, plan.levels), sigma * sigma, 0.02));
    }
    NVGblurPlan plan;
    CHECK(nvg__blurMakePlan(1, 3.0f, 3.0f, 4, &plan) == 1);
    CHECK(plan.npasses == 4);
    for (int i = 0; i < 4; ++i) CHECK(std::fabs(plan.passes[i].kawase - (i + 0.5f)) < 1e-6f);
}

static void invalidInput()
{
    NVGblurPlan plan;
    CHECK(nvg__blurMakePlan(3, 2.0f, 2.0f, 0, &plan) == 0);
    CHECK(nvg__blurMakePlan(0, -1.0f, 2.0f, 0, &plan) == 0);
    CHECK(nvg__blurMakePlan(0, 2.0f, 2.0f, -1, &plan) == 0);
    CHECK(nvg__blurMakePlan(0, 0.01f, 0.01f, 0, &plan) == 1);
    CHECK(plan.npasses == 0);
}

// A non-finite sigma is invalid (it would never fit the tap budget); a huge finite one plans like the largest
// useful sigma, with few enough levels that every shift by plan.levels is defined.
static void extremeSigma()
{
    NVGblurPlan plan;
    const float inf = INFINITY;
    for (int type = 0; type < 3; ++type) {
        CHECK(nvg__blurMakePlan(type, inf, 2.0f, 0, &plan) == 0);
        CHECK(nvg__blurMakePlan(type, 2.0f, inf, 0, &plan) == 0);
        CHECK(nvg__blurMakePlan(type, 1e12f, 1e12f, 0, &plan) == 1);
        CHECK(plan.levels >= 0 && plan.levels <= 24);
        NVGblurStep steps[NVG_BLUR_MAX_STEPS];
        const int n = nvg__blurMakeSteps(&plan, 4096, 4096, 4096, 4096, 1, 1, 0, steps);
        CHECK(n > 0);
        for (int i = 0; i < n; ++i) CHECK(steps[i].w >= 1 && steps[i].h >= 1);
    }
}

static void checkChain(const NVGblurStep* steps, int n, int srcPremul, int dstPremul)
{
    CHECK(n > 0);
    if (n <= 0) return;
    CHECK(steps[0].from == NVG_BLUR_IMG_SRC);
    CHECK(steps[n - 1].to == NVG_BLUR_IMG_DST);
    for (int i = 1; i < n; ++i) CHECK(steps[i].from == steps[i - 1].to);
    for (int i = 0; i < n; ++i) {
        CHECK(steps[i].premulIn == (i == 0 && !srcPremul ? 1 : 0));
        CHECK(steps[i].unpremulOut == (i == n - 1 && !dstPremul ? 1 : 0));
    }
}

static void stepsChain()
{
    struct Case { int type; float sigma; int sw, sh, dw, dh; };
    for (const Case& c : {Case{0, 3, 64, 64, 64, 64}, Case{1, 3, 256, 256, 32, 32}, Case{2, 3, 256, 256, 32, 32}, Case{0, 40, 128, 128, 128, 128}}) {
        NVGblurPlan plan;
        CHECK(nvg__blurMakePlan(c.type, c.sigma, c.sigma, 0, &plan) == 1);
        NVGblurStep steps[NVG_BLUR_MAX_STEPS];
        const int n = nvg__blurMakeSteps(&plan, c.sw, c.sh, c.dw, c.dh, 0, 0, 0, steps);
        checkChain(steps, n, 0, 0);
        if (c.sigma == 40) CHECK(plan.levels > 0);
    }
}

static void stepsInPlace()
{
    for (int type = 0; type < 3; ++type) {
        NVGblurPlan plan;
        CHECK(nvg__blurMakePlan(type, 3.0f, 3.0f, type == 1 ? 1 : 0, &plan) == 1);
        NVGblurStep steps[NVG_BLUR_MAX_STEPS];
        const int n = nvg__blurMakeSteps(&plan, 64, 64, 64, 64, 1, 1, 1, steps);
        checkChain(steps, n, 1, 1);
        CHECK(n >= 2);
        for (int i = 0; i + 1 < n; ++i) CHECK(steps[i].to != NVG_BLUR_IMG_DST);
        for (int i = 1; i < n; ++i) CHECK(steps[i].from != NVG_BLUR_IMG_SRC);
    }
    NVGblurPlan plan;
    CHECK(nvg__blurMakePlan(0, 0.0f, 0.0f, 0, &plan) == 1);
    NVGblurStep steps[NVG_BLUR_MAX_STEPS];
    CHECK(nvg__blurMakeSteps(&plan, 64, 64, 64, 64, 1, 1, 1, steps) == 0);
    CHECK(nvg__blurMakeSteps(&plan, 64, 64, 64, 64, 1, 1, 0, steps) == 1);
}

static void stepsDownsampleSizes()
{
    NVGblurPlan plan;
    CHECK(nvg__blurMakePlan(0, 2.0f, 2.0f, 0, &plan) == 1);
    NVGblurStep steps[NVG_BLUR_MAX_STEPS];
    const int n = nvg__blurMakeSteps(&plan, 256, 256, 32, 32, 1, 1, 0, steps);
    checkChain(steps, n, 1, 1);
    const int expect[] = {128, 64, 32};
    int i = 0;
    for (; i < n && steps[i].pass < 0; ++i) {
        CHECK(i < 3);
        if (i < 3) CHECK(steps[i].w == expect[i] && steps[i].h == expect[i]);
    }
    CHECK(i == 3);
    for (; i < n; ++i) CHECK(steps[i].w == 32 && steps[i].h == 32);
}

// Premultiplying after a bilinear fetch still mixes in the color of transparent texels, so a source that is not
// premultiplied must be premultiplied by a texel-exact copy at its own size before any filtering.
static void stepsPremultiplyFirstAtSourceSize()
{
    for (int type = 0; type < 3; ++type) {
        NVGblurPlan plan;
        CHECK(nvg__blurMakePlan(type, 3.0f, 3.0f, 0, &plan) == 1);
        NVGblurStep steps[NVG_BLUR_MAX_STEPS];
        const int n = nvg__blurMakeSteps(&plan, 256, 128, 32, 32, 0, 1, 0, steps);
        checkChain(steps, n, 0, 1);
        CHECK(n >= 2);
        CHECK(steps[0].pass == -1 && steps[0].premulIn == 1 && steps[0].w == 256 && steps[0].h == 128);
        CHECK(steps[0].to >= 0);
    }
}

// Variable blur: level count from the largest sigma (dst pixels).
static void varLevels()
{
    CHECK(nvg__blurVarLevels(0.01f, 0.01f) == 0);
    CHECK(nvg__blurVarLevels(1.0f, 0.5f) == 1);
    CHECK(nvg__blurVarLevels(3.0f, 12.0f) == 5);
    CHECK(nvg__blurVarLevels(1e6f, 1e6f) == NVG_BLUR_MAX_LEVELS);
}

// Tent weights over the level position: they sum to 1, amount 0 is only the sharp level, amount 1 only the
// strongest, and an amount whose sigma is level k's is only level k.
static void varWeights()
{
    for (int n = 1; n <= NVG_BLUR_MAX_LEVELS; ++n) {
        for (int i = 0; i <= 100; ++i) {
            const float f = nvg__blurVarPosition(i / 100.0f, n);
            double sum = 0.0;
            for (int k = 0; k <= n; ++k) {
                CHECK(nvg__blurVarWeight(f, k) >= 0.0f);
                sum += nvg__blurVarWeight(f, k);
            }
            CHECK(std::fabs(sum - 1.0) < 1e-5);
        }
        CHECK(nvg__blurVarWeight(nvg__blurVarPosition(0.0f, n), 0) == 1.0f);
        CHECK(nvg__blurVarWeight(nvg__blurVarPosition(1.0f, n), n) == 1.0f);
        CHECK(nvg__blurVarWeight(nvg__blurVarPosition(-1.0f, n), 0) == 1.0f);
        CHECK(nvg__blurVarWeight(nvg__blurVarPosition(2.0f, n), n) == 1.0f);
        for (int k = 1; k <= n; ++k) {
            const float a = std::ldexp(1.0f, k - n);  // sigma of level k over radius
            CHECK(std::fabs(nvg__blurVarWeight(nvg__blurVarPosition(a, n), k) - 1.0f) < 1e-5f);
        }
    }
}

static void levelSteps()
{
    NVGblurPlan plan;
    NVGblurStep steps[NVG_BLUR_MAX_STEPS];
    // The sharp level of a premultiplied source of dst's size is src itself.
    CHECK(nvg__blurMakePlan(0, 0.0f, 0.0f, 0, &plan) == 1);
    CHECK(nvg__blurMakeLevelSteps(&plan, 64, 64, 64, 64, 1, 0, steps) == 0);
    // ... but not when it must be premultiplied or resized.
    int n = nvg__blurMakeLevelSteps(&plan, 64, 64, 64, 64, 0, 0, steps);
    CHECK(n == 1 && steps[0].from == NVG_BLUR_IMG_SRC && steps[0].to == NVG_BLUR_IMG_LEVEL(0) && steps[0].premulIn == 1);
    n = nvg__blurMakeLevelSteps(&plan, 128, 128, 32, 32, 1, 0, steps);
    CHECK(n > 0 && steps[n - 1].to == NVG_BLUR_IMG_LEVEL(0) && steps[n - 1].w == 32 && steps[n - 1].h == 32);
    // A blurred level ends in its own image; at the working size when the plan downsamples (no upsample).
    CHECK(nvg__blurMakePlan(0, 3.0f, 3.0f, 0, &plan) == 1);
    n = nvg__blurMakeLevelSteps(&plan, 64, 64, 64, 64, 1, 2, steps);
    CHECK(n == 2 && steps[0].from == NVG_BLUR_IMG_SRC && steps[1].to == NVG_BLUR_IMG_LEVEL(2) && steps[1].w == 64);
    CHECK(nvg__blurMakePlan(0, 40.0f, 40.0f, 0, &plan) == 1 && plan.levels == 3);
    n = nvg__blurMakeLevelSteps(&plan, 64, 64, 64, 64, 1, 5, steps);
    CHECK(n > 0 && steps[n - 1].to == NVG_BLUR_IMG_LEVEL(5) && steps[n - 1].w == 8 && steps[n - 1].h == 8 && steps[n - 1].pass >= 0);
    for (int i = 0; i < n; ++i) {
        CHECK(steps[i].to != NVG_BLUR_IMG_DST && steps[i].unpremulOut == 0);
        if (i > 0) CHECK(steps[i].from == steps[i - 1].to);
    }
}

static void combineSteps()
{
    NVGblurStep steps[NVG_BLUR_MAX_STEPS];
    // Straight into a premultiplied dst: n + 1 additive steps, the first clears.
    int n = nvg__blurMakeCombineSteps(3, 50, 40, 1, 0, 1, steps);
    CHECK(n == 4);
    for (int k = 0; k < n; ++k) {
        CHECK(steps[k].pass == NVG_BLUR_PASS_COMBINE && steps[k].level == k && steps[k].clear == (k == 0));
        CHECK(steps[k].to == NVG_BLUR_IMG_DST && steps[k].w == 50 && steps[k].h == 40 && steps[k].unpremulOut == 0);
        CHECK(steps[k].from == (k == 0 ? NVG_BLUR_IMG_SRC : NVG_BLUR_IMG_LEVEL(k)));
    }
    // In place, or into a non-premultiplied dst: accumulate, then one copy that un-premultiplies if needed.
    for (int inPlace = 0; inPlace < 2; ++inPlace) {
        const int dstPremul = inPlace;
        n = nvg__blurMakeCombineSteps(2, 50, 40, dstPremul, inPlace, 0, steps);
        CHECK(n == 4);
        CHECK(steps[0].from == NVG_BLUR_IMG_LEVEL(0));
        for (int k = 0; k < 3; ++k) CHECK(steps[k].to == NVG_BLUR_IMG_ACC && steps[k].unpremulOut == 0);
        CHECK(steps[3].pass == -1 && steps[3].from == NVG_BLUR_IMG_ACC && steps[3].to == NVG_BLUR_IMG_DST);
        CHECK(steps[3].unpremulOut == !dstPremul && steps[3].clear == 0);
    }
}

// Directional blur: one axis only, so half the passes of the 2D blur; Kawase (isotropic) plans as Gaussian.
static void directionPlans()
{
    for (int type : {0, 1, 2}) {
        for (int dir : {1, 2}) {
            int t = type;
            float sx = 8.0f, sy = 8.0f;
            CHECK(nvg__blurApplyDirection(dir, &t, &sx, &sy) == 1);
            CHECK(t == (type == 1 ? 0 : type));
            CHECK(dir == 1 ? (sx == 8.0f && sy == 0.0f) : (sx == 0.0f && sy == 8.0f));
            NVGblurPlan plan, both;
            CHECK(nvg__blurMakePlan(t, sx, sy, 0, &plan) == 1);
            CHECK(nvg__blurMakePlan(t, 8.0f, 8.0f, 0, &both) == 1);
            CHECK(plan.npasses * 2 == both.npasses);
            for (int i = 0; i < plan.npasses; ++i) CHECK(plan.passes[i].kind == (dir == 1 ? NVG_BLURPASS_LINEAR_H : NVG_BLURPASS_LINEAR_V));
        }
    }
    int t = 0;
    float sx = 8.0f, sy = 8.0f;
    CHECK(nvg__blurApplyDirection(0, &t, &sx, &sy) == 1);
    CHECK(t == 0 && sx == 8.0f && sy == 8.0f);
    t = 1;
    CHECK(nvg__blurApplyDirection(0, &t, &sx, &sy) == 1);
    CHECK(t == 1);
    CHECK(nvg__blurApplyDirection(3, &t, &sx, &sy) == 0);
    CHECK(nvg__blurApplyDirection(-1, &t, &sx, &sy) == 0);
}

// A large one-axis blur works at a reduced size along that axis only: the other axis keeps its full
// resolution, so it is not softened by the down- and upsampling.
static void directionKeepsOtherAxis()
{
    for (int dir : {1, 2}) {
        for (int type : {0, 2}) {
            NVGblurPlan plan;
            CHECK(nvg__blurMakePlan(type, dir == 1 ? 40.0f : 0.0f, dir == 2 ? 40.0f : 0.0f, 0, &plan) == 1);
            CHECK(plan.levels >= 1);
            NVGblurStep steps[NVG_BLUR_MAX_STEPS];
            const int n = nvg__blurMakeSteps(&plan, 128, 96, 128, 96, 1, 1, 0, steps);
            checkChain(steps, n, 1, 1);
            bool reduced = false;
            for (int i = 0; i < n; ++i) {
                if (dir == 1) CHECK(steps[i].h == 96);
                if (dir == 2) CHECK(steps[i].w == 128);
                if (dir == 1 && steps[i].w < 128) reduced = true;
                if (dir == 2 && steps[i].h < 96) reduced = true;
            }
            CHECK(reduced);
            CHECK(steps[n - 1].w == 128 && steps[n - 1].h == 96);
        }
    }
}

int main()
{
    stepsPremultiplyFirstAtSourceSize();
    gaussianVarianceMatches();
    gaussianLargeSigmaDownsamples();
    boxVarianceMatches();
    kawaseVarianceMatches();
    invalidInput();
    extremeSigma();
    varLevels();
    varWeights();
    levelSteps();
    combineSteps();
    stepsChain();
    stepsInPlace();
    stepsDownsampleSizes();
    directionPlans();
    directionKeepsOtherAxis();
    if (gFailures) {
        std::printf("test_blur_plan: %d failure(s)\n", gFailures);
        return 1;
    }
    std::printf("test_blur_plan: all passed\n");
    return 0;
}
