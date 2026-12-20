// the refresh regions of risp (PIKLib61.dll, RiSP-piklib61), riu (PIKLIB71.dll, RiU-piklib71), riwc (BlooMooDLL.dll,
// RiWC-Patched; model 3 as ric's: __redraw 0x100d2380, the add 0x100d0aa0, Invalidate() 0x1002fbd0,
// CBackgroundManager::Redraw 0x100d1600, CWindow::Redraw 0x100ea1d0) and ric (PIKLIB8.dll, RiC-Patched; model 3:
// __redraw 0x100c9cc0, the region add 0x100c8140, Invalidate() 0x1002b500,
// CBackgroundManager::Redraw 0x100c8de0, CWindow::Redraw 0x100e1440): CRefreshScreen's
// region list, Invalidate, __redraw and CWindow::Redraw's part after it, read with rea ghidra (the vtables 0x100732c0 (risp) / 0x100b7538 (riu) with xrefs on each slot). the
// screen surface is not cleared between redraws: what no region covers keeps the last picture. only in strict mode
// (gfx::regionsActive); default mode and the other games' render draw every frame whole (canvas.cpp)
#include "gfx/canvas.h"

#include "engine/game.h"
#include "objects/behaviour.h"
#include "objects/freedgfx.h"

#include <algorithm>

