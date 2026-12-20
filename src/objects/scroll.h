#pragma once
// SCROLL: CMC_Scroll, a viewport rect over a list of graphics objects; scrolling moves the
// objects, those outside the viewport are hidden and the rest clipped to it
#include "objects/gfxref.h"

#include <map>

namespace bloomoo::objects {

class ScrollObject : public GfxScriptObject {
public:
    ScrollObject(Container* c, const script::CnvElement* e);

    // ONTOP / ONBOTTOM / ONLEFT / ONRIGHT are listed but nothing in the dll fires them
    std::vector<std::string> signalNames() const override {
        return {"ONINIT", "ONDONE", "ONSIGNAL", "ONTOP", "ONBOTTOM", "ONLEFT", "ONRIGHT"};
    }
    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;

    // CMC_Scroll::add 0x10006596 / remove 0x10007932 / invalidate 0x1000167c / move 0x1000600f
    void add(gfx::Drawable* d, const std::string& name);
    void remove(gfx::Drawable* d);
    void invalidate();
    void move(int dx, int dy);
    // CMC_Scroll::moveViewport N 0x100883b0 / W 0x10088840: CXRect::operator+=(dx, dy) on +0x48,
    // then invalidate. the runner's MOVEVIEWPORT N 0x100886a0 does the same inline (and then
    // CWindow::Invalidate), so it calls this here. the body itself is unreachable in RiKN/RiKwA:
    // its only reference is its stub 0x1000709f, whose only one is the export table
    void moveViewport(int dx, int dy);
    // scrollUp 0x10002658 / scrollDown 0x10004165 / scrollLeft 0x10002dfb / scrollRight 0x10007315
    void scroll(int dx, int dy);
    // CMC_Scroll::serialize N 0x10087820 / W 0x10087cb0 (vt 0x98, the same listing):
    // CMC_Object::serialize, then << / >> the CXRect +0x48 (VIEWPORT), nothing redone.
    // unreachable in RiKN/RiKwA: vt 0x98 runs only from CMC_Scene::serialize under STOREBINARY (no
    // ^STOREBINARY( in either game)
    void archive(XArchive& ar) override;

    gfx::Rect viewport;            // +0x48 (VIEWPORT)
    int scrollX = 0, scrollY = 0;  // +0x5c / +0x60
    struct Item {
        gfx::Drawable* d;
        std::string name;
    };
    std::vector<Item> items;       // +0x64
    // the per object SetClippingRect goes to the object (Drawable::setClippingRect)

private:
    void fit(gfx::Drawable* d);  // the hide / clip-and-show step of invalidate and the scrolls
    void dropStale();
};

}
