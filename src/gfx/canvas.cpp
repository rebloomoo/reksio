#include "gfx/canvas.h"

#include "engine/game.h"
#include "objects/behaviour.h"
#include "objects/freedgfx.h"

#include <algorithm>
#include <cstdio>

namespace bloomoo::gfx {

bool regionsActive() { return engine::game().refreshRegions != 0 && objects::strictMode(); }
int regionDll() { return regionsActive() ? engine::game().refreshRegions : 0; }

// CValidationQuene::add 0x10007284 through CSortedVector::add 0x10001eb0: inserted before the
// first element whose compare (0x100cb960: new < element) says so, so after equal priorities
// the queue (+0x190) of a CRefreshScreen a ~CButton deleted
static void touchScreen(const Canvas& c, const char* fn) {
    if (c.screenDeleted && objects::strictMode()) objects::strictCrash(fn);
}

void Canvas::put(Drawable* d, int priority) {
    if (d) touchScreen(*this, "CRefreshScreen::put 0x100cbe70 (the screen ~CButton 0x100a3130 deleted)");
    if (!d || contains(d)) return;
    // SetCanvas, then Invalidate, on it
    objects::touchFreedGfx(d, "CRefreshScreen::put 0x100cbe70 (SetCanvas of a graphic ~CButton 0x100a3130 deleted)");
    size_t i = 0;
    while (i < items_.size() && !(priority < items_[i].priority)) i++;
    items_.insert(items_.begin() + (ptrdiff_t)i, Item{d, priority});
    // risp 0x1004d230 / riu 0x1008c420: SetCanvas, CValidationQuene::add, then Invalidate(the object)
    if (regionsActive()) {
        d->canvas3c = this;
        invalidateObject(d);
    }
}

// CValidationQuene::remove 0x10001c67: the first element holding it
void Canvas::remove(Drawable* d) {
    if (d) touchScreen(*this, "CRefreshScreen::operator>> 0x100cbf30 (the screen ~CButton 0x100a3130 deleted)");
    if (!d) return;
    for (size_t i = 0; i < items_.size(); i++)
        if (items_[i].d == d) {
            items_.erase(items_.begin() + (ptrdiff_t)i);
            return;
        }
}

void Canvas::setPriority(Drawable* d, int priority) {
    if (d) touchScreen(*this, "CRefreshScreen::SetPriority 0x100cc090 (the screen ~CButton 0x100a3130 deleted)");
    if (!d || !contains(d)) return;
    remove(d);
    put(d, priority);
}

int Canvas::priority(const Drawable* d) const {
    for (auto& i : items_)
        if (i.d == d) return i.priority;
    return -1;
}

bool Canvas::contains(const Drawable* d) const {
    for (auto& i : items_)
        if (i.d == d) return true;
    return false;
}

// CRefreshScreen::SetBackground(CXString) 0x1000299b: the image is loaded with its file
// position and drawn through SetBackground(CGraphicsObject*) 0x1000523b into a surface of
// its size (a new surface reads as zero here), then the mode is worked out again
void Canvas::setBackground(const formats::Bitmap& bmp, int x, int y) {
    bkgFile.clear(), bkgMade.clear(), bkgPixelsOf.clear();
    bkg_.resize(bmp.w, bmp.h);
    blit(bkg_, bmp, x, y, 0xff);
    hasBkg_ = true;
    bkgX_ = bkgY_ = 0;
    mode_ = 0;
    checkScrollMode();
    // risp's CBackgroundManager::SetBackground 0x1004c050 / setBackground 0x1004c110: Invalidate(null) of its rect list
    if (regionDll() == 1) bgInvalidate(nullptr);
}

void Canvas::setBackgroundPixels(int w, int h, std::vector<uint16_t>&& px) {
    bkgFile.clear(), bkgMade.clear(), bkgPixelsOf.clear();
    bkg_.w = w, bkg_.h = h;
    bkg_.px = std::move(px);
    hasBkg_ = true;
    bkgX_ = bkgY_ = 0;
    mode_ = 0;
    checkScrollMode();
    // risp's CBackgroundManager::SetBackground 0x1004c050 / setBackground 0x1004c110: Invalidate(null) of its rect list
    if (regionDll() == 1) bgInvalidate(nullptr);
}

// SetBackground(CGraphicsObject*) 0x1000523b: a snapshot of the object (Size, SetDestiny,
// Redraw), the object itself stays where it is. null only drops the old surface
void Canvas::setBackgroundObject(Drawable* d) {
    bkgFile.clear(), bkgMade.clear(), bkgPixelsOf.clear();
    if (!d) {
        clearBackground();
        return;
    }
    // Size 0x10002496 (+0x38 / +0x3c)
    bkg_.resize(std::max(0, d->gfxWidth()), std::max(0, d->gfxHeight()));
    // SetDestiny(surface) 0x10006654, Redraw: redraw(destiny), the clip write back included
    d->setDestiny(bkg_.w, bkg_.h);
    d->redrawInto(bkg_);
    hasBkg_ = true;
    bkgX_ = bkgY_ = 0;
    mode_ = 0;
    checkScrollMode();
    if (regionDll() == 1) bgInvalidate(nullptr);
}

// CBackgroundManager::SetBackground(CColor*) 0x10004291: GetScreenSize, Fill with
// CColor(7,7,7) in 16 bit (GetInBPP 0x10005add: 0x0020), mode 0 without checkScrollMode
void Canvas::blankBackground() {
    bkgFile.clear(), bkgMade.clear(), bkgPixelsOf.clear();
    bkg_.resize(width, height);
    bkg_.fill(0x0020);
    hasBkg_ = true;
    bkgX_ = bkgY_ = 0;
    mode_ = 0;
    // risp's SetBackground(CColor*) 0x1004bf60: Invalidate(null) of the rect list
    if (regionDll() == 1) bgInvalidate(nullptr);
}

// the mode stays what it was, every later set starts over from 0
void Canvas::clearBackground() {
    if (keepBkg && hasBkg_ && !bkgPixelsOf.empty() && bkgPlain()) {
        *keepBkg = KeptBackground{bkgPixelsOf, bkgPixelsGen, bkg_.w, bkg_.h, std::move(bkg_.px)};
        keepBkg = nullptr;
    }
    bkgFile.clear(), bkgMade.clear(), bkgPixelsOf.clear();
    hasBkg_ = false;
    bkg_ = Surface{};
    bkgX_ = bkgY_ = 0;
}

void Canvas::setBackgroundSurface(const Surface* s, int x, int y) {
    clearBackground();
    mode_ = 0;
    if (!s) {
        // checkScrollMode 0x10004f25 calls vt 0xc4 of the null +0x14
        if (objects::strictMode()) objects::strictCrash("CBackgroundManager::checkScrollMode 0x100ca220 (null surface)");
        return;
    }
    bkg_ = *s;
    hasBkg_ = true;
    bkgX_ = x;
    bkgY_ = y;
    checkScrollMode();
}

// setBkgPos 0x100041b5 / moveBkg 0x100058bc call through a null getBackgroundIfc when there is none
void Canvas::setBackgroundPos(int x, int y) {
    if (!hasBkg_) {
        if (objects::strictMode()) objects::strictCrash("CMC_CanvasObserver_Runner::setBkgPos 0x1004c870");
        return;
    }
    bkgX_ = x;
    bkgY_ = y;
}

void Canvas::moveBackground(int dx, int dy) {
    if (!hasBkg_) {
        if (objects::strictMode()) objects::strictCrash("CMC_CanvasObserver_Runner::moveBkg 0x1004c900");
        return;
    }
    bkgX_ += dx;
    bkgY_ += dy;
}

// CBackgroundManager::checkScrollMode 0x100ca220: 3 bigger both ways, 1 same height, 2 same
// width, else unchanged
void Canvas::checkScrollMode() {
    // ric 0x100c8c80 (lst: cmp, jl over the store of 3): 3 when the background is no bigger than the screen
    // both ways (sw >= bw, sh >= bh), then the same 1 and 2
    if (engine::game().bkgMode3Fits) {
        if (width >= bkg_.w && height >= bkg_.h) {
            mode_ = 3;
            return;
        }
    } else if (width < bkg_.w && height < bkg_.h) {
        mode_ = 3;
        return;
    }
    if (height == bkg_.h) {
        mode_ = 1;
        return;
    }
    if (width == bkg_.w) mode_ = 2;
}

namespace {
// CXRect::Common 0x10004efd: zeroed only when it turns inside out, an edge-on result stays
Rect common(const Rect& a, const Rect& b) {
    Rect r{std::max(a.x0, b.x0), std::max(a.y0, b.y0), std::min(a.x1, b.x1), std::min(a.y1, b.y1)};
    if (r.x1 < r.x0 || r.y1 < r.y0) return Rect{};
    return r;
}
// CXRect::IsEmpty 0x10003c60
bool isEmpty(const Rect& r) { return r.x1 == r.x0 || r.y1 == r.y0; }
Rect offset(const Rect& r, int dx, int dy) { return {r.x0 + dx, r.y0 + dy, r.x1 + dx, r.y1 + dy}; }
}

// BltFast does not clip: a rect off the destination is refused (DDERR_INVALIDRECT, which the dll drops) and draws
// nothing. no shipped scene of the six games passes one (every scene row swept with a probe, 2026-11-16;
// rikn's CRefreshScreen::Invalidate 0x100cbc80 cuts each region to the screen), so the clip
// here never changes a rect in them
// false when nothing is left; r becomes the source rect, x / y where it lands. strict mode does as
// ddraw does: a rect off the destination draws nothing and says so; by default the clip below stays
static bool bltClip(int dstW, int dstH, int srcW, int srcH, int& x, int& y, Rect& r) {
    int rw = r.x1 - r.x0, rh = r.y1 - r.y0;
    if (srcW < rw || srcH < rh) {
        x = (rw - srcW) >> 1;
        y = (rh - srcH) >> 1;
        r = Rect{0, 0, srcW, srcH};
    }
    if (objects::strictMode()) {
        // wine 10's ddraw BltFast: the destination only, unsigned, so a negative x or y is out too
        const long w = r.x1 - r.x0, h = r.y1 - r.y0;
        if (x < 0 || y < 0 || w > dstW || h > dstH || x > dstW - w || y > dstH - h) {
            std::fprintf(stderr, "strict: BltFast refused (DDERR_INVALIDRECT): %ldx%ld at %d,%d onto %dx%d, nothing drawn\n", w, h, x, y,
                         dstW, dstH);
            return false;
        }
    }
    if (r.x0 < 0) x -= r.x0, r.x0 = 0;
    if (r.y0 < 0) y -= r.y0, r.y0 = 0;
    r.x1 = std::min(r.x1, srcW);
    r.y1 = std::min(r.y1, srcH);
    if (x < 0) r.x0 -= x, x = 0;
    if (y < 0) r.y0 -= y, y = 0;
    r.x1 = std::min(r.x1, r.x0 + dstW - x);
    r.y1 = std::min(r.y1, r.y0 + dstH - y);
    return r.x1 > r.x0 && r.y1 > r.y0;
}

void bltFast(Surface& dst, const Surface& src, int x, int y, Rect r) {
    if (!bltClip(dst.w, dst.h, src.w, src.h, x, y, r)) return;
    for (int sy = r.y0; sy < r.y1; sy++)
        std::copy(&src.px[(size_t)sy * src.w + r.x0], &src.px[(size_t)sy * src.w + r.x1],
                  &dst.px[(size_t)(y + sy - r.y0) * dst.w + x]);
}

void ddsRedraw(Surface& dest, const Surface& src, int x, int y) {
    if (!(-dest.w < x && x < dest.w && -dest.h < y && y < dest.h)) return;
    Rect r;
    r.x0 = x > 0 ? 0 : -x;
    r.y0 = y > 0 ? 0 : -y;
    r.x1 = x + src.w < dest.w ? src.w : 800 - x;
    r.y1 = y + src.h < dest.h ? src.h : 600 - y;
    bltFast(dest, src, x + r.x0, y + r.y0, r);
}

// CBackgroundManager::Redraw 0x100ca340 (body 0x100ca340): the background position is taken
// modulo its size and written back, mode 0 turns into 1 or 2 once it is off zero, then the
// region is blitted per mode with the wrapped part as a second blit
bool Canvas::wrapBackground(int& px, int& py) {
    if (engine::game().bkgRedrawRiu) {
        // riu 0x1008afc0 starts with GetPosition (vt 0x7c) of +0x10: null without a surface; the position as it is
        if (!hasBkg_) {
            if (objects::strictMode() && !engine::game().bkgRedrawNullSkip)
                objects::strictCrash("CBackgroundManager::Redraw 0x1008afc0 (vt 0x7c of the null background +0x10)");
            return false;
        }
        px = bkgX_;
        py = bkgY_;
        return true;
    }
    if (!hasBkg_) return false;
    const int bw = bkg_.w, bh = bkg_.h;
    if (bw == 0 || bh == 0) {
        // idiv by the size
        if (objects::strictMode()) objects::strictCrash("CBackgroundManager::Redraw 0x100ca340");
        return false;
    }
    px = bkgX_ % bw, py = bkgY_ % bh;
    if (px < 0) px += bw;
    if (py < 0) py += bh;
    bkgX_ = px;  // SetPosition (vtable 0x60)
    bkgY_ = py;
    if (mode_ == 0) {
        if (px != 0) mode_ = 1;
        if (mode_ == 0 && py != 0) mode_ = 2;
    }
    return true;
}

// the blits of one region at the wrapped position: blt(x, y, source rect). the jump table at
// 0x100cb1b8: 0 0x100cab38, 1 0x100ca564, 2 0x100ca83d, 3 0x100cac12; any other mode (unsigned
// above 3) blits nothing. the x tests take the screen width, the y tests the destination's
// Height (vtable 0xc8); a wrap's second blit takes the region moved back by the wrapped part
// (CXRect::operator- 0x10007946). a null region is the screen rect {0, 0, sw, sh}
template <class Blt>
void Canvas::backgroundBlits(int dstH, int px, int py, const Rect* region, Blt blt) const {
    const int sw = width, sh = height, bw = bkg_.w, bh = bkg_.h;
    const Rect r = region ? *region : Rect{0, 0, sw, sh};
    const Rect q = offset(r, px, py);
    // riwc's jump table 0x100d1d18 sends mode 3 to mode 0's block 0x100d1c38, the same as mode 0: one blit
    // of the common rect, no wrap (CBackgroundManager::Redraw 0x100d1600, reached through __redraw
    // 0x100d2380 from CRefreshScreen::Redraw 0x100d28c0)
    const int mode = mode_ == 3 && engine::game().bkgMode3Single ? 0 : mode_;
    switch (mode) {
    case 0: {
        Rect c = common(Rect{px, py, px + sw, py + sh}, q);
        if (c.x1 - c.x0 != 0 && c.y1 - c.y0 != 0) blt(r.x0, r.y0, c);
        break;
    }
    case 1:
        if (px <= bw - sw) {
            Rect c = common(Rect{px, 0, px + sw, sh}, q);
            if (c.x1 - c.x0 != 0 && c.y1 - c.y0 != 0) blt(r.x0, r.y0, c);
        } else {
            Rect c1 = common(Rect{px, 0, bw, sh}, q);
            if (c1.x1 - c1.x0 != 0 && c1.y1 - c1.y0 != 0) blt(r.x0, r.y0, c1);
            Rect c2 = common(Rect{0, 0, px - bw + sw, sh}, offset(r, -(bw - px), 0));
            if (c2.x1 - c2.x0 != 0 && c2.y1 - c2.y0 != 0) blt(c2.x0 + bw - px, r.y0, c2);
        }
        break;
    case 2:
        if (py <= bh - dstH) {
            Rect c = common(Rect{0, py, sw, py + sh}, q);
            if (c.x1 - c.x0 != 0 && c.y1 - c.y0 != 0) blt(r.x0, r.y0, c);
        } else {
            Rect c1 = common(Rect{0, py, sw, bh}, q);
            if (c1.x1 - c1.x0 != 0 && c1.y1 - c1.y0 != 0) blt(r.x0, r.y0, c1);
            Rect c2 = common(Rect{0, 0, sw, py - bh + sh}, offset(r, 0, -(bh - py)));
            if (c2.x1 - c2.x0 != 0 && c2.y1 - c2.y0 != 0) blt(r.x0, c2.y0 + bh - py, c2);
        }
        break;
    case 3: {
        bool wrapX = px > bw - sw, wrapY = py > bh - dstH;
        if (!wrapX && !wrapY) {
            Rect c = common(Rect{px, py, px + sw, py + sh}, q);
            if (c.x1 - c.x0 != 0 && c.y1 - c.y0 != 0) blt(r.x0, r.y0, c);
        } else if (wrapX && !wrapY) {
            Rect c1 = common(Rect{px, 0, bw, sh}, q);
            if (!isEmpty(c1)) blt(r.x0, r.y0, c1);
            Rect c2 = common(Rect{0, 0, px - bw + sw, sh}, offset(r, -(bw - px), 0));
            if (!isEmpty(c2)) blt(c2.x0 + bw - px, r.y0, c2);
        } else if (!wrapX && wrapY) {
            Rect c1 = common(Rect{0, py, sw, bh}, q);
            if (!isEmpty(c1)) blt(r.x0, r.y0, c1);
            Rect c2 = common(Rect{0, 0, sw, py - bh + sh}, offset(r, 0, -(bh - py)));
            if (!isEmpty(c2)) blt(r.x0, c2.y0 + bh - py, c2);
        }
        // wrapping both ways (0x100cad50 to 0x100caf45, then 0x100caf51 skips) nothing is
        // blitted: the region keeps what the surface held before
        break;
    }
    default: break;
    }
}

void Canvas::backgroundRegion(Surface& dst, int px, int py, const Rect* region) const {
    backgroundBlits(dst.h, px, py, region, [&](int x, int y, const Rect& c) { bltFast(dst, bkg_, x, y, c); });
}

void Canvas::drawBackground(Surface& dst, const Rect* region) {
    int px, py;
    if (!wrapBackground(px, py)) return;
#if defined(BLOOMOO_HAS_riu) || defined(BLOOMOO_HAS_risp)
    if (engine::game().bkgRedrawRiu) {
        std::optional<Rect> r;
        if (region) r = *region;
        backgroundBlitsRiu(dst.w, dst.h, px, py, r ? &*r : nullptr,
                           [&](int x, int y, const Rect& c) { bltFast(dst, bkg_, x, y, c); });
        return;
    }
#endif
    backgroundBlits(dst.h, px, py, region, [&](int x, int y, const Rect& c) { bltFast(dst, bkg_, x, y, c); });
}

// __redraw 0x10001f82 redraws the invalidated regions; here every frame is one full screen
// region, so each visible element is drawn once, in list order, over the background
const Drawable* Canvas::topDrawn() const {
    for (size_t i = items_.size(); i-- > 0;)
        if (items_[i].d->isVisible() && !items_[i].d->boundingBox().empty()) return items_[i].d;
    return nullptr;
}

static bool smallItem(const Rect& r) { return r.x1 - r.x0 < 128 && r.y1 - r.y0 < 128; }

const Drawable* Canvas::hiddenHand() const {
    if (!hideHand_) return nullptr;
    const Drawable* top = topDrawn();
    if (!top) return nullptr;
    Rect r = top->boundingBox();
    return smallItem(r) && r.x0 <= 0 && r.y0 <= 0 ? top : nullptr;
}

bool Canvas::handMoved() const {
    const Drawable* top = topDrawn();
    if (!top) return false;
    Rect r = top->boundingBox();
    return smallItem(r) && (r.x0 > 0 || r.y0 > 0);
}

bool Canvas::handBox(Rect& r) const {
    const Drawable* top = topDrawn();
    if (!top) return false;
    r = top->boundingBox();
    return smallItem(r);
}

const Drawable* Canvas::cursorAt(int x, int y) const {
    const Drawable* top = topDrawn();
    if (!top) return nullptr;
    const Rect r = top->boundingBox();
    if (!smallItem(r) || x < r.x0 - 2 || y < r.y0 - 2 || x >= r.x1 + 2 || y >= r.y1 + 2) return nullptr;
    return top;
}

void Canvas::composeWithout(Surface& dst, const Drawable* skip) {
    drawBackground(dst, nullptr);
    auto list = items_;
    for (auto& i : list)
        if (i.d->isVisible() && i.d != skip) {
            i.d->setDestiny(dst.w, dst.h);
            i.d->draw(dst);
        }
    if (flags & 2) toGrayScale(dst, bpp);
}

void Canvas::render(Surface& dst) {
    touchScreen(*this, "CRefreshScreen::__redraw 0x100cc990 (the screen ~CButton 0x100a3130 deleted)");
    if (regionsActive()) {
        renderRegions(dst);
        return;
    }
    refreshCounter++;
    drawBackground(dst, nullptr);
    // a snapshot, drawing never changes the list but be safe against reentrancy
    auto list = items_;
    const Drawable* hidden = hiddenHand();
    for (auto& i : list) {
        // __redraw 0x100cc990 reads +0x154 of every listed object
        objects::touchFreedGfx(i.d, "CRefreshScreen::__redraw 0x100cc990 (+0x154 of a graphic ~CButton 0x100a3130 deleted)");
        if (i.d->isVisible() && i.d != hidden) {
            // __redraw 0x100cc990: SetDestiny(screen) 0x10006654, then Redraw
            i.d->setDestiny(dst.w, dst.h);
            i.d->draw(dst);
        }
    }
    // __redraw 0x100cc990 ends with ToGrayScale(dest) when +0x160 & 2
    if (flags & 2) toGrayScale(dst, bpp);
    lastFrame = &dst;
    lastFrameStale = false;
}

// a hidden pass: everything render leaves behind but the pixels of dst. no blit of the
// background, no object drawn into dst; an object with a buffer of its own (an IMAGE's
// DRAWONTO queue, a CANVAS) still redraws that buffer. what the background does not cover
// keeps the pixels of the redraws before (the dll never clears the back surface), so without
// a background over all of dst the pass is composed in full
void Canvas::redrawState(Surface& dst) {
    touchScreen(*this, "CRefreshScreen::__redraw 0x100cc990 (the screen ~CButton 0x100a3130 deleted)");
    // the wrap is written back, a second one (render's) finds it done
    int px, py;
    if (!wrapBackground(px, py) || !backgroundCovers(dst, px, py)) {
        stateFallbacks++;
        render(dst);
        return;
    }
    refreshCounter++;
    auto list = items_;
    for (auto& i : list) {
        objects::touchFreedGfx(i.d, "CRefreshScreen::__redraw 0x100cc990 (+0x154 of a graphic ~CButton 0x100a3130 deleted)");
        if (i.d->isVisible()) {
            i.d->setDestiny(dst.w, dst.h);
            i.d->redrawState(dst.w, dst.h);
        }
    }
    lastFrame = &dst;
    lastFrameStale = true;
}

// the background blits of the whole screen region leave no pixel of dst from before: the
// blits (at most two, side by side) cover it. a vertical offset in mode 1 or a horizontal one
// in mode 2 leaves a strip, mode 3 wrapping both ways blits nothing
bool Canvas::backgroundCovers(const Surface& dst, int px, int py) const {
    if (!hasBkg_ || dst.w != width || dst.h != height) return false;
    int64_t area = 0;
    Rect seen[2];
    int n = 0;
    bool overlap = false;
    auto blt = [&](int x, int y, const Rect& c) {
        Rect r = c;
        if (!bltClip(dst.w, dst.h, bkg_.w, bkg_.h, x, y, r)) return;
        Rect d{x, y, x + r.x1 - r.x0, y + r.y1 - r.y0};
        for (int k = 0; k < n; k++)
            if (!d.intersect(seen[k]).empty()) overlap = true;
        if (n < 2) seen[n] = d;
        n++;
        area += (int64_t)(d.x1 - d.x0) * (d.y1 - d.y0);
    };
#if defined(BLOOMOO_HAS_riu) || defined(BLOOMOO_HAS_risp)
    if (engine::game().bkgRedrawRiu)
        backgroundBlitsRiu(dst.w, dst.h, px, py, nullptr, blt);
    else
#endif
        backgroundBlits(dst.h, px, py, nullptr, blt);
    return !overlap && n <= 2 && area == (int64_t)dst.w * dst.h;
}

bool Canvas::readyToDraw() {
    bool ok = true;
    for (auto& i : items_)
        if (i.d->isVisible() && !i.d->readyToDraw()) ok = false;  // keep going: ask for all of them
    return ok;
}

// body 0x100cc190: a priority window where -1 (any negative) is open, the bounding box, then
// the alpha at the point unless told to skip it; >= keeps the last of equal priorities
Drawable* Canvas::graphicsAt(int x, int y, bool onlyVisible, int minPrio, int maxPrio, bool ignoreAlpha) const {
    if (auto f = engine::game().canvasGraphicsAt) return f(*this, x, y, minPrio, maxPrio);
    Drawable* best = nullptr;
    int bestPrio = -1;
    for (auto& i : items_) {
        if (minPrio >= 0 && minPrio > i.priority) continue;
        if (maxPrio >= 0 && i.priority > maxPrio) continue;
        if (onlyVisible && !i.d->isVisible()) continue;
        const Rect b = i.d->boundingBox();
        // riu 0x1008c640 tests the box with CXRect::IsInRect 0x10089b10 -> 0x10089ae0: x0 <= x <= x1, y0 <= y <= y1,
        // the right and bottom edges inside. rikn 0x100cc190 (0x10003ed1 -> 0x100fbae0), rikwa 0x100cc210
        // (0x10003ef9 -> 0x100fc330), riwc 0x100d3030 (0x100d0020 -> 0x100cfff0) and ric 0x100caa20 (0x100c70f0 ->
        // 0x100c70c0) leave them out (JGE)
        if (engine::game().inRectInclusive ? !(b.x0 <= x && x <= b.x1 && b.y0 <= y && y <= b.y1) : !b.contains(x, y))
            continue;
        if (i.d->hasAlpha() && !ignoreAlpha &&
            (engine::game().graphicsAtPixelIndexed ? i.d->getPixelAlphaRisp(x, y) : i.d->alphaAt(x, y)) == 0)
            continue;
        if (bestPrio <= i.priority) {
            bestPrio = i.priority;
            best = i.d;
        }
    }
    return best;
}

void ScreenObject::setVisible(bool v) {
    if (inVisible_) {
        // listed in its own queue: Visible runs into itself without end
        if (objects::strictMode()) objects::strictCrash("CRefreshScreen::Visible 0x100cbf60 (itself in its queue)");
        return;
    }
    inVisible_ = true;
    // the queue's own cursor (+0x20) walks the live list
    for (size_t i = 0; i < canvas_.items().size(); i++) canvas_.items()[i].d->setVisible(v);
    inVisible_ = false;
}

bool Canvas::setFlags(const Drawable* d, int v) {
    if (!d) {
        flags = v;
        return true;
    }
    for (Item& it : items_)
        if (it.d == d) {
            it.flags = v;
            return true;
        }
    return false;
}

Rect ScreenObject::boundingBox() const {
    Rect r = getRect();
    if (hasDest_) {
        r.x1 = std::min(r.x1, destW_);
        r.y1 = std::min(r.y1, destH_);
    }
    // the clipping rect moved by GetPosition (0, 0), CXRect::Common 0x10004efd (nothing left: the
    // zero rect)
    if (clip_.x1 != clip_.x0 && clip_.y1 != clip_.y0) {
        Rect c{std::max(r.x0, clip_.x0), std::max(r.y0, clip_.y0), std::min(r.x1, clip_.x1), std::min(r.y1, clip_.y1)};
        if (c.x0 > c.x1 || c.y0 > c.y1) c = {};
        r = c;
    }
    return r;
}

}

#if !defined(BLOOMOO_HAS_riwc) && !defined(BLOOMOO_HAS_ric) && !defined(BLOOMOO_HAS_riu) && !defined(BLOOMOO_HAS_risp)
// a build without riwc, ric, risp and riu has no refresh regions (refreshregion_riwc_ric_riu_risp.cpp): GameProfile::refreshRegions is
// 0 in every game it holds, so nothing reaches these
namespace bloomoo::gfx {
void Canvas::invalidate(const Rect*) {}
void Canvas::invalidateObject(const Drawable*) {}
void Canvas::gfxInvalidate(Drawable&) {}
void Canvas::regionAdd(const Rect*) {}
void Canvas::regionClear() {}
void Canvas::bgInvalidate(const Rect*) {}
void Canvas::presented() {}
void Canvas::renderRegions(Surface&) {}
void Canvas::renderWhole(Surface&) {}
}  // namespace bloomoo::gfx
#endif
