#pragma once
// the 565 bicubic helper and the float bicubic pass it calls. N and W the same code (masked).
// unreachable in RiKN/RiKwA: 0x100c0100 has no reference at all (not exported, no code or data
// xref), the others are called only from it and from each other (Difference 8F)
#include <cstdint>
#include <vector>

namespace bloomoo::gfx {

// N 0x100bf2b0 / W 0x100bf330: the four bicubic weights at t (floats)
void bicubicWeights(float t, float w[4]);
// N 0x100bf410 / W 0x100bf490: out[c] = ((a[c] * w0 + b[c] * w1) + c[c] * w2) + d[c] * w3 per channel (the
// listing's FADDP order)
void bicubicTap(const float w[4], const float* a, const float* b, const float* c, const float* d, float* out);
// N 0x100bf530 / W 0x100bf5b0: a w * h RGBA float image (16 bytes a pixel) through the 4 x 4
// taps at t = 0, the indices clamped to the image: a new w * h image
std::vector<float> bicubicPass(int w, int h, const float* src);
// N 0x100c0100 / W 0x100c0180: f(w, h, pixels565, alpha, &out565, &outAlpha); alpha null: no alpha
// out (outAlpha untouched)
void bicubic565(int w, int h, const uint16_t* px, const uint8_t* alpha, std::vector<uint16_t>& out565,
                std::vector<uint8_t>& outAlpha);

// port-rikn, three more of the family, from the listings (W 0x100bf550 / 0x100bfc00 / 0x100bfcf0, the rikwa
// ledger's seeded session) and the N decompiles; no reference in either dll (seeded gap code, dead):
// N 0x100bf4d0 / W 0x100bf550: the float index of pixel (x, y) of a w x h RGBA float image, x and y clamped to
// [0, w - 1] / [0, h - 1] (y below 0: row 0): (w * y + x) * 4
size_t bicubicIndex(int w, int h, int x, int y);
// N 0x100bfb80 / W 0x100bfc00: pixel (x, y) clamped, its 565 bits as floats (bits 0..4 / 31.0, the signed
// short >> 5 & 0x3f / 63.0, bits 11..15 / 31.0) and the alpha byte / 255.0 or, without alpha, 1.0
void bicubicPixel565(int w, int h, const uint16_t* px, const uint8_t* alpha, int x, int y, float out[4]);
// N 0x100bfc70 / W 0x100bfcf0: one pixel at (x, y) with the weights at tx (columns x - 1 .. x + 2) and ty
// (rows y - 1 .. y + 2). the 565 out: _ftol2(c2) << 6 | _ftol2(c1 * 63.0), << 5 | _ftol2(c2 * 31.0 * c0): the
// first _ftol2 takes c2 before its multiply and the 31.0 product stays on the stack for the last (the
// listing's FXCH), so red is c2 unscaled and blue c2 * 31 * c0. with alpha: (c3 * 255.0) chopped, its low byte
void bicubicSample565(int w, int h, const uint16_t* px, const uint8_t* alpha, int x, int y, float tx, float ty,
                      uint16_t* out565, uint8_t* outAlpha);

}
