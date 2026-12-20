// risp's blit: what CGraphicsObject::Redraw 0x100210a0 of PIKLib61.dll (RiSP-piklib61) picks for a 16 bit picture
// (decompiles and listings read with rea ghidra, job server p6). it is riu's 0x10025220 (gfx/surface_riu_risp.cpp's
// blitRiu) but for one kernel:
//   any opacity but 0xff without a source alpha: __copy_blend 0x1001ef90 -> __copy_blend16 0x1001ef80, which in
//     PIKLib61 is `return true` (the linker folded it with __mmx_copy, __mmx_copy_alpha, __mmx_copy_blend,
//     CUnitContainer6::done and CFontCollection::isMultifont): nothing is drawn
// the rest reads as riu's: no on-screen test before the kernels (riu's 0x10025220 has one; the port's blit clips),
// CXRect::IsEmpty 0x1004b230 (Width or Height 0) where riu tests x1 == x0 || y1 == y0, the same; __copy_bpp15_16
// 0x1001d4c0, __copy_alpha16 0x1001e4e0, __copy_alpha_as_mask 0x1001e730, __copy_alpha_blend16 0x1001ed30 are riu's
// with that IsEmpty call. no RiSP data reaches the empty kernel: no script calls SETOPACITY and every ANN of the
// 597 has the header, event and frame opacity 0xff
#include "formats/image.h"
#include "gfx/surface.h"

namespace bloomoo::gfx {

void blitRiu(Surface& dst, const formats::Bitmap& src, int dx, int dy, uint8_t opacity, const Rect* clip);

void blitRisp(Surface& dst, const formats::Bitmap& src, int dx, int dy, uint8_t opacity, const Rect* clip) {
    if (opacity != 0xff && !src.hasAlpha()) return;
    blitRiu(dst, src, dx, dy, opacity, clip);
}

}
