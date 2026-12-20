#include "objects/msvcr80_sincos.h"

#include <cstring>
#include <vector>

#include "formats/image.h"
#include "objects/behaviour.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <utility>

namespace bloomoo::objects {

// the frame extra block, CAnimo::Load3 0x100a9e80 (RiKN): 4 bytes skipped, then angle, sx, sy
void frameExtraRikn(const std::vector<uint8_t>& extra, float& angle, float& sx, float& sy) {
    if (extra.size() < 16) return;
    std::memcpy(&angle, extra.data() + 4, 4);
    std::memcpy(&sx, extra.data() + 8, 4);
    std::memcpy(&sy, extra.data() + 12, 4);
}

// FUN_100b9960 (RiKN): the rotated corners' extent, one more on each side. a1, a2 are the 1 / scale
// of the caller; the cosines go by 8192.2, the sines by 8192
static void rotoExtent(float rad, float a1, float a2, int w, int h, int cx, int cy, int& minX, int& minY, int& maxX,
                       int& maxY) {
#ifdef __clang__
#pragma clang fp contract(off)
#endif
    const float s = x87::toFloat(msvcr80::sinEntry((double)rad, x87::nowMxcsr(), x87::nowCw())),
               c = x87::toFloat(msvcr80::cosEntry((double)rad, x87::nowMxcsr(), x87::nowCw()));
    const int s1 = (int)((double)s * (double)a1 * 8192.0);
    const int c1 = (int)((double)a1 * (double)c * 8192.2);
    const int s2 = (int)((double)s * (double)a2 * 8192.0);
    const int c2 = (int)((double)c * (double)a2 * 8192.2);
    const int x0 = -cx, y0 = -cy, x1 = w - cx, y1 = h - cy;
    auto px = [&](int x, int y) { return ((x * c1 - y * s2) >> 13); };
    auto py = [&](int x, int y) { return ((y * c2 + x * s1) >> 13); };
    minX = maxX = px(x0, y0);
    minY = maxY = py(x0, y0);
    auto add = [&](int x, int y) {
        int v = px(x, y);
        if (maxX < v) maxX = v;
        else if (v < minX) minX = v;
        v = py(x, y);
        if (maxY < v) maxY = v;
        else if (v < minY) minY = v;
    };
    add(x1, y1);
    add(x0, y1);
    add(x1, y0);
    minX--;
    minY--;
    maxX++;
    maxY++;
}

// CGraphicsObject::Rotozoomer 0x100b9bf0 (RiKN). the scale it works out from 2^18 stays 1 whatever it is
// asked, so it only ever turns. 16.13 fixed point, the source position cut to a short. x == w and y == h
// pass the range check (0x100b9ea9, 0x100b9eb6): x == w is the next row's first pixel, the last row's and
// y == h are past the frame. the alpha there is whatever follows a new[w * h] block (__decompresschar
// 0x10005650), the pixels what is left in __decompress's 0x10004f07 block of ten times the size. wine shows
// both nonzero for the game's frames, so that is the heap's: 0 here, strict stops. without an alpha channel
// what falls outside is black, with one it gets alpha 0 and its pixel stays as malloc left it (here 0)
formats::Bitmap rotozoomRikn(const formats::Bitmap& src, float degrees) {
#ifdef __clang__
#pragma clang fp contract(off)
#endif
    const float rad = (float)((double)-degrees * 3.141592653589793 / 180.0);
    const int w = src.w, h = src.h;
    const int cx = w / 2, cy = h / 2;
    const float s = x87::toFloat(msvcr80::sinEntry((double)rad, x87::nowMxcsr(), x87::nowCw())),
               c = x87::toFloat(msvcr80::cosEntry((double)rad, x87::nowMxcsr(), x87::nowCw()));
    const int rowX = (int)((double)s * 8192.0);
    const int colX = (int)((double)c * 8192.0);
    const int colY = (int)((double)s * 8192.0);
    const int rowY = (int)((double)c * 8192.0);
    const int orgX = (int)((double)cx * 8192.0);
    const int orgY = (int)((double)cy * 8192.0);
    int minX, minY, maxX, maxY;
    rotoExtent(rad, 1.0f, 1.0f, w, h, cx, cy, minX, minY, maxX, maxY);
    const int absX = std::abs(minX), absY = std::abs(minY);
    formats::Bitmap out;
    out.w = maxX - minX;
    out.h = maxY - minY;
    out.px.assign((size_t)out.w * out.h, 0);
    const bool alpha = !src.alpha.empty();
    if (alpha) out.alpha.assign(out.px.size(), 0);
    const int startX = -absX * colX, startY = -absX * colY;
    const size_t n = src.px.size();
    for (int y = 0; y < out.h; y++) {
        int sx = (y - absY) * rowX + startX + orgX;
        int sy = (y - absY) * rowY - startY + orgY;
        for (int x = 0; x < out.w; x++, sx += colX, sy -= colY) {
            const int ix = (short)(sx >> 13), iy = (short)(sy >> 13);
            if (ix < 0 || w < ix || iy < 0 || h < iy) continue;
            const size_t from = (size_t)iy * w + ix, to = (size_t)y * out.w + x;
            if (from >= n) {
                if (strictMode()) strictCrash("CGraphicsObject::Rotozoomer 0x100b9ecb (past the frame)");
                continue;
            }
            out.px[to] = src.px[from];
            if (alpha) out.alpha[to] = src.alpha[from];
        }
    }
    return out;
}

// CGraphicsObject::redraw 0x100be600 (RiKN), the part before the blit, for a frame not turned yet. false when
// it leaves the frame alone (angle 0 and both scales 1). Rotozoomer never scales, so what sx, sy do:
// - angle not 0, a scale not 1 (0x100be724): turned as usual, its size in +0x38, +0x3c, and Move
//   -(new - old) / 2 (0x100be86b), for this one draw: CAnimo6::redraw 0x100af360 puts the frame's position back
// - angle 0, a scale not 1 (0x100be7ea): Rotozoomer(0.0) makes a w + 2 by h + 2 copy, but its out size is
//   dropped, +0x38, +0x3c get w * sx, h * sy (ftol 0x1015b1c0), so the rows are cut at the wrong place. Move as above
// - angle not 0, both 1 (0x100be8d5): turned, no Move
// what a smaller size reads stays in the copy; past the copy is another heap block, 0 here, strict stops
bool turnFrameRikn(const formats::Bitmap& src, float angle, float sx, float sy, formats::Bitmap& out, int& moveX,
                   int& moveY) {
    const bool scaled = sx != 1.0f || sy != 1.0f;
    moveX = moveY = 0;
    if (angle == 0.0f && !scaled) return false;
    out = rotozoomRikn(src, angle);
    if (scaled && angle == 0.0f) {
        const int nw = (int)((double)src.w * (double)sx), nh = (int)((double)src.h * (double)sy);
        if (nw < 0 || nh < 0) {
            // the rect 0, 0, nw, nh gives __copy_bpp15_16 0x10001a2d a huge width
            if (strictMode()) strictCrash("CGraphicsObject::redraw 0x100be7ea (negative scale)");
            out.w = out.h = 0;
            return true;
        }
        const size_t have = out.px.size(), want = (size_t)nw * nh;
        if (want > have && strictMode()) strictCrash("CGraphicsObject::redraw 0x100be7ea (past the turned copy)");
        // the animo's stride stays the old w until its next Set, so the rows it can reach stay readable too
        const size_t room = std::max({have, want, (size_t)nh * src.w + nw});
        out.px.resize(room, 0);
        if (!out.alpha.empty()) out.alpha.resize(room, 0);
        out.w = nw;
        out.h = nh;
    }
    if (scaled) {
        moveX = -((out.w - src.w) / 2);
        moveY = -((out.h - src.h) / 2);
    }
    return true;
}

}
