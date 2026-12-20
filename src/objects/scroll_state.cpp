// CMC_Scroll in a save state (engine/state/registry.h).
//
// SCROLL, version 1: the rect +0x48 (VIEWPORT), i32 +0x5c, +0x60 how far it scrolled, u32 n, then the list +0x64
// in ADD order: str the graphics object's id (objects/gfx_state.h), str the name it was added under.
// what a scroll wrote on its objects (shown, position, clip) is in their own blocks
#include "engine/state/pixels.h"
#include "objects/gfx_state.h"
#include "objects/object_state.h"
#include "objects/scroll.h"

namespace bloomoo::engine::state {

using objects::ScrollObject;

template <>
struct StateIo<ScrollObject> {
    static void save(SaveCtx& c, Writer& w, const ScrollObject& o) {
        putRect(w, o.viewport);
        w.i32(o.scrollX), w.i32(o.scrollY);
        w.u32((uint32_t)o.items.size());
        for (auto& it : o.items) {
            putGfx(c, w, it.d, "an object of the scroll " + c.pathOf(&o));
            w.str(it.name);
        }
    }
    static void load(LoadCtx& c, Reader& r, ScrollObject& o) {
        o.viewport = getRect(r);
        o.scrollX = r.i32(), o.scrollY = r.i32();
        o.items.clear();
        std::vector<std::string> ids;
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
            ids.push_back(r.str());
            o.items.push_back({nullptr, r.str()});
        }
        ScrollObject* p = &o;
        LoadCtx* cp = &c;
        later(c, [cp, p, ids] {
            for (size_t i = 0; i < ids.size() && i < p->items.size(); i++) p->items[i].d = drawableOf(*cp, ids[i]);
        });
    }
};

void registerScrollState(Registry& reg) { reg.type<ScrollObject>("SCROLL", 1, kObjs); }

}
