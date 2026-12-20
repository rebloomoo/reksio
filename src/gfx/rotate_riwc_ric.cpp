// riwc's CGraphRotateFilter vtable 0x24 (RiWC-Patched/BlooMooDLL.dll 0x10031d60, the REA listing 0x10031d60..0x10032169):
// STATICFILTER ACTION=ROTATE, which riwc's SAMOCHODZIK, NUREK and mamut scenes link (FROTATE^SETPROPERTY("ANGLE", ..),
// FROTATE^LINK). where it differs from rikn's / rikwa's (gfx/surface.cpp rotateFilter):
// - the angle is one fmul by the folded constant [0x10114db0] = -0.017453233333333335 (rikn: * -3.141582, then / 180)
// - fsin and fcos are the x87 instructions on that register, each fstp'd to a double (rikn: msvcr80's _CIsin / _CIcos)
// - the source row is (y * c + h / 2) + x0 * s, in that order (rikn adds x0 * s before h / 2)
// - no SMOOTH pass: riwc's rotate settings (0x100aa710) know only ANGLE and the kernel has no smoothing step
// the corners, the size, the column-major copy, the alpha tests and the move are rikn's
// ric's 0x1002d3f0 (RiC-Patched/PIKLIB8.dll, its REA listing 0x1002d3f0..0x1002d7fb) is the same code: 334
// instructions each, the same up to the addresses but for two vtable slots of CGraphicsObject, riwc's Size 0xcc and
// setSize 0xd0 where ric's table has them at 0xc8 and 0xcc; the angle constant is the same double (riwc [0x10114db0],
// ric [0x10109e48], both 952681a942df91bf by read_bytes) and both call MSVCRT.DLL's ftol import (riwc's jump 0x10100f1a,
// ric's 0x100f7d9a: xp msvcrt's _ftol, crt/msvcrt_xp.h, not msvcr80's _ftol2) and AlphaChannel. ric's own copy of this
// kernel (port-ric's rotateFilterRic) went at the dllports merge; it had the xp _ftol, which this one now takes
#include "crt/msvcrt_xp.h"
#include "engine/runners_riwc_ric.h"
#include "gfx/surface.h"
#include "objects/msvcr80_sincos.h"
#include "objects/x87_math.h"

#include <algorithm>
#include <cstdlib>

#ifdef __clang__
#pragma clang fp contract(off)
#endif

namespace bloomoo::gfx {

Rotated rotateFilterRiwcRic(const formats::Bitmap& src, double degrees) {
    using objects::x87::fadd;
    using objects::x87::fmul;
    using objects::x87::fsub;
    using riwc::crt::ftol;
    Rotated out;
    const int w = src.w, h = src.h;
    // fld [settings +0x10], fmul [0x10114db0]; fld st0, fsin, fstp; fcos, fstp
    const double r = fmul(degrees, -0.017453233333333335);
    const double s = objects::msvcr80::fstDouble(engine::fsinFcos(r, false));
    const double c = objects::msvcr80::fstDouble(engine::fsinFcos(r, true));
    // GetSize (vt 0xcc) and getCenterPoint (vt 0x54)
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
    // _ftol 0x10100f1a (msvcrt: chop, the low half of a qword fistp), then cdq / xor / sub
    const int t1 = std::abs(ftol(fsub(g, e))), t2 = std::abs(ftol(fsub(cc, a)));
    const int W = t2 > t1 ? t2 : t1;
    const int t3 = std::abs(ftol(fsub(hh, f))), t4 = std::abs(ftol(fsub(d, b)));
    const int H = t4 > t3 ? t4 : t3;
    const bool alpha = src.hasAlpha();
    out.bmp.w = W;
    out.bmp.h = H;
    out.bmp.px.assign((size_t)std::max(0, W) * (size_t)std::max(0, H), 0);
    if (alpha) out.bmp.alpha.assign(out.bmp.px.size(), 0);
    const int w2 = w / 2, h2 = h / 2, W2 = W / 2, H2 = H / 2;
    const double w2d = (double)w2, h2d = (double)h2;
    for (int ix = 0; ix < W; ix++) {
        const double x0 = (double)(ix - W2);
        // fmul st2 (c), fstp [esp+0x88]; fmul st2 (s) stays in the register
        const double cx0 = fmul(x0, c), sx0 = fmul(x0, s);
        for (int iy = 0; iy < H; iy++) {
            const double y = (double)(iy - H2);
            // fmul st5 (s), fsubr [cx0], fadd [w / 2], _ftol
            const int sx = ftol(fadd(fsub(cx0, fmul(y, s)), w2d));
            // fmul st3 (c), fadd st1 (h / 2), fadd st2 (x0 * s), _ftol
            const int sy = ftol(fadd(fadd(fmul(y, c), h2d), sx0));
            if (sx < 0 || sy < 0 || sx >= w || sy >= h) continue;
            const size_t si = (size_t)sy * w + sx;
            if (alpha && src.alpha[si] == 0) continue;
            const size_t di = (size_t)iy * W + ix;
            out.bmp.px[di] = src.px[si];
            if (alpha) out.bmp.alpha[di] = src.alpha[si];
        }
    }
    // SetSize (vt 0xd0) to W x H, then Move (vt 0x6c) by the first getCenterPoint minus the new half size
    out.moveX = cx - W2;
    out.moveY = cy - H2;
    return out;
}

}
