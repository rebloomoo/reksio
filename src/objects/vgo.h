#pragma once
// VIRTUALGRAPHICSOBJECT: CMC_VirtualGraphicsObject around a CVirtualGraphicsObject, which shows
// another graphics object (SETSOURCE), optionally through a third one's alpha (SETMASK)
#include "engine/collision.h"
#include "objects/gfxref.h"

namespace bloomoo::objects {

class VirtualGfx : public GfxScriptObject, public gfx::Drawable, public engine::CollisionObserver {
public:
    VirtualGfx(Container* c, const script::CnvElement* e);
    ~VirtualGfx() override;

    std::vector<std::string> signalNames() const override { return {"ONINIT", "ONDONE", "ONSIGNAL"}; }
    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;
    std::unique_ptr<Object> cloneObject() override;

    // FUN_100d3cd0 / FUN_100d3d30 (any object) / FUN_100d3d90 (ANIMO, its current frame)
    void setSource(gfx::Drawable* d, const std::string& name);
    void setMask(gfx::Drawable* d, const std::string& name, bool animo);

    // Drawable
    bool isVisible() const override { return visible; }
    void setVisible(bool v) override { visible = v; }
    gfx::Rect boundingBox() const override { return {x, y, x + w, y + h}; }
    // FUN_100d3920, the CVirtualGraphicsObject redraw
    void draw(gfx::Surface& dst) override;
    void drawAt(gfx::Surface& dst, int px, int py) override;
    // a hidden pass: without a mask the source's redraw state; the masked copy reads only
    void redrawState(int w, int h) override;
    // CGraphicsObject::SetClippingRect 0x10003fd0 (+0x58..+0x64)
    bool setClippingRect(const gfx::Rect& r) override {
        clip = r;
        return true;
    }
    // testHit (vt 0x50): riwc 0x100e8b30 / ric 0x100dffd0 (GameProfile::vgoTestHitRiwcRic), N 0x100d3fb0 / W 0x100d4030
    int testHitOwn(int px, int py, bool ignoreAlpha) const override;
    int gfxWidth() const override;
    int gfxHeight() const override;
    // CMC_VirtualGraphicsObject::onCollision 0x1000150f / onCollisionFinished 0x10001721: empty
    void onCollision(gfx::Drawable*, gfx::Drawable*) override {}
    void onCollisionFinished(gfx::Drawable*, gfx::Drawable*) override {}
    void sceneMonitorCollisions(bool alpha);

    // CMC_VirtualGraphicsObject
    bool toCanvas = false;
    int priority = 0;                  // +0x58
    bool asButton = false;             // +0x5c (ASBUTTON, SETASBUTTON sets it whatever it is told)
    bool cursor = true;                // +0x5d
    // CMC_VirtualGraphicsObject::setAsButton(bool, bool) N 0x10022900 / W 0x10022c50: +0x5c = 1
    // whatever the first argument, +0x5d = the second; getVirtualGraphicsObject N 0x10022890 / W
    // 0x10022be0: +0x54, the CVirtualGraphicsObject (this object here). unreachable in RiKN/RiKwA:
    // each body's only reference is its stub, whose only one is the export table
    void setAsButton(bool, bool cursorOn) {
        asButton = true;
        cursor = cursorOn;
    }
    gfx::Drawable* getVirtualGraphicsObject() { return this; }
    std::string sourceProp, maskProp;  // +0x60 / +0x70 SOURCE and MASK, only stored
    bool monitorCollision = false, monitorCollisionAlpha = false;
    // CVirtualGraphicsObject
    int x = 0, y = 0;                  // +0x7c / +0x80
    int w = 0, h = 0;                  // +0x38 / +0x3c, set by FUN_100d3720
    bool visible = true;               // +0x154
    gfx::Rect clip;                    // +0x58..+0x64
    bool collisions = false;           // setMonitorCollisions
    gfx::Drawable* source = nullptr;   // +0x15c
    std::string sourceName;
    gfx::Drawable* maskObj = nullptr;  // +0x160
    std::string maskName;
    // +0x164: the mask graphics object; an ANIMO mask is the frame it showed at SETMASK
    formats::Bitmap maskFrame;
    int maskFrameX = 0, maskFrameY = 0;
    bool maskIsFrame = false;
    // a clone holds a plain CGraphicsObject copy (CGraphicsObject::clone 0x10007a36): no source,
    // no mask, no buffer
    bool plain = false;
    uint8_t opacity = 0xff;  // +0xf8, SetOpacity's (the redraw 0x100d3920 does not read it)
    // +0x44 / +0xb0: null from CGraphicsObject(window); the redraw draws the source, only the
    // filters reach these (gobjstate.h)
    std::shared_ptr<formats::Bitmap> gobjData;
    // the collision inspector told of a new position (+0x140)
    void positionChanged();

private:
    void resize();  // FUN_100d3720
    // Width / Height (vtable 0xc4 / 0xc8): FUN_100d36e0 / FUN_100d3700 ask the mask
    bool maskSize(int& mw, int& mh);
    gfx::Drawable* live(gfx::Drawable* d, const std::string& name) const;
};

}
