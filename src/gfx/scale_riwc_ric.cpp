// CGraphicsObject::Scale of riwc and ric (riwc's BlooMooDLL.dll and ric's PIKLIB8.dll, read with rea ghidra), what
// the canvas and observer SAVE handlers of both scale with (objects/savescale_riwc_ric.cpp)
#include "engine/game_riwc.h"
#include "formats/image.h"
#include "objects/behaviour.h"
#include "crt/msvcrt_xp.h"

#include <cstddef>
#include <vector>

namespace bloomoo::gfx {

// Scale(double sx, double sy) riwc 0x10030520 / ric 0x1002bd30 (the same code once the addresses are masked): every ftol is the dll's _ftol thunk 0x10100f1a, xp msvcrt's
// _ftol (riwc::crt::ftol: the low dword of the int64 truncation, not msvcr80's 0x80000000 out of range).
// nw = ftol(fild w * sx), nh = ftol(fild h * sy) (x87, the
// 53 bit precision control msvcrt leaves: the same as doubles), new pixels nw * nh, new alpha nw * nh
// only when there is an alpha plane. row y reads source row ftol(y / sy), column x source column
// ftol(x / sx) (sx loaded once, fdiv st0, st1), the pixel and, with alpha, the alpha byte at
// +0x38 * row + col. the pixel row pointer moves on by nw, the alpha row pointer by nh (0x10030638
// add edx, ebp, ebp = nh), so alpha row y starts at y * nh: for nh != nw the alpha lands in the
// wrong places, and for nh > nw the last rows run past the nw * nh plane (heap overrun, a strict
// stop; the bytes past the end are dropped here). alpha bytes nothing wrote are the heap's (0 here).
// then the old planes are freed and +0x38 = nw, +0x3c = nh
void scaleRiwc(formats::Bitmap& b, double sx, double sy) {
    const int nw = riwc::crt::ftol((double)b.w * sx);
    const int nh = riwc::crt::ftol((double)b.h * sy);
    const size_t n = (size_t)(nw > 0 && nh > 0 ? (long long)nw * nh : 0);
    std::vector<uint16_t> px(n);
    std::vector<uint8_t> alpha(b.alpha.empty() ? 0 : n);
    for (int y = 0; y < nh; y++) {
        const int fy = riwc::crt::ftol((double)y / sy);
        for (int x = 0; x < nw; x++) {
            const int fx = riwc::crt::ftol((double)x / sx);
            const long long from = (long long)b.w * fy + fx;
            if (from < 0 || from >= (long long)b.px.size()) {
                if (objects::strictMode()) objects::strictCrash("CGraphicsObject::Scale 0x10030520 (source outside the pixels)");
                continue;
            }
            px[(size_t)y * nw + x] = b.px[(size_t)from];
            if (alpha.empty()) continue;
            const long long to = (long long)y * nh + x;
            if (to >= (long long)alpha.size()) {
                if (objects::strictMode()) objects::strictCrash("CGraphicsObject::Scale 0x10030520 (alpha row stride nh: past the plane)");
                continue;
            }
            alpha[(size_t)to] = (size_t)from < b.alpha.size() ? b.alpha[(size_t)from] : 0;
        }
    }
    b.w = nw;
    b.h = nh;
    b.px = std::move(px);
    b.alpha = std::move(alpha);
}

}
