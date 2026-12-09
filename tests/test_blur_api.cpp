// Unit tests for Context::blurImage / backdropPattern and their stable C API mirrors, on a stub renderer.
#include "nanovg.hpp"
#include "nanovg.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>

static int gFailures = 0;
#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            std::printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            ++gFailures;                                                     \
        }                                                                    \
    } while (0)

namespace
{
struct Stub {
    int nextId = 1;
    std::map<int, std::pair<int, int>> sizes;
    int blurCalls = 0;
    int src = 0, dst = 0, type = -1, passes = -1;
    float radius = -1.0f;
};

int stubCreate(void*) { return 1; }
int stubCreateTexture(void* u, int, int w, int h, int, const unsigned char*)
{
    Stub* s = static_cast<Stub*>(u);
    const int id = s->nextId++;
    s->sizes[id] = {w, h};
    return id;
}
int stubDeleteTexture(void* u, int image) { return static_cast<Stub*>(u)->sizes.erase(image) ? 1 : 0; }
int stubUpdateTexture(void*, int, int, int, int, int, const unsigned char*) { return 1; }
int stubGetTextureSize(void* u, int image, int* w, int* h)
{
    Stub* s = static_cast<Stub*>(u);
    auto it = s->sizes.find(image);
    if (it == s->sizes.end()) return 0;
    *w = it->second.first;
    *h = it->second.second;
    return 1;
}
void stubViewport(void*, float, float, float) {}
void stubCancel(void*) {}
void stubFlush(void*) {}
void stubFill(void*, nvg::Paint*, nvg::CompositeOperationState, nvg::Scissor*, float, const float*, const nvg::Path*, int) {}
void stubStroke(void*, nvg::Paint*, nvg::CompositeOperationState, nvg::Scissor*, float, float, int, const nvg::Path*, int) {}
void stubTriangles(void*, nvg::Paint*, nvg::CompositeOperationState, nvg::Scissor*, const nvg::Vertex*, int, float) {}
void stubDelete(void*) {}
int stubBlur(void* u, int src, int dst, int type, float radius, int passes)
{
    Stub* s = static_cast<Stub*>(u);
    ++s->blurCalls;
    s->src = src;
    s->dst = dst;
    s->type = type;
    s->radius = radius;
    s->passes = passes;
    return 1;
}

nvg::Params stubParams(Stub& s)
{
    nvg::Params p{};
    p.userPtr = &s;
    p.edgeAntiAlias = 1;
    p.renderCreate = stubCreate;
    p.renderCreateTexture = stubCreateTexture;
    p.renderDeleteTexture = stubDeleteTexture;
    p.renderUpdateTexture = stubUpdateTexture;
    p.renderGetTextureSize = stubGetTextureSize;
    p.renderViewport = stubViewport;
    p.renderCancel = stubCancel;
    p.renderFlush = stubFlush;
    p.renderFill = stubFill;
    p.renderStroke = stubStroke;
    p.renderTriangles = stubTriangles;
    p.renderDelete = stubDelete;
    p.renderBlurImage = stubBlur;
    return p;
}
}  // namespace

static void hookReceivesParams()
{
    Stub s;
    nvg::Context ctx(stubParams(s));
    const int a = ctx.createImageRGBA(64, 64, 0, nullptr);
    const int b = ctx.createImageRGBA(32, 32, 0, nullptr);
    CHECK(ctx.blurImage(a, b, nvg::BlurParams{nvg::BlurType::Kawase, 5.0f, 3}));
    CHECK(s.blurCalls == 1);
    CHECK(s.src == a && s.dst == b && s.type == 1 && s.radius == 5.0f && s.passes == 3);
}

static void rejectsInsideFrame()
{
    Stub s;
    nvg::Context ctx(stubParams(s));
    const int a = ctx.createImageRGBA(64, 64, 0, nullptr);
    ctx.beginFrame(100, 100, 1);
    CHECK(!ctx.blurImage(a, a, nvg::BlurParams{}));
    CHECK(s.blurCalls == 0);
    ctx.endFrame();
    CHECK(ctx.blurImage(a, a, nvg::BlurParams{}));
    ctx.beginFrame(100, 100, 1);
    ctx.cancelFrame();
    CHECK(ctx.blurImage(a, a, nvg::BlurParams{}));
    CHECK(s.blurCalls == 2);
}

