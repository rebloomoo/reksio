// ric's STATICFILTER kernels where PIKLIB8.dll's differ from rikn / rikwa's (RiC-Patched/PIKLIB8.dll, read with rea
// ghidra, decompile and instruction listing). the shared filter is
// objects/misc.cpp's StaticFilter; this is the game row's staticGrayScale (ROTATE and WAVES are riwc's code:
// gfx/rotate_riwc_ric.cpp, gfx/surface.cpp wavesPoints)
#include "crt/msvcrt_xp.h"
#include "engine/game.h"
#include "engine/game_riwc.h"
#include "engine/runners_riwc_ric.h"
#include "gfx/surface.h"
#include "objects/msvcr80_sincos.h"
#include "objects/object.h"
#include "objects/x87_math.h"

#include <cstdlib>

#ifdef __clang__
#pragma clang fp contract(off)
#endif

namespace bloomoo::engine {

namespace x87 = objects::x87;

// CGraphGrayScaleFilter vt 0x24 0x10027980: a w * h copy of the data (from null data when there is none), the flag's
// delete, +0x44, then ric's CGraphicsObject::ToGrayScale 0x1002ba30 (riwc's 0x10030200: red read as (p & 0xf700) >>
// 0xb), not rikn's
formats::Bitmap grayScaleFilterRic(const formats::Bitmap& src, int bpp) {
    if (src.px.empty() && src.w * src.h > 0 && objects::strictMode())
        objects::strictCrash("GRAYSCALE filter 0x10027980 (a copy from null data)");
    gfx::Surface s;
    s.w = src.w;
    s.h = src.h;
    s.px = src.px;
    gfx::toGrayScaleRiwc(s, bpp);
    formats::Bitmap out = src;
    out.px = std::move(s.px);
    return out;
}

}