namespace bloomoo::gfx {

namespace {
// CXRect::Common (risp 0x1004b350, riu 0x10089c50): zeroed only when it turns inside out
Rect common(const Rect& a, const Rect& b) {
    Rect r{std::max(a.x0, b.x0), std::max(a.y0, b.y0), std::min(a.x1, b.x1), std::min(a.y1, b.y1)};
    if (r.x1 < r.x0 || r.y1 < r.y0) return Rect{};
    return r;
}
// CXRect::IsEmpty (risp 0x1004b230): Width or Height 0, a negative size is not empty
bool isEmpty(const Rect& r) { return r.x1 == r.x0 || r.y1 == r.y0; }
// CXRect::IsInRect(CXPoint) risp 0x1004b1e0: both edges in
bool inRect(const Rect& r, int x, int y) { return r.x0 <= x && x <= r.x1 && r.y0 <= y && y <= r.y1; }
bool risp() { return engine::game().refreshRegions == 1; }
}  // namespace

void Canvas::regionClear() {
    // risp FUN_1004bc00 / riu 0x1008a4e0: the flag 0, every rect deleted, removeAll
    regions.flag = 0;
    regions.rects.clear();
}

void Canvas::regionAdd(const Rect* n) {
    auto& v = regions.rects;
    if (risp()) {
        // FUN_1004bc60 (slot 0x60, xref 0x10073320; a seeded decompile): a full list takes nothing; null makes it
        // full (clear, flag 1, a null entry). else the first kept rect inside the new one is replaced by it (removed,
        // the new one appended, the loop left), or the new one inside a kept one is dropped; none of either: appended
        if (regions.flag) return;
        if (!n) {
            regionClear();
            regions.flag = 1;
            v.push_back(std::nullopt);
            return;
        }
        for (size_t i = 0; i < v.size(); i++) {
            // a null entry only stands in a full list, which returned above
            const Rect k = v[i] ? *v[i] : Rect{};
            if (inRect(*n, k.x0, k.y0) && inRect(*n, k.x1, k.y1)) {
                v.erase(v.begin() + (ptrdiff_t)i);
                v.push_back(*n);
                return;
            }
            if (inRect(k, n->x0, n->y0) && inRect(k, n->x1, n->y1)) return;
        }
        v.push_back(*n);
        return;
    }
    // riu 0x1008a520 (slot 0x58, xref 0x100b7590): a full list takes nothing; null or exactly {0, 0, 800, 600}
    // makes it full. else against the first kept rect it overlaps (Common neither 0 wide nor high) the first of 16
    // inclusive edge cases decides: k holds n: dropped; n holds k: k removed, n queued; else the pieces of n
    // outside k queued, k kept. the queued rects are added again from the start (the recursion), one by one. no
    // overlap at all: n appended. a piece can be 0 wide on equal edges: it overlaps nothing and is appended so
    if (regions.flag) return;
    if (!n || (n->x0 == 0 && n->y0 == 0 && n->x1 == 800 && n->y1 == 600)) {
        regionClear();
        regions.flag = 1;
        v.push_back(std::nullopt);
        return;
    }
    const Rect N = *n;
    std::vector<Rect> tmp;
    auto P = [&](int a, int b, int c, int d) { tmp.push_back(Rect{a, b, c, d}); };
    bool matched = false;
    for (size_t i = 0; i < v.size() && !matched; i++) {
        const Rect k = v[i] ? *v[i] : Rect{};
        const Rect c = common(k, N);
        if (c.x1 == c.x0 || c.y1 == c.y0) continue;
        const int kx0 = k.x0, ky0 = k.y0, kx1 = k.x1, ky1 = k.y1;
        const int nx0 = N.x0, ny0 = N.y0, nx1 = N.x1, ny1 = N.y1;
        matched = true;
        if (kx0 <= nx0 && ky0 <= ny0 && kx1 >= nx1 && ky1 >= ny1) {
            // 0x1008ad55: k holds n
        } else if (kx0 >= nx0 && ky0 >= ny0 && kx1 <= nx1 && ky1 <= ny1) {
            // 0x1008a882: n holds k
            P(nx0, ny0, nx1, ny1);
            v.erase(v.begin() + (ptrdiff_t)i);
        } else if (kx0 <= nx0 && ky0 <= ny0 && kx1 <= nx1 && ky1 <= ny1) {
            P(kx1, ny0, nx1, ny1), P(nx0, ky1, kx1, ny1);  // 0x1008a8e9
        } else if (kx0 >= nx0 && ky0 >= ny0 && kx1 >= nx1 && ky1 >= ny1) {
            P(nx0, ny0, kx0, ny1), P(kx0, ny0, nx1, ky0);  // 0x1008a95a
        } else if (kx0 >= nx0 && ky0 <= ny0 && kx1 >= nx1 && ky1 <= ny1) {
            P(nx0, ny0, kx0, ny1), P(kx0, ky1, nx1, ny1);  // 0x1008a9b9
        } else if (kx0 <= nx0 && ky0 >= ny0 && kx1 <= nx1 && ky1 >= ny1) {
            P(nx0, ny0, nx1, ky0), P(kx1, ky0, nx1, ny1);  // 0x1008aa15
        } else if (kx0 >= nx0 && ky0 <= ny0 && kx1 <= nx1 && ky1 <= ny1) {
            P(nx0, ny0, kx0, ny1), P(kx0, ky1, kx1, ny1), P(kx1, ny0, nx1, ny1);  // 0x1008aa86
        } else if (kx0 <= nx0 && ky0 >= ny0 && kx1 >= nx1 && ky1 >= ny1) {
            P(nx0, ny0, nx1, ky0);  // 0x1008aafb
        } else if (kx0 >= nx0 && ky0 <= ny0 && kx1 >= nx1 && ky1 >= ny1) {
            P(nx0, ny0, kx0, ny1);  // 0x1008ab30
        } else if (kx0 <= nx0 && ky0 >= ny0 && kx1 <= nx1 && ky1 <= ny1) {
            P(nx0, ny0, nx1, ky0), P(kx1, ky0, nx1, ky1), P(nx0, ky1, nx1, ny1);  // 0x1008ab65
        } else if (kx0 <= nx0 && ky0 <= ny0 && kx1 >= nx1 && ky1 <= ny1) {
            P(nx0, ky1, nx1, ny1);  // 0x1008acc0
        } else if (kx0 >= nx0 && ky0 >= ny0 && kx1 <= nx1 && ky1 >= ny1) {
            P(nx0, ny0, kx0, ny1), P(kx0, ny0, kx1, ky0), P(kx1, ny0, nx1, ny1);  // 0x1008abda
        } else if (kx0 >= nx0 && ky0 >= ny0 && kx1 >= nx1 && ky1 <= ny1) {
            P(nx0, ny0, nx1, ky0), P(nx0, ky0, kx0, ky1), P(nx0, ky1, nx1, ny1);  // 0x1008ac36
        } else if (kx0 <= nx0 && ky0 <= ny0 && kx1 <= nx1 && ky1 >= ny1) {
            P(kx1, ny0, nx1, ny1);  // 0x1008ad1d
        } else if (kx0 <= nx0 && ky0 >= ny0 && kx1 >= nx1 && ky1 <= ny1) {
            P(nx0, ny0, nx1, ky0), P(nx0, ky1, nx1, ny1);  // 0x1008ac91
        } else if (kx0 >= nx0 && ky0 <= ny0 && kx1 <= nx1 && ky1 >= ny1) {
            P(nx0, ny0, kx0, ny1), P(kx1, ny0, nx1, ny1);  // 0x1008acee
        } else {
            matched = false;  // no case (an overlap always has one): the next kept rect
        }
    }
    if (!matched) {
        v.push_back(N);
        return;
    }
    // 0x1008ad79: each queued rect through vt 0x58 again
    for (const Rect& p : tmp) regionAdd(&p);
}

void Canvas::bgInvalidate(const Rect* r) {
    // CBackgroundManager::Invalidate 0x1004c140: nothing while the head is the whole screen ({0, 0} and the
    // screen's Width / Height, vt 0x64 / 0x68 of +0x28); null: the list made the whole screen alone (Validate,
    // then the one rect); an empty rect: the whole screen appended; else x0 / y0 not below 0 and, with a
    // background surface (+0x24), x1 / y1 not past its Width / Height, appended
    if (!bgRects.empty()) {
        const Rect& h = bgRects.front();
        if (h.x0 == 0 && h.y0 == 0 && h.x1 == width && h.y1 == height) return;
    }
    const Rect whole{0, 0, width, height};
    if (!r) {
        bgRects.clear();
        bgRects.push_back(whole);
        return;
    }
    if (isEmpty(*r)) {
        bgRects.push_back(whole);
        return;
    }
    Rect q{std::max(r->x0, 0), std::max(r->y0, 0), r->x1, r->y1};
    if (hasBkg_) {
        q.x1 = std::min(q.x1, bkg_.w);
        q.y1 = std::min(q.y1, bkg_.h);
    }
    bgRects.push_back(q);
}

void Canvas::invalidate(const Rect* a) {
    if (!regionsActive()) return;
    if (risp()) {
        // 0x1004d0e0: Common({0, 0, 800, 600}, *a), null the whole 800 x 600; then the region (vt 0x60) and
        // InvalidateBackground 0x1004d050 with the same rect, unless a was given and nothing of it is left
        Rect r = a ? common(Rect{0, 0, 800, 600}, *a) : Rect{0, 0, 800, 600};
        if (a && isEmpty(r)) return;
        regionAdd(&r);
        bgInvalidate(&r);
        return;
    }
    // riu 0x1008c2d0: the screen's Width / Height (vt 0x68 / 0x6c, the CGraphicsObject ones: the screen size; no
    // dll code sets the screen's size again), Common with it or the whole of it for null; only the region (vt 0x58)
    Rect r = a ? common(Rect{0, 0, width, height}, *a) : Rect{0, 0, width, height};
    if (a && isEmpty(r)) return;
    regionAdd(&r);
}

void Canvas::invalidateObject(const Drawable* d) {
    // risp 0x1004d070 / riu 0x1008c260: IsVisible, CValidationQuene::find, then Invalidate(the box, vt 0x78 / 0x80)
    if (!d || !d->isVisible() || !contains(d)) return;
    const Rect b = d->boundingBox();
    invalidate(&b);
}

void Canvas::gfxInvalidate(Drawable& d) {
    const int rr = regionDll();
    if (!rr) return;
    if (rr == 3) {
        // model 3 Invalidate() (ric 0x1002b500 slot 0x100, riwc 0x1002fbd0 slot 0x104): the box to the canvas (+0x28)
        // when there is one, the invalidate observers (the list +0x120; not ported: no DRAWONTO / CANVAS / VGO
        // forwarding), then +0x11c = 1, canvas or not
        const Rect b = d.boundingBox();
        if (d.canvas3c) d.canvas3c->invalidate(&b);
        d.invalidated108 = true;
        return;
    }
    // risp 0x10021a20: +0x38 (the window, set for every object) and the canvas +0x3c; riu 0x10025b60: +0x18 and
    // +0x1c, +0x108 = 1 first. no visibility test in either
    if (!d.canvas3c) return;
    if (!risp()) d.invalidated108 = true;
    const Rect b = d.boundingBox();
    d.canvas3c->invalidate(&b);
}

void Canvas::renderRegions(Surface& dst) {
    refreshCounter++;
    const bool isRisp = risp();
    const bool full = regions.flag != 0;
    // the background first: risp CBackgroundManager::Redraw 0x1004c310 (optimize 0x1004bd90 has no effect: its
    // Common result is not kept) blits the background surface (+0x24) at each rect of its own list, at the rect's
    // place (CDirectDrawSurface::Blt, bltFast here); riu 0x1008afc0 goes over the refresh regions (a region's rect
    // can be taken modulo the background in place, which the objects then see)
    if (isRisp) {
        if (hasBkg_)
            for (const Rect& r : bgRects) bltFast(dst, bkg_, r.x0, r.y0, r);
    } else if (engine::game().refreshRegions == 3) {
        // model 3 CBackgroundManager::Redraw (ric 0x100c8de0, riwc 0x100d1600): no background, nothing; the position
        // taken modulo the size and written back, mode 0 made 1
        // or 2 (wrapBackground); then for each region (null: the whole screen) its part of the background by the
        // scroll mode at the region's place (backgroundBlits); the regions are not changed
        int px, py;
        if (wrapBackground(px, py))
            for (size_t i = 0; i < regions.rects.size(); i++)
                backgroundRegion(dst, px, py, regions.rects[i] ? &*regions.rects[i] : nullptr);
    } else {
#if defined(BLOOMOO_HAS_riu) || defined(BLOOMOO_HAS_risp)
        int px, py;
        if (wrapBackground(px, py))
            for (size_t i = 0; i < regions.rects.size(); i++) {
                Rect* g = regions.rects[i] ? &*regions.rects[i] : nullptr;
                backgroundBlitsRiu(dst.w, dst.h, px, py, g, [&](int x, int y, const Rect& c) { bltFast(dst, bkg_, x, y, c); });
            }
#endif
    }
    const Drawable* hidden = hiddenHand();
    // one object drawn into dst cut to r (screen coordinates): the object's own clip is what __redraw saves,
    // replaces when it is empty (risp 0x1004cb7e, riu 0x1008bdbc) and puts back
    auto drawCut = [&](Drawable* d, const Rect& r, bool clipAlways) {
        d->setDestiny(dst.w, dst.h);
        const Rect own = d->clippingRect();
        const bool ownEmpty = isEmpty(own);
        if (clipAlways && !ownEmpty) d->setClippingRect(Rect{});
        if ((ownEmpty || clipAlways) && d->redrawHonoursClip()) dst.regionClip = &r;
        d->draw(dst);
        dst.regionClip = nullptr;
        if (clipAlways && !ownEmpty) d->setClippingRect(own);
    };
    // the queue as it is (drawing never changes it); the drawn marks of its elements
    auto list = items_;
    for (auto& e : list) {
        Drawable* d = e.d;
        bool mark = false;
        objects::touchFreedGfx(d, isRisp ? "CRefreshScreen::__redraw 0x1004c9d0 (a graphic ~CButton deleted)"
                                         : "CRefreshScreen::__redraw 0x1008ba60 (a graphic ~CButton deleted)");
        if (d == hidden) continue;
        if (!isRisp && d->isVisible() && d->invalidated108) {
            // riu 0x1008bafc: isInvalidated 0x10025bc0 (reads +0x108 and clears it) of a visible object: drawn once,
            // cut to Common(its box, the screen) whatever its own clip, no region loop and no mark (ric 0x100c9cc0: +0x11c)
            d->invalidated108 = false;
            const Rect c = common(d->boundingBox(), Rect{0, 0, width, height});
            if (!isEmpty(c)) drawCut(d, c, true);
            continue;
        }
        for (size_t i = 0; i < regions.rects.size(); i++) {
            if (!d->isVisible()) continue;
            const Rect box = d->boundingBox();
            const auto& g = regions.rects[i];
            const Rect r = g ? common(box, *g) : box;
            if (mark) continue;
            if (!(full || !isEmpty(r))) continue;
            drawCut(d, r, false);
            // the drawn mark: the region held the whole object (Size, vt 0x6c / 0x70, equal to the part's size)
            if (d->regionSizeW() == r.x1 - r.x0 && d->regionSizeH() == r.y1 - r.y0) mark = true;
        }
    }
    // the marks are gone again: CValidationQuene::clearMarks (risp 0x1004cf80, riu 0x1008c1a0)
    // risp: the region list emptied (vt 0x4c at 0x1004ccbb); riu's __redraw leaves it to CWindow::Redraw
    if (isRisp) regionClear();
    // ToGrayScale (risp +0x144 & 2, riu +0x11c & 2)
    if (flags & 2) toGrayScale(dst, bpp);
    lastFrame = &dst;
    lastFrameStale = false;
}

void Canvas::renderWhole(Surface& dst) {
    const RefreshRegions keep = regions;
    const std::vector<Rect> keepBg = bgRects;
    regions.rects.assign(1, std::nullopt);
    regions.flag = 1;
    bgRects.assign(1, Rect{0, 0, width, height});
    renderRegions(dst);
    regions = keep;
    bgRects = keepBg;
}

void Canvas::presented() {
    if (risp()) {
        // CWindow::Redraw 0x10062910: the windowed blit (CSurface +0x34, no back buffer, in both modes: the CSurface
        // ctors 0x10055a70 / 0x10055cc0 make the primary alone) of each background rect, then Validate 0x1004bf00
        bgRects.clear();
        return;
    }
    // riu 0x100a43c0: without a back buffer (+0x28) each region is blitted and the list cleared (vt 0x48 at
    // 0x100a4561); with one CSurface::Flip and the list stays. then Invalidate(null) when the redraw asked for it
    if (!flipChain) regionClear();
    if (reinvalidate) {
        reinvalidate = false;
        invalidate(nullptr);
    }
}

}  // namespace bloomoo::gfx
