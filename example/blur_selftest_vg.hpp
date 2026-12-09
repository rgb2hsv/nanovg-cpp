// Scene for the blur GPU self-test (see blur_selftest.h), on the C++ API.
#pragma once
#include "nanovg.hpp"
#include "blur_selftest.h"

struct BlurSelfTest {
    int src[BLUR_SELFTEST_CELLS]{};
    int dst[BLUR_SELFTEST_CELLS]{};
};

// Creates the sources and runs the blurs (outside a frame). Returns false, naming the cell, if a blurImage fails.
bool blurSelfTestCreate(nvg::Context& vg, BlurSelfTest& t);
// Draws the results 1:1 in device pixels over a black background. Call inside a frame.
void blurSelfTestDraw(nvg::Context& vg, const BlurSelfTest& t, float pxRatio);
void blurSelfTestFree(nvg::Context& vg, BlurSelfTest& t);
