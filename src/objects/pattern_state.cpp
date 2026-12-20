// CMC_Pattern and its CPattern in a save state (engine/state/registry.h).
//
// PATTERN, version 1:
//   i32 +0x54, +0x58 the size, i32 +0x5c, +0x60 the grid, i32 +0x168 the layers, i32 the grid arrays' columns and
//     rows (a binary scene's load makes them anew), i32 +0x7c, +0x80, u8 +0xf8, the buffer +0x44 (a PIXL id),
//     flag +0x154 visible, flag TOCANVAS, i32 PRIORITY
//   per layer u32 n and its list (+0x164) in ADD order: i32 +0x10, +0x14 the cell, str +0x18 the alias, str the
//     graphics object's id (objects/gfx_state.h), str the name it was added under, i32 +0x2c, str +0x30, flag +0x40
// the mouse part (+0x50..+0x53) is INPT's, the place on the canvas GFX's
// last CGraphicsObject's own part (objects/gfx_state.h putDrawable)
#include "engine/state/pixels.h"
#include "objects/gfx_state.h"
#include "objects/object_state.h"
#include "objects/pattern.h"

namespace bloomoo::engine::state {

using objects::PatternObject;

template <>
struct StateIo<PatternObject> {
    static void save(SaveCtx& c, Writer& w, const PatternObject& o) {
        const std::string path = c.pathOf(&o);
        if (PatternObject::redrawDepth()) c.notSerialized("a PATTERN's redraw under way (" + path + ")");
        w.i32(o.width), w.i32(o.height), w.i32(o.gridX), w.i32(o.gridY);
        w.i32(o.layers), w.i32(o.cols), w.i32(o.rows);
        w.i32(o.x), w.i32(o.y);
        w.u8(o.opacity);
        w.u32(putPixels(c, o.gobjData.get()));
        w.flag(o.visible), w.flag(o.toCanvas);
        w.i32(o.priority);
        for (auto& list : o.lists) {
            w.u32((uint32_t)list.size());
            for (auto& e : list) {
                w.i32(e->col), w.i32(e->row);
                w.str(e->alias);
                putGfx(c, w, e->gfx, "a cell of " + path);
                w.str(e->gfxName);
                w.i32(e->info);
                w.str(e->infoStr);
                w.flag(e->locked);
            }
        }
        putDrawable(c, w, o, c.pathOf(&o));
    }

    static void load(LoadCtx& c, Reader& r, PatternObject& o) {
        o.width = r.i32(), o.height = r.i32(), o.gridX = r.i32(), o.gridY = r.i32();
        o.layers = r.i32(), o.cols = r.i32(), o.rows = r.i32();
        o.x = r.i32(), o.y = r.i32();
        o.opacity = r.u8();
        o.gobjData = getPixels(c, r.u32());
        o.visible = r.flag(), o.toCanvas = r.flag();
        o.priority = r.i32();
        if (r.bad || o.layers < 0 || o.layers > (1 << 16)) {
            r.bad = true;
            return;
        }
        // the cells anew (the start adds none: an ADD is a script's call)
        o.lists.clear();
        o.lists.resize((size_t)o.layers);
        LoadCtx* cp = &c;
        for (auto& list : o.lists)
            for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
                auto e = std::make_unique<PatternObject::Entry>();
                PatternObject::Entry* p = e.get();
                e->col = r.i32(), e->row = r.i32();
                e->alias = r.str();
                std::string gfx = r.str();
                e->gfxName = r.str();
                e->info = r.i32();
                e->infoStr = r.str();
                e->locked = r.flag();
                list.push_back(std::move(e));
                later(c, [cp, p, gfx] { p->gfx = drawableOf(*cp, gfx); });
            }
        if (!r.bad) getDrawable(c, r, o);
    }
};

void registerPatternState(Registry& reg) { reg.type<PatternObject>("PATTERN", 1, kObjs); }

}
