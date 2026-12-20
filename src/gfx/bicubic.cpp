#include "gfx/bicubic.h"

#include <algorithm>
#include <cstddef>

namespace bloomoo::gfx {

// x87 at the crt's 53 bit precision: each expression in double, rounded to float where the dll
// stores it (FSTP float)
// (port-rikn, from the listing N 0x100bf2b0: t + 1, 1 - t, 2 - t, each square and each cube (square * value) go
// through float stack slots (FSTP float) before the sums; at t = 0 they are all exact, the weights 0, 1, 0, 0)
void bicubicWeights(float t, float w[4]) {
    const float a = (float)((double)t + 1.0), b = (float)(1.0 - (double)t), c = (float)(2.0 - (double)t);
    const float a2 = (float)((double)a * a), t2 = (float)((double)t * t), b2 = (float)((double)b * b),
                c2 = (float)((double)c * c);
    const float a3 = (float)((double)a2 * a), t3 = (float)((double)t2 * t), b3 = (float)((double)b2 * b),
                c3 = (float)((double)c2 * c);
    w[0] = (float)(((double)a * -6.0 - ((double)a3 * 0.75 + (double)a2 * -3.75)) - -3.0);
    w[1] = (float)(((double)t3 * 1.25 - (double)t2 * 2.25) + 1.0);
    w[2] = (float)(((double)b3 * 1.25 - (double)b2 * 2.25) + 1.0);
    w[3] = (float)(((double)c * -6.0 - ((double)c3 * 0.75 + (double)c2 * -3.75)) - -3.0);
}

void bicubicTap(const float w[4], const float* a, const float* b, const float* c, const float* d, float* out) {
    // the listing (N 0x100bf418.., W 0x100bf498..): the a and b products added first, then c's, then d's, each
    // FADDP in turn. the decompile prints the sum the other way round; addition and multiplication in one step
    // are commutative, so channel 0 (b * w1 loaded first) and 1..3 (a * w0 first) give the same bits
    for (int i = 0; i < 4; i++) {
        double s = (double)a[i] * w[0] + (double)b[i] * w[1];
        s = s + (double)c[i] * w[2];
        s = s + (double)d[i] * w[3];
        out[i] = (float)s;
    }
}

namespace {
int clampTo(int v, int n) { return v < 0 ? 0 : v >= n ? n - 1 : v; }
}

// the weights at t = 0 (FLDZ); per pixel (x, y): for the rows y - 1 .. y + 2 a tap over the
// columns x - 1 .. x + 2, then a tap over the four rows into the result; every index clamped to
// [0, w - 1] / [0, h - 1]. h below 1: the result as new[] gave it
std::vector<float> bicubicPass(int w, int h, const float* src) {
    std::vector<float> out((size_t)std::max(w * h * 4, 0));
    float wt[4];
    bicubicWeights(0.0f, wt);
    auto px = [&](int x, int y) { return src + ((size_t)clampTo(y, h) * (size_t)w + (size_t)clampTo(x, w)) * 4; };
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            float rows[4][4];
            for (int r = 0; r < 4; r++) {
                int yy = y - 1 + r;
                bicubicTap(wt, px(x - 1, yy), px(x, yy), px(x + 1, yy), px(x + 2, yy), rows[r]);
            }
            bicubicTap(wt, rows[0], rows[1], rows[2], rows[3], &out[((size_t)y * (size_t)w + (size_t)x) * 4]);
        }
    return out;
}

