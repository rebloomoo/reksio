// risp's own IMAGE and CANVAS_OBSERVER code (RiSP-piklib61/PIKLib61.dll, read with rea ghidra through the p6 job
// server). the cases PIKLib61's runners share with the port's
// image.cpp / canvasobserver.cpp stay there
#include "objects/image.h"

#include <cstdio>

#include "engine/engine.h"
#include "engine/game.h"
#include "objects/canvasobserver.h"
#include "objects/container.h"
#include "objects/freedgfx.h"
#include "script/interp.h"

namespace bloomoo::objects {

using script::Value;

// CImage::Load(CXString, bool) 0x10023bb0 (listing): Invalidate (vt 0x8c), flush (vt 0x98), CFile::Open
// 0x1001a3c0 of the name and Load(CFile*) (vt 0x58); no name test, every file is read as a PIK / NVI / BMP header
// by Load(CFile*) 0x100239f0 (the header formats are the animo group's)
bool imageNameIsImgRisp(const std::string&) { return true; }

// 0x10023bb0: a failed open with no big file at the window's +0x9c is error 2000 (with one, a Seek of -1 leaves
// no error); then CWindow::QuitOnError 0x10063430 (this, name): CUnit6::quitOnError is CHashtable::contains
// 0x10047c00, folded to `return false`, so the box always shows (GameProfile::quitOnError, image.cpp).
// unreachable in risp: every IMAGE FILENAME of the 141 scripts is shipped

// CMC_Image::onCollision 0x10033180 / onCollisionFinished 0x10033230 (listing, this the CCollisionObserver at
// +0x48): for the image itself (+0x50) "onCollision^" + CMC_Scene::getGraphicsObjectName 0x100394e0 of the other
// through vt 0x38; when nobody took it the plain "onCollision" through vt 0x38 again, with no parameters. no +0x34
// flag test. no RiSP IMAGE has an ONCOLLISION handler
void imageCollisionRisp(Image& im, const char* sig, gfx::Drawable* a, gfx::Drawable* b) {
    if (a != im.img_) return;
    std::string other = graphicsObjectName(im.container_, b, true);
    if (im.onSignal(std::string(sig) + "^" + other)) return;
    im.onSignal(sig);
}

// CMC_Image of risp has no done of its own: the vtable 0x10071da4's slot 0x24 is CMC_Object::done 0x10036f00. the
// CImage stays on the screen, in the inspector and in the resources until the dtor
void imageDoneRisp(Image& im) { im.Object::done(); }

// ~CMC_Image 0x10032fe0: removeCollisionsMonitoring 0x1003f0a0 (the scene's vt 0x70 with +0x50 and the observer at
// +0x48) and CRefreshScreen::operator>> of +0x50; no Visible(0), and the CImage is not deleted (a clone has none:
// clone is `return 0`)
void imageDtorRisp(Image& im) {
    if (!im.hasImg_) return;
    Image* p = im.img_;
    im.removeCollisionsMonitoring();
    touchFreedGfx(p, "~CMC_Image 0x10032fe0 (operator>> of a CImage already deleted)");
    if (auto* en = im.eng()) en->canvas().remove(p);
}

// CImage::show 0x10024320 (vt 0x88 of +0x140): not loaded (isLoaded +0x164) with a name (+0x144): Load(name, true)
// (vt 0x90); then Visible(1) (vt 0x3c). only a flush leaves a loaded CImage unloaded here
void showRisp(Image* p) {
    touchFreedGfx(p, "CImage::show 0x10024320 (a CImage already deleted)");
    const bool rr = gfx::regionDll() != 0;
    if (p->flushedRisp_ && !p->playName_.empty()) {
        // CImage::Load 0x10023bb0: Invalidate (vt 0x8c) before, Visible(1) and Invalidate again after a load
        if (rr) gfx::Canvas::gfxInvalidate(*p);
        imageLoadInPlaceRiu(*p, p->playName_);
        p->flushedRisp_ = false;
        if (rr && p->bmp_) p->gfxVisible(true), gfx::Canvas::gfxInvalidate(*p);
    }
    p->gfxVisible(true);
}

// CImage::hide 0x10024380: with releaseAfterUse (vt 0x14, +0x165) flush 0x10023df0 (Flush vt 0x40, +0x164 = 0);
// then Visible(0). +0x165 is FLUSHAFTERPLAYED, which no RiSP IMAGE has
void hideRisp(Image* p) {
    touchFreedGfx(p, "CImage::hide 0x10024380 (a CImage already deleted)");
    if (p->releaseAfterUse) {
        p->bmp_.reset();
        p->data_.reset();
        p->flushedRisp_ = true;
    }
    p->gfxVisible(false);
}

// CMC_Image::CMC_Image 0x100326a0 after CRefreshScreen::put (0x10032a8b): CImage::setVisibility (vt 0x84 of +0x140,
// 0x1000ac30, shared with CAnimo) with VISIBLE: show (vt 0x88) or hide (vt 0x8c). so a CImage on the screen gets
// its box invalidated a second time (Visible's Invalidate, vt 0x8c, 0x10021a20, no visibility test): the refresh
// regions' list moves that box to its end, or holds it twice
void imageInitVisibilityRisp(Image& im, bool visible) {
    if (visible) showRisp(im.img_);
    else hideRisp(im.img_);
}

bool imageRunnerRisp(Object& o, script::Ctx& ctx, const std::string& m, script::Args& a, Value& out) {
    auto* im = dynamic_cast<Image*>(&o);
    if (!im) return false;
    Image* p = im->img_;
    auto need = [&](size_t i) {
        if (i >= a.size() && strictMode()) strictCrash("CMC_Runner::getParameter (CMC_Image_Runner::run 0x100333a0)");
        return i < a.size();
    };
    auto argInt = [&](size_t i) { return need(i) ? a[i].toInt() : 0; };
    Container* cont = ctx.cont ? ctx.cont : im->container_;
    if (m == "SHOW") {
        showRisp(p);
        return out = {}, true;
    }
    if (m == "HIDE") {
        hideRisp(p);
        return out = {}, true;
    }
    if (m == "LOAD") {
        // 0x100335ee: getParameter string (vt 0x38), Load(value, true) (vt 0x90) on the CImage: the riu in-place
        // load, then 0x10023c6c's Visible(1) when it loaded
        const std::string f = need(0) ? a[0].toStr() : std::string();
        touchFreedGfx(p, "CMC_Image_Runner::run 0x100333a0 LOAD (vt 0x90 of a CImage already deleted)");
        // CImage::Load 0x10023bb0: Invalidate (vt 0x8c) first, then Visible(1) (vt 0x3c, its own Invalidate) and
        // Invalidate again once loaded
        const bool rr = gfx::regionDll() != 0;
        if (rr) gfx::Canvas::gfxInvalidate(*p);
        imageLoadInPlaceRiu(*im, f);
        p->flushedRisp_ = false;
        if (p->bmp_) {
            p->gfxVisible(true);
            if (rr) gfx::Canvas::gfxInvalidate(*p);
        }
        return out = {}, true;
    }
    if (m == "SETCLIPPING") {
        // 0x100336d0: one argument: getGraphicsObject of its name and that object's GetBoundingBox (vt 0x78) with no
        // null test; else four integers. SetClippingRect 0x10022200 (vt 0x88) stores it while +0x124 is 0, which
        // only the ctors and copies write (0)
        gfx::Rect r;
        if (a.size() == 1) {
            gfx::Drawable* d = graphicsObject(cont, a[0].toStr());
            if (!d) {
                if (strictMode()) strictCrash("CMC_Image_Runner::run 0x100333a0 SETCLIPPING (GetBoundingBox of null)");
                return out = {}, true;
            }
            r = d->boundingBox();
        } else {
            r = {argInt(0), argInt(1), argInt(2), argInt(3)};
        }
        p->clip = r;
        return out = {}, true;
    }
    if (m == "SETSCALEFACTOR") {
        // 0x10033ec0: two integers, setScaleFactor 0x10022100 (arg0 * 0.001, arg1 * 0.001) as floats; GetBoundingBox
        // 0x10020730 scales by them (Image::boundingBox)
        const int sx = argInt(0), sy = argInt(1);
        p->scaleX = (float)((double)sx * 0.001);
        p->scaleY = (float)((double)sy * 0.001);
        return out = {}, true;
    }
    return false;
}

// CMC_CanvasObserver_Runner::run 0x1002dc80 (listing): REFRESH ADD REMOVE SETBACKGROUND as the shared cases;
// GETGRAPHICSAT reads x and y (getParameter 0 and 1), and min / max (2 and 3) only with exactly 4 arguments, else
// -1; 0x1002db20 calls CRefreshScreen::getGraphicsAt 0x1004d640 (vt 0x90; no visibility test, the alpha through
// GetPixel when there is one) and names the result with CMC_Scene::getGraphicsObjectName on the observer's own scene
// (+0x50); none gives "" (0x100a2ae0), not "NULL". getGraphicsAt's max test compares the priority with the MIN
// (`max < 0 || prio <= min`). reached: 24LASER's three getgraphicsat(x, y)
bool observerRunnerRisp(Object& o, script::Ctx& ctx, const std::string& m, script::Args& a, Value& out) {
    auto* ob = dynamic_cast<CanvasObserver*>(&o);
    if (!ob || m != "GETGRAPHICSAT") return false;
    engine::Engine* en = ob->container() ? ob->container()->engine() : nullptr;
    if (!en) return false;
    auto need = [&](size_t i) {
        if (i >= a.size() && strictMode())
            strictCrash("CMC_Runner::getParameter (CMC_CanvasObserver_Runner::run 0x1002dc80)");
        return i < a.size();
    };
    const int px = need(0) ? a[0].toInt() : 0;
    const int py = need(1) ? a[1].toInt() : 0;
    int mn = -1, mx = -1;
    if (a.size() == 4) {
        mn = a[2].toInt();
        mx = a[3].toInt();
    }
    gfx::Drawable* d = nullptr;
    if (mx >= 0 && mn < 0) {
        // prio <= a negative min: the canvas's own max filter takes only a max >= 0, so the walk is done here
        int best = -1;
        for (auto& i : en->canvas().items()) {
            if (i.priority > mn) continue;
            if (!i.d->boundingBox().contains(px, py)) continue;
            if (i.d->hasAlpha() && i.d->alphaAt(px, py) == 0) continue;
            if (best <= i.priority) best = i.priority, d = i.d;
        }
    } else {
        d = en->canvas().graphicsAt(px, py, false, mn, mx >= 0 ? mn : -1, false);
    }
    out = Value::ofStr(d ? graphicsObjectName(ob->container(), d, false) : std::string());
    return true;
}

}
