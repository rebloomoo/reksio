// CMC_VirtualGraphicsObject and its CVirtualGraphicsObject in a save state (engine/state/registry.h).
//
// VIRTUALGRAPHICSOBJECT, version 1:
//   i32 +0x58 PRIORITY, flag +0x5c ASBUTTON, flag +0x5d its cursor, i32 +0x7c, +0x80, i32 +0x38, +0x3c, flag +0x154
//     visible, the clip +0x58..+0x64, flag the collisions are monitored (+0x140), u8 +0xf8
//   str the source's id (+0x15c: objects/gfx_state.h) and the name SETSOURCE got, str the mask's id (+0x160) and
//     its name, flag the mask is an ANIMO's frame, that frame as it was at SETMASK (+0x164, a PIXL id) and where
//     it drew, flag a clone's plain CGraphicsObject, the buffer +0x44 (a PIXL id)
//   the element's TOCANVAS, SOURCE, MASK and the two MONITORCOLLISION flags, told apart from the start's
// the place on the canvas is GFX's, the collision inspector's lists COLL's
// last CGraphicsObject's own part (objects/gfx_state.h putDrawable)
#include "engine/state/pixels.h"
#include "objects/gfx_state.h"
#include "objects/object_state.h"
#include "objects/vgo.h"

namespace bloomoo::engine::state {

using objects::VirtualGfx;

template <>
struct StateIo<VirtualGfx> {
    static std::string element(const VirtualGfx& o) {
        return std::string(o.toCanvas ? "1" : "0") + (o.monitorCollision ? "1" : "0") + (o.monitorCollisionAlpha ? "1" : "0") + " " + o.sourceProp + " " + o.maskProp;
    }
    static void save(SaveCtx& c, Writer& w, const VirtualGfx& o) {
        const std::string path = c.pathOf(&o);
        w.i32(o.priority);
        w.flag(o.asButton), w.flag(o.cursor);
        w.i32(o.x), w.i32(o.y), w.i32(o.w), w.i32(o.h);
        w.flag(o.visible);
        putRect(w, o.clip);
        w.flag(o.collisions);
        w.u8(o.opacity);
        putGfx(c, w, o.source, "the source of " + path);
        w.str(o.sourceName);
        putGfx(c, w, o.maskObj, "the mask of " + path);
        w.str(o.maskName);
        w.flag(o.maskIsFrame);
        w.u32(o.maskIsFrame ? putPixels(c, &o.maskFrame) : 0);
        w.i32(o.maskFrameX), w.i32(o.maskFrameY);
        w.flag(o.plain);
        w.u32(putPixels(c, o.gobjData.get()));
        w.str(element(o));
        putDrawable(c, w, o, c.pathOf(&o));
    }
    static void load(LoadCtx& c, Reader& r, VirtualGfx& o) {
        o.priority = r.i32();
        o.asButton = r.flag(), o.cursor = r.flag();
        o.x = r.i32(), o.y = r.i32(), o.w = r.i32(), o.h = r.i32();
        o.visible = r.flag();
        o.clip = getRect(r);
        o.collisions = r.flag();
        o.opacity = r.u8();
        std::string source = r.str();
        o.sourceName = r.str();
        std::string mask = r.str();
        o.maskName = r.str();
        o.maskIsFrame = r.flag();
        auto frame = getPixels(c, r.u32());
        o.maskFrame = frame ? *frame : formats::Bitmap{};
        o.maskFrameX = r.i32(), o.maskFrameY = r.i32();
        o.plain = r.flag();
        o.gobjData = getPixels(c, r.u32());
        std::string was = r.str();
        if (!c.wasMade(&o)) c.sameAsStart("the element of " + c.pathOf(&o), was, element(o));
        VirtualGfx* p = &o;
        LoadCtx* cp = &c;
        later(c, [cp, p, source, mask] {
            p->source = drawableOf(*cp, source);
            p->maskObj = drawableOf(*cp, mask);
        });
        if (!r.bad) getDrawable(c, r, o);
    }
};

void registerVirtualGfxState(Registry& reg) { reg.type<VirtualGfx>("VIRTUALGRAPHICSOBJECT", 1, kObjs); }

}
