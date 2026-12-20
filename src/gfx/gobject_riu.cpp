// riu's CGraphicsObject functions on the memory model (gobject_riu.h)
#include "gfx/gobject_riu.h"

#include "gfx/kernels_riu.h"
#include "objects/behaviour.h"

#include <vector>

namespace bloomoo::gfx {

namespace {

int64_t pixelAt(const GraphicsObject& g, int32_t x, int32_t y) {
    return (int64_t)(int32_t)((uint32_t)g.pitch * (uint32_t)y + (uint32_t)x) * 2;
}

}

void putPixel15Riu(GraphicsObject& g, int32_t x, int32_t y, int16_t c, int32_t a) {
    const int32_t v = c;
    const uint32_t r = (uint32_t)(((v >> 10 & 0x1f) * a) >> 8) & 0x1f;
    const uint32_t gr = (uint32_t)(((v >> 5 & 0x1f) * a) >> 8) & 0x1f;
    const uint32_t b = (((uint32_t)v & 0x1f) * (uint32_t)a >> 8) & 0x1f;
    heapWr16(g.data, pixelAt(g, x, y), (uint16_t)(((r << 5 | gr) << 5) | b), "CGraphicsObject::putPixel15 0x10024f10");
}

void putPixel16Riu(GraphicsObject& g, int32_t x, int32_t y, int16_t c, int32_t a) {
    const int32_t v = c;
    const uint32_t gr = (uint32_t)(((v >> 5 & 0x3f) * a) >> 8) & 0x3f;
    const uint32_t r = (uint32_t)(((v >> 0xb & 0x1f) * a) >> 8);
    const uint32_t b = (((uint32_t)v & 0x1f) * (uint32_t)a >> 8) & 0x1f;
    heapWr16(g.data, pixelAt(g, x, y), (uint16_t)(((gr | r << 6) << 5) | b), "CGraphicsObject::putPixel16 0x10024f80");
}

void putPixelRiu(GraphicsObject& g, int32_t x, int32_t y, int16_t c, int32_t a) {
    if (g.bpp == 15) putPixel15Riu(g, x, y, c, a);
    else if (g.bpp == 16) putPixel16Riu(g, x, y, c, a);
}

void scale2xRiu(GraphicsObject& g) {
    const char* fn = "CGraphicsObject::Scale2x 0x100262e0 (outside a block)";
    const int32_t nh = g.h / 2, nw = g.w / 2;
    HeapPtr px = heapNew((uint32_t)((uint32_t)nh * (uint32_t)nw * 2u), fn);
    // made and dropped: the pointer is not kept anywhere
    if (g.alpha) heapNew((uint32_t)((uint32_t)nh * (uint32_t)nw), fn);
    if (nw <= 0 || nh <= 0) {
        // the do-while loops count from nh and nw: 0 or below runs near 2^32 times
        if (objects::strictMode()) objects::strictCrash("CGraphicsObject::Scale2x 0x100262e0 (a loop count of 0)");
    } else {
        int64_t si = 0, di = 0;
        for (int32_t r = 0; r < nh; r++) {
            for (int32_t c = 0; c < nw; c++) {
                heapWr16(px, di, heapRd16(g.data, si, fn), fn);
                si += 4;
                di += 2;
            }
            si += (int64_t)nw * 4;
        }
    }
    // the old pixels are let go, not deleted; the alpha stays
    g.w = nw;
    g.h = nh;
    g.data = px;
}

int pixelSizeRiu(int bpp) {
    switch (bpp) {
    case 8: return 1;
    case 15:
    case 16: return 2;
    case 24: return 3;
    default: return 0;
    }
}

int32_t dataSizeRiu(int32_t w, int32_t h, int bpp) {
    return (int32_t)((uint32_t)pixelSizeRiu(bpp) * (uint32_t)w * (uint32_t)h);
}

namespace {

const char* const kConv = "CGraphicsObject::__convert_bpp 0x10020d00 (outside a block)";

// a do-while over n: 0 or below runs near 2^32 times
bool countGuard(int64_t n, const char* fn) {
    if (n > 0) return true;
    if (objects::strictMode()) objects::strictCrash(fn);
    return false;
}

// the three bytes of a 24 bit pixel (the dword read's fourth byte is masked away by every user)
uint32_t rd24(HeapPtr p, int64_t off) {
    return (uint32_t)heapRd8(p, off, kConv) | (uint32_t)heapRd8(p, off + 1, kConv) << 8 |
           (uint32_t)heapRd8(p, off + 2, kConv) << 16;
}

// _convert24to15 0x10017120 / _convert24to16 0x10017210
void conv24(HeapPtr src, HeapPtr dst, int32_t n, bool to16) {
    if (!countGuard(n, "CGraphicsObject::_convert24to15 / 16 (a count of 0)")) return;
    for (int32_t i = 0; i < n; i++) {
        const uint32_t p = rd24(src, (int64_t)i * 3);
        const uint16_t v = to16 ? (uint16_t)(((p >> 8) & 0xf800) | ((p & 0xfc00) >> 5) | ((p & 0xf8) >> 3))
                                : (uint16_t)(((p & 0xf80000) >> 9) | ((p & 0xf800) >> 6) | ((p & 0xf8) >> 3));
        heapWr16(dst, (int64_t)i * 2, v, kConv);
    }
}

// _convert15to16 0x10017350 / _convert16to15 0x10017400: (w * h) >> 1 dword pairs in place
void convPairs(HeapPtr p, int32_t w, int32_t h, bool to16) {
    const uint32_t n = (uint32_t)((uint32_t)h * (uint32_t)w) >> 1;
    if (!countGuard(n, "CGraphicsObject::_convert15to16 / _convert16to15 (a count of 0)")) return;
    for (uint32_t i = 0; i < n; i++) {
        const int64_t o = (int64_t)i * 4;
        const uint32_t v = (uint32_t)heapRd16(p, o, kConv) | (uint32_t)heapRd16(p, o + 2, kConv) << 16;
        const uint32_t r = to16 ? ((v & 0x1f001f) | (v & 0xffc0ffc0) << 1) : ((v & 0x1f001f) | (v & 0xffc0ffc0) >> 1);
        heapWr16(p, o, (uint16_t)r, kConv);
        heapWr16(p, o + 2, (uint16_t)(r >> 16), kConv);
    }
}

// _convert15to24 0x100172f0 / _convert16to24 0x100173a0: stosb of al after each and / shl of ax
void conv24out(HeapPtr src, HeapPtr dst, int32_t n, bool from16) {
    if (!countGuard(n, "CGraphicsObject::_convert15to24 / _convert16to24 (a LOOP count of 0)")) return;
    for (int32_t i = 0; i < n; i++) {
        const uint16_t p = heapRd16(src, (int64_t)i * 2, kConv);
        const uint8_t b = (uint8_t)((p & 0x1f) << 3);
        const uint8_t g = from16 ? (uint8_t)((uint16_t)(p & 0x7e0) << 2) : (uint8_t)((uint16_t)(p & 0x3e0) << 3);
        const uint8_t r = from16 ? (uint8_t)((uint16_t)(p & 0xf80) << 3) : (uint8_t)((uint16_t)(p & 0x7c0) << 3);
        heapWr8(dst, (int64_t)i * 3, b, kConv);
        heapWr8(dst, (int64_t)i * 3 + 1, g, kConv);
        heapWr8(dst, (int64_t)i * 3 + 2, r, kConv);
    }
}

// _convert32to15 / _convert32to16 through the vector kernels: pixels and alpha block read out, written back
void conv32(HeapPtr src, HeapPtr alpha, HeapPtr dst, int32_t w, int32_t h, bool to16) {
    const int32_t n = (int32_t)((uint32_t)w * (uint32_t)h);
    std::vector<uint32_t> in(n > 0 ? (size_t)n : 0);
    for (size_t i = 0; i < in.size(); i++)
        in[i] = (uint32_t)heapRd16(src, (int64_t)i * 4, kConv) |
                (uint32_t)heapRd16(src, (int64_t)i * 4 + 2, kConv) << 16;
    std::vector<uint8_t> a = alpha ? alpha->bytes : std::vector<uint8_t>{};
    std::vector<uint16_t> out;
    if (to16) kernels::convert32to16Riu(in, w, h, a, out);
    else kernels::convert32to15Riu(in, w, h, a, out);
    if (alpha) alpha->bytes = a;
    for (size_t i = 0; i < out.size(); i++) heapWr16(dst, (int64_t)i * 2, out[i], kConv);
}

}

bool convertBppRiu(HeapPtr& data, HeapPtr& alpha, int32_t w, int32_t h, int from, int to, HeapPtr* palette,
                   bool freeOld) {
    const int32_t n = (int32_t)((uint32_t)w * (uint32_t)h);
    HeapPtr old = data;
    HeapPtr made = nullptr;
    const int code = kernels::getConvertCodeRiu(from, to);
    switch (code) {
    case 0:
        return false;
    case 1: {
        made = heapNew(dataSizeRiu(w, h, 8), kConv);
        HeapPtr tmp = heapNew(dataSizeRiu(w, h, 15), kConv);
        conv24(data, tmp, n, false);
        if (palette) *palette = nullptr;
        heapDelete(tmp, kConv);
        break;
    }
    case 2:
    case 5:
        convPairs(data, w, h, code == 2);
        return true;
    case 3:
    case 6:
        made = heapNew((int32_t)((uint32_t)n * 3u), kConv);
        conv24out(data, made, n, code == 6);
        break;
    case 9:
    case 10:
        made = heapNew(dataSizeRiu(w, h, code == 9 ? 15 : 16), kConv);
        conv24(data, made, n, code == 10);
        break;
    case 12:
    case 13:
        alpha = heapNew(n, kConv);
        made = heapNew(dataSizeRiu(w, h, code == 12 ? 15 : 16), kConv);
        conv32(data, alpha, made, w, h, code == 13);
        break;
    default:
        return true;
    }
    data = made;
    if (freeOld) heapDelete(old, kConv);
    return true;
}

}
