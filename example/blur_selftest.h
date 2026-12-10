// GPU self-test for blurImage / nvgBlurImage (the --blur-test flag of the examples). The examples blur known
// sources, draw the results 1:1 in device pixels, read the framebuffer back and pass it here; this file only
// analyses pixels, so it is shared by the C++ and the stable C examples on every backend.
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// Scene layout in device pixels: cell k is drawn at x = BLUR_SELFTEST_X(k), y = BLUR_SELFTEST_Y, size 64x64
// (cell 3: its 32x32 result in the top-left corner; cell 7: its 4x4 result scaled up). Background black, opaque.
#define BLUR_SELFTEST_CELLS 12
#define BLUR_SELFTEST_X(k) (8 + 72 * (k))
#define BLUR_SELFTEST_Y 8
#define BLUR_SELFTEST_SIZE 64
#define BLUR_SELFTEST_WIDTH (8 + 72 * BLUR_SELFTEST_CELLS)
#define BLUR_SELFTEST_HEIGHT 80

// Cell k: 0 Gaussian r=3, 1 Kawase r=3, 2 Box r=3, 3 Gaussian r=6 into a 32x32 dst (expected sigma 3 in dst
// pixels), 4 Box r=3 in place, 5 Gaussian r=3 of the non-premultiplied "invisible red" source, 6 Gaussian r=100,
// 7 Gaussian r=512 of a flat BLUR_SELFTEST_LONG_SIZE^2 source into a 4x4 dst (a long chain of downsampling steps
// through many scratch targets; the result must stay the flat color), 8 Gaussian r=8 of vertical stripes with
// an amount: linearGradient from x = BLUR_SELFTEST_VAR_X0 (transparent, sharp) to BLUR_SELFTEST_VAR_X1 (opaque,
// full radius), 9 Gaussian r=3 horizontal only, 10 Kawase r=3 vertical only (computed as a Gaussian), 11 Box
// r=40 horizontal only (a working image reduced along x only: the rows must stay sharp).
// Sources are 64x64: opaque white top-left quadrant (32x32), transparent black elsewhere; cell 5's transparent
// texels are (255, 0, 0, 0), stored non-premultiplied. Destinations are premultiplied.
static const int blurSelfTestType[BLUR_SELFTEST_CELLS] = {0, 1, 2, 0, 2, 0, 0, 0, 0, 0, 1, 2};
static const float blurSelfTestRadius[BLUR_SELFTEST_CELLS] = {3.0f, 3.0f, 3.0f, 6.0f, 3.0f, 3.0f, 100.0f, 512.0f, 8.0f, 3.0f, 3.0f, 40.0f};
// 0 both axes, 1 horizontal only, 2 vertical only (nvg::BlurDirection / NVGblurDirection).
static const int blurSelfTestDirection[BLUR_SELFTEST_CELLS] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 1};
#define BLUR_SELFTEST_VAR_X0 16
#define BLUR_SELFTEST_VAR_X1 56
#define BLUR_SELFTEST_LONG_SIZE 1024
#define BLUR_SELFTEST_LONG_DST 4
#define BLUR_SELFTEST_FLAT_R 200
#define BLUR_SELFTEST_FLAT_G 100
#define BLUR_SELFTEST_FLAT_B 50

// Fills a 64x64 RGBA source: invisibleRed = 0 for cells other than 5.
void blurSelfTestSource(unsigned char* rgba, int invisibleRed);
// Fills a BLUR_SELFTEST_LONG_SIZE^2 RGBA source with the opaque flat color of cell 7.
void blurSelfTestFlatSource(unsigned char* rgba);
// Fills a 64x64 RGBA source with cell 8's opaque vertical stripes: white where x % 16 < 8, black elsewhere.
void blurSelfTestStripes(unsigned char* rgba);

// Checks the read-back framebuffer (RGBA8, `width` pixels per row, rows top-down when topDown, else bottom-up).
// Returns 1 when every cell passes, else 0 with a description of the first failure in msg.
int blurSelfTestVerify(const unsigned char* rgba, int width, int height, int topDown, char* msg, int msgSize);

#ifdef __cplusplus
}
#endif