// the floats per pixel: bits 0..4 / 31.0, bits 5..10 / 63.0, bits 11..15 / 31.0, the alpha byte /
// 255.0 or 1.0 without alpha; bicubicPass; out565 new[](w * h * 2), outAlpha new[](w * h) with
// alpha; per pixel (_ftol2(c2 * 31.0) << 6 | _ftol2(c1 * 63.0)) << 5 | _ftol2(c0 * 31.0) as 16
// bits, no clamp (a channel past its field spills into the next one); the alpha FISTP with the
// rounding control set to chop (OR 0xc00) of c3 * 255.0, its low byte
void bicubic565(int w, int h, const uint16_t* px, const uint8_t* alpha, std::vector<uint16_t>& out565,
                std::vector<uint8_t>& outAlpha) {
    size_t n = (size_t)std::max(w * h, 0);
    std::vector<float> f(n * 4);
    for (size_t i = 0; i < n; i++) {
        uint16_t p = px[i];
        f[i * 4 + 0] = (float)((double)(p & 0x1f) / 31.0);
        f[i * 4 + 1] = (float)((double)(int)(int16_t)(((int16_t)p >> 5) & 0x3f) / 63.0);
        f[i * 4 + 2] = (float)((double)(p >> 11) / 31.0);
        f[i * 4 + 3] = alpha ? (float)((double)alpha[i] / 255.0) : 1.0f;
    }
    std::vector<uint16_t> o(n);
    std::vector<uint8_t> oa(alpha ? n : 0);
    std::vector<float> r = bicubicPass(w, h, f.data());
    auto ftol = [](double v) { return (uint16_t)(int64_t)v; };
    for (size_t i = 0; i < n; i++) {
        uint16_t v = ftol((double)r[i * 4 + 2] * 31.0);
        v = (uint16_t)(v << 6);
        v = (uint16_t)(v | ftol((double)r[i * 4 + 1] * 63.0));
        v = (uint16_t)(v << 5);
        v = (uint16_t)(v | ftol((double)r[i * 4 + 0] * 31.0));
        o[i] = v;
        if (alpha) oa[i] = (uint8_t)(int32_t)((double)r[i * 4 + 3] * 255.0);
    }
    out565 = std::move(o);
    if (alpha) outAlpha = std::move(oa);
}

size_t bicubicIndex(int w, int h, int x, int y) {
    x = x < 0 ? 0 : x >= w ? w - 1 : x;
    y = y < 0 ? 0 : y >= h ? h - 1 : y;
    return ((size_t)w * (size_t)y + (size_t)x) * 4;
}

void bicubicPixel565(int w, int h, const uint16_t* px, const uint8_t* alpha, int x, int y, float out[4]) {
    x = x < 0 ? 0 : x >= w ? w - 1 : x;
    y = y < 0 ? 0 : y >= h ? h - 1 : y;
    const size_t i = (size_t)w * (size_t)y + (size_t)x;
    const uint16_t p = px[i];
    out[0] = (float)((double)(p & 0x1f) / 31.0);
    out[1] = (float)((double)(int)(int16_t)(((int16_t)p >> 5) & 0x3f) / 63.0);
    out[2] = (float)((double)(p >> 11) / 31.0);
    out[3] = alpha ? (float)((double)alpha[i] / 255.0) : 1.0f;
}

void bicubicSample565(int w, int h, const uint16_t* px, const uint8_t* alpha, int x, int y, float tx, float ty,
                      uint16_t* out565, uint8_t* outAlpha) {
    float wx[4], wy[4], rows[4][4], c[4][4], r[4];
    bicubicWeights(tx, wx);
    for (int k = 0; k < 4; k++) {
        const int yy = y - 1 + k;
        // each row: x + 2, x + 1, x, x - 1 read in that order, the tap gets them as a .. d = x - 1 .. x + 2
        bicubicPixel565(w, h, px, alpha, x + 2, yy, c[3]);
        bicubicPixel565(w, h, px, alpha, x + 1, yy, c[2]);
        bicubicPixel565(w, h, px, alpha, x, yy, c[1]);
        bicubicPixel565(w, h, px, alpha, x - 1, yy, c[0]);
        bicubicTap(wx, c[0], c[1], c[2], c[3], rows[k]);
    }
    bicubicWeights(ty, wy);
    bicubicTap(wy, rows[0], rows[1], rows[2], rows[3], r);
    auto ftol = [](double v) { return (uint16_t)(int64_t)v; };
    const double red31 = 31.0 * (double)r[2];
    uint16_t v = ftol((double)r[2]);
    v = (uint16_t)(v << 6);
    v = (uint16_t)(v | ftol((double)r[1] * 63.0));
    v = (uint16_t)(v << 5);
    v = (uint16_t)(v | ftol(red31 * (double)r[0]));
    *out565 = v;
    if (alpha) *outAlpha = (uint8_t)(int32_t)((double)r[3] * 255.0);
}

}
