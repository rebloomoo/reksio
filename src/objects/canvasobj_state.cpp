// CMC_Canvas and its CCanvas in a save state (engine/state/registry.h).
//
// CANVAS, version 1:
//   flag the CCanvas has an alpha plane (+0xb0), i32 w, h its size, the buffer +0x44 / +0xb0 (a PIXL id; 0 for a
//     shown canvas on the screen: every redraw clears and draws it anew, the load's own included)
//   flag + the background layer +0x15c (a PIXL id), flag it is drawn, i32 +0x7c, +0x80, flag +0x154 visible, u8
//     +0xf8, f32 +0x148, +0x14c
//   u32 n, then the sorted list +0x158 in its order: str the graphics object's id (objects/gfx_state.h; "" the
//     background layer's entry), str the name it was added under, i32 the priority
//   u32 n, then CMC_Canvas +0x50, the IMAGE and TEXT objects' names in ADD order
// the mouse part (+0x54..+0x57) is INPT's, the place on the screen GFX's
// last CGraphicsObject's own part (objects/gfx_state.h putDrawable)
#include "engine/runtime.h"
#include "engine/state/pixels.h"
#include "objects/canvasobj.h"
#include "objects/gfx_state.h"
#include "objects/object_state.h"

namespace bloomoo::engine::state {

using objects::CanvasObject;

template <>
struct StateIo<CanvasObject> {
    static void save(SaveCtx& c, Writer& w, const CanvasObject& o) {
        const std::string path = c.pathOf(&o);
        if (CanvasObject::redrawDepth()) c.notSerialized("a CANVAS's redraw under way (" + path + ")");
        const bool redrawn = o.visible && c.rt.canvas().contains(&o);
        w.flag(o.alphaOn);
        w.i32(o.img.w), w.i32(o.img.h);
        w.u32(redrawn ? 0 : putPixels(c, &o.img));
        w.flag(o.bkg != nullptr);
        w.u32(putPixels(c, o.bkg.get()));
        w.flag(o.bkgVisible);
        w.i32(o.x), w.i32(o.y);
        w.flag(o.visible);
        w.u8(o.opacity);
        w.f32(o.scaleX), w.f32(o.scaleY);
        w.u32((uint32_t)o.children.size());
        for (auto& k : o.children) {
            putGfx(c, w, k.d, "an object of the canvas " + path);
            w.str(k.name);
            w.i32(k.priority);
        }
        w.u32((uint32_t)o.stored.size());
        for (auto& n : o.stored) w.str(n);
        putDrawable(c, w, o, c.pathOf(&o));
    }

    static void load(LoadCtx& c, Reader& r, CanvasObject& o) {
        o.alphaOn = r.flag();
        int w = r.i32(), h = r.i32();
        auto img = getPixels(c, r.u32());
        if (r.bad || w < 0 || h < 0 || (img && (img->w != w || img->h != h))) {
            r.bad = true;
            return;
        }
        if (img) {
            o.img = *img;
        } else {
            o.img = formats::Bitmap{};
            o.img.w = w, o.img.h = h;
            o.img.px.assign((size_t)w * h, 0);
            if (o.alphaOn) o.img.alpha.assign((size_t)w * h, 0);
        }
        bool hasBkg = r.flag();
        auto bkg = getPixels(c, r.u32());
        o.bkg = hasBkg && bkg ? std::make_unique<formats::Bitmap>(*bkg) : nullptr;
        o.bkgVisible = r.flag();
        o.x = r.i32(), o.y = r.i32();
        o.visible = r.flag();
        o.opacity = r.u8();
        o.scaleX = r.f32(), o.scaleY = r.f32();
        o.children.clear();
        std::vector<std::string> ids;
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
            ids.push_back(r.str());
            std::string name = r.str();
            o.children.push_back({nullptr, name, r.i32()});
        }
        o.stored.clear();
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) o.stored.push_back(r.str());
        CanvasObject* p = &o;
        LoadCtx* cp = &c;
        later(c, [cp, p, ids] {
            for (size_t i = 0; i < ids.size() && i < p->children.size(); i++) p->children[i].d = drawableOf(*cp, ids[i]);
        });
        if (!r.bad) getDrawable(c, r, o);
    }
};

void registerCanvasObjectState(Registry& reg) { reg.type<CanvasObject>("CANVAS", 1, kObjs); }

}
