#include "blur_selftest_vg.hpp"

#include <cstdio>
#include <vector>

bool blurSelfTestCreate(nvg::Context& vg, BlurSelfTest& t)
{
    using nvg::ImageFlags;
    const int premul = static_cast<int>(ImageFlags::Premultiplied);
    const int target = static_cast<int>(ImageFlags::Premultiplied | ImageFlags::Nearest);
    std::vector<unsigned char> pixels(BLUR_SELFTEST_SIZE * BLUR_SELFTEST_SIZE * 4);
    std::vector<unsigned char> flat(BLUR_SELFTEST_LONG_SIZE * BLUR_SELFTEST_LONG_SIZE * 4);
    blurSelfTestFlatSource(flat.data());
    bool ok = true;
    for (int k = 0; k < BLUR_SELFTEST_CELLS; ++k) {
        if (k == 8)
            blurSelfTestStripes(pixels.data());
        else
            blurSelfTestSource(pixels.data(), k == 5);
        // Cell 4 blurs in place, so its source is also what gets drawn; cell 5's source is not premultiplied.
        if (k == 7)
            t.src[k] = vg.createImageRGBA(BLUR_SELFTEST_LONG_SIZE, BLUR_SELFTEST_LONG_SIZE, premul, flat.data());
        else
            t.src[k] = vg.createImageRGBA(BLUR_SELFTEST_SIZE, BLUR_SELFTEST_SIZE, k == 4 ? target : (k == 5 ? 0 : premul), pixels.data());
        const int size = k == 3 ? BLUR_SELFTEST_SIZE / 2 : (k == 7 ? BLUR_SELFTEST_LONG_DST : BLUR_SELFTEST_SIZE);
        t.dst[k] = k == 4 ? t.src[k] : vg.createImageRGBA(size, size, target, nullptr);
        const nvg::BlurParams params{static_cast<nvg::BlurType>(blurSelfTestType[k]), blurSelfTestRadius[k], 0, static_cast<nvg::BlurDirection>(blurSelfTestDirection[k])};
        const nvg::Paint amount = vg.linearGradient(BLUR_SELFTEST_VAR_X0, 0, BLUR_SELFTEST_VAR_X1, 0, nvg::rgba(0, 0, 0, 0), nvg::rgba(0, 0, 0, 255));
        if (!(k == 8 ? vg.blurImage(t.src[k], t.dst[k], params, amount) : vg.blurImage(t.src[k], t.dst[k], params))) {
            std::printf("blur self-test: blurImage failed for cell %d\n", k);
            ok = false;
        }
    }
    return ok;
}

void blurSelfTestDraw(nvg::Context& vg, const BlurSelfTest& t, float pxRatio)
{
    vg.drawColor(nvg::rgba(0, 0, 0, 255));
    for (int k = 0; k < BLUR_SELFTEST_CELLS; ++k) {
        const float size = static_cast<float>(k == 3 ? BLUR_SELFTEST_SIZE / 2 : BLUR_SELFTEST_SIZE);
        vg.drawImageRect(t.dst[k], nvg::Rect{BLUR_SELFTEST_X(k) / pxRatio, BLUR_SELFTEST_Y / pxRatio, size / pxRatio, size / pxRatio});
    }
}

void blurSelfTestFree(nvg::Context& vg, BlurSelfTest& t)
{
    for (int k = 0; k < BLUR_SELFTEST_CELLS; ++k) {
        if (t.dst[k] != t.src[k] && t.dst[k] != 0) vg.deleteImage(t.dst[k]);
        if (t.src[k] != 0) vg.deleteImage(t.src[k]);
        t.src[k] = t.dst[k] = 0;
    }
}
