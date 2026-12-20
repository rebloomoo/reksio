#include "objects/canvasobj.h"

#include "engine/engine.h"
#include "engine/game.h"
#include "objects/archive.h"
#include "engine/paths.h"
#include "objects/behaviour.h"
#include "platform/vfs.h"
#include "objects/container.h"
#include "objects/freedgfx.h"
#include "script/cnv.h"
#include "script/interp.h"
#include "gfx/wrap32.h"

#include <algorithm>

namespace bloomoo::objects {

// CMC_Canvas::CMC_Canvas(container, element) 0x1000602d: PRIORITY, WIDTH, HEIGHT, ALPHA,
// BACKGROUND, then create(size, ALPHA, BACKGROUND, PRIORITY, false); always on the screen
CanvasObject::CanvasObject(Container* c, const script::CnvElement* e) : GfxButton(c, e ? e->name : "", TCanvas) {
    int prio = 0, w = 0, h = 0;
    bool alpha = false, background = false;
    if (e) {
        prio = e->getInt("PRIORITY");
        w = e->getInt("WIDTH");
        h = e->getInt("HEIGHT");
        alpha = e->getBool("ALPHA");
        background = e->getBool("BACKGROUND");
        initHandlers(c, e);
        verifyBehaviours();
    }
    create(w, h, alpha, background, prio, false);
}

CanvasObject::~CanvasObject() {
    // ~CMC_Canvas 0x1004bbb0: >> and the delete of +0x4c (CMC_Canvas::done 0x100494f0 did it first
    // when it ran)
    touchFreedGfx(this, "~CMC_Canvas 0x1004bbb0 (delete of the CCanvas ~CButton 0x100a3130 deleted)");
    if (auto* en = eng()) en->forgetDrawable(this);
}

void CanvasObject::archive(XArchive& ar) {
    serializeBase(ar);
    auto* en = eng();
    if (ar.storing) {
        int prio = en ? en->canvas().priority(this) : -1;
        ar.putInt(img.w);
        ar.putInt(img.h);
        ar.putInt(prio);
        ar.putBool(alphaOn);
        ar.putBool(bkg != nullptr);
        return;
    }
    int32_t w = 0, h = 0, prio = 0;
    uint8_t alpha = 0, background = 0;
    ar.getInt(w);
    ar.getInt(h);
    ar.getInt(prio);
    ar.getBool(alpha);
    ar.getBool(background);
    create(w, h, alpha == 1, background == 1, prio, true);
}

// getBehavioursList 0x10001a64
std::vector<std::string> CanvasObject::signalNames() const {
    return {"ONINIT", "ONDONE", "ONSIGNAL", "ONFOCUSON", "ONFOCUSOFF", "ONCLICK", "ONRELEASE"};
}

void CanvasObject::init() { Object::init(); }

// CMC_Canvas::done 0x100494f0: the CCanvas leaves the screen
void CanvasObject::done() {
    touchFreedGfx(this, "CMC_Canvas::done 0x100494f0 (delete of the CCanvas ~CButton 0x100a3130 deleted)");
    if (auto* en = eng()) en->forgetDrawable(this);
}

void CanvasObject::create(int w, int h, bool alpha, bool background, int priority, bool noRestore) {
    auto* en = eng();
    if (en) en->canvas().remove(this);
    // CGraphicsObject(window, size, bpp) N 0x100bce10 keeps the size and new[]s __get_data_size
    // (w * h * 2); with ALPHA CCanvas new[]s w * h more. one size below 0 is a new[] of near 4 GB
    // (bad_alloc, not caught); two give a positive product and an object with negative sizes.
    // guard: a 0 size, strictCrash
    if ((w < 0 || h < 0) && strictMode()) strictCrash("CMC_Canvas::create 0x10049370 (a negative canvas size)");
    w = std::max(0, w);
    h = std::max(0, h);
    // CCanvas::CCanvas 0x10004331; the buffers are new[]ed, clear(false) zeroes the canvas, the
    // layer's alpha is memset, its colour is left as allocated (zero here)
    img = formats::Bitmap{};
    img.w = w;
    img.h = h;
    img.px.assign((size_t)w * h, 0);
    alphaOn = alpha;
    if (alpha) img.alpha.assign((size_t)w * h, 0);
    bkg.reset();
    children.clear();
    x = y = 0;
    visible = true;
    opacity = 0xff;
    if (background) {
        bkg = std::make_unique<formats::Bitmap>();
        bkg->w = w;
        bkg->h = h;
        bkg->px.assign((size_t)w * h, 0);
        if (alpha) bkg->alpha.assign((size_t)w * h, 0);
        bkgVisible = true;
        children.push_back({nullptr, "", -1});
    }
    if (en) en->canvas().put(this, priority);
    if (noRestore) return;
    for (auto& n : stored)
        if (gfx::Drawable* d = gfxObject(container_, n)) addChild(d, n, priority);
}

// CSortedVector::add 0x10001eb0: after the entries of equal priority, each object once
void CanvasObject::addChild(gfx::Drawable* d, const std::string& name, int priority) {
    for (auto& c : children)
        if (c.d == d) return;
    auto it = std::upper_bound(children.begin(), children.end(), priority,
                               [](int p, const Child& c) { return p < c.priority; });
    children.insert(it, Child{d, name, priority});
}

void CanvasObject::removeChild(gfx::Drawable* d) {
    for (auto it = children.begin(); it != children.end(); ++it)
        if (it->d && it->d == d) {
            children.erase(it);
            return;
        }
}

// removeAll 0x1000146f: everything goes, the background layer is added back at -1
void CanvasObject::removeAllChildren() {
    children.clear();
    if (bkg) children.push_back({nullptr, "", -1});
}

void CanvasObject::clear(bool background) {
    std::fill(img.px.begin(), img.px.end(), 0);
    std::fill(img.alpha.begin(), img.alpha.end(), 0);
    if (background && bkg) {
        std::fill(bkg->px.begin(), bkg->px.end(), 0);
        std::fill(bkg->alpha.begin(), bkg->alpha.end(), 0);
    }
}

// a child destroyed elsewhere is dropped like CCanvas::onDestroy 0x100035d5 would
void CanvasObject::dropStale() {
    children.erase(std::remove_if(children.begin(), children.end(),
                                  [&](const Child& c) { return c.d && gfxObject(container_, c.name) != c.d; }),
                   children.end());
}

// canvases inside each other recurse until the stack runs out in the dll
static int depth = 0;

int CanvasObject::redrawDepth() { return depth; }

void CanvasObject::recompose() {
    if (depth > 8 && guardsOn()) return;
    depth++;
    clear(false);
    dropStale();
    auto list = children;
    for (auto& c : list) {
        if (!c.d) {
            if (bkg && bkgVisible) blitInto(img, {bkg.get(), 0, 0, 0xff});
            continue;
        }
        if (c.d == this && guardsOn()) continue;
        if (gfxVisibleFlag(c.d)) objects::redrawInto(img, c.d);
    }
    depth--;
}

void CanvasObject::draw(gfx::Surface& dst) { drawAt(dst, x, y); }

void CanvasObject::drawAt(gfx::Surface& dst, int px, int py) {
    recompose();
    gfx::blit(dst, img, px, py, opacity);
}

uint8_t CanvasObject::alphaAt(int px, int py) const {
    if (!img.hasAlpha()) return 0xff;
    int lx = px - x, ly = py - y;
    if (lx < 0 || ly < 0 || lx >= img.w || ly >= img.h) return 0;
    return img.alpha[(size_t)ly * img.w + lx];
}

// CMC_Canvas_Runner (run 0x10005240)
// what a CMC_Canvas_Runner::run case (body N 0x1004b6f0, the 18 cases read) reads through +0x4c
// (the CCanvas) when a ~CButton (0x100a3130) deleted it (freedgfx.h). from the listings: ERASE
// (vt 0x12c) and DRAW (vt 0x130) read +0x4c after their three parameters, DRAW's named graphic's
// vt 0x114 first; CAPTURE (an optional bool) goes to CMC_Canvas::capture 0x100498f0, whose first
// act is vt 0x128 of +0x4c; RECREATE takes its six parameters, then CMC_Canvas::create 0x10049370
// deletes +0x4c. SETPRIORITY ends with its Invalidate (vt 0x104). ADD (CMC_Canvas::add
// 0x100072b1, vt 0x118 of +0x4c) and REMOVE 0x100067ee read it only when the named object is
// found (checked in call); SETASBUTTON 0x10004a6b sets the object's own flags (not listed)
static const FreedCase kFreedCanvasCases[] = {
    {"SAVE", "CMC_Canvas_Runner::save 0x1004a640 (the CCanvas ~CButton 0x100a3130 deleted)", 1},
    {"GETPOSITIONX", "CMC_Canvas_Runner::getPositionX 0x1004a8e0 (the CCanvas ~CButton 0x100a3130 deleted)", 0},
    {"GETWIDTH", "CMC_Canvas_Runner::getWidth 0x1004a980 (the CCanvas ~CButton 0x100a3130 deleted)", 0},
    {"SETPOSITION", "CMC_Canvas_Runner::setPosition 0x1004a1f0 (the CCanvas ~CButton 0x100a3130 deleted)", 2},
    {"CAPTURE", "CMC_Canvas::capture 0x100498f0 (vt 0x128 of the CCanvas ~CButton 0x100a3130 deleted)", 0},
    {"ERASE", "CMC_Canvas_Runner::erase 0x1004a430 (the CCanvas ~CButton 0x100a3130 deleted)", 3},
    {"MOVE", "CMC_Canvas_Runner::move 0x1004a270 (the CCanvas ~CButton 0x100a3130 deleted)", 2},
    {"CLEAR", "CMC_Canvas_Runner::clear 0x1004a2d0 (the CCanvas ~CButton 0x100a3130 deleted)", 0},
    {"GETHEIGHT", "CMC_Canvas_Runner::getHeight 0x1004a9d0 (the CCanvas ~CButton 0x100a3130 deleted)", 0},
    {"SETPRIORITY", "CMC_Canvas_Runner::setPriority 0x1004a190 (the CCanvas ~CButton 0x100a3130 deleted)", 1},
    {"SETOPACITY", "CMC_Canvas_Runner::setOpacity 0x1004a370 (the CCanvas ~CButton 0x100a3130 deleted)", 1},
    {"DRAW", "CMC_Canvas_Runner::draw 0x1004a590 (the CCanvas ~CButton 0x100a3130 deleted)", 3},
    {"GETNUMVISIBLEPIXELS", "CMC_Canvas_Runner::getNumVisiblePixels 0x1004a4d0 (the CCanvas ~CButton 0x100a3130 deleted)", 0},
    {"GETPOSITIONY", "CMC_Canvas_Runner::getPositionY 0x1004a930 (the CCanvas ~CButton 0x100a3130 deleted)", 0},
    {"RECREATE", "CMC_Canvas::create 0x10049370 (delete of the CCanvas ~CButton 0x100a3130 deleted)", 6},
};

Value CanvasObject::call(script::Ctx& ctx, const std::string& m, script::Args& a) {
    auto argInt = [&](size_t i) { return i < a.size() ? a[i].toInt() : 0; };
    auto argBool = [&](size_t i, bool def) { return i < a.size() ? a[i].toBool() : def; };
    auto argStr = [&](size_t i) { return i < a.size() ? a[i].toStr() : std::string(); };
    Container* cont = ctx.cont ? ctx.cont : container_;
    auto* en = eng();
    // draw 0x100067c6: the named graphic's vt 0x114 comes before +0x4c's vt 0x130
    if (m == "DRAW" && a.size() >= 3 && cont)
        touchFreedGfx(cont->getGraphicsObject(a[0].toStr()), "CMC_Canvas_Runner::draw 0x1004a590 (vt 0x114 of the named graphic ~CButton 0x100a3130 deleted)");
    touchFreedCase(this, kFreedCanvasCases, m, a.size());
    if (m == "ADD" && a.size() >= 1 && container_ && container_->getGraphicsObject(a[0].toStr()))
        touchFreedGfx(this, "CMC_Canvas::add 0x10049800 (vt 0x118 of the CCanvas ~CButton 0x100a3130 deleted)");
    if (m == "REMOVE" && a.size() >= 1 && cont && cont->getGraphicsObject(a[0].toStr()))
        touchFreedGfx(this, "CMC_Canvas_Runner::remove 0x1004a0f0 (vt 0x11c of the CCanvas ~CButton 0x100a3130 deleted)");
    if (m == "ADD") {
        needArgs(a, 1);
        // add 0x10005e8e -> CMC_Canvas::add 0x10049800: IMAGE and TEXT are remembered too
        std::string n = argStr(0);
        gfx::Drawable* d = gfxObject(container_, n);
        if (!d) return {};
        if (Object* o = container_ ? container_->getObject(n) : nullptr)
            if (o->type() == TImage || o->type() == TText) stored.push_back(n);
        addChild(d, n, a.size() > 1 ? argInt(1) : 0);
        return {};
    }
    if (m == "REMOVE") {
        needArgs(a, 1);
        // remove 0x100067ee: off the canvas, still remembered for RECREATE
        if (gfx::Drawable* d = gfxObject(cont, argStr(0))) removeChild(d);
        return {};
    }
    if (m == "SHOW" || m == "HIDE") {
        // cases 3 / 4: Visible on the CCanvas
        visible = m == "SHOW";
        return {};
    }
    if (m == "SETPRIORITY") {
        needArgs(a, 1);
        // setPriority 0x100042a0: CRefreshScreen::SetPriority
        if (en) en->canvas().setPriority(this, argInt(0));
        return {};
    }
    if (m == "SETPOSITION") {
        needArgs(a, 2);
        // setPosition 0x10003030
        x = argInt(0);
        y = argInt(1);
        return {};
    }
    if (m == "MOVE") {
        needArgs(a, 2);
        // move 0x10003495
        x += argInt(0);
        y += argInt(1);
        return {};
    }
    if (m == "CLEAR") {
        // clear 0x10003b43: removeAll, clear(true) (the layer too), Invalidate
        removeAllChildren();
        clear(true);
        return {};
    }
    if (m == "CAPTURE") {
        // capture 0x10003035 -> CMC_Canvas::capture 0x100498f0 -> CCanvas::capture 0x100b0890:
        // the canvas redrawn into its layer at (0,0) opaque, every child taken off; with TRUE
        // (the default) the remembered IMAGE / TEXT objects are deleted from the scene
        bool del = argBool(0, true);
        if (!bkg) {
            // SetDestiny(null) + Redraw: the final blit has no destination
            if (strictMode()) strictCrash("CCanvas::capture 0x100b0890");
        } else {
            int ox = x, oy = y;
            uint8_t op = opacity;
            x = y = 0;
            opacity = 0xff;
            recompose();
            blitInto(*bkg, {&img, 0, 0, 0xff});
            x = ox;
            y = oy;
            opacity = op;
            removeAllChildren();
        }
        if (del && container_) {
            for (auto& n : stored) {
                Object* o = container_->getObject(n);
                if (!o) continue;
                auto owned = container_->removeObject(o);
                if (owned && en) en->graveyard.push_back(std::move(owned));
            }
        }
        stored.clear();
        return {};
    }
    if (m == "SETOPACITY") {
        needArgs(a, 1);
        // setOpacity 0x1000498a
        opacity = (uint8_t)argInt(0);
        return {};
    }
    if (m == "SETASBUTTON") {
        needArgs(a, 1);
        // setAsButton 0x10004a6b -> 0x10002c2a: +0x56 the button, +0x57 the cursor (default TRUE)
        asButton = argBool(0, false);
        cursor = argBool(1, true);
        return {};
    }
    if (m == "ERASE") {
        needArgs(a, 3);
        // erase 0x1000324c -> CCanvas::erase 0x100b0950: the object's alpha (from its own
        // corner, even when x or y is clipped) taken off the canvas and layer alpha
        gfx::Drawable* d = gfxObject(cont, argStr(0));
        GfxPixels p;
        bool ok = d && gfxPixels(d, p) && p.bmp->hasAlpha() && bkg && bkg->hasAlpha() && img.hasAlpha();
        if (!ok) {
            // a missing object, layer or alpha channel is a null read in the dll
            if (strictMode()) strictCrash("CCanvas::erase 0x100b0950");
            return {};
        }
        int px = argInt(1), py = argInt(2);
        const formats::Bitmap& s = *p.bmp;
        int x0 = std::max(px, 0), y0 = std::max(py, 0);
        int x1 = s.w + px <= img.w ? s.w + px : img.w;
        int y1 = s.h + py <= img.h ? s.h + py : img.h;
        // both indices are 32 bit, added to a pointer: they wrap (imul 0x100b0950)
        uint32_t oi = 0, ci = (uint32_t)wrap32::add32(wrap32::mul32(img.w, y0), x0);
        for (int row = y0; row < y1; row++) {
            if (x0 < x1) {
                for (int k = 0; k < x1 - x0; k++, oi++) {
                    const uint32_t c = ci + (uint32_t)k;
                    if (oi >= s.alpha.size() || c >= img.alpha.size()) continue;
                    uint8_t o = s.alpha[oi];
                    img.alpha[c] = o < img.alpha[c] ? (uint8_t)(img.alpha[c] - o) : 0;
                    bkg->alpha[c] = o < bkg->alpha[c] ? (uint8_t)(bkg->alpha[c] - o) : 0;
                }
                ci += (uint32_t)(x1 - x0);
            }
            oi += (uint32_t)(s.w - x1 + x0);
            ci += (uint32_t)(x0 - x1 + img.w);
        }
        return {};
    }
    if (m == "DRAW") {
        needArgs(a, 3);
        // draw 0x100067c6 -> CCanvas::draw 0x100b0be0: the object redrawn into the layer at x, y,
        // shown or not; its GetPosition is put back with setPosition afterwards
        // getParameterString 0, getParameterInteger 1 and 2, all before CCanvas::draw (0x1004a5ad..0x1004a5e0)
        gfx::Drawable* d = gfxObject(cont, argStr(0));
        const int x = argInt(1);
        const int y = argInt(2);
        if (!d || !bkg) {
            if (strictMode()) strictCrash("CCanvas::draw 0x100b0be0");
            return {};
        }
        int ox, oy;
        gfxDrawnPosition(d, ox, oy);
        gfxSetPosition(d, x, y);
        objects::redrawInto(*bkg, d);
        gfxSetPosition(d, ox, oy);
        return {};
    }
    if (m == "SAVE") {
        // save 0x10002329: file [, scale x [, scale y [, x0, y0, x1, y1]]]. a rect with width and
        // height is a Copy 0x100042fa cropped (crop 0x10003a03), otherwise the CCanvas itself;
        // what the scales do is the game's (game_<game>.cpp);
        // CGraphicsObject::Save 0x10003350 / 0x100070cc writes it uncompressed
        needArgs(a, 1);
        std::string file = argStr(0);
        double sx = a.size() > 1 ? a[1].toDbl() : 1.0;
        double sy = a.size() > 2 ? a[2].toDbl() : 1.0;
        gfx::Rect r;
        if (a.size() > 3) {
            needArgs(a, 7);
            r = {argInt(3), argInt(4), argInt(5), argInt(6)};
        }
        bool copy = r.x1 - r.x0 != 0 && r.y1 - r.y0 != 0;
        formats::Bitmap cropped;
        if (copy) cropped = gfxCrop(img, r);
        formats::Bitmap& target = copy ? cropped : img;
        bool deletesOwn = false;
        if (auto f = engine::game().canvasSaveScaleDbl) deletesOwn = f(target, sx, sy, copy);
        else engine::game().canvasSaveScale(target, (float)sx, (float)sy, copy, scaleX, scaleY);
        const formats::Bitmap& out = target;
        if (Container* fc = container_)
            platform::vfs().write(engine::resolveFile(file, fc->fileDir()), gfxSaveImg(out, x, y, 0));
        // riwc 0x1005c703: the saved object deleted, here the canvas's own CCanvas (+0x4c), which
        // every later use of this CANVAS reads freed
        if (deletesOwn && strictMode()) strictCrash("CMC_Canvas_Runner::save 0x1005c703 (the canvas's CCanvas deleted)");
        return {};
    }
    if (m == "GETPOSITIONX") return Value::ofInt(x);  // getPositionX 0x10002478, getPosition
    if (m == "GETPOSITIONY") return Value::ofInt(y);  // getPositionY 0x10006ab9
    if (m == "GETWIDTH") return Value::ofInt(img.w);  // getWidth 0x10002e50, Size().cx
    if (m == "GETHEIGHT") return Value::ofInt(img.h); // getHeight 0x10003db9, Size().cy
    if (m == "GETNUMVISIBLEPIXELS") {
        // getNumVisiblePixels 0x10006a96: non-zero bytes of the layer's alpha
        if (!bkg || !bkg->hasAlpha()) {
            if (strictMode()) strictCrash("CMC_Canvas_Runner::getNumVisiblePixels 0x1004a4d0");
            return Value::ofInt(0);
        }
        int n = (int)std::count_if(bkg->alpha.begin(), bkg->alpha.end(), [](uint8_t v) { return v != 0; });
        return Value::ofInt(n);
    }
    if (m == "RECREATE") {
        needArgs(a, 6);
        // recreate 0x100076df: create(size(a0, a1), a2 alpha, a3 background, a4 priority,
        // a5 leave the remembered objects out)
        // read in order 0..5 (0x1004aa35..0x1004aa81)
        const int w = argInt(0), h = argInt(1);
        const bool alpha = argBool(2, false), back = argBool(3, false);
        const int prio = argInt(4);
        const bool leave = argBool(5, false);
        create(w, h, alpha, back, prio, leave);
        return {};
    }
    Value r = Object::call(ctx, m, a);
    if (m == "ADDBEHAVIOUR") verifyBehaviours();
    return r;
}

}
