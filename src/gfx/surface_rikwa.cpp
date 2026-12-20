#include "gfx/surface.h"
#include "gfx/gobject_rikwa.h"


#include <cmath>

namespace bloomoo::gfx {

// __copy_alpha16 0x100b5090 of RiKWA's dll, the MMX loop: alpha below 8 leaves the pixel, from 0xf8
// on it copies, else each channel is ((src - dst) * alpha >> 8) + dst, the shift arithmetic and
// the word table of __initialize_mmx_array 0x100badf0 being alpha in all four words. no bias and
// no clamp: the sum can't leave the channel's range
//
// the multiplier comes from the table: __get_mmx_array 0x100bad80 at the start, then MOVD MM0,
// [table + a * 8] and PUNPCKLDQ (0x100b5244), PMULLW by it (0x100b52a0). every CGraphicsObject's
// initialize 0x100bd1f0 makes the table (__initialize_mmx_array 0x100badf0) and a blit has two
// objects, so it is there at every blend; the port has no such ctor on its surfaces and makes it
// at the first blend instead
uint16_t blendAlpha16Rikwa(uint16_t d, uint16_t s, uint8_t a) {
    if (a < 8) return d;
    if (a >= 0xf8) return s;
    // a table heapReset dropped (tests) is made again
    if (!heapLive(mmxArray())) {
        mmxArray() = nullptr;
        initializeMmxArray();
    }
    const std::vector<uint8_t>& t = mmxArray()->bytes;
    const int m = (int16_t)(t[(size_t)a * 8] | t[(size_t)a * 8 + 1] << 8);
    auto chan = [m](int dc, int sc) { return (int16_t)((int16_t)((sc - dc) * m) >> 8) + dc; };
    int b = chan(d & 0x1f, s & 0x1f);
    int g = chan((d >> 5) & 0x3f, (s >> 5) & 0x3f);
    int r = chan(d >> 11, s >> 11);
    return (uint16_t)(b | g << 5 | r << 11);
}

// CGraphicsObject::Scale 0x100bb8b0 of RiKWA's dll: at once and for good, nearest neighbour. the new
// size is ftol(w * sx), ftol(h * sy) on x87 doubles, and each pixel comes from ftol(y / sy),
// ftol(x / sx); the alpha the same way when there is one
void scaleNearest(formats::Bitmap& b, float sx, float sy) {
    int nw = (int)((double)b.w * (double)sx);
    int nh = (int)((double)b.h * (double)sy);
    std::vector<uint16_t> px((size_t)std::max(nw, 0) * std::max(nh, 0));
    std::vector<uint8_t> alpha(b.alpha.empty() ? 0 : px.size());
    for (int y = 0; y < nh; y++) {
        int fy = (int)((double)y / (double)sy);
        for (int x = 0; x < nw; x++) {
            int fx = (int)((double)x / (double)sx);
            size_t from = (size_t)b.w * fy + fx;
            size_t to = (size_t)nw * y + x;
            px[to] = b.px[from];
            if (!alpha.empty()) alpha[to] = b.alpha[from];
        }
    }
    b.w = nw;
    b.h = nh;
    b.px = std::move(px);
    b.alpha = std::move(alpha);
}

}

#include "gfx/surface_blit.inl"

namespace bloomoo::gfx {

void blitRikwa(Surface& dst, const formats::Bitmap& src, int dx, int dy, uint8_t opacity, const Rect* clip) {
    blitWith<blendAlpha16Rikwa>(dst, src, dx, dy, opacity, clip);
}

}
