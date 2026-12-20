#pragma once
// what CANVAS, VIRTUALGRAPHICSOBJECT, GRBUFFER, PATTERN and SCROLL do to the graphics object a
// script name resolves to: the CGraphicsObject calls (position, visibility, pixels, redraw onto
// another object) over the rewrite's IMAGE / ANIMO / TEXT and the new types
#include "engine/input.h"
#include "formats/image.h"
#include "gfx/canvas.h"
#include "objects/object.h"

namespace bloomoo::engine {
class Engine;
}

namespace bloomoo::objects {

class Container;

// CMC_GrBuffer type id (0x7ea), not in getTypeId's table
constexpr int TGrBuffer = 2026;

// CMC_ObjectsContainer::getGraphicsObject 0x10001785: IMAGE, ANIMO, TEXT, CANVAS, PATTERN and
// VIRTUALGRAPHICSOBJECT (canvasobserver.cpp graphicsObject)
gfx::Drawable* gfxObject(Container* c, const std::string& name);
// CMC_ObjectsContainer::getGraphicsObjectName 0x10003850 (class instances searched inside), "UNKNOWN"
std::string gfxObjectName(Container* c, const gfx::Drawable* d, bool searchParents);

// CGraphicsObject getPosition (vtable 0xd4, 0x10004a89) / setPosition(int, int) (0x58, 0x10005925)
// / Move (0x6c, 0x1000555b); ANIMO overrides them: getPosition 0x10002171 (+0x230 / +0x234, the
// global position), setPosition 0x10001fe6 -> SetGlobalPosition 0x1000631b (anchor subtracted),
// Move 0x10002f68. a TEXT keeps the base getPosition / setPosition (+0x7c / +0x80, the rect left
// alone) and has its own Move (CMultilineText6::Move 0x100c4b40: the rect moved, justified again)
void gfxPosition(const gfx::Drawable* d, int& x, int& y);
void gfxSetPosition(gfx::Drawable* d, int x, int y);
void gfxMove(gfx::Drawable* d, int dx, int dy);
// GetPosition (0xd8, 0x10007527): where it draws; ANIMO's 0x100063c0 adds the frame image and
// its offset
void gfxDrawnPosition(const gfx::Drawable* d, int& x, int& y);
// the +0x154 flag itself (an IMAGE without a file still counts as shown)
bool gfxVisibleFlag(const gfx::Drawable* d);

// a graphics object's own buffer: +0x44 colour, +0xb0 alpha (empty: none), drawn at x, y
struct GfxPixels {
    const formats::Bitmap* bmp = nullptr;
    int x = 0, y = 0;
    uint8_t opacity = 0xff;
};
// false for objects without a buffer of their own (TEXT, PATTERN, VIRTUALGRAPHICSOBJECT)
bool gfxPixels(gfx::Drawable* d, GfxPixels& out);

// CGraphicsObject::redraw 0x10001933 with dst as destiny: a plain copy, __copy_alpha, the
// opacity blend, or copyToCanvas 0x100018c5 when dst has an alpha channel of its own
void blitInto(formats::Bitmap& dst, const GfxPixels& src);
// d->Redraw() with its destiny set to dst (CCanvas::draw / Redraw, CPattern::Redraw)
void redrawInto(formats::Bitmap& dst, gfx::Drawable* d);

// a bitmap borrowed as a gfx::Surface (the colour vector is swapped in and back)
class SurfaceView {
public:
    explicit SurfaceView(formats::Bitmap& b) : b_(b) {
        s.w = b.w;
        s.h = b.h;
        s.px.swap(b.px);
    }
    ~SurfaceView() { s.px.swap(b_.px); }
    SurfaceView(const SurfaceView&) = delete;
    SurfaceView& operator=(const SurfaceView&) = delete;
    gfx::Surface s;

private:
    formats::Bitmap& b_;
};

// CGraphicsObject::crop 0x10003a03: x0 / y0 raised to 0, x1 / y1 raised (not lowered) to the
// width / height, pixels read at width * y + x
formats::Bitmap gfxCrop(const formats::Bitmap& src, const gfx::Rect& r);
// CGraphicsObject::Save(CFile*, compression) 0x100070cc: the 40 byte "PIK" header (width,
// height, bpp 16, colour size, 0, compression, alpha size, x, y), raw colour, raw alpha
std::string gfxSaveImg(const formats::Bitmap& b, int x, int y, int compression);

// CXRect::Common 0x10001fb9 / 0x10004efd: max of the tops, min of the bottoms, all zero when inverted
gfx::Rect rectCommon(const gfx::Rect& a, const gfx::Rect& b);

// CMC_Runner::getParameter 0x1000605f reads the argument vector unchecked: fewer than n
// arguments read garbage in the dll (strict: abort); here the missing ones read 0 / "" / FALSE
void needArgs(const script::Args& a, size_t n);

// CMC_Mouse::getButton 0x10003f44 names: 0 LEFT, 1 MIDDLE, 2 RIGHT, as CMC_Mouse_Runner uses them
const char* mouseButtonName(int button);

// shared by the five types: engine access and the CMC_Object+0x34 behaviour flags
class GfxScriptObject : public Object {
public:
    using Object::Object;

protected:
    engine::Engine* eng() const;
    // +0x34[i]: a handler whose name starts with getBehavioursList()[i] (initializeBehaviours
    // 0x100019ce, addBehaviour 0x1000183e)
    bool behaviourFlag(size_t i) const;
    // a handler starting with prefix
    bool hasHandlerPrefix(const std::string& prefix) const;
};

// the mouse part CMC_Canvas and CMC_Pattern share (onMouseMove 0x10003c5b / 0x100045f2, onClick
// 0x10004714 / 0x100056be, onRelease 0x100055ec / 0x100062df), registered by verifyBehaviour
// 0x10004719 / 0x1000185c once a click, release or focus handler shows up
class GfxButton : public GfxScriptObject, public engine::MouseListener {
public:
    using GfxScriptObject::GfxScriptObject;
    ~GfxButton() override;

    bool onMouseMove(int x, int y) override;
    bool onClick(int button, int x, int y) override;
    bool onRelease(int button, int x, int y) override;

    bool listening = false;  // CMC_Canvas+0x54 / CMC_Pattern+0x50
    bool focused = false;    // +0x55 / +0x51
    bool asButton = true;    // +0x56 / +0x52
    bool cursor = true;      // +0x57 / +0x53

protected:
    // CMC_*::verifyBehaviour (vtable 0x68), called by CMC_Object::addBehaviour 0x1000183e for
    // every handler (initializeBehaviours 0x100019ce and ADDBEHAVIOUR go through it): the first
    // ONCLICK*, ONRELEASE*, ONFOCUSON or ONFOCUSOFF registers the listener, once
    void verifyBehaviours();
    virtual gfx::Drawable* buttonGfx() = 0;
};

}
