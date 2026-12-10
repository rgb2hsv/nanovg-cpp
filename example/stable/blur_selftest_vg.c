#include "blur_selftest_vg.h"

#include <stdio.h>
#include <string.h>

int nvgBlurSelfTestCreate(NVGcontext* vg, NVGblurSelfTest* t)
{
    static unsigned char pixels[BLUR_SELFTEST_SIZE * BLUR_SELFTEST_SIZE * 4];
    static unsigned char flat[BLUR_SELFTEST_LONG_SIZE * BLUR_SELFTEST_LONG_SIZE * 4];
    const int target = NVG_IMAGE_PREMULTIPLIED | NVG_IMAGE_NEAREST;
    int ok = 1, k;
    memset(t, 0, sizeof(*t));
    blurSelfTestFlatSource(flat);
    for (k = 0; k < BLUR_SELFTEST_CELLS; ++k) {
        const int size = k == 3 ? BLUR_SELFTEST_SIZE / 2 : (k == 7 ? BLUR_SELFTEST_LONG_DST : BLUR_SELFTEST_SIZE);
        NVGblurParams params = {0};
        if (k == 8)
            blurSelfTestStripes(pixels);
        else
            blurSelfTestSource(pixels, k == 5);
        // Cell 4 blurs in place, so its source is also what gets drawn; cell 5's source is not premultiplied.
        if (k == 7)
            t->src[k] = nvgCreateImageRGBA(vg, BLUR_SELFTEST_LONG_SIZE, BLUR_SELFTEST_LONG_SIZE, NVG_IMAGE_PREMULTIPLIED, flat);
        else
            t->src[k] = nvgCreateImageRGBA(vg, BLUR_SELFTEST_SIZE, BLUR_SELFTEST_SIZE, k == 4 ? target : (k == 5 ? 0 : NVG_IMAGE_PREMULTIPLIED), pixels);
        t->dst[k] = k == 4 ? t->src[k] : nvgCreateImageRGBA(vg, size, size, target, NULL);
        params.type = blurSelfTestType[k];
        params.radius = blurSelfTestRadius[k];
        params.passes = 0;
        params.direction = blurSelfTestDirection[k];
        if (!(k == 8 ? nvgBlurImageVariable(vg, t->src[k], t->dst[k], &params, nvgLinearGradient(vg, BLUR_SELFTEST_VAR_X0, 0, BLUR_SELFTEST_VAR_X1, 0, nvgRGBA(0, 0, 0, 0), nvgRGBA(0, 0, 0, 255)))
                     : nvgBlurImage(vg, t->src[k], t->dst[k], &params))) {
            printf("blur self-test: nvgBlurImage failed for cell %d\n", k);
            ok = 0;
        }
    }
    return ok;
}

void nvgBlurSelfTestDraw(NVGcontext* vg, const NVGblurSelfTest* t, float pxRatio)
{
    int k;
    nvgDrawColor(vg, nvgRGBA(0, 0, 0, 255));
    for (k = 0; k < BLUR_SELFTEST_CELLS; ++k) {
        const float size = (float)(k == 3 ? BLUR_SELFTEST_SIZE / 2 : BLUR_SELFTEST_SIZE);
        NVGrect r;
        r.x = BLUR_SELFTEST_X(k) / pxRatio;
        r.y = BLUR_SELFTEST_Y / pxRatio;
        r.w = r.h = size / pxRatio;
        nvgDrawImageRect(vg, t->dst[k], NULL, r, 1.0f);
    }
}

void nvgBlurSelfTestFree(NVGcontext* vg, NVGblurSelfTest* t)
{
    int k;
    for (k = 0; k < BLUR_SELFTEST_CELLS; ++k) {
        if (t->dst[k] != t->src[k] && t->dst[k] != 0) nvgDeleteImage(vg, t->dst[k]);
        if (t->src[k] != 0) nvgDeleteImage(vg, t->src[k]);
        t->src[k] = t->dst[k] = 0;
    }
}
