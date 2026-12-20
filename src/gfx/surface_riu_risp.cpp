// riu's blit: what CGraphicsObject::Redraw 0x10025220 of PIKLIB71.dll (RiU-piklib71) picks for a 16 bit picture
// (decompiles read with rea ghidra, job server u7). there is no copyToCanvas and no target alpha test:
//   +0xe0 opacity 0xff: __copy 0x10020fd0 (-> __copy_bpp15_16 0x10020610, a plain copy) without a source alpha
//     (+0x9c 0), else __copy_alpha 0x100219f0 -> __copy_alpha16 0x10021630 (riwc's pixel step: green 0x7e0 >> 6,
//     red 0xf700 >> 0xb, written back & 0x1f << 6 and & 0x1e << 0xb), or __copy_alpha_as_mask 0x10021880 with
//     +0xa4 set (objects/image.cpp's, as rikn's)
//   any other opacity: __copy_blend 0x100222e0 -> __copy_blend16 0x100220d0 without a source alpha,
//     __copy_alpha_blend16 0x10021e80 with one (riwc's, same-layout)
// a target's alpha is never written (riwc's copyToCanvas sets it to 0xff or adds the alphas)
#include "engine/game_riwc.h"
#include "formats/image.h"
#include "gfx/surface.h"
#include "objects/behaviour.h"
#include "objects/msvcr80_sincos.h"
#include "objects/x87_math.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace bloomoo::gfx {

void blitRiu(Surface& dst, const formats::Bitmap& src, int dx, int dy, uint8_t opacity, const Rect* clip) {
    if (src.px.empty()) return;
    Rect area{0, 0, src.w, src.h};
    if (clip && !clip->empty()) area = area.intersect(*clip);
    Rect onDst{dx + area.x0, dy + area.y0, dx + area.x1, dy + area.y1};
    onDst = onDst.intersect(Rect{0, 0, dst.w, dst.h});
    if (onDst.empty()) return;
    const bool alpha = src.hasAlpha();
    for (int y = onDst.y0; y < onDst.y1; y++) {
        const int sy = y - dy;
        const uint16_t* sp = &src.px[(size_t)sy * src.w];
        const uint8_t* ap = alpha ? &src.alpha[(size_t)sy * src.w] : nullptr;
        uint16_t* dp = &dst.px[(size_t)y * dst.w];
        if (opacity == 0xff && !alpha) {
            std::memcpy(dp + onDst.x0, sp + (onDst.x0 - dx), (size_t)(onDst.x1 - onDst.x0) * 2);
            continue;
        }
        for (int x = onDst.x0; x < onDst.x1; x++) {
            const int sx = x - dx;
            if (opacity == 0xff) dp[x] = blendAlpha16Riwc(dp[x], sp[sx], ap[sx]);
            else if (!alpha) dp[x] = blendOpacity16Riwc(dp[x], sp[sx], opacity);
            else dp[x] = blendOpacity16Riwc(dp[x], sp[sx], (uint8_t)(((unsigned)ap[sx] * opacity) >> 8));
        }
    }
}

// riu's ROTATE static filter kernel (CGraphStaticFilter vt 0x20 0x10026b70, listing; the other games' is
// rotateFilter in gfx/surface.cpp). against them: the angle times the one double -0.017453233333333335
// (0x100b4c10), the x87's own fsin / fcos of it (no crt call), each stored as a double; the source row is
// (y c + h / 2) + x s, in that order; no SMOOTH pass. the pixel block is new'd only when the source has an alpha
// (+0x9c) and is cleared by rep stosd all the same: no alpha and a size above 0 writes through null
Rotated rotateFilterRiu(const formats::Bitmap& src, double degrees, int) {
#ifdef __clang__
#pragma clang fp contract(off)
#endif
    using objects::x87::fadd;
    using objects::x87::fmul;
    using objects::x87::fsub;
    Rotated out;
    const int w = src.w, h = src.h;
    const double r = fmul(degrees, -0.017453233333333335);
    objects::x87::DD sd, cd;
    objects::msvcr80::x87SinCos(r, sd, cd);
    const double s = objects::msvcr80::fstDouble(sd), c = objects::msvcr80::fstDouble(cd);
    // GetCenterPoint (vt 0x24, 0x100263f0): Size / 2
    const int cx = w / 2, cy = h / 2;
    const double ncx = (double)-cx, ncy = (double)-cy;
    const double x1 = (double)(w - cx), y1 = (double)(h - cy);
    const double ncxc = fmul(ncx, c), ncys = fmul(ncy, s), ncyc = fmul(ncy, c), ncxs = fmul(ncx, s);
    const double a = fsub(ncxc, ncys);
    const double b = fadd(ncxs, ncyc);
    const double x1c = fmul(x1, c), y1s = fmul(y1, s), y1c = fmul(y1, c), x1s = fmul(x1, s);
    const double cc = fsub(x1c, y1s);
    const double d = fadd(x1s, y1c);
    const double e = fsub(x1c, ncys);
    const double f = fadd(x1s, ncyc);
    const double g = fsub(ncxc, y1s);
    const double hh = fadd(y1c, ncxs);
    // _ftol 0x100a7db0 of each difference, the larger magnitude of each pair
    const int t1 = std::abs((int)fsub(g, e)), t2 = std::abs((int)fsub(cc, a));
    const int W = t2 > t1 ? t2 : t1;
    const int t3 = std::abs((int)fsub(hh, f)), t4 = std::abs((int)fsub(d, b));
    const int H = t4 > t3 ? t4 : t3;
    const bool alpha = src.hasAlpha();
    if (!alpha && (long)W * H > 0 && objects::strictMode())
        objects::strictCrash("ROTATE filter 0x10026b70 (rep stosd into the pixel block new'd only with an alpha)");
    out.bmp.w = W;
    out.bmp.h = H;
    out.bmp.px.assign((size_t)W * (size_t)H, 0);
    // the new alpha block, zeros where nothing is written, set by AlphaChannel 0x10025770
    if (alpha) out.bmp.alpha.assign(out.bmp.px.size(), 0);
    const int w2 = w / 2, h2 = h / 2, W2 = W / 2, H2 = H / 2;
    // column by column, top to bottom
    for (int ix = 0; ix < W; ix++) {
        const double x0 = (double)(ix - W2);
        const double cx0 = fmul(x0, c), sx0 = fmul(x0, s);
        for (int iy = 0; iy < H; iy++) {
            const double y = (double)(iy - H2);
            const int sx = (int)fadd(fsub(cx0, fmul(y, s)), (double)w2);
            const int sy = (int)fadd(fadd(fmul(y, c), (double)h2), sx0);
            if (sx < 0 || sy < 0 || sx >= w || sy >= h) continue;
            const size_t si = (size_t)sy * w + sx;
            if (alpha && src.alpha[si] == 0) continue;
            const size_t di = (size_t)iy * W + ix;
            out.bmp.px[di] = src.px[si];
            if (alpha) out.bmp.alpha[di] = src.alpha[si];
        }
    }
    // SetSize (vt 0x74) to W x H, then Move (vt 0x3c) by the old centre less the new half size
    out.moveX = cx - W2;
    out.moveY = cy - H2;
    return out;
}

}  // namespace bloomoo::gfx
