// riu's CRefreshScreen::CBackgroundManager functions where PIKLIB71.dll (RiU-piklib71) is not the other games'
// (canvas.h), read with rea ghidra (job server u7)
#include "gfx/canvas.h"

#include "objects/behaviour.h"

#include <algorithm>

namespace bloomoo::gfx {

void Canvas::setBackgroundColorRiu(const uint16_t* color) {
    clearBackground();
    if (!color) return;
    bkg_.resize(width, height);
    bkg_.fill(*color);
    hasBkg_ = true;
}

// CBackgroundManager::Redraw 0x1008afc0 (listing), the body of one pass of its region loop. no scroll mode, no
// modulo of the position written back: bx / by is the background surface's GetPosition (vt 0x7c, +0x74 / +0x78),
// bw / bh its Size (vt 0x70), sw / sh the screen's Size; R is the screen's GetBoundingBox (vt 0x80, {0, 0, sw, sh})
// += the position (0x100899a0). every blit is CDirectDrawSurface::Blt 0x10017e70 (BltFast, a source rect bigger
// than the surface centred). in the dll R lives across the passes and a later pass that blits R takes what the
// pass before left there; the port has one region, the whole screen
void Canvas::backgroundBlitsRiu(int dstW, int dstH, int bx, int by, Rect* r,
                                const std::function<void(int, int, const Rect&)>& blt) const {
    const int sw = width, sh = height, bw = bkg_.w, bh = bkg_.h;
    Rect R{bx, by, sw + bx, sh + by};
    // 0x1008b096: both offsets above 0, or the background bigger than the screen both ways: the screen's rect of
    // the background, kept inside it and not below 0, whatever the region
    if ((bx > 0 && by > 0) || (bw > sw && bh > sh)) {
        int x = sw + bx > bw ? bw - sw : bx;
        int y = sh + by > bh ? bh - sh : by;
        x = std::max(x, 0);
        y = std::max(y, 0);
        blt(0, 0, Rect{x, y, sw + x, sh + y});
        return;
    }
    // the modulo of 0x1008b33f / 0x1008b411 (idiv by the size)
    auto zero = [](int n) {
        if (n != 0) return false;
        if (objects::strictMode()) objects::strictCrash("CBackgroundManager::Redraw 0x1008afc0 (idiv by a 0 size)");
        return true;
    };
    if (!r) {
        if (bx > 0) {
            // 0x1008b18d: the seam inside the screen: the right part at 0, the left one after it
            if (bx < bw && sw + bx > bw) {
                R = Rect{bx, 0, bw, bh};
                blt(0, 0, R);
                const int x = R.x1 - R.x0;
                R = Rect{0, 0, sw - bw + bx, bh};
                blt(x, 0, R);
            } else
                blt(0, 0, R);
        } else if (by > 0) {
            // 0x1008b201: the same down
            if (by < bh && sh + by > bh) {
                R = Rect{0, by, bw, bh};
                blt(0, 0, R);
                const int y = R.y1 - R.y0;
                R = Rect{0, 0, bw, sh - bh + by};
                blt(0, y, R);
            } else
                blt(0, 0, R);
        } else {
            // 0x1008b161: the destination's Width / Height (vt 0x68 / 0x6c) at 0, 0
            blt(0, 0, Rect{0, 0, dstW, dstH});
        }
        return;
    }
    if (bx > 0) {
        if (r->x0 + bx < bw && r->x1 + bx > bw) {
            // 0x1008b2a8
            R = Rect{r->x0 + bx, r->y0, bw, r->y1};
            blt(r->x0, r->y0, R);
            const int w1 = R.x1 - R.x0;
            R = Rect{0, r->y0, (r->x1 - r->x0) - w1, r->y1};
            blt(bw - bx, r->y0, R);
        } else {
            // 0x1008b31f: LeftTop (0x10089850) kept, the region's own x taken modulo bw, blitted there
            const int lx = r->x0, ly = r->y0;
            if (zero(bw)) return;
            r->x0 = (r->x0 + bx) % bw;
            r->x1 = (r->x1 + bx) % bw;
            blt(lx, ly, *r);
        }
    } else if (by > 0) {
        if (r->y0 + by < bh && by + r->y1 > bh) {
            // 0x1008b374
            R = Rect{r->x0, r->y0 + by, r->x1, bh};
            blt(r->x0, r->y0, R);
            const int h1 = R.y1 - R.y0;
            R = Rect{r->x0, 0, r->x1, (r->y1 - r->y0) - h1};
            blt(r->x0, bh - by, R);
        } else {
            // 0x1008b3ea
            const int lx = r->x0, ly = r->y0;
            if (zero(bh)) return;
            r->y0 = (r->y0 + by) % bh;
            r->y1 = (by + r->y1) % bh;
            blt(lx, ly, *r);
        }
    } else {
        // 0x1008b285: the region of the background at the region
        blt(r->x0, r->y0, *r);
    }
}

}
