#include "blur_selftest.h"
#include "nanovg_blur.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

void blurSelfTestSource(unsigned char* rgba, int invisibleRed)
{
    int x, y;
    for (y = 0; y < BLUR_SELFTEST_SIZE; ++y) {
        for (x = 0; x < BLUR_SELFTEST_SIZE; ++x) {
            unsigned char* p = &rgba[(y * BLUR_SELFTEST_SIZE + x) * 4];
            const int inside = x < BLUR_SELFTEST_SIZE / 2 && y < BLUR_SELFTEST_SIZE / 2;
            p[0] = (unsigned char)(inside || invisibleRed ? 255 : 0);
            p[1] = p[2] = p[3] = (unsigned char)(inside ? 255 : 0);
        }
    }
}

typedef struct Frame {
    const unsigned char* rgba;
    int width, height, topDown;
} Frame;

void blurSelfTestFlatSource(unsigned char* rgba)
{
    int i;
    for (i = 0; i < BLUR_SELFTEST_LONG_SIZE * BLUR_SELFTEST_LONG_SIZE; ++i) {
        rgba[i * 4 + 0] = BLUR_SELFTEST_FLAT_R;
        rgba[i * 4 + 1] = BLUR_SELFTEST_FLAT_G;
        rgba[i * 4 + 2] = BLUR_SELFTEST_FLAT_B;
        rgba[i * 4 + 3] = 255;
    }
}

void blurSelfTestStripes(unsigned char* rgba)
{
    int i;
    for (i = 0; i < BLUR_SELFTEST_SIZE * BLUR_SELFTEST_SIZE; ++i) {
        const unsigned char v = (unsigned char)((i % BLUR_SELFTEST_SIZE) % 16 < 8 ? 255 : 0);
        rgba[i * 4 + 0] = rgba[i * 4 + 1] = rgba[i * 4 + 2] = v;
        rgba[i * 4 + 3] = 255;
    }
}

// Cell 8's stripes at column x blurred by a Gaussian of standard deviation sigma, edges clamped.
static double stripesBlurred(int x, double sigma)
{
    double sum = 0.0, wsum = 0.0;
    int i;
    if (sigma <= 0.0) return x % 16 < 8 ? 255.0 : 0.0;
    for (i = x - (int)ceil(5.0 * sigma); i <= x + (int)ceil(5.0 * sigma); ++i) {
        const int c = i < 0 ? 0 : (i >= BLUR_SELFTEST_SIZE ? BLUR_SELFTEST_SIZE - 1 : i);
        const double w = exp(-(double)(i - x) * (i - x) / (2.0 * sigma * sigma));
        sum += w * (c % 16 < 8 ? 255.0 : 0.0);
        wsum += w;
    }
    return sum / wsum;
}

static int px(const Frame* f, int x, int y, int c)
{
    const int row = f->topDown ? y : f->height - 1 - y;
    if (x < 0 || y < 0 || x >= f->width || y >= f->height) return -1;
    return f->rgba[((size_t)row * f->width + x) * 4 + c];
}

// Standard deviation of the derivative of a profile that falls from white to black (the 1D kernel), with the
// 1/12 texel^2 of the pixel-difference sampling removed. *sum receives the total fall.
static double profileSigma(const int* v, int n, double* sum)
{
    double s = 0.0, m = 0.0, var = 0.0;
    int i;
    for (i = 0; i + 1 < n; ++i) {
        const double d = v[i] - v[i + 1];
        s += d;
        m += d * (i + 0.5);
    }
    *sum = s;
    if (s <= 0.0) return 0.0;
    m /= s;
    for (i = 0; i + 1 < n; ++i) {
        const double d = v[i] - v[i + 1];
        var += d * (i + 0.5 - m) * (i + 0.5 - m);
    }
    var = var / s - 1.0 / 12.0;
    return var > 0.0 ? sqrt(var) : 0.0;
}

