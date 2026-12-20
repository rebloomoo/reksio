#include "objects/gfxref.h"

#include "engine/engine.h"
#include "engine/game.h"
#include "gfx/wrap32.h"
#include "objects/animo.h"
#include "objects/behaviour.h"
#include "objects/canvasobj.h"
#include "objects/canvasobserver.h"
#include "objects/container.h"
#include "objects/gobjstate.h"
#include "objects/image.h"
#include "objects/misc.h"
#include "objects/pattern.h"
#include "objects/vgo.h"
#include "script/xstring.h"

#include <algorithm>

namespace bloomoo::objects {

// both delegate to the CANVAS_OBSERVER lookup, which has the 0x7e4 / 0x7e5 / 0xbbd cases
gfx::Drawable* gfxObject(Container* c, const std::string& name) { return graphicsObject(c, name); }

std::string gfxObjectName(Container* c, const gfx::Drawable* d, bool searchParents) {
    if (!d) return "UNKNOWN";
    return graphicsObjectName(c, d, searchParents);
}

void gfxPosition(const gfx::Drawable* d, int& x, int& y) {
    x = y = 0;
    if (auto* i = dynamic_cast<const Image*>(d)) x = i->x, y = i->y;
    else if (auto* a = dynamic_cast<const Animo*>(d)) x = a->globalX(), y = a->globalY();
    // a TEXT keeps the base getPosition (CMultilineText6 vt 0xd4 N 0x10004a89 / W 0x10004b5b ->
    // GetPosition 0x10007527 / 0x100075f9): +0x7c / +0x80, where setJustify put the lines
    else if (auto* t = dynamic_cast<const Text*>(d)) x = t->posX, y = t->posY;
    else if (auto* c = dynamic_cast<const CanvasObject*>(d)) x = c->x, y = c->y;
    else if (auto* p = dynamic_cast<const PatternObject*>(d)) x = p->x, y = p->y;
    else if (auto* v = dynamic_cast<const VirtualGfx*>(d)) x = v->x, y = v->y;
}

// an IMAGE's and a VGO's setPosition (vt 0x58 / 0x5c, the CGraphicsObject one: N 0x100bb770 -> SetPosition
// 0x100b93d0, W 0x100bbbf0 -> 0x100b9de0, riwc 0x10030830 -> 0x1002e520, ric -> 0x10029d30, riu -> 0x10024c20,
// risp -> 0x10020b70): +0x7c = x - the anchor +0x84, +0x80 = y - +0x88, then the collision inspector's notice
// (rikn..ric: only while +0x140 / +0x130; riu / risp: always, they have no anchor). every caller routed here goes
// through that slot: CCanvas::draw N 0x100b0be0 (vt 0x58, the old place put back with vt 0x5c from GetPosition
// vt 0xd8, +0x7c as stored, so an anchored IMAGE ends up anchor further up and left), the pattern's hit test and
// redraw, the dragged object's bring-back, the inertia and world links
void gfxSetPosition(gfx::Drawable* d, int x, int y) {
    if (auto* i = dynamic_cast<Image*>(d)) i->setPosition(x, y);
    else if (auto* a = dynamic_cast<Animo*>(d)) a->setGlobalPosition(x, y);
    // a TEXT keeps the base setPosition (vt 0x58 N 0x10005925 / W 0x100059ed -> SetPosition
    // 0x100076f8 / 0x100077ca): +0x7c = x - the anchor +0x84, +0x80 = y - +0x88 (no SETANCHOR on a
    // TEXT: 0), the rect and the lines' own places untouched
    else if (auto* t = dynamic_cast<Text*>(d)) t->posX = x, t->posY = y;
    else if (auto* c = dynamic_cast<CanvasObject*>(d)) c->x = x, c->y = y;
    else if (auto* p = dynamic_cast<PatternObject*>(d)) p->x = x, p->y = y;
    else if (auto* v = dynamic_cast<VirtualGfx*>(d)) {
        v->x = x;
        v->y = y;
        v->positionChanged();
    }
}

void gfxMove(gfx::Drawable* d, int dx, int dy) {
    if (auto* a = dynamic_cast<Animo*>(d)) return a->move(dx, dy);
    // CGraphicsObject::Move (vt 0x6c, riwc 0x1002e570, riu 0x10024c50): +0x7c / +0x80 plus the step, no anchor,
    // then the inspector's notice as SetPosition gives it
    if (auto* i = dynamic_cast<Image*>(d)) {
        i->x += dx;
        i->y += dy;
        i->positionChanged();
        return;
    }
    if (auto* v = dynamic_cast<VirtualGfx*>(d)) {
        v->x += dx;
        v->y += dy;
        v->positionChanged();
        return;
    }
    // CMultilineText6::Move (vt 0x6c N 0x1000530d -> 0x100c4b40 / W 0x100053d0 -> 0x100c4bc0)
    if (dynamic_cast<Text*>(d)) return gobjMove(d, dx, dy);
    int x, y;
    gfxPosition(d, x, y);
    gfxSetPosition(d, x + dx, y + dy);
}

void gfxDrawnPosition(const gfx::Drawable* d, int& x, int& y) {
    if (auto* a = dynamic_cast<const Animo*>(d)) {
        x = a->drawnX();
        y = a->drawnY();
        return;
    }
    gfxPosition(d, x, y);
}

bool gfxVisibleFlag(const gfx::Drawable* d) {
    if (auto* i = dynamic_cast<const Image*>(d)) return i->visible;
    if (auto* a = dynamic_cast<const Animo*>(d)) return a->visible;
    return d && d->isVisible();
}

bool gfxPixels(gfx::Drawable* d, GfxPixels& out) {
    out = {};
    if (auto* i = dynamic_cast<Image*>(d)) {
        out = {i->bitmap(), i->x, i->y, i->opacity};
        return out.bmp != nullptr;
    }
    if (auto* a = dynamic_cast<Animo*>(d)) {
        out = {a->currentBitmap(), a->drawnX(), a->drawnY(), a->opacity};
        return out.bmp != nullptr;
    }
    if (auto* c = dynamic_cast<CanvasObject*>(d)) {
        c->recompose();
        out = {&c->img, c->x, c->y, c->opacity};
        return true;
    }
    return false;
}

void blitInto(formats::Bitmap& dst, const GfxPixels& src) {
    if (!src.bmp || src.bmp->px.empty() || dst.px.empty()) return;
    const formats::Bitmap& s = *src.bmp;
    if (src.opacity != 0xff || !dst.hasAlpha()) {
        SurfaceView v(dst);
        gfx::blit(v.s, s, src.x, src.y, src.opacity);
        return;
    }
    // copyToCanvas 0x100018c5: the destination keeps an alpha of its own
    gfx::Rect r = gfx::Rect{src.x, src.y, src.x + s.w, src.y + s.h}.intersect({0, 0, dst.w, dst.h});
    for (int y = r.y0; y < r.y1; y++)
        for (int x = r.x0; x < r.x1; x++) {
            size_t si = (size_t)(y - src.y) * s.w + (x - src.x), di = (size_t)y * dst.w + x;
            if (!s.hasAlpha()) {
                dst.px[di] = s.px[si];
                dst.alpha[di] = 0xff;
                continue;
            }
            uint8_t a = s.alpha[si];
            if (a == 0) continue;
            if (a == 0xff || dst.alpha[di] == 0) {
                dst.px[di] = s.px[si];
                dst.alpha[di] = a;
            } else {
                dst.px[di] = gfx::blendAlpha16(dst.px[di], s.px[si], a);
                dst.alpha[di] = (uint8_t)std::min(0xff, dst.alpha[di] + a);
            }
        }
}

void redrawInto(formats::Bitmap& dst, gfx::Drawable* d) {
    if (!d) return;
    if (auto* p = dynamic_cast<PatternObject*>(d)) {
        p->drawEntries(nullptr, &dst, p->x, p->y);
        return;
    }
    GfxPixels px;
    if (gfxPixels(d, px)) {
        blitInto(dst, px);
        return;
    }
    // TEXT, VIRTUALGRAPHICSOBJECT: colour only
    SurfaceView v(dst);
    d->draw(v.s);
}

formats::Bitmap gfxCrop(const formats::Bitmap& src, const gfx::Rect& r) {
    // one 32 bit imul, used unsigned: new[] of that many pixels (0x100b8002)
    const uint32_t alloc = (uint32_t)wrap32::mul32(r.y1 - r.y0, r.x1 - r.x0);
    int x0 = std::max(r.x0, 0), y0 = std::max(r.y0, 0);
    int x1 = r.x1 <= src.w ? src.w : r.x1;
    int y1 = r.y1 <= src.h ? src.h : r.y1;
    // ric 0x10028d10 walks the rect as given: no raise of x0 / y0 to 0, no x1 / y1 to the size
    if (engine::game().cropNoClamp) x0 = r.x0, y0 = r.y0, x1 = r.x1, y1 = r.y1;
    const int64_t count = wrap32::loopCount(y1 - y0, x1 - x0);
    // the buffer is sized from the rect as given, the copy loop from the raised one
    if ((wrap32::newArrayOverflows(alloc, 2) || count > (int64_t)alloc) && strictMode()) strictCrash("CGraphicsObject::crop 0x100b7fc0 (heap overrun)");
    formats::Bitmap out;
    out.w = x1 - x0;
    out.h = y1 - y0;
    out.px.assign((size_t)count, 0);
    if (src.hasAlpha()) out.alpha.assign(out.px.size(), 0);
    size_t k = 0, n = (size_t)src.w * src.h;
    for (int yy = y0; yy < y1; yy++)
        for (int xx = x0; xx < x1; xx++, k++) {
            // imul by the width, add: 32 bit (0x100b80b7)
            const int32_t i = wrap32::add32(wrap32::mul32(src.w, yy), xx);
            if (i < 0 || (size_t)i >= n) {
                // past the source buffer: garbage in the dll
                if (strictMode()) strictCrash("CGraphicsObject::crop 0x100b7fc0 (read past the buffer)");
                continue;
            }
            out.px[k] = src.px[i];
            if (!out.alpha.empty()) out.alpha[k] = src.alpha[i];
        }
    return out;
}

std::string gfxSaveImg(const formats::Bitmap& b, int x, int y, int compression) {
    std::string out;
    auto u32 = [&](uint32_t v) {
        for (int k = 0; k < 4; k++) out.push_back((char)((v >> (8 * k)) & 0xff));
    };
    uint32_t colour = (uint32_t)b.w * b.h * 2;
    uint32_t alpha = b.hasAlpha() ? (uint32_t)b.w * b.h : 0;
    u32(0x4b4950);  // "PIK\0"
    u32((uint32_t)b.w);
    u32((uint32_t)b.h);
    u32(16);        // +0x48, the screen's 16 bit format
    u32(colour);
    u32(0);
    u32((uint32_t)compression);
    u32(alpha);
    u32((uint32_t)x);
    u32((uint32_t)y);
    for (size_t i = 0; i < (size_t)b.w * b.h; i++) {
        uint16_t p = i < b.px.size() ? b.px[i] : 0;
        out.push_back((char)(p & 0xff));
        out.push_back((char)(p >> 8));
    }
    if (alpha) out.append(reinterpret_cast<const char*>(b.alpha.data()), alpha);
    return out;
}

gfx::Rect rectCommon(const gfx::Rect& a, const gfx::Rect& b) {
    gfx::Rect r{std::max(a.x0, b.x0), std::max(a.y0, b.y0), std::min(a.x1, b.x1), std::min(a.y1, b.y1)};
    if (r.x1 < r.x0 || r.y1 < r.y0) return {};
    return r;
}

void needArgs(const script::Args& a, size_t n) {
    if (a.size() < n && strictMode()) strictCrash("CMC_Runner::getParameter 0x1007e540");
}

const char* mouseButtonName(int b) { return b == 0 ? "LEFT" : b == 1 ? "MIDDLE" : b == 2 ? "RIGHT" : ""; }

engine::Engine* GfxScriptObject::eng() const { return container_ ? container_->engine() : nullptr; }

bool GfxScriptObject::behaviourFlag(size_t i) const {
    auto names = signalNames();
    // the +0x34 flag itself, sticky across removeBehaviour
    return i < names.size() && signalFlag(names[i]);
}

bool GfxScriptObject::hasHandlerPrefix(const std::string& prefix) const {
    for (auto& [sig, list] : handlers_)
        if (!list.empty() && script::startsWith(sig, prefix)) return true;
    return false;
}

GfxButton::~GfxButton() {
    if (listening)
        if (auto* en = eng()) en->input().removeMouseListener(this);
}

void GfxButton::verifyBehaviours() {
    if (listening) return;
    bool any = false;
    for (auto& [sig, list] : handlers_)
        if (!list.empty() && (script::startsWith(sig, "ONCLICK") || script::startsWith(sig, "ONRELEASE") ||
                              sig == "ONFOCUSON" || sig == "ONFOCUSOFF"))
            any = true;
    if (!any) return;
    listening = true;
    if (auto* en = eng()) en->input().addMouseListener(this);
}

// +0x34[3] ONFOCUSON or [4] ONFOCUSOFF needed; focus follows the bounding box
bool GfxButton::onMouseMove(int px, int py) {
    gfx::Drawable* g = buttonGfx();
    if (!asButton || !gfxVisibleFlag(g) || (!behaviourFlag(3) && !behaviourFlag(4))) return false;
    bool in = g->boundingBox().contains(px, py);
    // CMC_Canvas 0x10049970 / CMC_Pattern 0x100799d0: the cursor flag (+0x57 / +0x53) asks
    // the window for the active cursor on the way in and the main one on the way out
    if (!focused && in) {
        focused = true;
        onSignal("ONFOCUSON");
        if (cursor)
            if (auto* en = eng()) en->input().beginActiveCursor();
    } else if (focused && !in) {
        focused = false;
        onSignal("ONFOCUSOFF");
        if (cursor)
            if (auto* en = eng()) en->input().endActiveCursor();
    }
    return false;
}

// +0x34[5] ONCLICK; a hit is taken (the other listeners do not see it)
bool GfxButton::onClick(int button, int px, int py) {
    gfx::Drawable* g = buttonGfx();
    if (!asButton || !gfxVisibleFlag(g) || !behaviourFlag(5)) return false;
    if (!g->boundingBox().contains(px, py)) return false;
    if (!onSignal(std::string("ONCLICK^") + mouseButtonName(button))) onSignal("ONCLICK");
    // onClick 0x10049ae0 / 0x10079b40: EndActiveCursor after the signal
    if (cursor)
        if (auto* en = eng()) en->input().endActiveCursor();
    return true;
}

// the dll tests +0x34[4] (ONFOCUSOFF) here, not [6] ONRELEASE
bool GfxButton::onRelease(int button, int px, int py) {
    gfx::Drawable* g = buttonGfx();
    if (!asButton || !gfxVisibleFlag(g) || !behaviourFlag(4)) return false;
    if (!g->boundingBox().contains(px, py)) return false;
    if (!onSignal(std::string("ONRELEASE^") + mouseButtonName(button))) onSignal("ONRELEASE");
    return false;
}

}