static void rejectsBadInput()
{
    Stub s;
    nvg::Context ctx(stubParams(s));
    const int a = ctx.createImageRGBA(64, 64, 0, nullptr);
    CHECK(!ctx.blurImage(99, a, nvg::BlurParams{}));
    CHECK(!ctx.blurImage(a, 99, nvg::BlurParams{}));
    CHECK(!ctx.blurImage(a, a, nvg::BlurParams{nvg::BlurType::Gaussian, -1.0f, 0}));
    CHECK(!ctx.blurImage(a, a, nvg::BlurParams{nvg::BlurType::Box, 2.0f, -1}));
    CHECK(!ctx.blurImage(a, a, nvg::BlurParams{static_cast<nvg::BlurType>(7), 2.0f, 0}));
    CHECK(!ctx.blurImage(a, a, nvg::BlurParams{nvg::BlurType::Gaussian, INFINITY, 0}));
    CHECK(!ctx.blurImage(a, a, nvg::BlurParams{nvg::BlurType::Gaussian, NAN, 0}));
    CHECK(s.blurCalls == 0);
}

static void nullHookFails()
{
    Stub s;
    nvg::Params p = stubParams(s);
    p.renderBlurImage = nullptr;
    nvg::Context ctx(p);
    const int a = ctx.createImageRGBA(64, 64, 0, nullptr);
    CHECK(!ctx.blurImage(a, a, nvg::BlurParams{}));
}

static void backdropPatternIgnoresTransform()
{
    Stub s;
    nvg::Context ctx(stubParams(s));
    const int a = ctx.createImageRGBA(64, 64, 0, nullptr);
    ctx.beginFrame(300, 200, 1);
    ctx.translate(10, 20);
    ctx.scale(2, 2);
    ctx.rotate(0.3f);
    const nvg::Paint p = ctx.backdropPattern(a, 0.5f);
    // fillPaint() multiplies the paint by the current transform; the result must be the identity.
    float xf[6], t[6];
    ctx.currentTransform(xf);
    for (int i = 0; i < 6; ++i) t[i] = p.xform[i];
    nvg::transformMultiply(t, xf);
    const float id[6] = {1, 0, 0, 1, 0, 0};
    for (int i = 0; i < 6; ++i) CHECK(std::fabs(t[i] - id[i]) < 1e-5f);
    CHECK(p.extent[0] == 300.0f && p.extent[1] == 200.0f);
    CHECK(p.image == a);
    CHECK(std::fabs(p.innerColor.a - 0.5f) < 1e-6f);
    ctx.endFrame();
}

static void stableApiMirrors()
{
    Stub s;
    nvg::Params p = stubParams(s);
    NVGparams cp;
    static_assert(sizeof(NVGparams) == sizeof(nvg::Params));
    std::memcpy(&cp, &p, sizeof(cp));
    NVGcontext* ctx = nvgCreateInternal(&cp);
    CHECK(ctx != nullptr);
    if (!ctx) return;
    const int a = nvgCreateImageRGBA(ctx, 64, 64, 0, nullptr);
    NVGblurParams bp{NVG_BLUR_BOX, 4.0f, 2};
    CHECK(nvgBlurImage(ctx, a, a, &bp) == 1);
    CHECK(s.type == 2 && s.radius == 4.0f && s.passes == 2);
    CHECK(nvgBlurImage(ctx, a, a, nullptr) == 0);
    nvgBeginFrame(ctx, 300, 200, 1);
    nvgTranslate(ctx, 5, 5);
    NVGpaint np = nvgBackdropPattern(ctx, a, 1.0f);
    CHECK(std::fabs(np.xform[4] + 5.0f) < 1e-5f && np.extent[0] == 300.0f);
    nvgEndFrame(ctx);
    nvgDeleteInternal(ctx);
}

int main()
{
    hookReceivesParams();
    rejectsInsideFrame();
    rejectsBadInput();
    nullHookFails();
    backdropPatternIgnoresTransform();
    stableApiMirrors();
    if (gFailures) {
        std::printf("test_blur_api: %d failure(s)\n", gFailures);
        return 1;
    }
    std::printf("test_blur_api: all passed\n");
    return 0;
}
