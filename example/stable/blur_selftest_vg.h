// Scene for the blur GPU self-test (see ../blur_selftest.h), on the stable C API. Mirrors blur_selftest_vg.hpp.
#pragma once
#include "nanovg.h"
#include "../blur_selftest.h"

typedef struct NVGblurSelfTest {
    int src[BLUR_SELFTEST_CELLS];
    int dst[BLUR_SELFTEST_CELLS];
} NVGblurSelfTest;

// Creates the sources and runs the blurs (outside a frame). Returns 0, naming the cell, if a nvgBlurImage fails.
int nvgBlurSelfTestCreate(NVGcontext* vg, NVGblurSelfTest* t);
// Draws the results 1:1 in device pixels over a black background. Call inside a frame.
void nvgBlurSelfTestDraw(NVGcontext* vg, const NVGblurSelfTest* t, float pxRatio);
void nvgBlurSelfTestFree(NVGcontext* vg, NVGblurSelfTest* t);
