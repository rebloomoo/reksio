#include "objects/vgo.h"

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/input.h"
#include "gfx/wrap32.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "objects/freedgfx.h"
#include "script/cnv.h"
#include "script/interp.h"

#include <algorithm>
#include <cmath>

namespace bloomoo::objects {

// CMC_VirtualGraphicsObject::CMC_VirtualGraphicsObject(container, element) 0x100041ba: TOCANVAS,
// VISIBLE, MONITORCOLLISION, MONITORCOLLISIONALPHA, PRIORITY; SOURCE and MASK are only stored
VirtualGfx::VirtualGfx(Container* c, const script::CnvElement* e) : GfxScriptObject(c, e ? e->name : "", TVirtualGfx) {
    if (!e) return;
    toCanvas = e->getBool("TOCANVAS");
    visible = e->getBool("VISIBLE");
    monitorCollision = e->getBool("MONITORCOLLISION");
    monitorCollisionAlpha = e->getBool("MONITORCOLLISIONALPHA");
    priority = e->getInt("PRIORITY");
    // 0x100a0f1f: CMC_Scene::monitorCollisions(vgo, MONITORCOLLISIONALPHA, observer) before the canvas
    if (monitorCollision || monitorCollisionAlpha) sceneMonitorCollisions(monitorCollisionAlpha);
    if (toCanvas)
        if (auto* en = eng()) en->canvas().put(this, priority);
    sourceProp = e->get("SOURCE");
    maskProp = e->get("MASK");
    asButton = e->getBool("ASBUTTON");
    initHandlers(c, e);
}

VirtualGfx::~VirtualGfx() {
    // ~CMC_VirtualGraphicsObject 0x100a10e0: the delete of +0x54
    touchFreedGfx(this, "~CMC_VirtualGraphicsObject 0x100a10e0 (delete of the graphic ~CButton 0x100a3130 deleted)");
    if (auto* en = eng()) {
        // no removeNotifier (its removeCollisionsMonitoring N 0x100228c0 / W 0x10022c10 is empty):
        // the observer stays in +0x14 as freed memory, the object's entry as a freed one
        en->collisions().observerFreed(this);
        en->forgetDrawable(this);
    }
}

// CMC_Scene::monitorCollisions 0x100036e8: only while +0x140 is clear
void VirtualGfx::sceneMonitorCollisions(bool alpha) {
    if (collisions) return;
    auto* en = eng();
    if (!en) return;
    en->collisions().addNotifier(this);
    en->collisions().addMonitoredObject(this, alpha);
    // ric 0x10095bc0: vt 0x34 with 1, whatever the alpha choice
    collisions = alpha || engine::game().monitorFlagAlwaysSet;
}

// CGraphicsObject::SetPosition 0x100076f8 / Move 0x1000555b (the CVirtualGraphicsObject
// vtable 0x1019cf54 keeps both): a monitored object tells the inspector
void VirtualGfx::positionChanged() {
    if (collisions)
        if (auto* en = eng()) en->collisions().onPositionChanged(this);
}

// Width 0x100049a8 / Height 0x1000791e: the mask object's (+0x164); without one the dll calls
// through a null pointer
int VirtualGfx::gfxWidth() const {
    if (maskIsFrame) return maskFrame.w;
    if (maskObj) return maskObj->gfxWidth();
    if (strictMode()) strictCrash("CVirtualGraphicsObject Width 0x100049a8");
    return w;
}

int VirtualGfx::gfxHeight() const {
    if (maskIsFrame) return maskFrame.h;
    if (maskObj) return maskObj->gfxHeight();
    if (strictMode()) strictCrash("CVirtualGraphicsObject Height 0x1000791e");
    return h;
}

// CMC_VirtualGraphicsObject::clone 0x10001852: the CVirtualGraphicsObject's clone is the
// inherited CGraphicsObject::clone 0x10007a36, a plain CGraphicsObject made by the copy
// constructor 0x100055ab (size, data pointer, visibility, clipping, GetPosition, opacity); it is
// put on the screen at the original's priority when the original is there, and wrapped by the
// (container, object) constructor 0x10005191 (+0x5c FALSE, +0x5d TRUE, no SOURCE / MASK)
std::unique_ptr<Object> VirtualGfx::cloneObject() {
    auto c = std::make_unique<VirtualGfx>(container_, nullptr);
    c->setName(name_);
    c->plain = true;
    c->w = w;
    c->h = h;
    c->visible = visible;
    c->clip = clip;
    c->x = x;
    c->y = y;
    if (auto* en = eng()) {
        int p = en->canvas().priority(this);
        if (p > -1) en->canvas().put(c.get(), p);
    }
    return c;
}

gfx::Drawable* VirtualGfx::live(gfx::Drawable* d, const std::string& name) const {
    if (!d || gfxObject(container_, name) != d) return nullptr;
    return d;
}

static void sizeOf(gfx::Drawable* d, int& w, int& h) {
    GfxPixels p;
    if (gfxPixels(d, p)) {
        w = p.bmp->w;
        h = p.bmp->h;
        return;
    }
    gfx::Rect r = d->boundingBox();
    w = r.x1 - r.x0;
    h = r.y1 - r.y0;
}

// FUN_100d3720: the source's size, the mask's, the smaller of each when both are set
void VirtualGfx::resize() {
    gfx::Drawable* s = live(source, sourceName);
    bool mask = maskIsFrame ? !maskFrame.px.empty() : live(maskObj, maskName) != nullptr;
    int sw = 0, sh = 0, mw = 0, mh = 0;
    if (s) sizeOf(s, sw, sh);
    if (mask) {
        if (maskIsFrame) mw = maskFrame.w, mh = maskFrame.h;
        else sizeOf(maskObj, mw, mh);
    }
    if (s && mask) {
        w = std::min(sw, mw);
        h = std::min(sh, mh);
    } else if (s) {
        w = sw;
        h = sh;
    } else if (mask) {
        w = mw;
        h = mh;
    } else {
        w = h = 0;
    }
}

bool VirtualGfx::maskSize(int& mw, int& mh) {
    if (maskIsFrame) {
        if (maskFrame.px.empty()) return false;
        mw = maskFrame.w;
        mh = maskFrame.h;
        return true;
    }
    gfx::Drawable* m = live(maskObj, maskName);
    if (!m) return false;
    sizeOf(m, mw, mh);
    return true;
}

// FUN_100d3cd0: a different source is taken and the size recomputed
void VirtualGfx::setSource(gfx::Drawable* d, const std::string& name) {
    if (live(source, sourceName) == d) return;
    source = d;
    sourceName = name;
    resize();
}

// FUN_100d3d90 (ANIMO): the animation's current frame becomes the mask, as it is now;
// FUN_100d3d30: any other graphics object is its own mask
void VirtualGfx::setMask(gfx::Drawable* d, const std::string& name, bool animo) {
    maskObj = d;
    maskName = name;
    maskIsFrame = animo;
    maskFrame = formats::Bitmap{};
    if (animo) {
        GfxPixels p;
        if (gfxPixels(d, p)) {
            maskFrame = *p.bmp;
            maskFrameX = p.x;
            maskFrameY = p.y;
        }
    }
    resize();
}

// riwc 0x100e8b30 = ric 0x100dffd0 (listing, the same code masked; GameProfile::vgoTestHitRiwcRic): a mask (+0x148):
// GetBoundingBox (vt 0xe8) and IsInRect 0x100cfff0 (x0 <= x < x1, y0 <= y < y1); inside, the mask's alpha (+0xb0) at
// (py - +0x80) * +0x38 - +0x7c + px != 0: the row taken with the object's own width, not the mask's; outside false.
// no mask: no source (+0x140) true, else the source's vt 0x50 with the point. the mask's alpha read with no null
// test; bytes past the buffer read as 0.
// N 0x100d3fb0 (W 0x100d4030 the same, listing): testHit(CXPoint, bool skip), RET 0xc: the same steps (mask +0x164,
// source +0x15c) but for the flag: a point inside the box with the flag set is a hit with no alpha read, and the
// source's vt 0x50 gets the flag too. unreachable in RiKN/RiKwA: no VIRTUALGRAPHICSOBJECT in their scripts
int VirtualGfx::testHitOwn(int px, int py, bool ignoreAlpha) const {
    const bool vc6 = engine::game().vgoTestHitRiwcRic;
    const formats::Bitmap* mb = nullptr;
    bool masked = false;
    if (maskIsFrame) {
        if (!maskFrame.px.empty()) masked = true, mb = &maskFrame;
    } else if (gfx::Drawable* m = live(maskObj, maskName)) {
        masked = true;
        GfxPixels mp;
        if (gfxPixels(m, mp)) mb = mp.bmp;
    }
    if (masked) {
        if (!boundingBox().contains(px, py)) return 0;
        // N 0x100d407a: CMP byte [ESP + 0x40], 0; JNZ to the true exit
        if (!vc6 && ignoreAlpha) return 1;
        if (!mb || !mb->hasAlpha()) {
            if (strictMode())
                strictCrash(vc6 ? "CVirtualGraphicsObject::testHit 0x100e8c05 (the mask's +0xb0 null)"
                                : "CVirtualGraphicsObject::testHit 0x100d4098 (the mask's +0xb0 null)");
            return 0;
        }
        // sub, imul, sub, add: 32 bit (N 0x100d408b, riwc 0x100e8bef)
        const int32_t i = wrap32::add32(wrap32::sub32(wrap32::mul32(wrap32::sub32(py, y), w), x), px);
        if (i < 0 || (size_t)i >= mb->alpha.size()) return 0;
        return mb->alpha[(size_t)i] != 0 ? 1 : 0;
    }
    gfx::Drawable* s = live(source, sourceName);
    if (!s) return 1;
    return engine::gfxTestHit(s, px, py, ignoreAlpha) ? 1 : 0;
}

void VirtualGfx::draw(gfx::Surface& dst) { drawAt(dst, x, y); }

// FUN_100d3920: without a mask the source redraws itself where it is; with one, the source's
// pixels from the mask's position onwards go to x, y through the mask's alpha
void VirtualGfx::drawAt(gfx::Surface& dst, int px, int py) {
    // a clone's CGraphicsObject has no buffer (GetDataPtr null): nothing to copy
    if (plain) return;
    gfx::Drawable* s = live(source, sourceName);
    if (!s) return;
    const formats::Bitmap* mb = nullptr;
    int mx = 0, my = 0;
    if (maskIsFrame) {
        if (!maskFrame.px.empty()) {
            mb = &maskFrame;
            mx = maskFrameX;
            my = maskFrameY;
        }
    } else if (gfx::Drawable* m = live(maskObj, maskName)) {
        GfxPixels mp;
        if (gfxPixels(m, mp)) mb = mp.bmp;
        gfxDrawnPosition(m, mx, my);
        if (!mb) {
            // a mask without a buffer of its own: GetDataPtr / +0xb0 are null in the dll
            if (strictMode()) strictCrash("FUN_100d3920 (CVirtualGraphicsObject redraw)");
            return;
        }
    }
    if (!mb) {
        s->draw(dst);
        return;
    }
    if (!mb->hasAlpha()) {
        if (strictMode()) strictCrash("FUN_100d3920 (CVirtualGraphicsObject redraw)");
        return;
    }
    GfxPixels sp;
    if (!gfxPixels(s, sp)) return;
    const formats::Bitmap& sb = *sp.bmp;
    gfx::Rect r{0, 0, w, h};
    if (!clip.empty()) r = rectCommon(clip, r);
    for (int ly = r.y0; ly < r.y1; ly++) {
        int dy = py + ly, sy = my + ly;
        if (dy < 0 || dy >= dst.h || sy < 0 || sy >= sb.h) continue;
        for (int lx = r.x0; lx < r.x1; lx++) {
            int dx = px + lx, sx = mx + lx;
            if (dx < 0 || dx >= dst.w || sx < 0 || sx >= sb.w) continue;
            size_t mi = (size_t)ly * mb->w + lx;
            if (mi >= mb->alpha.size()) continue;
            uint8_t a = mb->alpha[mi];
            uint16_t c = sb.px[(size_t)sy * sb.w + sx];
            uint16_t& d = dst.px[(size_t)dy * dst.w + dx];
            if (a == 0xff) d = c;
            else if (a) d = gfx::blendAlpha16(d, c, a);
        }
    }
}

// FUN_100d3920 without the copy: the same checks in the same order, the reads that redraw
void VirtualGfx::redrawState(int dw, int dh) {
    if (plain) return;
    gfx::Drawable* s = live(source, sourceName);
    if (!s) return;
    const formats::Bitmap* mb = nullptr;
    if (maskIsFrame) {
        if (!maskFrame.px.empty()) mb = &maskFrame;
    } else if (gfx::Drawable* m = live(maskObj, maskName)) {
        GfxPixels mp;
        if (gfxPixels(m, mp)) mb = mp.bmp;
        if (!mb) {
            if (strictMode()) strictCrash("FUN_100d3920 (CVirtualGraphicsObject redraw)");
            return;
        }
    }
    if (!mb) {
        s->redrawState(dw, dh);
        return;
    }
    if (!mb->hasAlpha()) {
        if (strictMode()) strictCrash("FUN_100d3920 (CVirtualGraphicsObject redraw)");
        return;
    }
    GfxPixels sp;
    gfxPixels(s, sp);  // a CANVAS source redraws its buffer
}

// CGraphicsObject::isNear(CXRect, int) 0x100028dd: the shared area in percent of the own
// bounding box, near when the limit is at most that (an empty box gives NaN, never near)
static bool isNearRect(const gfx::Rect& own, const gfx::Rect& r, int limit) {
    gfx::Rect c = rectCommon(own, r);
    int area = (own.x1 - own.x0) * (own.y1 - own.y0);
    double common = (double)((c.x1 - c.x0) * (c.y1 - c.y0));
    double pct = common * 100.0 / (double)area;
    return (double)limit <= pct;
}

// CMC_VirtualGraphicsObject_Runner (run 0x10006bc2)
// what a CMC_VirtualGraphicsObject_Runner::run case (body N 0x100a2930, the 18 cases read) reads
// through +0x54 when a ~CButton (0x100a3130) deleted it (freedgfx.h). SETPRIORITY 0x100015f0
// compares pointers and SETASBUTTON 0x100029c3 sets the object's own +0x5c/+0x5d (not listed);
// SETMASK 0x10001569 and SETSOURCE 0x10002699 read it only when the named object is found. two
// cases are inline in the run body (the listing): case 2 HIDE at 0x100a295e (+0x54 vt 0x7c(0))
// and INVALIDATE at 0x100a2ad0 (+0x54 vt 0x104), neither with a parameter
static const FreedCase kFreedVgoCases[] = {
    {"GETWIDTH", "CMC_VirtualGraphicsObject_Runner::getWidth 0x100a1850 (the VGO's graphic ~CButton 0x100a3130 deleted)", 0},
    {"SETPOSITION", "CMC_VirtualGraphicsObject_Runner::setPosition 0x100a1380 (the VGO's graphic ~CButton 0x100a3130 deleted)", 2},
    {"MONITORCOLLISION", "CMC_VirtualGraphicsObject_Runner::monitorCollision 0x100a1ba0 (the VGO's graphic ~CButton 0x100a3130 deleted)", 1},
    {"ISINSIDE", "CMC_VirtualGraphicsObject_Runner::isInside 0x100a1ad0 (the VGO's graphic ~CButton 0x100a3130 deleted)", 3},
    {"SHOW", "CMC_VirtualGraphicsObject_Runner::show 0x100a1340 (the VGO's graphic ~CButton 0x100a3130 deleted)", 0},
    {"HIDE", "CMC_VirtualGraphicsObject_Runner::run 0x100a2930 (case 2 inline 0x100a295e: vt 0x7c of the VGO's graphic ~CButton 0x100a3130 deleted)", 0},
    {"INVALIDATE", "CMC_VirtualGraphicsObject_Runner::run 0x100a2930 (inline 0x100a2ad0: vt 0x104 of the VGO's graphic ~CButton 0x100a3130 deleted)", 0},
    {"GETPOSITIONY", "CMC_VirtualGraphicsObject_Runner::getPositionY 0x100a1800 (the VGO's graphic ~CButton 0x100a3130 deleted)", 0},
    {"GETPOSITIONX", "CMC_VirtualGraphicsObject_Runner::getPositionX 0x100a17b0 (the VGO's graphic ~CButton 0x100a3130 deleted)", 0},
    {"ISNEAR", "CMC_VirtualGraphicsObject_Runner::isNear 0x100a18d0 (the VGO's graphic ~CButton 0x100a3130 deleted)", 5, 2, 2},
    {"GETHEIGHT", "CMC_VirtualGraphicsObject_Runner::getHeight 0x100a1890 (the VGO's graphic ~CButton 0x100a3130 deleted)", 0},
    {"ISVISIBLE", "CMC_VirtualGraphicsObject_Runner::isVisible 0x100a1ce0 (the VGO's graphic ~CButton 0x100a3130 deleted)", 0},
    {"REMOVEMONITORCOLLISION", "CMC_VirtualGraphicsObject_Runner::removeMonitorCollision 0x100a1c30 (the VGO's graphic ~CButton 0x100a3130 deleted)", 0},
    {"SETCLIPPING", "CMC_VirtualGraphicsObject_Runner::setClipping 0x100a15e0 (the VGO's graphic ~CButton 0x100a3130 deleted)", 4, 1, 1},
    {"CLEARCLIPPING", "CMC_VirtualGraphicsObject_Runner::clearClipping 0x100a15c0 (the VGO's graphic ~CButton 0x100a3130 deleted)", 0},
    {"MOVE", "CMC_VirtualGraphicsObject_Runner::move 0x100a1400 (the VGO's graphic ~CButton 0x100a3130 deleted)", 2},
};

Value VirtualGfx::call(script::Ctx& ctx, const std::string& m, script::Args& a) {
    auto argInt = [&](size_t i) { return i < a.size() ? a[i].toInt() : 0; };
    auto argBool = [&](size_t i, bool def) { return i < a.size() ? a[i].toBool() : def; };
    auto argStr = [&](size_t i) { return i < a.size() ? a[i].toStr() : std::string(); };
    Container* cont = ctx.cont ? ctx.cont : container_;
    auto* en = eng();
    touchFreedCase(this, kFreedVgoCases, m, a.size());
    // setMask / setSource read getParameterString 0 once (rikn 0x100a14e2 / 0x100a146c): the name is kept for the
    // bodies below
    const std::string firstName = (m == "SETMASK" || m == "SETSOURCE") && a.size() >= 1 ? a[0].toStr() : std::string();
    if ((m == "SETMASK" || m == "SETSOURCE") && a.size() >= 1 && cont && cont->getGraphicsObject(firstName))
        touchFreedGfx(this, m == "SETMASK" ? "CMC_VirtualGraphicsObject_Runner::setMask 0x100a14b0 (the VGO's graphic ~CButton 0x100a3130 deleted)"
                                           : "CMC_VirtualGraphicsObject_Runner::setSource 0x100a1460 (the VGO's graphic ~CButton 0x100a3130 deleted)");
    if (m == "SHOW" || m == "HIDE") {
        // show 0x10003913 (through CMC_Image::getImage, +0x54 here too) / case 2: Visible
        visible = m == "SHOW";
        return {};
    }
    if (m == "SETPOSITION") {
        needArgs(a, 2);
        // setPosition 0x10001ee2: SetPosition(int, int)
        x = argInt(0);
        y = argInt(1);
        positionChanged();
        return {};
    }
    if (m == "MOVE") {
        needArgs(a, 2);
        // move 0x100079fa: Move(int, int)
        x += argInt(0);
        y += argInt(1);
        positionChanged();
        return {};
    }
    if (m == "SETSOURCE") {
        needArgs(a, 1);
        if (plain) {
            // FUN_100d3cd0 / FUN_100d3d30 write past the end of a clone's 0x158 byte object
            if (strictMode()) strictCrash("CVirtualGraphicsObject on a clone (heap overrun)");
            return {};
        }
        // setSource 0x10002699
        const std::string& n = firstName;
        if (gfx::Drawable* d = gfxObject(cont, n)) setSource(d, n);
        return {};
    }
    if (m == "SETMASK") {
        needArgs(a, 1);
        if (plain) {
            // FUN_100d3cd0 / FUN_100d3d30 write past the end of a clone's 0x158 byte object
            if (strictMode()) strictCrash("CVirtualGraphicsObject on a clone (heap overrun)");
            return {};
        }
        // setMask 0x10001569: an ANIMO lends its current frame
        const std::string& n = firstName;
        Object* o = cont ? cont->getObject(n) : nullptr;
        if (gfx::Drawable* d = gfxObject(cont, n)) setMask(d, n, o && o->type() == TAnimo);
        return {};
    }
    if (m == "CLEARCLIPPING") {
        // clearClipping 0x10007432: SetClippingRect(0, 0, 0, 0)
        clip = {};
        return {};
    }
    if (m == "SETCLIPPING") {
        // setClipping 0x10005b0f: one argument names an object whose bounding box is taken
        // (a missing one leaves an empty rect), otherwise x0, y0, x1, y1
        if (a.size() == 1) {
            gfx::Drawable* d = gfxObject(cont, argStr(0));
            clip = d ? d->boundingBox() : gfx::Rect{};
        } else {
            needArgs(a, 4);
            clip = {argInt(0), argInt(1), argInt(2), argInt(3)};
        }
        return {};
    }
    if (m == "GETPOSITIONX") return Value::ofInt(x);  // getPositionX 0x10004bba, GetPosition
    if (m == "GETPOSITIONY") return Value::ofInt(y);  // getPositionY 0x1000459d
    if (m == "GETWIDTH" || m == "GETHEIGHT") {
        // getWidth 0x100016c2 / getHeight 0x10005141: Width / Height, which a
        // CVirtualGraphicsObject takes from its mask (FUN_100d36e0 / FUN_100d3700, a null call
        // without one); a clone's plain CGraphicsObject answers +0x38 / +0x3c
        if (plain) return Value::ofInt(m == "GETWIDTH" ? w : h);
        int mw = 0, mh = 0;
        if (!maskSize(mw, mh)) {
            if (strictMode()) strictCrash("FUN_100d36e0 (CVirtualGraphicsObject::Width)");
            return Value::ofInt(0);
        }
        return Value::ofInt(m == "GETWIDTH" ? mw : mh);
    }
    if (m == "ISNEAR") {
        // isNear 0x10004c0a: (object, limit) with two arguments, else (x0, y0, x1, y1, limit)
        if (a.size() == 2) {
            // getParameterString 0, the lookup, then getParameterInteger 1 whether or not it found one
            // (0x100a191b / 0x100a1945)
            gfx::Drawable* d = gfxObject(cont, argStr(0));
            const int limit = argInt(1);
            if (!d) {
                if (strictMode()) strictCrash("CMC_VirtualGraphicsObject_Runner::isNear 0x100a18d0");
                return Value::ofBool(false);
            }
            return Value::ofBool(isNearRect(boundingBox(), d->boundingBox(), limit));
        }
        needArgs(a, 5);
        // 0, 1, 2, 3, then 4 (0x100a198d..0x100a19cd)
        const gfx::Rect box{argInt(0), argInt(1), argInt(2), argInt(3)};
        const int limit = argInt(4);
        return Value::ofBool(isNearRect(boundingBox(), box, limit));
    }
    if (m == "ISINSIDE") {
        needArgs(a, 3);
        // isInside 0x10003544 -> CGraphicsObject::isInside 0x100bb830: the bounding box, then
        // with TRUE the own alpha channel, which a CVirtualGraphicsObject does not have
        // getParameterInteger 0, 1 and getParameterBool 2, all read (0x100a1af7..0x100a1b15)
        const int px = argInt(0);
        const int py = argInt(1);
        const bool alpha = argBool(2, false);
        bool in = boundingBox().contains(px, py);
        if (in && alpha && strictMode()) strictCrash("CGraphicsObject::isInside 0x100bb830");
        return Value::ofBool(in);
    }
    if (m == "MONITORCOLLISION") {
        needArgs(a, 1);
        // monitorCollision 0x10002cac: registered with the collision inspector; the dll's
        // onCollision 0x1000150f / onCollisionFinished 0x10001721 do nothing, no signal
        sceneMonitorCollisions(argBool(0, false));
        collisions = true;
        return {};
    }
    if (m == "REMOVEMONITORCOLLISION") {
        // removeMonitorCollision 0x1000592a: removeCollisionsMonitoring 0x10002626 is empty for a
        // VGO, so the inspector keeps it active; only +0x140 is cleared
        collisions = false;
        return {};
    }
    if (m == "SETPRIORITY") {
        needArgs(a, 1);
        // setPriority 0x100015f0: CRefreshScreen::SetPriority, +0x58 is left alone
        if (en) en->canvas().setPriority(this, argInt(0));
        return {};
    }
    if (m == "INVALIDATE") return {};  // case 18: Invalidate
    if (m == "ISVISIBLE") return Value::ofBool(visible);  // isVisible 0x100056c3, +0x154
    if (m == "SETASBUTTON") {
        needArgs(a, 2);
        // setAsButton 0x100029c3: +0x5d the second argument, +0x5c always TRUE (the first is read
        // and dropped); the dll's mouse handlers are empty, so nothing reacts
        asButton = true;
        cursor = argBool(1, true);
        return {};
    }
    return Object::call(ctx, m, a);
}

}
