#include "objects/scroll.h"

#include "engine/game.h"

#include "objects/archive.h"
#include "objects/container.h"
#include "objects/misc.h"
#include "script/cnv.h"
#include "script/interp.h"
#include "script/xstring.h"

#include <algorithm>

namespace bloomoo::objects {

void ScrollObject::archive(XArchive& ar) {
    serializeBase(ar);
    if (ar.storing) ar.putRect(viewport);
    else ar.getRect(viewport);
}

// CMC_Scroll::CMC_Scroll(container, element) 0x10004da9 (N 0x10087500): +0x48 the VIEWPORT rect
// (getPropertyRectValue: ", \n\r" separated, a missing one zero), +0x5c / +0x60 0, +0x64 the
// CXVector, then initializeBehaviours
ScrollObject::ScrollObject(Container* c, const script::CnvElement* e) : GfxScriptObject(c, e ? e->name : "", TScroll) {
    if (!e) return;
    viewport = propertyRect(e, "VIEWPORT");
    initHandlers(c, e);
}

// CGraphicsObject::SetClippingRect (vtable 0xfc, 0x10003fd0) on the object, object-local; a
// zero rect clears it
static void setClip(gfx::Drawable* d, const gfx::Rect* r) { d->setClippingRect(r ? *r : gfx::Rect{}); }

void ScrollObject::dropStale() {
    items.erase(std::remove_if(items.begin(), items.end(),
                               [&](const Item& i) { return gfxObject(container_, i.name) != i.d; }),
                items.end());
}

// outside the viewport: hidden; inside: clipped to it (GetPosition-relative) and shown
void ScrollObject::fit(gfx::Drawable* d) {
    gfx::Rect c = rectCommon(d->boundingBox(), viewport);
    if (c.x1 == c.x0 || c.y1 == c.y0) {
        if (gfxVisibleFlag(d)) d->setVisible(false);
        return;
    }
    int px, py;
    gfxDrawnPosition(d, px, py);
    gfx::Rect r{c.x0 - px, c.y0 - py, c.x1 - px, c.y1 - py};
    setClip(d, &r);
    if (!gfxVisibleFlag(d)) d->setVisible(true);
}

// add 0x10006596: like fit, except that an object outside is left as it is
void ScrollObject::add(gfx::Drawable* d, const std::string& name) {
    gfx::Rect c = rectCommon(d->boundingBox(), viewport);
    if (c.x1 != c.x0 && c.y1 != c.y0) {
        int px, py;
        gfxDrawnPosition(d, px, py);
        gfx::Rect r{c.x0 - px, c.y0 - py, c.x1 - px, c.y1 - py};
        setClip(d, &r);
        if (!gfxVisibleFlag(d)) d->setVisible(true);
    }
    items.push_back({d, name});
}

// remove 0x10007932: out of the list, clipping cleared, visibility kept
void ScrollObject::remove(gfx::Drawable* d) {
    for (auto it = items.begin(); it != items.end(); ++it)
        if (it->d == d) {
            items.erase(it);
            break;
        }
    setClip(d, nullptr);
}

void ScrollObject::invalidate() {
    dropStale();
    if (engine::game().scrollInvalidateAppends) {
        // riwc 0x100a3090 (unreachable in riwc: no SCROLL in its scripts): no SetClippingRect(0, 0, 0, 0) first,
        // the fit as rikn's, and then each object goes back into +0x64 (vt 0x2c CXVector::add 0x100ebc50,
        // 0x100a31a0) while the loop walks it to the count it reads each round: the list grows by one per object,
        // the loop never ends and the vector grows until the heap gives out. strict stops; the guard does the
        // first pass, which every later round repeats on the same objects
        if (!items.empty() && strictMode())
            strictCrash("CMC_Scroll::invalidate 0x100a3090 (each object added again to the list it walks)");
        for (auto& i : items) fit(i.d);
        return;
    }
    for (auto& i : items) {
        setClip(i.d, nullptr);
        fit(i.d);
    }
}

void ScrollObject::scroll(int dx, int dy) {
    scrollX += dx;
    scrollY += dy;
    dropStale();
    for (auto& i : items) {
        setClip(i.d, nullptr);
        gfxMove(i.d, dx, dy);
        fit(i.d);
    }
}

// move 0x1000600f: viewport and objects together, nothing hidden or shown
void ScrollObject::move(int dx, int dy) {
    if (dx == 0 && dy == 0) return;
    viewport = {viewport.x0 + dx, viewport.y0 + dy, viewport.x1 + dx, viewport.y1 + dy};
    dropStale();
    for (auto& i : items) gfxMove(i.d, dx, dy);
}

// CMC_Scroll_Runner (run 0x100042be)
void ScrollObject::moveViewport(int dx, int dy) {
    viewport = {viewport.x0 + dx, viewport.y0 + dy, viewport.x1 + dx, viewport.y1 + dy};
    invalidate();
}

Value ScrollObject::call(script::Ctx& ctx, const std::string& m, script::Args& a) {
    auto argInt = [&](size_t i) { return i < a.size() ? a[i].toInt() : 0; };
    auto argStr = [&](size_t i) { return i < a.size() ? a[i].toStr() : std::string(); };
    Container* cont = ctx.cont ? ctx.cont : container_;
    if (m == "ADD") {
        needArgs(a, 1);
        // add 0x100029fa
        std::string n = argStr(0);
        if (gfx::Drawable* d = gfxObject(cont, n)) add(d, n);
        return {};
    }
    if (m == "REMOVE") {
        needArgs(a, 1);
        // remove 0x1000763a
        if (gfx::Drawable* d = gfxObject(container_, argStr(0))) remove(d);
        return {};
    }
    // scrollUp 0x10003800 / scrollDown 0x100026ee / scrollLeft 0x10001c7b / scrollRight 0x100051a5
    if (m == "SCROLLUP" || m == "SCROLLDOWN" || m == "SCROLLLEFT" || m == "SCROLLRIGHT") {
        needArgs(a, 1);
        int n = argInt(0);
        if (m == "SCROLLUP") scroll(0, -n);
        else if (m == "SCROLLDOWN") scroll(0, n);
        else if (m == "SCROLLLEFT") scroll(-n, 0);
        else scroll(n, 0);
        return {};
    }
    if (m == "SETVIEWPORT") {
        needArgs(a, 4);
        // setViewport 0x10005402 -> CMC_Scroll::setViewport 0x10007937: x0, y0, x1, y1
        viewport = {argInt(0), argInt(1), argInt(2), argInt(3)};
        invalidate();
        return {};
    }
    if (m == "MOVEVIEWPORT") {
        needArgs(a, 2);
        // moveViewport 0x100033d7 -> 0x1000709f
        int dx = argInt(0), dy = argInt(1);
        moveViewport(dx, dy);
        return {};
    }
    if (m == "MOVE") {
        needArgs(a, 2);
        // move 0x10003e3b
        const int dx = argInt(0);
        const int dy = argInt(1);
        move(dx, dy);
        return {};
    }
    if (m == "INVALIDATE") {
        // invalidate 0x10001b63
        invalidate();
        return {};
    }
    return Object::call(ctx, m, a);
}

}
