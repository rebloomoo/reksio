#pragma once
// CANVAS: CMC_Canvas around a CCanvas, an off-screen graphics object that redraws the objects
// ADDed to it (in its own coordinates) over an optional persistent background layer
#include "objects/gfxref.h"

#include <memory>

namespace bloomoo::objects {

class CanvasObject : public GfxButton, public gfx::Drawable {
public:
    CanvasObject(Container* c, const script::CnvElement* e);
    ~CanvasObject() override;

    std::vector<std::string> signalNames() const override;
    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;
    void init() override;
    void done() override;

    // CMC_Canvas::create 0x100031a7 (size, ALPHA, BACKGROUND, priority, keep the IMAGE / TEXT
    // objects out): a fresh CCanvas on the screen, the stored IMAGE / TEXT objects added back
    void create(int w, int h, bool alpha, bool background, int priority, bool noRestore);
    // CCanvas::Redraw 0x10007b7b without the final blit: clear(false), then every shown child
    void recompose();
    // for a save state: how deep a redraw of canvases inside each other is, 0 outside one
    static int redrawDepth();
    // CMC_Canvas::serialize N 0x10049ea0 / W 0x1004a2f0 (vt 0x98; W calls clear through vt 0x128,
    // N 0x124, else the same listing): CMC_Object::serialize; storing: the CCanvas's GetWidth (vt
    // 0xc4) and GetHeight (vt 0xc8), its CRefreshScreen priority, (+0xb0 != 0) the alpha plane,
    // (+0x15c != 0) the background layer. loading reads them back: a new CCanvas(window, size,
    // bpp, alpha, background) at +0x4c (the old one leaked), clear(false), put at that priority.
    // unreachable in RiKN/RiKwA: vt 0x98 runs only from CMC_Scene::serialize under STOREBINARY (no
    // ^STOREBINARY( in either game)
    void archive(XArchive& ar) override;
    bool alphaOn = false;  // the CCanvas was made with ALPHA (+0xb0 set)
    // CMC_Canvas::getCanvas N 0x1001c660 / W 0x1001c9b0: +0x4c, the CCanvas (this object here).
    // unreachable in RiKN/RiKwA: the body's only reference is its stub, whose only one is the
    // export table
    gfx::Drawable* getCanvas() { return this; }
    // CCanvas::getBackground N 0x10049100 / W 0x10049550: +0x15c, the background layer (null
    // without BACKGROUND). unreachable in RiKN/RiKwA: the body's only reference is its stub, whose
    // only one is the export table
    formats::Bitmap* getBackground() const { return bkg.get(); }

    // Drawable: the CCanvas buffer at its position
    bool isVisible() const override { return visible; }
    void setVisible(bool v) override { visible = v; }
    gfx::Rect boundingBox() const override { return {x, y, x + img.w, y + img.h}; }
    void draw(gfx::Surface& dst) override;
    void drawAt(gfx::Surface& dst, int px, int py) override;
    // a hidden pass: the own buffer is still redrawn (CCanvas::Redraw 0x10007b7b), not blitted
    void redrawState(int, int) override { recompose(); }
    bool hasAlpha() const override { return img.hasAlpha(); }
    uint8_t alphaAt(int px, int py) const override;

    // CCanvas
    formats::Bitmap img;                      // +0x44 / +0xb0, cleared on every redraw
    std::unique_ptr<formats::Bitmap> bkg;     // +0x15c, the persistent layer (BACKGROUND=TRUE)
    bool bkgVisible = true;
    int x = 0, y = 0;                         // +0x7c / +0x80
    bool visible = true;                      // +0x154
    uint8_t opacity = 0xff;                   // +0xf8
    // +0x148 / +0x14c, set by SAVE's scale arguments; the redraw's rotozoom path that would use
    // them is not in the rewrite
    float scaleX = 1.0f, scaleY = 1.0f;
    struct Child {
        gfx::Drawable* d;   // nullptr: the background layer
        std::string name;   // checked before use, the object may be gone
        int priority;
    };
    std::vector<Child> children;              // +0x158 CSortedVector
    // CMC_Canvas+0x50: IMAGE and TEXT objects ADDed, re-added by RECREATE, deleted by CAPTURE
    std::vector<std::string> stored;

    // CCanvas::add 0x1000641a / remove 0x10004aed / removeAll 0x1000146f
    void addChild(gfx::Drawable* d, const std::string& name, int priority);
    void removeChild(gfx::Drawable* d);
    void removeAllChildren();
    // CCanvas::clear 0x100038a5
    void clear(bool background);

protected:
    gfx::Drawable* buttonGfx() override { return this; }

private:
    void dropStale();
};

}
