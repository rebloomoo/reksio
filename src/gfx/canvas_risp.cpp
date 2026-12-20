// risp's CRefreshScreen functions where PIKLib61.dll (RiSP-piklib61) is not the other games' (canvas.h), read with
// rea ghidra (job server p6)
#include "gfx/canvas.h"

#include "objects/behaviour.h"

#include <cstdio>

namespace bloomoo::gfx {

// CRefreshScreen::getGraphicsAt(int, int, int, int) 0x1004d640 (listing): four arguments, no onlyVisible and no
// ignoreAlpha (riu's 0x1008c640 has both). for each queue entry, first to last:
//   min (ESI) above -1 and the priority below it, or max above -1 and the priority above min (not max: the listing
//   compares with ESI again, 0x1004d6aa): back to the loop test with the same entry (0x1004d775), so the dll never
//   leaves the loop
//   the box (vt 0x78) with IsInRect 0x1004b210 -> 0x1004b1e0: x0 <= x <= x1, y0 <= y <= y1, both edges in
//   +0xbc (an alpha plane) set: ClientCoords (vt 0x84) and GetPixel(-1, point) 0x10020cc0, 0 skips it
//   a hit at a priority at or above the best so far takes it (the last of equals wins)
Drawable* graphicsAtRisp(const Canvas& c, int x, int y, int minPrio, int maxPrio) {
    Drawable* best = nullptr;
    int bestPrio = -1;
    for (auto& i : c.items()) {
        if ((minPrio > -1 && i.priority < minPrio) || (maxPrio > -1 && i.priority > minPrio)) {
            if (objects::strictMode()) {
                std::fprintf(stderr, "strict mode: the original hangs in CRefreshScreen::getGraphicsAt 0x1004d640 here\n");
                volatile bool spin = true;
                while (spin) {
                }
            }
            return best;
        }
        const Rect b = i.d->boundingBox();
        if (!(b.x0 <= x && x <= b.x1 && b.y0 <= y && y <= b.y1)) continue;
        if (i.d->hasAlpha() && i.d->getPixelAlphaRisp(x, y) == 0) continue;
        if (bestPrio <= i.priority) {
            bestPrio = i.priority;
            best = i.d;
        }
    }
    return best;
}

// CDirectDrawSurface::Redraw 0x10016e40 (risp, decompile): no test of the position against the destiny and no
// 800 x 600 cut (N's 0x100b2fd0 has both). the rect's right past the width (+0x48 < +0x8c): Blt(+0x40, this, x, y,
// left .. the width), then the rest from 0 (right - width wide) to x - (right - width) + 800, the same y and rows;
// else one Blt of the rect at x, y. each Blt is 0x10016aa0 (bltFast: a rect bigger than the source is all of it,
// centred)
void ddsRedrawRisp(Surface& dest, const Surface& src, int x, int y, Rect r) {
    if (src.w < r.x1) {
        const int over = r.x1 - src.w;
        bltFast(dest, src, x, y, Rect{r.x0, r.y0, src.w, r.y1});
        bltFast(dest, src, x - over + 800, y, Rect{0, r.y0, over, r.y1});
        return;
    }
    bltFast(dest, src, x, y, r);
}

}
