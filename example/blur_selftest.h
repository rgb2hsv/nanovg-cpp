// GPU self-test for blurImage / nvgBlurImage (the --blur-test flag of the examples). The examples blur known
// sources, draw the results 1:1 in device pixels, read the framebuffer back and pass it here; this file only
// analyses pixels, so it is shared by the C++ and the stable C examples on every backend.
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// Scene layout in device pixels: cell k is drawn at x = BLUR_SELFTEST_X(k), y = BLUR_SELFTEST_Y, size 64x64
// (cell 3: its 32x32 result in the top-left corner). Background black, opaque.
#define BLUR_SELFTEST_CELLS 7
#define BLUR_SELFTEST_X(k) (8 + 72 * (k))
#define BLUR_SELFTEST_Y 8
#define BLUR_SELFTEST_SIZE 64
#define BLUR_SELFTEST_WIDTH (8 + 72 * BLUR_SELFTEST_CELLS)
#define BLUR_SELFTEST_HEIGHT 80

// Cell k: 0 Gaussian r=3, 1 Kawase r=3, 2 Box r=3, 3 Gaussian r=6 into a 32x32 dst (expected sigma 3 in dst
// pixels), 4 Box r=3 in place, 5 Gaussian r=3 of the non-premultiplied "invisible red" source, 6 Gaussian r=100.
// Sources are 64x64: opaque white top-left quadrant (32x32), transparent black elsewhere; cell 5's transparent
// texels are (255, 0, 0, 0), stored non-premultiplied. Destinations are premultiplied.
static const int blurSelfTestType[BLUR_SELFTEST_CELLS] = {0, 1, 2, 0, 2, 0, 0};
static const float blurSelfTestRadius[BLUR_SELFTEST_CELLS] = {3.0f, 3.0f, 3.0f, 6.0f, 3.0f, 3.0f, 100.0f};

// Fills a 64x64 RGBA source: invisibleRed = 0 for cells other than 5.
void blurSelfTestSource(unsigned char* rgba, int invisibleRed);

// Checks the read-back framebuffer (RGBA8, `width` pixels per row, rows top-down when topDown, else bottom-up).
// Returns 1 when every cell passes, else 0 with a description of the first failure in msg.
int blurSelfTestVerify(const unsigned char* rgba, int width, int height, int topDown, char* msg, int msgSize);

#ifdef __cplusplus
}
#endif
