#include "objects/image.h"

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/paths.h"
#include "engine/scene.h"
#include "formats/compression.h"
#include "objects/animo.h"
#include "objects/behaviour.h"
#include "objects/canvasobserver.h"
#include "objects/collections.h"
#include "objects/container.h"
#include "objects/freedgfx.h"
#include "objects/misc.h"
#include "objects/sequence.h"
#include "objects/msvcr80_sincos.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/interp.h"
#include "script/xstring.h"

#include <algorithm>
#include <cstring>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>

namespace bloomoo::objects {

namespace {
// CGraphicsObject +0x104..+0x118: the region and the saved alpha of the last mergeAlpha that
// used an object as the mask, kept on that object
struct MergeState {
    int l = 0, t = 0, r = 0, b = 0;
    bool held = false;           // +0x118 not null
    std::vector<uint8_t> saved;  // +0x118
};
std::map<const gfx::Drawable*, MergeState>& mergeStates() {
    static std::map<const gfx::Drawable*, MergeState> m;
    return m;
}

// the bitmap a graphics object currently shows (GetDataPtr / +0xb0 of a CGraphicsObject)
const formats::Bitmap* drawableBitmap(const gfx::Drawable* d) {
    if (auto* i = dynamic_cast<const Image*>(d)) return i->bitmap();
    if (auto* a = dynamic_cast<const Animo*>(d)) return a->currentBitmap();
    return nullptr;
}

}  // namespace

void resetMergeStates() { mergeStates().clear(); }

std::vector<MergeStateView> mergeStateList() {
    std::vector<MergeStateView> v;
    for (auto& [on, st] : mergeStates()) v.push_back({on, st.l, st.t, st.r, st.b, st.held, st.saved});
    return v;
}

void setMergeStateList(const std::vector<MergeStateView>& v) {
    mergeStates().clear();
    for (auto& m : v) mergeStates()[m.on] = MergeState{m.l, m.t, m.r, m.b, m.held, m.saved};
}

// CGraphicsObject::mergeAlpha N 0x100bba60 (body 0x100bba60, W 0x100bbee0)
void mergeAlpha(const gfx::Drawable* self, int w, int h, const std::function<uint8_t*(size_t&)>& alpha, int px, int py,
                const gfx::Drawable* mask) {
    // risp 0x10022350 keeps the region (+0x128) and the save (+0x13c) on this object, not on the mask
    const bool unclamped = engine::game().mergeAlphaUnclamped;
    MergeState& st = mergeStates()[unclamped ? self : mask];
    // Width() (vtable 0xc4) is the row stride of this alpha
    int sw = self->gfxWidth();
    auto crash = [] {
        if (strictMode()) strictCrash("CGraphicsObject::mergeAlpha 0x100bba60");
    };
    // risp's restoreAlpha 0x100222a0 and mergeAlpha 0x10022350's end / riu's 0x10026660 and 0x10026740's end:
    // Invalidate of the region rect as it is stored (+0x128 / +0xf0, the object's own coordinates: no position
    // added) on this object's canvas, while the refresh regions run
    // riwc's mergeAlpha 0x10030ae0 adds the image's position (+0x7c / +0x80) to the new rect (0x10030dc8..0x10030dfa)
    // and only there: restoreAlpha 0x10030a00 and the tail 0x10030e19 take the stored rect as it is
    bool withPos = false;
    auto invalidateRegion = [&] {
        if (!gfx::regionDll() || !self->canvas3c) return;
        gfx::Rect r{st.l, st.t, st.r, st.b};
        if (withPos) {
            const gfx::Rect at = self->getRect();
            r = {r.x0 + at.x0, r.y0 + at.y0, r.x1 + at.x0, r.y1 + at.y0};
        }
        self->canvas3c->invalidate(&r);
    };
    // restoreAlpha 0x10001bbd: the mask's saved rows back into this alpha, the save kept
    auto restore = [&] {
        if (!st.held) return;
        struct Inv {
            decltype(invalidateRegion)& f;
            ~Inv() { f(); }
        } inv{invalidateRegion};
        int rw = st.r - st.l, rows = st.b - st.t;
        if (rows <= 0) return;
        size_t n = 0;
        uint8_t* a = alpha(n);
        for (int r = 0; r < rows; r++) {
            // memcpy of a negative width
            if (rw < 0) return crash();
            for (int c = 0; c < rw; c++) {
                long long di = (long long)sw * (st.t + r) + st.l + c;
                if (!a || di < 0 || di >= (long long)n) {
                    crash();
                    continue;
                }
                a[di] = st.saved[(size_t)r * rw + c];
            }
        }
    };
    // ric 0x1002c2f0: no size test, the restore first whatever the point, and the mask's alpha read from its
    // start at the region's width (no -px, no -py * width offset) (gfx group)
    const bool plain = engine::game().mergeAlphaPlain;
    if (!plain && !unclamped && !(px < w && py < h)) {
        // past the size: the last merge with this mask undone, its save freed
        if (st.held) {
            restore();
            // riwc 0x10030e19: the stored rect once more
            if (gfx::regionDll() == 3 && engine::game().regionMergeAlphaAtPos) invalidateRegion();
            st.saved.clear();
            st.held = false;
        }
        return;
    }
    restore();
    int mw = mask->gfxWidth(), mh = mask->gfxHeight(), shh = self->gfxHeight();
    st.l = px > 0 ? px : 0;
    st.t = py > 0 ? py : 0;
    st.r = mw + px < sw ? mw + px : sw;
    st.b = mh + py < shh ? mh + py : shh;
    if (unclamped) {
        // risp 0x10022350: the region is the point and the point plus the mask's Width / Height (vt 0x64 / 0x68), not
        // cut to this object; the rows go in at (t + row) * Width + l, so a column outside lands in the row beside it
        st.l = px;
        st.t = py;
        st.r = mw + px;
        st.b = mh + py;
    }
    int size = st.r - st.l, rows = st.b - st.t;
    int sx = px < 0 ? -px : 0;
    int sy = py < 0 ? -(mw * py) : 0;
    const int mstride = plain ? size : mw;
    if (plain || unclamped) sx = sy = 0;
    st.saved.clear();
    st.held = false;
    struct InvEnd {
        decltype(invalidateRegion)& f;
        bool& withPos;
        bool pos;
        ~InvEnd() {
            withPos = pos;
            f();
        }
    } invEnd{invalidateRegion, withPos, gfx::regionDll() == 3 && engine::game().regionMergeAlphaAtPos};
    // new[rows * size] as an unsigned size: a product past 2 GB fails
    uint32_t bytes = (uint32_t)rows * (uint32_t)size;
    if (bytes >= 0x80000000u) return crash();
    st.saved.assign(bytes, 0);
    st.held = true;
    if (rows <= 0) return;
    size_t n = 0;
    uint8_t* a = alpha(n);
    const formats::Bitmap* mb = drawableBitmap(mask);
    const uint8_t* ma = mask->gfxAlpha();
    size_t mn = mb && ma ? mb->alpha.size() : 0;
    // risp 0x10022350 / riu 0x10026740 copy from the mask's +0xbc / +0x9c (piVar1[0x2f] in risp's): an animo's is
    // what CAnimo::Set copied, a frame of compression 4 its rle stream (risp's CIEMNOSC beh_Follow merges the
    // "pochodnia" animo: 4 frames of 436 rle bytes for 717 pixels), read as if it were the plane, past it the heap
    // (no fault in the original; this alpha keeps its byte here). strict mode's only
    const size_t plane = mb && ma ? mb->alpha.size() : 0;
    if (engine::game().annRleAlpha && strictMode()) ma = mask->gfxAlphaBytes(mn);
    for (int r = 0; r < rows; r++) {
        if (size < 0) return crash();
        for (int c = 0; c < size; c++) {
            long long di = (long long)sw * (st.t + r) + st.l + c;
            if (!a || di < 0 || di >= (long long)n) {
                crash();
                continue;
            }
            st.saved[(size_t)r * size + c] = a[di];
        }
    }
    for (int r = 0; r < rows; r++)
        for (int c = 0; c < size; c++) {
            long long di = (long long)sw * (st.t + r) + st.l + c;
            long long si = (long long)sy + (long long)r * mstride + sx + c;
            if (!a || !ma || di < 0 || di >= (long long)n || si < 0 || si >= (long long)mn) {
                // past a packed mask's stream but in its plane: the heap
                if (!(a && ma && di >= 0 && di < (long long)n && si >= (long long)mn && si < (long long)plane)) crash();
                continue;
            }
            a[di] = ma[si];
        }
}

void dropMergeState(const gfx::Drawable* mask) { mergeStates().erase(mask); }

namespace {
// CXRect::Common 0x10004efd: max of the lefts, min of the rights, all zero when they cross
gfx::Rect common(const gfx::Rect& a, const gfx::Rect& b) {
    gfx::Rect r{std::max(a.x0, b.x0), std::max(a.y0, b.y0), std::min(a.x1, b.x1), std::min(a.y1, b.y1)};
    if (r.x0 > r.x1 || r.y0 > r.y1) return {};
    return r;
}

// redraw(dest) 0x100be600 stops only on an empty visible rect. a clipping rect that misses it
// leaves clip and visible rect crossed with no width or height, and the kernels go on: with x1 ==
// x0 or y1 == y0 they take the rect as none (__copy_bpp15_16 0x100b5ff0, __copy_blend16 0x100b56c0
// test x1 != x0 && y1 != y0) and copy the whole bitmap to the rect's corner, past the row ends;
// a negative width or height is a do-while count near 2^32. the guard draws nothing
bool missedClip(const gfx::Rect& c) {
    if (c.x0 < c.x1 && c.y0 < c.y1) return false;
    if (strictMode()) strictCrash("CGraphicsObject::redraw 0x100be600 (clip misses the visible rect)");
    return true;
}

}  // namespace

// CGraphicsObject::Save(CFile*, compression) N body 0x100bc120: a 0x28 byte PIK header, the
// pixels and the alpha. a clipping rect with both sizes, or one size above 0 that is not the
// image's, crops: rows y0..y1-1, each cw pixels from the start of the row (x0 is not added), into
// a new buffer, the alpha the same; the header has the cropped size, the depth +0x48, compression
// the argument (no branch reads it: any value is written into the header over raw pixels), the
// alpha size +0xa0 = w * h of the whole image (0 without alpha) and the position plus x0,
// y0. that alpha size is also what is written from the cropped alpha buffer
std::string graphicsSaveData(const formats::Bitmap& b, int x, int y, const gfx::Rect& clip, int compression) {
    const int W = b.w, H = b.h;
    const uint32_t alphaSize = b.hasAlpha() ? (uint32_t)(W * H) : 0;
    const int cw = clip.x1 - clip.x0, ch = clip.y1 - clip.y0;
    bool crop = cw != 0 && ch != 0;
    if (!crop) crop = (cw > 0 && W != cw) || (ch > 0 && H != ch);
    auto guard = [] {
        if (strictMode()) strictCrash("CGraphicsObject::Save 0x100bc120");
    };
    std::vector<uint16_t> px = b.px;
    std::vector<uint8_t> alpha = b.alpha;
    int ow = W, oh = H;
    if (crop) {
        // new[ch * cw * 2] as an unsigned size
        if ((int64_t)ch * cw < 0) {
            guard();
            return {};
        }
        px.assign((size_t)ch * cw, 0);
        if (b.hasAlpha()) alpha.assign((size_t)ch * cw, 0);
        for (int yy = clip.y0; yy < clip.y1; yy++)
            for (int c = 0; c < cw; c++) {
                size_t from = (size_t)W * yy + c, to = (size_t)cw * (yy - clip.y0) + c;
                if (from >= b.px.size()) {
                    guard();
                    continue;
                }
                px[to] = b.px[from];
                if (b.hasAlpha()) alpha[to] = b.alpha[from];
            }
        ow = cw;
        oh = ch;
    }
    std::string out;
    auto put = [&](uint32_t v) {
        for (int i = 0; i < 4; i++) out.push_back((char)((v >> (8 * i)) & 0xff));
    };
    put(0x4b4950);  // "PIK"
    put((uint32_t)ow);
    put((uint32_t)oh);
    put(16);  // +0x48, the depth the pixels have after Convert(16)
    put((uint32_t)(oh * ow * 2));
    put(0);
    put((uint32_t)compression);  // +0x18 the compression argument, as it is: the pixels stay raw
    put(alphaSize);
    put((uint32_t)(x + clip.x0));
    put((uint32_t)(y + clip.y0));
    for (size_t i = 0; i < (size_t)std::max(oh * ow, 0); i++) {
        uint16_t p = i < px.size() ? px[i] : 0;
        out.push_back((char)(p & 0xff));
        out.push_back((char)(p >> 8));
    }
    // alphaSize bytes from a buffer of the cropped size: what lies past it is the heap's
    if (alphaSize > alpha.size()) guard();
    for (size_t i = 0; i < alphaSize; i++) out.push_back((char)(i < alpha.size() ? alpha[i] : 0));
    return out;
}

namespace {
// CMC_Mouse::getButton 0x10003f44
const char* buttonName(int b) { return b == 0 ? "LEFT" : b == 1 ? "MIDDLE" : b == 2 ? "RIGHT" : ""; }
}

// CMC_Image::CMC_Image(container, element) 0x10004c14
Image::Image(Container* c, const script::CnvElement* e) : Object(c, e ? e->name : "", TImage) {
    if (!e) return;
    toCanvas = e->getBool("TOCANVAS");
    bool vis = e->getBool("VISIBLE");
    bool flush = e->getBool("FLUSHAFTERPLAYED");
    preload = e->getBool("PRELOAD");
    monitorCollision = e->getBool("MONITORCOLLISION");
    monitorCollisionAlpha = e->getBool("MONITORCOLLISIONALPHA");
    priority = e->getInt("PRIORITY");
    // 0x100639f3: load(FILENAME, b) with b true when the PRELOAD string is empty, else +0x6a
    load(e->get("FILENAME"), e->get("PRELOAD").empty() || preload);
    // riu 0x10053035: PRELOAD TRUE loads the CImage (+0x44) a second time (vt 0x98, Load(FILENAME, true)) after the
    // resources gave it or the first load made it, so a CImage another IMAGE of that file holds is read again
    if (engine::game().imagePreloadReloads && preload && hasImg_) img_->initImage(e->get("FILENAME"), true, true);
    // everything past the load is on +0x54, in a scene the listed CImage of the file when there
    // is one: its toRelease, Visible and canvas place are the last IMAGE's that set them, and put
    // does nothing to one already on the screen
    Image* p = img_;
    // CPlayable vt 0x10, CFileResolver::toRelease N 0x100126b0: the CImage's +0x16d
    p->releaseAfterUse = flush;
    auto initVisibility = engine::game().imageInitVisibility;
    if (!initVisibility) p->visible = vis;
    fileX = p->x;
    fileY = p->y;
    // 0x10063a57: CMC_Scene::monitorCollisions(image, +0x69, observer) before the canvas
    if (monitorCollision || monitorCollisionAlpha) sceneMonitorCollisions(monitorCollisionAlpha);
    if (toCanvas)
        if (auto* en = eng()) en->canvas().put(p, priority);
    if (initVisibility) initVisibility(*this, vis);
    // risp 0x100326a0 reads no ASBUTTON
    if (!engine::game().imageNoMouse) asButton = e->getBool("ASBUTTON");
    initHandlers(c, e);
    verifyMouse();
}

Image::~Image() {
    // riu's ~CMC_Image 0x10053190 (image_riu.cpp)
    if (auto f = engine::game().imageDtorOwn) f(*this);
#ifdef BLOOMOO_HAS_riu
    else if (engine::game().imageDtorTeardown) imageDtorRiu(*this);
#endif
    if (hasImg_ && img_ != this) std::erase(img_->holders_, this);
    // other IMAGEs still holding this object's own CImage (it is deleted on its own; a scene
    // unload runs every done first): the dll's CImage lives on, here they lose it
    for (Image* h : std::vector<Image*>(holders_)) {
        h->img_ = h;
        h->imgRef_.reset();
        h->hasImg_ = false;
    }
    holders_.clear();
    if (unitRef_)
        if (auto* en = eng()) unitResources(*en).forget(this);
    unlinkDrawn();
    dropMergeState(this);
    if (auto* en = eng()) {
        // ~CMC_Image 0x100623f0: the listener goes when it was registered
        if (listening) en->input().removeMouseListener(this);
        // and nothing else: removeNotifier only through vt 0xa0, so a CMC_Image still listed stays
        // in +0x14 as freed memory (W 0x10062870, riwc 0x10076e40 the same)
        en->collisions().observerFreed(this);
        en->forgetDrawable(this);
    }
}

engine::Engine* Image::eng() const { return container_ ? container_->engine() : nullptr; }

// CMC_Scene::monitorCollisions 0x100036e8: only while +0x140 is clear: observer added, image
// monitored, +0x140 = the alpha choice
// (the image is +0x54)
void Image::sceneMonitorCollisions(bool alpha) {
    // riu's CMC_Scene::monitorCollisions 0x10067130: no +0x140 test and no flag; the scene's +0xc0 list it also adds
    // to is the scene's (its dtor 0x10063b10 takes them out of the inspector)
    const bool noFlag = engine::game().imageMonitorNoFlag;
    if (!noFlag && img_->monitorCollisions) return;
    auto* en = eng();
    if (!en) return;
    en->collisions().addNotifier(this);
    en->collisions().addMonitoredObject(img_, alpha);
    // ric 0x10095bc0: vt 0x34 with 1, whatever the alpha choice
    if (!noFlag) img_->monitorCollisions = alpha || engine::game().monitorFlagAlwaysSet;
}

// CMC_Image::removeCollisionsMonitoring 0x10004f7a -> CMC_Scene::removeMonitorCollisions 0x100050fb
void Image::removeCollisionsMonitoring() {
    auto* en = eng();
    if (!en) return;
    en->collisions().removeNotifier(this);
    en->collisions().removeMonitoredObject(img_);
}

// CGraphicsObject::SetPosition 0x100076f8 / Move 0x1000555b: a monitored CImage (+0x140) tells
// the collision inspector (onPositionChanged 0x10001c12)
void Image::setPosition(int px, int py) {
    x = px - anchorX;
    y = py - anchorY;
    positionChanged();
}

void Image::positionChanged() {
    // riu's CGraphicsObject::SetPosition 0x10024c20 / 0x10024c50: the inspector's vt 0x24 whatever the flag (an object it
    // does not monitor is not found there); imageMonitorNoFlag (btn) and collisionNotifyAlways (animo) are both set for riu
    if (monitorCollisions || engine::game().imageMonitorNoFlag)
        if (auto* en = eng()) en->collisions().onPositionChanged(this);
}

// CMC_Image::onCollision 0x10005abf (body 0x10062780) / onCollisionFinished 0x1000144c (body
// 0x10062940): only for the moved image itself and with a handler: SIG^OTHER, then SIG with two
// parameters, getGraphicsObjectName of the moved image first, then the other's
void Image::collisionSignal(const char* sig, gfx::Drawable* a, gfx::Drawable* b) {
    if (auto f = engine::game().imageCollisionOwn) return f(*this, sig, a, b);
    if (a != img_ || !hasSignal(sig)) return;
    std::string other = graphicsObjectName(container_, b, true);
    if (onSignal(std::string(sig) + "^" + other)) return;
    std::string self = graphicsObjectName(container_, a, true);
    onSignal(sig, std::vector<std::string>{self, other});
}

void Image::onCollision(gfx::Drawable* a, gfx::Drawable* b) { collisionSignal("ONCOLLISION", a, b); }
void Image::onCollisionFinished(gfx::Drawable* a, gfx::Drawable* b) { collisionSignal("ONCOLLISIONFINISHED", a, b); }

// CMC_Image::getBehavioursList 0x100047c8
std::vector<std::string> Image::signalNames() const {
    // risp's CMC_Image::getBehavioursList 0x10033050: new 0x18, the five names and a null (no mouse signals)
    if (engine::game().imageNoMouse) return {"ONINIT", "ONDONE", "ONSIGNAL", "ONCOLLISION", "ONCOLLISIONFINISHED"};
    return {"ONINIT",    "ONDONE",     "ONSIGNAL", "ONCOLLISION", "ONCOLLISIONFINISHED",
            "ONFOCUSON", "ONFOCUSOFF", "ONCLICK",  "ONRELEASE"};
}

// CMC_Object+0x34 flags: a behaviour of the signal, or of one of its ^ variants
// the +0x34 flag of that list name: set by addBehaviour, kept by removeBehaviour (the signal
// functions test it, not the handler table)
bool Image::hasSignal(const std::string& sig) const { return signalFlag(sig); }

// CMC_Image::verifyBehaviour 0x100624a0: the first ONCLICK* / ONRELEASE* / ONFOCUSON /
// ONFOCUSOFF behaviour registers the mouse listener (hover cleared)
void Image::verifyMouse() {
    // risp's CMC_Image has no verifyBehaviour and no mouse handlers
    if (engine::game().imageNoMouse) return;
    if (listening) return;
    bool want = false;
    for (auto& [k, list] : handlers_) {
        if (list.empty()) continue;
        if (script::startsWith(k, "ONCLICK") || script::startsWith(k, "ONRELEASE") || k == "ONFOCUSON" ||
            k == "ONFOCUSOFF")
            want = true;
    }
    if (!want) return;
    auto* en = eng();
    if (!en) return;
    hover = false;
    listening = true;
    // CWindow::registerMouseListener 0x10007545 with +0x60
    en->input().addMouseListener(this, priority);
}

// CMC_Image::clone N 0x10062b30 (W 0x10062fb0): the CImage at +0x54 is copied (vt 0x18,
// CImage::clone N 0x100c1700); the unit's resources get the original's CPlayable name (vt 8),
// the result unused, so its entry has one use more (the clone count load's remove loop takes
// back); the copy goes on the screen at the original's priority when it has one (> -1); a new
// CMC_Image(container, copy) holds it. the copy (CImage(CImage&) N 0x100c1640) gets the
// CGraphicsObject part (0x100bd5a0, +0x14 copied there) and a fresh CPlayable (N 0x10012520,
// name ""), then +0x14 = "": a clone has neither file name, so its own clone's get is of "". the
// CMC_Image(container, CImage*) ctor N 0x10062350 starts +0x58/+0x5c, +0x60 and +0x64..+0x66
// at 0 and +0x67 at 1 (+0x68..+0x6a are not written: false here)
std::unique_ptr<Object> Image::cloneObject() {
    // risp: the CMC_Image vtable 0x10071da4 slot 0x10 (clone) is 0x1000ad30, `return 0`
    if (engine::game().imageCloneNull) return nullptr;
    Image& s = *img_;
    auto c = std::make_unique<Image>(container_, nullptr);
    c->setName(name_);
    c->img_ = c.get();
    c->hasImg_ = true;
    c->selfLive_ = true;
    // the copy ctor's CGraphicsObject(window, object) (N 0x100bd5a0, W 0x100bd9d0, riwc 0x1002d0a0 from CImage::clone
    // 0x10034030, ric 0x10028850 from 0x1002f2f0, riu 0x10023bf0 from 0x10028550): +0x44 is the original's GetDataPtr
    // and the alpha pointers are the original's, one buffer for both, so a later write through either (DRAWONTO's
    // redraw, MERGEALPHA, a flip) is seen by the other; the cache's picture becomes the original's own first, as
    // LINK does. the size, +0xc4 compression, the alpha size (+0x94..+0xa0), +0x2c the destiny, the clip, the
    // position (GetPosition, +0x7c as stored), visibility and opacity are copied; the anchor (+0x84 / +0x88) and
    // the flips (+0x8c / +0x8d) stay the ctor's 0 (riu and risp have neither). the dll's clone does not own the
    // buffers (+0x28 / +0x30 0): the original's delete leaves it on freed memory, here the buffer lives on
    if (s.bmp_) s.own();
    c->bmp_ = s.bmp_;
    c->owned_ = s.owned_;
    c->data_ = s.data_;
    c->comp_ = s.comp_;
    c->alphaSize_ = s.alphaSize_;
    c->destW_ = s.destW_;
    c->destH_ = s.destH_;
    c->x = s.x;
    c->y = s.y;
    c->visible = s.visible;
    c->opacity = s.opacity;
    c->clip = s.clip;
    c->alphaAsMask = s.alphaAsMask;
    if (auto* en = eng()) {
        int p = en->canvas().priority(img_);
        // riu 0x10053c60: no resources lookup, and the copy is put whatever the priority: -1 (not on the screen)
        // becomes 0 (-(p != -1) & p)
        if (engine::game().imageCloneRiu) {
            en->canvas().put(c.get(), p != -1 ? p : 0);
            return c;
        }
        unitResources(*en).touch(s.playName_);
        if (p > -1) en->canvas().put(c.get(), p);
    }
    return c;
}

std::shared_ptr<Image> Image::selfRef() {
    if (!unitRef_) unitRef_ = std::shared_ptr<Image>(this, [](Image*) {});
    return unitRef_;
}

// new CImage(window) N 0x100c14f0: this object's own CImage side when nothing uses it, else an
// Image object of its own making, kept by imgRef_
Image* Image::freshImage() {
    imgRef_.reset();
    if (!selfLive_ && holders_.empty()) return this;
    auto np = std::make_shared<Image>(container_, nullptr);
    np->setName(name_);
    imgRef_ = np;
    return np.get();
}

// the CImage deleted (CResourcesManager::remove N 0x100df0d0 at 0, or the delete of
// CMC_Image::load and done): off the screen and out of the inspector and the queues
void Image::dieAsImage() {
    if (!selfLive_) return;
    selfLive_ = false;
    if (auto* en = eng()) {
        en->collisions().forget(this);
        en->canvas().remove(this);
    }
    unlinkDrawn();
}

// +0x54 = 0
void Image::leaveImage() {
    if (hasImg_ && img_ != this) std::erase(img_->holders_, this);
    img_ = this;
    imgRef_.reset();
    hasImg_ = false;
}

// CMC_Image::load N 0x100631c0 (lst; W 0x10063640 the same after the vtable slots). the old
// CImage's priority first (GetPriority, -1 off the screen). in a scene (container type 0x3ea)
// with a name of length > 0 the default unit's CResourcesManager (getDefUnit, vt 0x80) holds
// the CImages by file name: the old one gets removeCollisionsMonitoring (vt 0xa0) and loses
// clone count (+0x44) + 1 uses (remove 0x10005d2b: at 0 hidden, off the screen and deleted; a
// CImage the list does not hold, a clone's copy, stays where it is), then the listed CImage of
// that name with one use more (get 0x10004f66), or a new one with the CPlayable name (vt 4) and,
// only with b, Load (vt 0x11c), added (add 0x10003d5a). so a scene's IMAGEs of one file share one
// CImage: cutscenki's IMG0..IMG9 (_PUSTY.IMG) until each LOADs its own, and a slot's RELEASE
// gives it back. anywhere else, and in a scene for an empty name, the old one is hidden, off the
// screen and deleted, the new one gets CGraphicsObject::setFileName (+0x14) and, in a scene, is
// added. then with the old priority > -1: put (nothing for one already on the screen), the
// scene's monitor call when +0x68 or +0x69, vt 0x34 setMonitorCollisions(+0x68 || +0x69).
// without b (the ctor's PRELOAD there and not TRUE) a new CImage has no pixels, size 0; nothing
// in the CMC_Image path loads it later (the runner's SHOW is Visible, vtable 0x7c)
void Image::load(const std::string& file, bool b) {
    auto* en = eng();
    Image* old = hasImg_ ? img_ : nullptr;
    int prio = en && old ? en->canvas().priority(old) : -1;
    UnitResources* ur = en && container_ && container_->type() == TScene ? &unitResources(*en) : nullptr;
    Image* p;
    if (!ur || file.empty()) {
        if (old) {
            removeCollisionsMonitoring();
            touchFreedGfx(old, "CMC_Image::load 0x100631c0 (Visible of the old CImage, ~CButton 0x100a3130 deleted it)");
            // Visible(0): model 3's box invalidated while the regions run
            if (gfx::regionDll() == 3) old->gfxVisible(false);
            else old->visible = false;
            if (ur && ur->uses(old) > 1) {
                // a listed CImage the others still hold: they keep a freed one in the dll
                if (strictMode()) strictCrash("CMC_Image::load 0x100631c0 (a listed CImage deleted under its holders)");
                if (en) en->canvas().remove(old);
            } else {
                if (ur) ur->forget(old);
                old->dieAsImage();
            }
            leaveImage();
        }
        p = freshImage();
        p->initImage(file, b, false);
        if (ur) ur->add(p->playName_, 'I', p == this ? selfRef() : imgRef_);
        // riu 0x10052830: with no resources manager the new CImage still goes to CResourcesManager::add 0x1008c9c0 on
        // a null this, which reads +0xc of null once the CImage's name (vt 8, the FILENAME setFileName gave it) is
        // not empty. unreachable in riu: every riu IMAGE is in a scene (Ufo.cnv and Przygoda.cnv have none)
        if (!ur && !file.empty() && engine::game().imageNullResourcesAdd && strictMode())
            strictCrash("CResourcesManager::add 0x1008c9c0 (null this: CMC_Image 0x10052830 with no resources manager)");
    } else {
        if (old) {
            removeCollisionsMonitoring();
            bool listed = ur->contains(old);
            for (int i = 0; i < cloneCount + 1; i++)
                if (ur->contains(old) && ur->remove(old)) {
                    // remove's vt 0xa4 (CImage::hide N 0x100c21e0: Visible(0)), >>, delete
                    if (gfx::regionDll() == 3) old->gfxVisible(false);
                    else old->visible = false;
                    old->dieAsImage();
                }
            if (!listed && old != this && old->selfLive_ && imgRef_.get() == old) leaked_.push_back(imgRef_);
            leaveImage();
        }
        auto got = std::static_pointer_cast<Image>(ur->get(file, 'I'));
        if (got) {
            p = got.get();
            if (p != this) imgRef_ = got;
        } else {
            p = freshImage();
            p->initImage(file, b, true);
            ur->add(file, 'I', p == this ? selfRef() : imgRef_);
        }
    }
    img_ = p;
    hasImg_ = true;
    if (p != this) p->holders_.push_back(this);
    if (prio > -1 && en) {
        en->canvas().put(p, prio);
        if (monitorCollision || monitorCollisionAlpha) sceneMonitorCollisions(monitorCollisionAlpha);
        p->monitorCollisions = monitorCollision || monitorCollisionAlpha;
    }
}

// createObject(window, element): TYPE (getPropertyValue) equal to "IMAGE" (operator==, case
// kept): FILENAME; its length above 0: VISIBLE (getPropertyBoolValue), new CImage(window, the
// name) (0x1dc bytes; CImage(CWindow*, CXString) N 0x100c22d0: +0x14 the name, Load(name, true))
// and its vt 0x7c Visible(VISIBLE) with no test of the new (a failed new calls through null:
// the port's new throws instead, so that branch has no input). any other TYPE or an empty
// FILENAME: null
std::unique_ptr<Image> Image::createObject(Container* window, const script::CnvElement& e) {
    if (e.get("TYPE") != "IMAGE") return nullptr;
    std::string file = e.get("FILENAME");
    if (file.empty()) return nullptr;
    bool vis = e.getBool("VISIBLE");
    auto img = std::make_unique<Image>(window, nullptr);
    img->initImage(file, true, false);
    img->setVisible(vis);
    return img;
}

// new CImage(window), its name, Load(name, true) (vt 0x11c) with b, on this object's own
// CImage side
void Image::initImage(const std::string& file, bool b, bool cplay) {
    unlinkDrawn();
    selfLive_ = true;
    file_ = file;
    // a new CImage: no validation queue and no +0x30 backup
    queue.clear();
    bmp_.reset();
    data_.reset();
    linkSrc_.reset();
    owned_ = false;
    x = y = 0;
    visible = true;
    opacity = 0xff;
    anchorX = anchorY = 0;
    clip = {};
    flippedH = flippedV = false;
    // a new CImage starts unmonitored
    monitorCollisions = false;
    // CFileResolver's ctor N 0x10012520 clears +0x16d and the name (+4)
    releaseAfterUse = false;
    playName_ = cplay ? file : std::string();
    gfxFileName_ = cplay ? std::string() : file;
    comp_ = 0;
    alphaSize_ = -1;
    auto* en = eng();
    if (!en || file.empty() || !b) return;
    std::string path = engine::resolveFile(file, container_ ? container_->fileDir() : "");
    // CImage::Load(CXString, bool) N 0x100c1bb0 / W 0x100c1c30: a name the game's test does not
    // take goes to CImage::load (vtable 0x118, W 0x11c) on CFile::getPath: the JPEG decoder at
    // the window's depth. +0x14 stays as it was, the position 0, no alpha
    if (!engine::game().imageNameIsImg(file)) {
        std::string gp = engine::getPath(file, container_ ? container_->fileDir() : "");
        auto j = formats::loadJpegFile(gp.empty() ? std::nullopt : platform::vfs().readPlain(gp), 16);
        auto d = std::make_shared<engine::ImgData>();
        d->bmp = std::make_shared<formats::Bitmap>(std::move(j->bmp));
        bmp_ = d->bmp;
        data_ = d;
        return;
    }
    auto d = en->resources().img(path);
    if (!d) {
        if (auto q = engine::game().quitOnError; q && !platform::vfs().exists(path)) {
            // risp's CImage::Load 0x10023bb0: the open's error 2000, QuitOnError(this, name) 0x10063430: the box and,
            // the CError type being 1, PostQuitMessage(2000)
            q(*en, 2000, 1, file);
        } else if (auto f = engine::game().imageFileMissing; f && !platform::vfs().exists(path)) {
            f(file);
        }
        return;
    }
    // success: the CPlayable's setFileName and +0x14 = the name
    gfxFileName_ = file;
    playName_ = file;
    bmp_ = d->bmp;
    data_ = d;
    comp_ = d->comp;
    alphaSize_ = d->alphaSize;
    x = d->x;
    y = d->y;
}

// CMC_Image::done N 0x100630f0: remove(+0x54) on the default unit's resources whatever the
// container; at its last use the CImage is gone (+0x54 = 0). a clone (+0x24) or an IMAGE outside
// a scene deletes what is left at +0x54; in a scene the CImage only gets
// removeCollisionsMonitoring (vt 0xa0) and lives on (the unit's flush deletes a listed one)
void Image::done() {
    if (auto f = engine::game().imageDone) return f(*this);
    if (hasImg_) {
        auto* en = eng();
        UnitResources* ur = en ? &unitResources(*en) : nullptr;
        Image* p = img_;
        if (ur && ur->contains(p) && ur->remove(p)) {
            p->visible = false;
            p->dieAsImage();
        } else if (isClone || !(container_ && container_->type() == TScene)) {
            touchFreedGfx(p, "CMC_Image::done 0x100630f0 (delete of the CImage ~CButton 0x100a3130 deleted)");
            if (ur && ur->uses(p) > 0) {
                // the list keeps a freed CImage in the dll
                if (strictMode()) strictCrash("CMC_Image::done 0x100630f0 (a listed CImage deleted)");
                ur->forget(p);
            }
            p->dieAsImage();
        } else {
            removeCollisionsMonitoring();
            if (p != this && imgRef_.get() == p && !(ur && ur->contains(p))) leaked_.push_back(imgRef_);
        }
        leaveImage();
    }
    Object::done();
}

// CMC_Image::serialize N 0x10063570 (W 0x100639f0 the same code). storing: the CRefreshScreen
// priority, then the bytes +0x66 (ASBUTTON), +0x68, +0x69 (the monitor flags), the CImage's
// getFileName (+0x14), (priority == -1), the CImage's +0x154, the int +0x60, releaseAfterUse,
// +0x6a. loading reads them back in that order, then load(name, +0x6a) (vt 0xa4), toRelease,
// Visible, the scene's monitor call when +0x68 or +0x69, and put at +0x60 when the stored
// (priority == -1) is set: an image that was off the screen goes on it, one that was on stays off
void Image::serialize(XArchive& ar) {
    auto* en = eng();
    if (ar.storing) {
        int prio = en ? en->canvas().priority(img_) : -1;
        ar.putBool(asButton);
        ar.putBool(monitorCollision);
        ar.putBool(monitorCollisionAlpha);
        ar.putString(img_->gfxFileName_);
        ar.putBool(prio == -1);
        ar.putBool(img_->visible);
        ar.putInt(priority);
        ar.putBool(img_->releaseAfterUse);
        ar.putBool(preload);
        return;
    }
    uint8_t button = asButton, mon = monitorCollision, monAlpha = monitorCollisionAlpha, pre = preload;
    uint8_t offScreen = 0, vis = 0, rel = 0;
    std::string name;
    int32_t prio = priority;
    ar.getBool(button);
    ar.getBool(mon);
    ar.getBool(monAlpha);
    ar.getString(name);
    ar.getBool(offScreen);
    ar.getBool(vis);
    ar.getInt(prio);
    ar.getBool(rel);
    ar.getBool(pre);
    asButton = button;
    monitorCollision = mon;
    monitorCollisionAlpha = monAlpha;
    priority = prio;
    preload = pre;
    load(name, preload);
    img_->releaseAfterUse = rel;
    img_->visible = vis;
    if (monitorCollision || monitorCollisionAlpha) sceneMonitorCollisions(monitorCollisionAlpha);
    if (offScreen == 1 && en) en->canvas().put(img_, priority);
}

// copy on write: the bitmap may be the resource cache's
formats::Bitmap& Image::own() {
    if (!owned_) {
        bmp_ = std::make_shared<formats::Bitmap>(bmp_ ? *bmp_ : formats::Bitmap{});
        owned_ = true;
    }
    return *bmp_;
}

formats::Bitmap* Image::writableBitmap() { return bmp_ ? &own() : nullptr; }

// CGraphicsObject::GetBoundingBox 0x1000553d: position + size, left / top floored at 0, right /
// bottom cut to the destiny surface (+0x2c) when there is one, then cut to the clipping rect
// moved to the position
// (N 0x100b8d80, lst). an image without pixels has +0x38 = +0x3c = 0: (x, y, x, y) floored
gfx::Rect Image::boundingBox() const {
    int w = bmp_ ? bmp_->w : 0, h = bmp_ ? bmp_->h : 0;
    gfx::Rect r{x, y, x + w, y + h};
    if (r.x0 < 0) r.x0 = 0;
    if (r.y0 < 0) r.y0 = 0;
    if (destW_ >= 0) {
        if (r.x1 > destW_) r.x1 = destW_;
        if (r.y1 > destH_) r.y1 = destH_;
    }
    if (clip.x1 - clip.x0 != 0 && clip.y1 - clip.y0 != 0)
        r = common(r, gfx::Rect{clip.x0 + x, clip.y0 + y, clip.x1 + x, clip.y1 + y});
    // risp's GetBoundingBox 0x10020730 (0x10020854 .. 0x10020891): right = left + _ftol(Width() * +0x60), bottom =
    // top + _ftol(Height() * +0x64) (FILD, FMUL float, exact in double); the factors are 1.0 from
    // CGraphicsObject::initialize 0x1001f5d0 and only risp's SETSCALEFACTOR changes them
    if (scaleX != 1.0f || scaleY != 1.0f) {
        r.x1 = r.x0 + (int)((double)(r.x1 - r.x0) * (double)scaleX);
        r.y1 = r.y0 + (int)((double)(r.y1 - r.y0) * (double)scaleY);
    }
    return r;
}

// CGraphicsObject::redraw(dest) 0x100be600 with +0x50 set (CGraphicsObject ctor 0x10004471):
// nothing when the bitmap is off the destination; else the part on it in bitmap coordinates,
// cut by the clipping rect unless that is empty (CXRect::IsEmpty 0x10003c60: zero width or
// height), and the result is written back into the clipping rect. the screen redraw
// (__redraw 0x100cc990) saves and restores the rect around it, so only the other callers
// (the validation queue, PASTE, the background copy) keep the narrowed rect
void Image::paint(gfx::Surface& dst, int px, int py, bool writeBack) {
    if (!bmp_) return;
    int w = bmp_->w, h = bmp_->h;
    if (!writeBack && gfx::regionDll() == 1 && !(bmp_->hasAlpha() && alphaAsMask) && dst.alpha.empty()) {
        // risp's CGraphicsObject::Redraw 0x100210a0: a CImage's +0x69 (autoClip) is 0 (CGraphicsObject(CWindow*)
        // 0x1001f950), so the copy is the own clip (+0x6c, all of it when empty) and nothing cuts it to the screen: what
        // passes the right edge shows at the start of the next row (gfx::blitLinear). strict mode only (the regions:
        // default mode draws every frame whole and keeps the cut)
        const gfx::Rect c = (clip.x1 - clip.x0 != 0 && clip.y1 - clip.y0 != 0) ? clip : gfx::Rect{0, 0, w, h};
        gfx::blitLinear(dst, *bmp_, px, py, opacity, c);
        return;
    }
    if (px + w <= 0 || py + h <= 0 || px >= dst.w || py >= dst.h) return;
    gfx::Rect v{0, 0, w, h};
    if (px < 0) v.x0 = -px;
    if (py < 0) v.y0 = -py;
    if (px + w > dst.w) v.x1 = dst.w - px;
    if (py + h > dst.h) v.y1 = dst.h - py;
    if (v.x0 >= v.x1 || v.y1 <= v.y0) return;
    gfx::Rect c = v;
    if (clip.x1 - clip.x0 != 0 && clip.y1 - clip.y0 != 0)
        c = {std::max(clip.x0, v.x0), std::max(clip.y0, v.y0), std::min(clip.x1, v.x1), std::min(clip.y1, v.y1)};
    if (writeBack) clip = c;
    if (missedClip(c)) return;
    if (opacity == 0xff && dst.alpha.empty() && bmp_->hasAlpha() && alphaAsMask) {
        // __copy_alpha_as_mask 0x10006f64 (redraw picks it with +0xb4 set): a pixel is copied
        // where its alpha is not 0, nothing blended
        for (int sy = c.y0; sy < c.y1; sy++)
            for (int sx = c.x0; sx < c.x1; sx++) {
                size_t si = (size_t)sy * w + sx;
                if (bmp_->alpha[si] != 0) dst.px[(size_t)(sy + py) * dst.w + sx + px] = bmp_->px[si];
            }
        return;
    }
    gfx::blit(dst, *bmp_, px, py, opacity, &c);
}

// CGraphicsObject::Redraw 0x100058cb: with objects drawn onto it the pixels go back to the
// +0x30 copy, then each of them is redrawn into them at its own position
void Image::redrawOwn() {
    if (!base_) return;
    formats::Bitmap& b = own();
    // memcpy(+0x44, the backup's cursor (+0x18), count * size)
    const size_t n = base_->data.size() - std::min(base_->cursor, base_->data.size());
    if (n > b.px.size() * 2 && objects::strictMode())
        strictCrash("CGraphicsObject::Redraw 0x100be570 (the backup is larger than the pixels)");
    std::memcpy(b.px.data(), base_->data.data() + base_->cursor, std::min(n, b.px.size() * 2));
    gfx::Surface s;
    s.w = b.w;
    s.h = b.h;
    s.px = std::move(b.px);
    // Redraw 0x100058cb puts back only the pixels; the alpha (+0xb0) keeps what earlier
    // passes added (copyToCanvas)
    s.alpha = std::move(b.alpha);
    for (gfx::Drawable* d : queue) {
        if (d == this) redrawSelf(s);
        else d->redrawInto(s);
    }
    b.px = std::move(s.px);
    b.alpha = std::move(s.alpha);
}

// an image queued on itself: Redraw 0x100058cb calls its own redraw(dest) 0x10001933 with dest
// the image, so the copy kernels read the buffer they write, in their own order. without alpha
// __copy_bpp15_16 0x10001a2d (an odd first pixel, then two at a time as a dword); with alpha the
// destination has it too, so copyToCanvas 0x100018c5, one pixel at a time, the source alpha being
// the destination's; below 255 opacity __copy_blend16 0x10005029 / __copy_alpha_blend16 0x10001db1
// pixel by pixel. the rect is paint's (redraw's own clipping, kept as the clipping rect)
void Image::redrawSelf(gfx::Surface& s) {
    int w = s.w, h = s.h;
    int px = x, py = y;
    if (px + w <= 0 || py + h <= 0 || px >= s.w || py >= s.h) return;
    gfx::Rect v{0, 0, w, h};
    if (px < 0) v.x0 = -px;
    if (py < 0) v.y0 = -py;
    if (px + w > s.w) v.x1 = s.w - px;
    if (py + h > s.h) v.y1 = s.h - py;
    if (v.x0 >= v.x1 || v.y1 <= v.y0) return;
    gfx::Rect c = v;
    if (clip.x1 - clip.x0 != 0 && clip.y1 - clip.y0 != 0)
        c = {std::max(clip.x0, v.x0), std::max(clip.y0, v.y0), std::min(clip.x1, v.x1), std::min(clip.y1, v.y1)};
    clip = c;
    if (missedClip(c)) return;
    bool alpha = !s.alpha.empty();
    uint16_t* P = s.px.data();
    uint8_t* A = alpha ? s.alpha.data() : nullptr;
    for (int sy = c.y0; sy < c.y1; sy++) {
        int dy = sy + py;
        if (opacity == 0xff && !alpha) {
            int n = c.x1 - c.x0, sx = c.x0, dx = c.x0 + px;
            if (n & 1) {
                P[(size_t)dy * w + dx] = P[(size_t)sy * w + sx];
                sx++;
                dx++;
            }
            for (int k = 0; k < n / 2; k++, sx += 2, dx += 2) {
                uint16_t a0 = P[(size_t)sy * w + sx], a1 = P[(size_t)sy * w + sx + 1];
                P[(size_t)dy * w + dx] = a0;
                P[(size_t)dy * w + dx + 1] = a1;
            }
            continue;
        }
        for (int sx = c.x0; sx < c.x1; sx++) {
            size_t si = (size_t)sy * w + sx, di = (size_t)dy * w + sx + px;
            if (opacity == 0xff) {
                uint8_t a = A[si];
                if (a == 0) continue;
                if (a == 0xff) {
                    P[di] = P[si];
                    A[di] = 0xff;
                } else if (A[di] == 0) {
                    P[di] = P[si];
                    A[di] = a;
                } else {
                    // copyToCanvas has RiKN's blend in both dlls
                    P[di] = gfx::blendAlpha16Rikn(P[di], P[si], a);
                    unsigned t = (unsigned)A[di] + a;
                    A[di] = (uint8_t)(t > 0xff ? 0xff : t);
                }
            } else if (!alpha) {
                P[di] = gfx::blendOpacity16(P[di], P[si], opacity);
            } else {
                uint8_t b = (uint8_t)(((unsigned)A[si] * opacity) >> 8);
                if (b) P[di] = gfx::blendOpacity16(P[di], P[si], b);
            }
        }
    }
}

// CGraphicsObject::addObject 0x100bc720: the lookup is CXVector::contains 0x10004ca5 (vtable
// 0x4c), which compares the CValidationElement wrappers with the object, so it never finds one
// and every call queues again; the first one makes the +0x30 copy
void Image::addObject(gfx::Drawable* d) {
    if (!d) return;
    queue.push_back(d);
    if (auto* i = dynamic_cast<Image*>(d)) {
        i->drawnOnto_.push_back(this);
        queuedImages_.push_back(i);
    }
    // +0x30 = new CDataBuffer2Dim(+0x44, CXSize(+0x38, +0x3c), 2) N 0x1002a610
    if (!base_ && bmp_)
        base_.emplace(reinterpret_cast<const uint8_t*>(bmp_->px.data()), bmp_->w, bmp_->h, 2);
}

// CGraphicsObject::removeObject (N 0x100bc850, W 0x100bccd0, riwc 0x100316d0, ric 0x1002cd40, all the same): no
// queue (+0x144, riwc / ric +0x134), nothing; else CValidationQuene::remove (riwc 0x100d2b40) takes out the first
// entry for d only, and a queue left empty (+0x1c 0) is deleted with the +0x30 copy of the pixels, so the next
// addObject copies the pixels as they are then
void Image::removeObject(gfx::Drawable* d) {
    if (queue.empty()) return;
    auto q = std::find(queue.begin(), queue.end(), d);
    if (q != queue.end()) {
        queue.erase(q);
        auto qi = std::find(queuedImages_.begin(), queuedImages_.end(), d);
        if (qi != queuedImages_.end()) {
            Image* i = *qi;
            queuedImages_.erase(qi);
            auto t = std::find(i->drawnOnto_.begin(), i->drawnOnto_.end(), this);
            if (t != i->drawnOnto_.end()) i->drawnOnto_.erase(t);
        }
    }
    if (queue.empty()) base_.reset();
}

// a queued object going away: its dtor (~CGraphicsObject N 0x100bd960) calls onDestroy 0x100017da once on each
// invalidate observer (+0x120 holds each target once, riwc 0x10031320 adds only when absent), which is one
// removeObject. a second DRAWONTO of the same object onto the same target leaves its other entries in the queue,
// pointing at the freed object, which the target's next Redraw reads; here they go with it, strict stops
void Image::queuedObjectGone(gfx::Drawable* d) {
    removeObject(d);
    if (std::find(queue.begin(), queue.end(), d) == queue.end()) return;
    if (strictMode()) strictCrash("CGraphicsObject::removeObject 0x100bc850 (a twice queued object freed, its other entry left)");
    dropQueued(d);
}

// the port's own cleanup of every entry for d, the +0x30 copy kept
void Image::dropQueued(gfx::Drawable* d) {
    std::erase(queue, d);
    for (Image* i : queuedImages_)
        if (i == d) std::erase(i->drawnOnto_, this);
    std::erase_if(queuedImages_, [&](Image* i) { return i == d; });
}

// redraw(dest) 0x10001933 as a queue entry: the own pixels at the own position
void Image::redrawInto(gfx::Surface& dst) {
    syncLink();
    paint(dst, x, y, true);
}

// LINK of a different sized IMAGE (link 0x100016cc): +0x44 and +0xb0 are the other's buffers,
// read with this image's size, so they are read again from the other's current pixels
void Image::syncLink() {
    if (!linkSrc_) return;
    auto nb = std::make_shared<formats::Bitmap>();
    nb->w = linkW_;
    nb->h = linkH_;
    nb->px.assign((size_t)linkW_ * linkH_, 0);
    bool crash = false;
    for (size_t i = 0; i < nb->px.size(); i++)
        if (i < linkSrc_->px.size()) nb->px[i] = linkSrc_->px[i];
        else crash = true;
    if (linkSrc_->hasAlpha()) {
        nb->alpha.assign(nb->px.size(), 0);
        for (size_t i = 0; i < nb->alpha.size(); i++)
            if (i < linkSrc_->alpha.size()) nb->alpha[i] = linkSrc_->alpha[i];
            else crash = true;
    }
    if (crash && strictMode()) strictCrash("CGraphicsObject::redraw 0x100be600");
    bmp_ = nb;
    owned_ = true;
}

// getRect 0x100027bb: position plus size
gfx::Rect Image::getRect() const {
    if (!bmp_) return {x, y, x, y};
    return {x, y, x + bmp_->w, y + bmp_->h};
}

// the screen path: the clipping rect saved and restored by __redraw 0x100cc990
void Image::draw(gfx::Surface& dst) {
    syncLink();
    redrawOwn();
    paint(dst, x, y, false);
}

void Image::drawAt(gfx::Surface& dst, int px, int py) {
    syncLink();
    redrawOwn();
    // redraw(dest) directly, nothing restores the rect
    paint(dst, px, py, true);
}

// PASTE N 0x1004cce0 / W 0x1004d160 on a CImage: getPosition 0x10004a89 -> GetPosition 0x10007527
// (+0x7c as stored), setPosition 0x10005925 -> SetPosition 0x100076f8 (the point minus the
// anchor, the inspector told while +0x140), redraw 0x10001933 at that, then setPosition
// 0x10005f01 of the saved point, which takes the anchor off a second time: an anchored image is
// drawn at the point minus the anchor and is left the anchor further up and left
void Image::pasteInto(gfx::Surface& dst, int px, int py) {
    int sx = x, sy = y;
    x = px - anchorX;
    y = py - anchorY;
    positionChanged();
    drawAt(dst, x, y);
    x = sx - anchorX;
    y = sy - anchorY;
    positionChanged();
}

uint8_t Image::alphaAt(int px, int py) const {
    if (!bmp_ || !bmp_->hasAlpha()) return 0xff;
    int lx = px - x, ly = py - y;
    if (lx < 0 || ly < 0 || lx >= bmp_->w || ly >= bmp_->h) return 0;
    return bmp_->alpha[(size_t)ly * bmp_->w + lx];
}

// CGraphicsObject::GetPixel(-1, ClientCoords(point)) 0x10020cc0 for risp's getGraphicsAt 0x1004d640 (only canvas_risp.cpp calls it; here as the
// vtable is every game's): ClientCoords
// (vt 0x84, 0x10020a00) is the point minus the position (+0x94 / +0x98); i = Width (+0x48) * y + x, with no column
// or row bound. +0xd4 == 4 first unpacks the RLE alpha to w * h (+0xac = w * h stays, the packed plane is put back
// after). i above +0xac gives the channel's own low byte, 0xff (a hit); else +0xbc[i]. the box is inclusive, so a
// point on the right edge (x == w) reads the first byte of the next row, one on the bottom edge (y == h, x > 0) is
// past +0xac: 0xff. i == +0xac reads one byte past the plane (strict stops; 0 here)
uint8_t Image::getPixelAlphaRisp(int px, int py) const {
    if (!bmp_ || !bmp_->hasAlpha()) return alphaAt(px, py);
    int64_t i = (int64_t)bmp_->w * (py - y) + (px - x);
    std::vector<uint8_t> plain;
    const std::vector<uint8_t>* plane = &bmp_->alpha;
    if (comp_ == formats::CompRle) {
        size_t n = (size_t)bmp_->w * (size_t)bmp_->h;
        plain = formats::rleDecompress8(bmp_->alpha.data(), alphaSize_ >= 0 ? std::min((size_t)alphaSize_, bmp_->alpha.size()) : bmp_->alpha.size(), n);
        plain.resize(n, 0);
        alphaSize_ = (int64_t)n;
        plane = &plain;
    }
    int64_t size = alphaSize_ >= 0 ? alphaSize_ : (int64_t)plane->size();
    // riu's 0x10024d70 (getGraphicsAt 0x1008c640, graphicsAtPixelIndexed) is the same but past the size: 0
    if (i > size) return engine::game().gfxPixelPastIsChannel ? 0xff : 0;
    if (i < 0 || i >= (int64_t)plane->size()) {
        if (strictMode()) strictCrash("CGraphicsObject::GetPixel 0x10020cc0 (past the alpha plane)");
        return 0;
    }
    return (*plane)[(size_t)i];
}

// isAt 0x10001023 (N 0x100bcbb0, lst): inside the bounding box, then with alpha GetPixel(-1,
// ClientCoords(point)) 0x100020cc != 0. GetPixel takes i = Width * cy + cx; with +0xc4 == 4 it
// first decodes the RLE plane (__decompresschar to w * h, +0xa0 = w * h for good) and puts the
// packed one back after. it gives 0 when i > +0xa0 (0 without an alpha plane), else +0xb0[i]: one
// byte past the plane at i == +0xa0, and through null for i == 0 without a plane
bool Image::isAt(int px, int py, bool alpha) const {
    if (!boundingBox().contains(px, py)) return false;
    if (!alpha) return true;
    int64_t i = (int64_t)bmp_->w * (py - y) + (px - x);
    std::vector<uint8_t> plain;
    const std::vector<uint8_t>* plane = &bmp_->alpha;
    if (comp_ == formats::CompRle) {
        size_t n = (size_t)bmp_->w * (size_t)bmp_->h;
        if (bmp_->hasAlpha()) {
            plain = formats::rleDecompress8(bmp_->alpha.data(), alphaSize_ >= 0 ? std::min((size_t)alphaSize_, bmp_->alpha.size()) : bmp_->alpha.size(), n);
            plain.resize(n, 0);
        } else if (strictMode()) {
            strictCrash("CRLECompression::__decompresschar 0x100f4da0 (no alpha)");
        }
        alphaSize_ = (int64_t)n;
        plane = &plain;
    }
    int64_t size = alphaSize_ >= 0 ? alphaSize_ : (int64_t)plane->size();
    if (i > size) return false;
    if (plane->empty() || i >= (int64_t)plane->size()) {
        if (strictMode()) strictCrash("CGraphicsObject::GetPixel 0x100020cc");
        return false;
    }
    return (*plane)[(size_t)i] != 0;
}

// isInside 0x10004601: like isAt, but the alpha byte is taken relative to the bounding box
// origin ((y - box.y0) * width + x - box.x0)
bool Image::isInside(int px, int py, bool alpha) const {
    gfx::Rect r = boundingBox();
    if (!r.contains(px, py)) return false;
    if (!alpha) return true;
    if (!bmp_->hasAlpha()) {
        if (strictMode()) strictCrash("CGraphicsObject::isInside 0x100bb830");
        return true;
    }
    size_t i = (size_t)(py - r.y0) * bmp_->w + (px - r.x0);
    return i < bmp_->alpha.size() && bmp_->alpha[i] > 0;
}

// isNear(CXRect, int) 0x100028dd: common area * 100.0 / own box area >= percent (x87
// compare, a NaN gives false)
bool Image::isNear(const gfx::Rect& other, int percent) const {
    gfx::Rect b = boundingBox();
    int area = (b.y1 - b.y0) * (b.x1 - b.x0);
    gfx::Rect c = common(b, other);
    int ca = (c.y1 - c.y0) * (c.x1 - c.x0);
    double ratio = (double)ca * 100.0 / (double)area;
    // riwc 0x1002e39e: jz after test ah, 0x41 is not-above, true for an unordered compare
    if (engine::game().isNearNanTrue) return !((double)percent > ratio);
    return (double)percent <= ratio;
}

// FlipH 0x1000745f: row i swaps with row h - 1 - i (pixels and alpha), +0x8c toggles
// FlipH N 0x100bdd00 / FlipV 0x10005e20 start with +0xc4 != 0: DeCompressRLE2 (vt 0x44, N
// 0x100bb1a0), then the buffers that were there are freed. for 4 that unpacks the RLE pixels to
// the data size and the alpha to w * h (+0xa0 = w * h, +0xc4 = 0; the freed packed buffers stay in
// +0x124/+0x128 for bringBackCompressed, which no CImage reaches). any other value: DeCompressRLE2
// does nothing and the live buffers are freed
void Image::unpackForFlip() {
    if (comp_ == 0) return;
    formats::Bitmap& b = own();
    if (comp_ == formats::CompRle) {
        size_t n = (size_t)std::max(b.w, 0) * (size_t)std::max(b.h, 0);
        std::vector<uint8_t> raw(b.px.size() * 2);
        for (size_t i = 0; i < b.px.size(); i++) {
            raw[2 * i] = (uint8_t)b.px[i];
            raw[2 * i + 1] = (uint8_t)(b.px[i] >> 8);
        }
        std::vector<uint8_t> d = formats::rleDecompress16(raw.data(), raw.size(), (size_t)formats::dataSize(b.w, b.h, 16));
        b.px.assign(n, 0);
        for (size_t i = 0; i < n && 2 * i + 1 < d.size(); i++) b.px[i] = (uint16_t)(d[2 * i] | (d[2 * i + 1] << 8));
        if (b.hasAlpha()) {
            b.alpha = formats::rleDecompress8(b.alpha.data(), alphaSize_ >= 0 ? std::min((size_t)alphaSize_, b.alpha.size()) : b.alpha.size(), n);
        } else if (strictMode()) {
            strictCrash("CRLECompression::__decompresschar 0x100f4da0 (no alpha)");
        }
        alphaSize_ = (int64_t)n;
        comp_ = 0;
        return;
    }
    // the flip goes on over freed buffers
    if (strictMode()) strictCrash("CGraphicsObject::FlipH / FlipV (freed buffers)");
}

void Image::flipRows() {
    if (bmp_) {
        unpackForFlip();
        formats::Bitmap& b = own();
        for (int r = 0; r < b.h / 2; r++) {
            std::swap_ranges(b.px.begin() + (size_t)r * b.w, b.px.begin() + (size_t)(r + 1) * b.w,
                             b.px.begin() + (size_t)(b.h - 1 - r) * b.w);
            if (b.hasAlpha())
                std::swap_ranges(b.alpha.begin() + (size_t)r * b.w, b.alpha.begin() + (size_t)(r + 1) * b.w,
                                 b.alpha.begin() + (size_t)(b.h - 1 - r) * b.w);
        }
    }
    flippedH = !flippedH;
}

// FlipV 0x10005e20: every row mirrored (pixels and alpha), +0x8d toggles
void Image::flipColumns() {
    if (bmp_) {
        unpackForFlip();
        formats::Bitmap& b = own();
        for (int r = 0; r < b.h; r++) {
            std::reverse(b.px.begin() + (size_t)r * b.w, b.px.begin() + (size_t)(r + 1) * b.w);
            if (b.hasAlpha()) std::reverse(b.alpha.begin() + (size_t)r * b.w, b.alpha.begin() + (size_t)(r + 1) * b.w);
        }
    }
    flippedV = !flippedV;
}

// resetFlips 0x10006235: FlipV when +0x8d, then FlipH when +0x8c
void Image::resetFlips() {
    if (flippedV) flipColumns();
    if (flippedH) flipRows();
}

// a CGraphicsObject going away leaves the +0x144 queues it is in (dtor 0x100bd960)
void Image::unlinkDrawn() {
    // each target told once (onDestroy -> removeObject, queuedObjectGone)
    std::vector<Image*> targets;
    for (Image* t : drawnOnto_)
        if (std::find(targets.begin(), targets.end(), t) == targets.end()) targets.push_back(t);
    for (Image* t : targets) t->queuedObjectGone(this);
    drawnOnto_.clear();
    // only the queued images are told: other entries may already be gone
    for (Image* i : queuedImages_) std::erase(i->drawnOnto_, this);
    queuedImages_.clear();
    queue.clear();
    base_.reset();
}

// the hit test of CMC_Image's mouse handlers: riu's CXRect::IsInRect 0x10089ae0 / 0x10089b10 takes the right and
// bottom edges in (x <= x1, y <= y1)
static bool handlerHit(const gfx::Rect& r, int px, int py) {
    if (engine::game().inRectInclusive) return px >= r.x0 && px <= r.x1 && py >= r.y0 && py <= r.y1;
    return r.contains(px, py);
}

// CMC_Image::onMouseMove 0x100078a6: as a button, visible, with an ONFOCUSON or ONFOCUSOFF
// behaviour: entering the box sends ONFOCUSON, leaving it ONFOCUSOFF, each followed by
// BeginActiveCursor / EndActiveCursor when +0x67 is set (0x10062d37 / 0x10062d73)
bool Image::onMouseMove(int px, int py) {
    if (!asButton || !img_->visible) return false;
    if (!hasSignal("ONFOCUSON") && !hasSignal("ONFOCUSOFF")) return false;
    if (!listening) return false;
    bool in = handlerHit(img_->boundingBox(), px, py);
    if (!hover) {
        if (!in) return false;
        hover = true;
        onSignal("ONFOCUSON");
        if (activeCursor)
            if (auto* en = eng()) en->input().beginActiveCursor();
    } else {
        if (in) return false;
        hover = false;
        onSignal("ONFOCUSOFF");
        if (activeCursor)
            if (auto* en = eng()) en->input().endActiveCursor();
    }
    return false;
}

// CMC_Image::onClick 0x1000736a: ONCLICK^BUTTON, else ONCLICK; a hit takes the click
bool Image::onClick(int button, int px, int py) {
    if (!asButton || !img_->visible || !hasSignal("ONCLICK") || !listening) return false;
    if (!handlerHit(img_->boundingBox(), px, py)) return false;
    if (!onSignal(std::string("ONCLICK^") + buttonName(button))) onSignal("ONCLICK");
    // EndActiveCursor after the signal with +0x67 (0x10062ee1)
    if (activeCursor)
        if (auto* en = eng()) en->input().endActiveCursor();
    return true;
}

// CMC_Image::onRelease 0x100047f5: the flag tested is ONFOCUSOFF's (+0x34 byte 6), not
// ONRELEASE's; never takes the release
bool Image::onRelease(int button, int px, int py) {
    if (!asButton || !img_->visible || !hasSignal("ONFOCUSOFF") || !listening) return false;
    if (!handlerHit(img_->boundingBox(), px, py)) return false;
    if (!onSignal(std::string("ONRELEASE^") + buttonName(button))) onSignal("ONRELEASE");
    return false;
}

// what a method wrote into a linked image of another size, those are the other's pixels after it
void Image::pushLink() {
    if (!linkSrc_ || !bmp_) return;
    for (size_t i = 0; i < bmp_->px.size() && i < linkSrc_->px.size(); i++) linkSrc_->px[i] = bmp_->px[i];
    for (size_t i = 0; i < bmp_->alpha.size() && i < linkSrc_->alpha.size(); i++) linkSrc_->alpha[i] = bmp_->alpha[i];
}

namespace {
// CMC_Image_Runner::prepareMthHashSet N 0x10066040: the runner's 46 names
bool isImageMethod(const std::string& m) {
    static const char* const names[] = {
        "SHOW", "HIDE", "SETPOSITION", "MOVE", "LOAD", "CLEARCLIPPING", "SETCLIPPING", "GETPOSITIONX",
        "GETPOSITIONY", "GETWIDTH", "GETHEIGHT", "ISNEAR", "ISINSIDE", "MONITORCOLLISION",
        "REMOVEMONITORCOLLISION", "SETSCALEFACTOR", "SETPRIORITY", "GETALPHA", "GETPIXEL", "MERGEALPHA",
        "INVALIDATE", "GETCENTERX", "GETCENTERY", "ISVISIBLE", "LINK", "SETASBUTTON", "SETOPACITY", "SAVE",
        "SETANCHOR", "FLIPH", "FLIPV", "RESETFLIPS", "DRAWONTO", "RESETPOSITION", "SETRESETPOSITION", "ISAT",
        "GETOPACITY", "GETSLIDECOMPS", "GETCOLORAT", "GETCOLORRAT", "GETCOLORGAT", "GETCOLORBAT",
        "MERGEALPHA2", "REPLACECOLOR", "GETPRIORITY"};
    for (const char* n : names)
        if (m == n) return true;
    return false;
}
// the runner methods that work on the CMC_Image itself (load, the scene's monitor call with this
// object as the observer, +0x58/+0x5c, +0x66/+0x67), not only on getImage
bool isCmcImageMethod(const std::string& m) {
    return m == "LOAD" || m == "MONITORCOLLISION" || m == "REMOVEMONITORCOLLISION" || m == "SETASBUTTON" ||
           m == "RESETPOSITION" || m == "SETRESETPOSITION";
}
}

namespace {
// what a runner case reads through getImage (+0x54) when a ~CButton (0x100a3130) deleted that
// CImage (freedgfx.h): CMC_Image_Runner::run's jump table (body N 0x10067a50), each case read.
// not listed, as they never read through it: SETSCALEFACTOR (no case), SETPRIORITY 0x10001cc6
// and GETPRIORITY 0x100065f5 (the canvas list compared by pointer; ~CButton took it off),
// SETASBUTTON 0x10001b81 and SETRESETPOSITION 0x10004fbb (the CMC_Image's own +0x66/+0x67,
// +0x58/+0x5c), LOAD 0x10001500 (CMC_Image::load reads the old one: checked there),
// GETCOLORAT 0x100050d8 (works on the named variables) and GETCOLORRAT / GAT / BAT 0x100048bd /
// 0x10004a2a / 0x10002ddd (a new integer, nothing read). MERGEALPHA, MERGEALPHA2, LINK and
// DRAWONTO read it only when the object they name is found (checked there). the count is the
// parameters each case takes before its first read through it (MOVE reads both first)
const FreedCase kFreedImageCases[] = {
    {"SHOW", "CMC_Image_Runner::show 0x10063be0 (vt 0x7c of the CImage ~CButton 0x100a3130 deleted)", 0},
    {"HIDE", "CMC_Image_Runner::hide 0x10063c00 (vt 0x7c of the CImage ~CButton 0x100a3130 deleted)", 0},
    {"SETPOSITION", "CMC_Image_Runner::setPosition 0x10063c20 (vt 0x104 of the CImage ~CButton 0x100a3130 deleted)", 2},
    {"MOVE", "CMC_Image_Runner::move 0x10063d90 (vt 0x6c of the CImage ~CButton 0x100a3130 deleted)", 2},
    {"CLEARCLIPPING", "CMC_Image_Runner::clearClipping 0x10063ee0 (the CImage ~CButton 0x100a3130 deleted)", 0},
    {"SETCLIPPING", "CMC_Image_Runner::setClipping 0x10063f10 (vt 0xfc of the CImage ~CButton 0x100a3130 deleted)", 4, 1, 1},
    {"GETPOSITIONX", "CMC_Image_Runner::getPositionX 0x10064120 (vt 0xd8 of the CImage ~CButton 0x100a3130 deleted)", 0},
    {"GETPOSITIONY", "CMC_Image_Runner::getPositionY 0x10064170 (vt 0xd8 of the CImage ~CButton 0x100a3130 deleted)", 0},
    {"GETWIDTH", "CMC_Image_Runner::getWidth 0x100641c0 (vt 0xc4 of the CImage ~CButton 0x100a3130 deleted)", 0},
    {"GETHEIGHT", "CMC_Image_Runner::getHeight 0x10064200 (vt 0xc8 of the CImage ~CButton 0x100a3130 deleted)", 0},
    {"ISNEAR", "CMC_Image_Runner::isNear 0x10064240 (vt 0xf0 / 0xf4 of the CImage ~CButton 0x100a3130 deleted)", 5, 2, 2},
    {"ISINSIDE", "CMC_Image_Runner::isInside 0x100644c0 (the CImage ~CButton 0x100a3130 deleted)", 3},
    {"MONITORCOLLISION", "CMC_Image_Runner::monitorCollision 0x10064590 (vt 0x34 of the CImage ~CButton 0x100a3130 deleted)", 1},
    {"REMOVEMONITORCOLLISION", "CMC_Image_Runner::removeMonitorCollision 0x10064620 (vt 0x34 of the CImage ~CButton 0x100a3130 deleted)", 0},
    {"GETALPHA", "CMC_Image_Runner::getAlpha 0x100646c0 (vt 0xd8 of the CImage ~CButton 0x100a3130 deleted)", 2},
    {"GETPIXEL", "CMC_Image_Runner::getPixel 0x10064880 (vt 0x4c of the CImage ~CButton 0x100a3130 deleted)", 2},
    {"INVALIDATE", "CMC_Image_Runner::invalidate 0x10064bf0 (vt 0x104 of the CImage ~CButton 0x100a3130 deleted)", 0},
    {"GETCENTERX", "CMC_Image_Runner::getCenterX 0x10064c10 (vt 0xd8 of the CImage ~CButton 0x100a3130 deleted)", 0},
    {"GETCENTERY", "CMC_Image_Runner::getCenterY 0x10064c80 (vt 0xd8 of the CImage ~CButton 0x100a3130 deleted)", 0},
    {"ISVISIBLE", "CMC_Image_Runner::isVisible 0x10064cf0 (+0x154 of the CImage ~CButton 0x100a3130 deleted)", 0},
    {"SETOPACITY", "CMC_Image_Runner::setOpacity 0x10064ee0 (vt 0x3c of the CImage ~CButton 0x100a3130 deleted)", 1},
    {"SAVE", "CMC_Image_Runner::save 0x10063e70 (vt 0xbc of the CImage ~CButton 0x100a3130 deleted)", 1},
    {"SETANCHOR", "CMC_Image_Runner::setAnchor 0x10064f60 (vt 0xd8 of the CImage ~CButton 0x100a3130 deleted)", 2, 1, 0},
    {"FLIPH", "CMC_Image_Runner::flipH 0x10065590 (vt 0x94 of the CImage ~CButton 0x100a3130 deleted)", 0},
    {"FLIPV", "CMC_Image_Runner::flipV 0x100655d0 (vt 0x98 of the CImage ~CButton 0x100a3130 deleted)", 0},
    {"RESETFLIPS", "CMC_Image_Runner::resetFlip 0x10065610 (vt 0x9c of the CImage ~CButton 0x100a3130 deleted)", 0},
    {"RESETPOSITION", "CMC_Image_Runner::resetPosition 0x10063d30 (vt 0x104 of the CImage ~CButton 0x100a3130 deleted)", 0},
    {"ISAT", "CMC_Image_Runner::isAt 0x100656e0 (the CImage ~CButton 0x100a3130 deleted)", 3},
    {"GETOPACITY", "CMC_Image_Runner::getOpacity 0x10064f30 (+0xf8 of the CImage ~CButton 0x100a3130 deleted)", 0},
    {"GETSLIDECOMPS", "CMC_Image_Runner::getSlideComps 0x10065790 (the CImage ~CButton 0x100a3130 deleted)", 5},
    {"REPLACECOLOR", "CMC_Image_Runner::replaceColor 0x10065e50 (the CImage ~CButton 0x100a3130 deleted)", 6},
};
}

// CMC_Image_Runner::run 0x10004f3e
Value Image::call(script::Ctx& ctx, const std::string& m, script::Args& a) { return callImpl(ctx, m, a, true); }

// forward false: the call reached this object as the CImage at another IMAGE's +0x54
Value Image::callImpl(script::Ctx& ctx, const std::string& m, script::Args& a, bool forward) {
    // a CImage a ~CButton deleted (freedgfx.h): the case's first read through getImage
    if (forward && hasImg_ && isImageMethod(m)) touchFreedCase(img_, kFreedImageCases, m, a.size());
    // the runner works on getImage (+0x54): with another object's CImage there, the CImage calls
    // go to it, the CMC_Image ones stay
    if (forward && img_ != this && isImageMethod(m) && !isCmcImageMethod(m)) return img_->callImpl(ctx, m, a, false);
    // a linked image of another size reads the other's buffers before the method
    syncLink();
    struct Push {
        Image* i;
        ~Push() { i->pushLink(); }
    } push{this};
    auto* en = eng();
    Container* cont = ctx.cont ? ctx.cont : container_;
    // getParameter 0x1000605f reads past the argument vector when one is missing
    // risp: CMC_Image_Runner::run 0x100333a0's own cases (image_risp.cpp)
    if (auto own = engine::game().imageRunner)
            if (Value r; own(*this, ctx, m, a, r)) return r;
    auto need = [&](size_t i) {
        if (i >= a.size() && strictMode()) strictCrash("CMC_Runner::getParameter 0x1007e540");
        return i < a.size();
    };
    auto argInt = [&](size_t i) { return need(i) ? a[i].toInt() : 0; };
    auto argBool = [&](size_t i) { return need(i) ? a[i].toBool() : false; };
    auto argDbl = [&](size_t i) { return need(i) ? a[i].toDbl() : 0.0; };
    auto argStr = [&](size_t i) { return need(i) ? a[i].toStr() : std::string(); };
    int w = bmp_ ? bmp_->w : 0, h = bmp_ ? bmp_->h : 0;

    // show 0x10001136 / hide 0x10003c38: Visible(true / false)
    if (m == "SHOW") return img_->gfxVisible(true), Value{};
    if (m == "HIDE") return img_->gfxVisible(false), Value{};
    if (m == "SETPOSITION") {
        // setPosition 0x10007810: SetPosition(x, y) 0x100076f8 stores the point minus the anchor. getParameterInteger
        // 0, then 1 (rikn 0x10063c3f / 0x10063c4d, riwc 0x10078bfc / 0x10078c08, ric 0x1007405c / 0x10074068)
        const int px = argInt(0);
        const int py = argInt(1);
        // risp's CMC_Image_Runner::run 0x100333a0 "setPosition" / riu's setPosition 0x100546c0: Invalidate (vt 0x8c /
        // 0x94), SetPosition (vt 0x30 / 0x34), Invalidate again
        const bool rr = gfx::regionDll() != 0;
        if (rr) gfx::Canvas::gfxInvalidate(*img_);
        setPosition(px, py);
        if (rr) gfx::Canvas::gfxInvalidate(*img_);
        return {};
    }
    if (m == "RESETPOSITION") {
        // resetPosition 0x1000694c: SetPosition(+0x58, +0x5c) of +0x54, anchor subtracted as well
        Image* t = img_;
        // ric's resetPosition 0x10074120 (riwc 0x10078cc0): Invalidate(), SetPosition, Invalidate()
        const bool rr = gfx::regionDll() == 3;
        if (rr) gfx::Canvas::gfxInvalidate(*t);
        t->x = fileX - t->anchorX;
        t->y = fileY - t->anchorY;
        t->positionChanged();
        if (rr) gfx::Canvas::gfxInvalidate(*t);
        return {};
    }
    if (m == "SETRESETPOSITION") {
        // setResetPosition 0x10004fbb: +0x58 / +0x5c only
        int px = argInt(0), py = argInt(1);
        fileX = px;
        fileY = py;
        return {};
    }
    if (m == "MOVE") {
        // move 0x10001181: Move(dx, dy) 0x1000555b adds to the position, no anchor
        int dx = argInt(0), dy = argInt(1);
        // CGraphicsObject::Move (risp 0x10020ba0 / riu 0x10024c50): the box before and after, their Sum invalidated
        // (a canvas: +0x3c / +0x1c); riu then +0x108 = 1
        const int rr = gfx::regionDll();
        const gfx::Rect before = rr ? img_->boundingBox() : gfx::Rect{};
        x += dx;
        y += dy;
        if (rr) {
            img_->regionInvalidate(gfx::rectSum(img_->boundingBox(), before));
            if (rr >= 2) img_->invalidated108 = true;
        }
        positionChanged();
        return {};
    }
#if defined(BLOOMOO_HAS_riu) || defined(BLOOMOO_HAS_risp)
    if (m == "LOAD" && engine::game().imageLoadInPlace) {
        // riu's CImage::Load 0x10028c50: Invalidate before the load and again after one that worked
        const bool rr = gfx::regionDll() != 0;
        if (rr) gfx::Canvas::gfxInvalidate(*img_);
        imageLoadInPlaceRiu(*this, argStr(0));
        if (rr && img_->bitmap()) gfx::Canvas::gfxInvalidate(*img_);
        return {};
    }
#endif
    if (m == "LOAD") {
        // load 0x10001500 -> CMC_Image::load(name, true): the old CImage goes (or loses a use),
        // the new one is put at its priority, registered again (+0x68 / +0x69) with +0x140 set
        load(argStr(0), true);
        return {};
    }
    // clearClipping 0x1000317a: SetClippingRect(0, 0, 0, 0)
    if (m == "CLEARCLIPPING") return clip = {}, Value{};
    if (m == "SETCLIPPING") {
        // setClipping 0x10001c26: one argument takes the bounding box of that graphics object
        // (all zero when there is none), else four integers; used as given (bitmap coordinates)
        gfx::Rect r;
        if (a.size() == 1) {
            if (gfx::Drawable* d = graphicsObject(cont, a[0].toStr())) r = d->boundingBox();
        } else {
            r = {argInt(0), argInt(1), argInt(2), argInt(3)};
        }
        clip = r;
        return {};
    }
    // getPositionX 0x1000777a / getPositionY 0x10005d71: GetPosition() (+0x7c/+0x80)
    if (m == "GETPOSITIONX") return Value::ofInt(x);
    if (m == "GETPOSITIONY") return Value::ofInt(y);
    // getWidth 0x10006c6c / getHeight 0x100052bd: Width() +0x38 / Height() +0x3c
    if (m == "GETWIDTH") return Value::ofInt(w);
    if (m == "GETHEIGHT") return Value::ofInt(h);
    if (m == "ISNEAR") {
        // isNear 0x10004e71: (name, percent) against that object's box, else (x0, y0, x1, y1, percent)
        if (a.size() == 2) {
            gfx::Drawable* d = graphicsObject(cont, a[0].toStr());
            int pc = argInt(1);
            if (!d) {
                // isNear(CGraphicsObject*) 0x10001dd9 calls GetBoundingBox through null
                if (strictMode()) strictCrash("CGraphicsObject::isNear 0x100b90c0");
                return Value::ofBool(false);
            }
            touchFreedGfx(d, "CGraphicsObject::isNear 0x100b90c0 (the other graphic ~CButton 0x100a3130 deleted)");
            return Value::ofBool(isNear(d->boundingBox(), pc));
        }
        gfx::Rect r{argInt(0), argInt(1), argInt(2), argInt(3)};
        int pc = argInt(4);
        // no test of the pixels in the runner (riu 0x10054a70, ric 0x100744d0): an image without them has the box
        // (x, y, x, y), area 0, so 0 / 0 is a NaN, true where isNearNanTrue (riwc, ric, riu, risp), false elsewhere
        return Value::ofBool(isNear(r, pc));
    }
    if (m == "ISINSIDE") {
        // isInside 0x100036a7: x, y, alpha
        int px = argInt(0), py = argInt(1);
        bool al = argBool(2);
        return Value::ofBool(bmp_ ? isInside(px, py, al) : false);
    }
    if (m == "ISAT") {
        // isAt 0x100027b6: x, y, alpha
        int px = argInt(0), py = argInt(1);
        bool al = argBool(2);
        return Value::ofBool(bmp_ ? isAt(px, py, al) : false);
    }
    if (m == "MONITORCOLLISION") {
        // monitorCollision 0x10002e00: CMC_Scene::monitorCollisions(image, alpha, observer), then
        // setMonitorCollisions(true)
        sceneMonitorCollisions(argBool(0));
        // riu 0x10054ce0: no setMonitorCollisions after it
        if (!engine::game().imageMonitorNoFlag) img_->monitorCollisions = true;
        return {};
    }
    if (m == "REMOVEMONITORCOLLISION") {
        // removeMonitorCollision 0x1000605a: removeCollisionsMonitoring 0x10004f7a, then
        // setMonitorCollisions(false)
        removeCollisionsMonitoring();
        // riu 0x10054d40: no setMonitorCollisions after it
        if (!engine::game().imageMonitorNoFlag) img_->monitorCollisions = false;
        return {};
    }
    // case 28 is not in the switch: CMC_Runner::run's default, null
    if (m == "SETSCALEFACTOR") return {};
    if (m == "SETPRIORITY") {
        // setPriority 0x10001cc6: CRefreshScreen::SetPriority only, +0x60 stays
        int p = argInt(0);
        if (en) en->canvas().setPriority(this, p);
        return {};
    }
    if (m == "GETPRIORITY") return Value::ofInt(en ? en->canvas().priority(this) : -1);  // 0x100065f5
    if (m == "GETALPHA" || m == "GETPIXEL") {
        // getAlpha 0x1000292d / getPixel 0x100026f3: 0 unless pos <= arg < pos + size on both
        // axes, then the signed byte (alpha) or word (pixel) at x + Width() * y with the raw
        // arguments; past the data that is foreign memory
        int px = argInt(0), py = argInt(1);
        // riu's getAlpha 0x10054db0 / getPixel 0x10054e40: no box test, the byte at +0x9c (the word at vt 0x20's
        // buffer) + x + Width() * y whatever the position
        const bool noBox = engine::game().imageAlphaNoBox;
        if (!noBox && (!bmp_ || px < x || px >= x + w || py < y || py >= y + h)) return Value::ofInt(0);
        if (!bmp_) {
            if (strictMode()) strictCrash("CMC_Image_Runner::getAlpha 0x10054db0 / getPixel 0x10054e40 (a CImage with no data)");
            return Value::ofInt(0);
        }
        long long i = (long long)w * py + px;
        if (m == "GETPIXEL") {
            if (i < 0 || i >= (long long)bmp_->px.size()) {
                if (strictMode()) strictCrash("CMC_Image_Runner::getPixel 0x10064880");
                return Value::ofInt(0);
            }
            return Value::ofInt((int16_t)bmp_->px[(size_t)i]);
        }
        if (!bmp_->hasAlpha() || i < 0 || i >= (long long)bmp_->alpha.size()) {
            if (strictMode()) strictCrash("CMC_Image_Runner::getAlpha 0x100646c0");
            return Value::ofInt(0);
        }
        return Value::ofInt((int8_t)bmp_->alpha[(size_t)i]);
    }
    if (m == "MERGEALPHA") {
        // mergeAlpha 0x1000541b -> CGraphicsObject::mergeAlpha(point, mask) 0x100bba60
        int px = argInt(0), py = argInt(1);
        gfx::Drawable* mask = graphicsObject(cont, argStr(2));
        // CGraphicsObject::mergeAlpha 0x100bba60 runs only with a mask, on both
        if (mask) touchFreedGfx(this, "CGraphicsObject::mergeAlpha 0x100bba60 (the CImage ~CButton 0x100a3130 deleted)");
        touchFreedGfx(mask, "CGraphicsObject::mergeAlpha 0x100bba60 (the mask ~CButton 0x100a3130 deleted)");
        if (!mask || !bmp_) return {};
        mergeAlpha(this, w, h, [&](size_t& n) -> uint8_t* {
            n = 0;
            if (!bmp_->hasAlpha()) return nullptr;
            formats::Bitmap& b = own();
            n = b.alpha.size();
            return b.alpha.data();
        }, px, py, mask);
        return {};
    }
    if (m == "MERGEALPHA2") {
        // mergeAlpha2 0x10001ded -> CGraphicsObject::mergeAlpha2(point, mask, reset) 0x100bbe80:
        // reset fills this alpha with 0xff; then every non zero alpha byte under the mask's
        // box size takes the mask's byte. the target index is not checked in the dll
        int px = argInt(0), py = argInt(1);
        gfx::Drawable* mask = graphicsObject(cont, argStr(2));
        bool reset = a.size() > 3 ? a[3].toBool() : false;
        if (mask) touchFreedGfx(this, "CGraphicsObject::mergeAlpha2 0x100bbe80 (the CImage ~CButton 0x100a3130 deleted)");
        touchFreedGfx(mask, "CGraphicsObject::mergeAlpha2 0x100bbe80 (the mask ~CButton 0x100a3130 deleted)");
        if (!mask || !bmp_) return {};
        const formats::Bitmap* mb = drawableBitmap(mask);
        if (!bmp_->hasAlpha() || !mb || !mb->hasAlpha()) {
            if (strictMode()) strictCrash("CGraphicsObject::mergeAlpha2 0x100bbe80");
            return {};
        }
        formats::Bitmap& b = own();
        if (reset) std::fill(b.alpha.begin(), b.alpha.end(), 0xff);
        gfx::Rect box = mask->boundingBox();
        for (int r = 0; r < box.y1 - box.y0; r++)
            for (int c = 0; c < box.x1 - box.x0; c++) {
                size_t si = (size_t)mb->w * r + c;
                long long di = (long long)b.w * (py + r) + px + c;
                if (si >= mb->alpha.size() || di < 0 || di >= (long long)b.alpha.size()) {
                    if (strictMode()) strictCrash("CGraphicsObject::mergeAlpha2 0x100bbe80");
                    continue;
                }
                if (b.alpha[(size_t)di] > 0) b.alpha[(size_t)di] = mb->alpha[si];
            }
        return {};
    }
    // invalidate 0x100019f6: Invalidate(), the screen is redrawn every frame here
    if (m == "INVALIDATE") {
        // risp's "invalidate" / riu's CMC_Image_Runner::invalidate 0x10054f90: vt 0x8c / 0x94 of the CImage
        if (gfx::regionDll()) gfx::Canvas::gfxInvalidate(*img_);
        return {};
    }
    // getCenterX 0x10005713 / getCenterY 0x10006875: (GetPosition() + Size()) / 2 per axis
    if (m == "GETCENTERX") return Value::ofInt((x + w) / 2);
    if (m == "GETCENTERY") return Value::ofInt((y + h) / 2);
    if (m == "ISVISIBLE") return Value::ofBool(visible);  // isVisible 0x1000491c: +0x154
    if (m == "LINK") {
        // link 0x100016cc: an IMAGE by name; SetPosition(GetPosition()) (so the anchor is taken
        // off once), its pixel pointer (GetDataPtr) and alpha pointer (+0xb0) become this
        // image's, the size stays
        Object* o = cont ? cont->getObject(argStr(0)) : nullptr;
        auto* other = dynamic_cast<Image*>(o);
        // a found object that is not an IMAGE goes to CMC_Image::getImage 0x10005349 unchecked
        // (0x10064db8) and its fields are read as an image's
        if (o) touchFreedGfx(this, "CMC_Image_Runner::link 0x10064d30 (vt 0xd8 of the CImage ~CButton 0x100a3130 deleted)");
        if (!other && o && strictMode()) strictCrash("CMC_Image_Runner::link 0x10064d30 (not an IMAGE)");
        if (!other) return {};
        touchFreedGfx(other->cimage(), "CMC_Image_Runner::link 0x10064d30 (vt 0x4c of the other CImage, ~CButton 0x100a3130 deleted it)");
        x -= anchorX;
        y -= anchorY;
        if (!other->bmp_ || !bmp_) {
            if (strictMode()) strictCrash("CMC_Image_Runner::link 0x10064d30");
            return {};
        }
        if (other->bmp_->w == w && other->bmp_->h == h) {
            // one buffer for both (+0x44 and +0xb0 are the other's pointers): a write through
            // either is seen by the other, so the other's cache bitmap becomes its own first
            other->own();
            bmp_ = other->bmp_;
            owned_ = true;
            linkSrc_.reset();
        } else {
            // a different size reads the other buffer row by row with this width, and keeps
            // reading it: AlphaChannel 0x10002f36 only stores the pointer (+0xb0 = it), as +0x44
            // is the other's GetDataPtr, so what the other draws later shows here too
            other->own();
            linkSrc_ = other->bmp_;
            linkW_ = w;
            linkH_ = h;
            syncLink();
        }
        // ric's link 0x10074c80 (riwc 0x100798c0): Invalidate() after
        if (gfx::regionDll() == 3) gfx::Canvas::gfxInvalidate(*img_);
        return {};
    }
    if (m == "SETASBUTTON") {
        // setAsButton 0x10001b81: argument 1 into +0x67 (active cursor), +0x66 = 1; argument 0
        // is read and not used
        bool cursor = argBool(1);
        argBool(0);
        activeCursor = cursor;
        asButton = true;
        return {};
    }
    // setOpacity 0x10005e89: SetOpacity(byte) 0x100032dd. getOpacity 0x10001212: +0xf8
    if (m == "SETOPACITY") return opacity = (uint8_t)argInt(0), Value{};
    if (m == "GETOPACITY") return Value::ofInt(opacity);
    if (m == "SAVE") {
        // save 0x100035ee: Save(name, 0) 0x10003350 -> Save(CFile*, 0) 0x100070cc (body 0x100bc120)
        std::string f = argStr(0);
        saveFile(engine::resolveFile(f, cont ? cont->fileDir() : ""), 0);
        return {};
    }
    if (m == "SETANCHOR") {
        // setAnchor 0x1000640b: one argument names a point of the box (exact case), the result
        // is a screen point (position + offset); else two integers; setAnchor(CXPoint) 0x10004296
        int ax = 0, ay = 0;
        if (a.size() == 1) {
            std::string s = a[0].toStr();
            if (s == "CENTER") ax = w / 2 + x, ay = h / 2 + y;
            else if (s == "LEFTUPPER") ax = x, ay = y;
            else if (s == "RIGHTUPPER") ax = w + x, ay = y;
            else if (s == "LEFTLOWER") ax = x, ay = h + y;
            else if (s == "RIGHTLOWER") ax = w + x, ay = h + y;
            else if (engine::game().imageAnchorCornersOnly) {
                // ric 0x10074e40 compares the five names only: any other leaves (0, 0)
            } else if (s == "LEFT") ax = x, ay = h / 2 + y;
            else if (s == "RIGHT") ax = w + x, ay = h / 2 + y;
            else if (s == "TOP") ax = w / 2 + x, ay = y;
            else if (s == "BOTTOM") ax = w / 2 + x, ay = h + y;
        } else {
            ax = argInt(0);
            ay = argInt(1);
        }
        anchorX = ax;
        anchorY = ay;
        return {};
    }
    // flipH 0x1000682f / flipV 0x100045a2 / resetFlip 0x10006c99, each then Invalidate()
    // ric's flipH / flipV / resetFlip 0x100753a0 / 0x100753d0 / 0x10075400 (riwc 0x1007a350 ..): the flip, then Invalidate()
    if (m == "FLIPH" || m == "FLIPV" || m == "RESETFLIPS") {
        if (m == "FLIPH") flipRows();
        else if (m == "FLIPV") flipColumns();
        else resetFlips();
        if (gfx::regionDll() == 3) gfx::Canvas::gfxInvalidate(*img_);
        return {};
    }
    if (m == "DRAWONTO") {
        // drawOnto 0x10005c0e: target->addObject(this, int) 0x10004c50 (the int, argument 1 with
        // two arguments, is not used); every call queues again
        gfx::Drawable* t = graphicsObject(cont, argStr(0));
        if (a.size() == 2) argInt(1);
        // CGraphicsObject::addObject 0x100bc720 on the target, this one its observer
        touchFreedGfx(t, "CGraphicsObject::addObject 0x100bc720 (the target ~CButton 0x100a3130 deleted)");
        if (t) touchFreedGfx(this, "CGraphicsObject::addObject 0x100bc720 (the CImage ~CButton 0x100a3130 deleted)");
        if (auto* ti = dynamic_cast<Image*>(t)) ti->addObject(this);
        return {};
    }
    if (m == "GETSLIDECOMPS") {
        // getSlideComps 0x10002cb6: (dx, dy) turned by +-57.29577951307855 rad and divided by 1.2
        // each round, while the point (x0, y0) + the turned vector is on this image (isAt with
        // alpha); the last vector found goes to the ARRAY as two doubles
        double a0 = argDbl(0), a1 = argDbl(1);
        int ox = argInt(2), oy = argInt(3);
        Object* arr = cont ? cont->getObject(argStr(4)) : nullptr;
        // 0x100658a5 to 0x100658e9: the imported msvcr80's _CIcos and _CIsin, each stored as a double
        const auto sc = [](double v, bool cosine) {
            return msvcr80::fstDouble(cosine ? msvcr80::cosEntry(v, x87::nowMxcsr(), x87::nowCw())
                                             : msvcr80::sinEntry(v, x87::nowMxcsr(), x87::nowCw()));
        };
        const double c1 = sc(57.29577951307855, true), s1 = sc(57.29577951307855, false);
        const double c2 = sc(-57.29577951307855, true), s2 = sc(-57.29577951307855, false);
        double b0 = a0, b1 = a1, t = 0.0;
        auto at = [&](double vx, double vy) { return bmp_ && isAt((int)vx + ox, (int)vy + oy, true); };
        // riwc 0x1007a4d0 (unreachable in riwc: no IMAGE^GETSLIDECOMPS in its scripts): fcos / fsin, a multiply
        // by 0.8333333333333334 and xp's _ftol, through the row (objects/unreached_riwc.cpp)
        if (auto f = engine::game().imageSlideComps) {
            f(a0, a1, ox, oy, [](void* c, int x, int y) {
                auto* self = static_cast<Image*>(c);
                return self->bmp_ && self->isAt(x, y, true);
            }, this);
        } else
        while (true) {
            t += 1.0;
            double nx = (c1 * a0 + s1 * a1) / 1.2, ny = (c1 * a1 - s1 * a0) / 1.2;
            a0 = nx;
            a1 = ny;
            if (!at(a0, a1)) break;
            double mx = (c2 * b0 + s2 * b1) / 1.2, my = (c2 * b1 - s2 * b0) / 1.2;
            b0 = mx;
            b1 = my;
            if (!at(b0, b1)) {
                a0 = b0;
                a1 = b1;
                break;
            }
            if (!(t < 90.0)) break;
        }
        if (auto* ar = dynamic_cast<Array*>(arr)) {
            ar->items.push_back(Value::ofDbl(a0));
            ar->items.push_back(Value::ofDbl(a1));
        } else if (strictMode()) {  // a non-ARRAY object is called through its vtable +0xa4 too
            strictCrash("CMC_Image_Runner::getSlideComps 0x10065790");
        }
        return {};
    }
    if (m == "GETCOLORAT") {
        // getColorAt 0x100050d8: x and y are read, then four new INTEGER "temp" (0) are added
        // to the ARRAY named by argument 2; no colour is looked at
        argInt(0);
        argInt(1);
        Object* arr = cont ? cont->getObject(argStr(2)) : nullptr;
        if (auto* ar = dynamic_cast<Array*>(arr)) {
            for (int i = 0; i < 4; i++) ar->items.push_back(Value::ofInt(0));
        } else if (strictMode()) {  // a non-ARRAY object is called through its vtable +0xa4 too
            strictCrash("CMC_Image_Runner::getColorAt 0x10065bd0");
        }
        return {};
    }
    if (m == "GETCOLORRAT" || m == "GETCOLORGAT" || m == "GETCOLORBAT") {
        // getColorRAt 0x100048bd / GAt 0x10004a2a / BAt 0x10002ddd: x and y read, then a pooled
        // integer from allocInteger 0x10001afa is returned unset (its last value); 0 here
        argInt(0);
        argInt(1);
        return Value::ofInt(0);
    }
    if (m == "REPLACECOLOR") {
        // replaceColor 0x100024aa: argument 0 is never read; rgb 1..3 -> rgb 4..6, packed by the
        // window depth (CRefreshScreen+0x48 == 15 at 0x10065ed0: 555 with every channel masked,
        // else 565 with r unmasked), replace_color 0x10002f09 on every pixel
        int r1 = argInt(1), g1 = argInt(2), b1 = argInt(3), r2 = argInt(4), g2 = argInt(5), b2 = argInt(6);
        uint16_t from, to;
        if (en && en->canvas().bpp == 15) {
            from = (uint16_t)(((((r1 >> 3) & 0x1f) << 5 | ((g1 >> 3) & 0x1f)) << 5) | ((b1 >> 3) & 0x1f));
            to = (uint16_t)(((((r2 >> 3) & 0x1f) << 5 | ((g2 >> 3) & 0x1f)) << 5) | ((b2 >> 3) & 0x1f));
        } else {
            from = (uint16_t)(((((r1 >> 3) << 6) | ((g1 >> 2) & 0x3f)) << 5) | ((b1 >> 3) & 0x1f));
            to = (uint16_t)(((((r2 >> 3) << 6) | ((g2 >> 2) & 0x3f)) << 5) | ((b2 >> 3) & 0x1f));
        }
        if (!bmp_ || bmp_->px.empty()) {
            // no data, or a zero count that the loop instruction takes as 2^32
            if (strictMode()) strictCrash("CGraphicsObject::replace_color 0x100bccd0");
            return {};
        }
        formats::Bitmap& b = own();
        for (uint16_t& p : b.px)
            if (p == from) p = to;
        return {};
    }
    Value r = Object::call(ctx, m, a);
    // CMC_Object::addBehaviour asks verifyBehaviour 0x100624a0
    if (m == "ADDBEHAVIOUR") verifyMouse();
    return r;
}

engine::DllColor Image::gfxGetPixel(int px, int py) const {
    engine::DllColor c((uint8_t)0, (uint8_t)0, (uint8_t)0);
    const int w = bmp_ ? bmp_->w : 0, h = bmp_ ? bmp_->h : 0;
    if (px < 0 || px > w || py < 0 || py > h || comp_ != 0 || !bmp_) return c;
    const long long i = (long long)w * py + px;
    if (i >= (long long)bmp_->px.size()) {
        if (strictMode()) strictCrash("CGraphicsObject::GetPixel 0x100b9280 (past the pixels)");
        return c;
    }
    c.Set((int16_t)bmp_->px[(size_t)i], 7);
    return c;
}

}