static int checkProfile(const int* v, int n, double expected, int cell, const char* axis, char* msg, int msgSize)
{
    double sum, sigma;
    int i;
    for (i = 0; i + 1 < n; ++i) {
        if (v[i + 1] > v[i] + 2) {
            snprintf(msg, msgSize, "cell %d %s profile rises at %d (%d -> %d)", cell, axis, i, v[i], v[i + 1]);
            return 0;
        }
    }
    sigma = profileSigma(v, n, &sum);
    if (fabs(sum - 255.0) > 6.0) {
        snprintf(msg, msgSize, "cell %d %s profile falls by %.1f, expected 255", cell, axis, sum);
        return 0;
    }
    if (fabs(sigma - expected) > 0.1 * expected) {
        snprintf(msg, msgSize, "cell %d %s sigma %.3f, expected %.3f", cell, axis, sigma, expected);
        return 0;
    }
    return 1;
}

int blurSelfTestVerify(const unsigned char* rgba, int width, int height, int topDown, char* msg, int msgSize)
{
    Frame f;
    int k, x, y;
    f.rgba = rgba;
    f.width = width;
    f.height = height;
    f.topDown = topDown;
    if (width < BLUR_SELFTEST_WIDTH || height < BLUR_SELFTEST_HEIGHT) {
        snprintf(msg, msgSize, "framebuffer %dx%d smaller than the %dx%d test scene", width, height, BLUR_SELFTEST_WIDTH, BLUR_SELFTEST_HEIGHT);
        return 0;
    }
    for (k = 0; k < BLUR_SELFTEST_CELLS; ++k) {
        const int ox = BLUR_SELFTEST_X(k), oy = BLUR_SELFTEST_Y;
        const int size = k == 3 ? BLUR_SELFTEST_SIZE / 2 : BLUR_SELFTEST_SIZE;
        int row[BLUR_SELFTEST_SIZE], col[BLUR_SELFTEST_SIZE];
        if (k == 8) {
            // Each column must lie between the two blur levels the amount blends there (Gaussians of the level
            // sigmas, computed here), so amount 0 is the sharp source and amount 1 the full blur.
            const double radius = blurSelfTestRadius[8];
            const int n = nvg__blurVarLevels((float)radius, (float)radius);
            for (x = 0; x < size; ++x) {
                const double a = (x + 0.5 - BLUR_SELFTEST_VAR_X0) / (double)(BLUR_SELFTEST_VAR_X1 - BLUR_SELFTEST_VAR_X0);
                const float pos = nvg__blurVarPosition((float)a, n);
                const int lo = (int)floor(pos), hi = lo < n ? lo + 1 : n;
                const double vlo = stripesBlurred(x, lo == 0 ? 0.0 : ldexp(radius, lo - n));
                const double vhi = stripesBlurred(x, ldexp(radius, hi - n));
                const double tol = lo == hi || pos == lo ? 5.0 : 8.0, mn = vlo < vhi ? vlo : vhi, mx = vlo < vhi ? vhi : vlo;
                for (y = 0; y < size; ++y) {
                    const int v = px(&f, ox + x, oy + y, 0);
                    if (v < (pos == lo ? vlo : mn) - tol || v > (pos == lo ? vlo : mx) + tol || abs(v - px(&f, ox + x, oy + y, 2)) > 2) {
                        snprintf(msg, msgSize, "cell 8 variable blur at (%d,%d): %d, expected %.0f..%.0f (amount %.2f)", x, y, v, pos == lo ? vlo : mn, pos == lo ? vlo : mx, a);
                        return 0;
                    }
                }
            }
            continue;
        }
        if (k == 7) {
            static const int flat[3] = {BLUR_SELFTEST_FLAT_R, BLUR_SELFTEST_FLAT_G, BLUR_SELFTEST_FLAT_B};
            int c;
            for (y = 0; y < size; ++y) {
                for (x = 0; x < size; ++x) {
                    for (c = 0; c < 3; ++c) {
                        const int v = px(&f, ox + x, oy + y, c);
                        if (abs(v - flat[c]) > 4) {
                            snprintf(msg, msgSize, "cell 7 long chain at (%d,%d) channel %d: %d, expected %d", x, y, c, v, flat[c]);
                            return 0;
                        }
                    }
                }
            }
            continue;
        }
        if (k == 6) {
            // radius 100 on 64 px with clamped edges: v(x, y) ~ 255 * P(x) * P(y), P falling from ~0.63 to ~0.38
            // across the cell, so the corners read about 100 and 36 and the center about 64.
            const int c = px(&f, ox + 32, oy + 32, 0);
            if (c < 50 || c > 78) {
                snprintf(msg, msgSize, "cell 6 center %d, expected about 64", c);
                return 0;
            }
            for (y = 0; y < size; ++y) {
                for (x = 0; x < size; ++x) {
                    const int v = px(&f, ox + x, oy + y, 0);
                    if (v < 24 || v > 116 || (x > 0 && v > px(&f, ox + x - 1, oy + y, 0) + 2) || (y > 0 && v > px(&f, ox + x, oy + y - 1, 0) + 2)) {
                        snprintf(msg, msgSize, "cell 6 not a smooth wide blur at (%d,%d): %d", x, y, v);
                        return 0;
                    }
                }
            }
            continue;
        }
        if (blurSelfTestDirection[k] != 0) {
            // Along the blurred axis every line is the same falling profile (that of the 32-wide white run);
            // across it the quadrant edge stays a sharp step at 32.
            const int horiz = blurSelfTestDirection[k] == 1;
            int i, j;
            for (i = 0; i < size; ++i) {
                const int edge = horiz ? px(&f, ox + i, oy + 31, 0) : px(&f, ox + 31, oy + i, 0);
                for (j = 0; j < size; ++j) {
                    const int v = horiz ? px(&f, ox + i, oy + j, 0) : px(&f, ox + j, oy + i, 0);
                    if (j < 32 ? abs(v - edge) > 3 : v > 2) {
                        snprintf(msg, msgSize, "cell %d not sharp across the blur at (%d,%d): %d", k, horiz ? i : j, horiz ? j : i, v);
                        return 0;
                    }
                }
            }
            for (i = 0; i < size; ++i) row[i] = horiz ? px(&f, ox + i, oy + size / 4, 0) : px(&f, ox + size / 4, oy + i, 0);
            if (blurSelfTestRadius[k] <= 8.0f) {
                if (!checkProfile(row, size, blurSelfTestRadius[k], k, horiz ? "horizontal" : "vertical", msg, msgSize)) return 0;
            } else {
                for (i = 0; i + 1 < size; ++i) {
                    if (row[i + 1] > row[i] + 2 || row[0] > 200 || row[size - 1] < 30) {
                        snprintf(msg, msgSize, "cell %d not a smooth wide blur at %d: %d -> %d", k, i, row[i], row[i + 1]);
                        return 0;
                    }
                }
            }
            continue;
        }
        for (x = 0; x < size; ++x) row[x] = px(&f, ox + x, oy + size / 4, 0);
        for (y = 0; y < size; ++y) col[y] = px(&f, ox + size / 4, oy + y, 0);
        if (!checkProfile(row, size, 3.0, k, "horizontal", msg, msgSize)) return 0;
        if (!checkProfile(col, size, 3.0, k, "vertical", msg, msgSize)) return 0;
        if (k == 5) {
            for (y = 0; y < size; ++y) {
                for (x = 0; x < size; ++x) {
                    const int r = px(&f, ox + x, oy + y, 0), g = px(&f, ox + x, oy + y, 1);
                    if (abs(r - g) > 3) {
                        snprintf(msg, msgSize, "cell 5 red bleeds from transparent texels at (%d,%d): r %d g %d", x, y, r, g);
                        return 0;
                    }
                }
            }
        }
    }
    snprintf(msg, msgSize, "all %d cells pass", BLUR_SELFTEST_CELLS);
    return 1;
}
