// CMC_GrBuffer in a save state (engine/state/registry.h).
//
// GRBUFFER, version 1:
//   str SOURCE, str DESTINY (told apart from the start's), str the source's id (+0x68) and the destiny's (+0x6c:
//     objects/gfx_state.h; "" once init found none or for the scene's BACKGROUND)
//   u32 n, then the used slots of +0x70 in slot order: i32 the slot (the handle CREATE gave), i32 x, y, the source
//     rect, flag + the backup DRAW took (a PIXL bytes id)
// what a DRAW wrote is in its target's own block (an IMAGE, an ANIMO, a CANVAS) or the background (GFX)
#include "engine/state/pixels.h"
#include "objects/gfx_state.h"
#include "objects/grbuffer.h"
#include "objects/object_state.h"

#include <bit>

namespace bloomoo::engine::state {

using objects::GrBuffer;

template <>
struct StateIo<GrBuffer> {
    static void save(SaveCtx& c, Writer& w, const GrBuffer& o) {
        const std::string path = c.pathOf(&o);
        w.str(o.sourceName), w.str(o.destinyName);
        putGfx(c, w, o.source_, "the source of " + path);
        putGfx(c, w, o.destiny_, "the destiny of " + path);
        uint32_t n = 0;
        for (auto& e : o.entries) n += e.has_value();
        w.u32(n);
        for (size_t i = 0; i < o.entries.size(); i++) {
            if (!o.entries[i]) continue;
            const GrBuffer::Entry& e = *o.entries[i];
            w.i32((int32_t)i);
            w.i32(e.x), w.i32(e.y);
            putRect(w, e.rect);
            w.flag(!e.backup.empty());
            if (e.backup.empty()) {
                w.u32(0);
            } else if (std::endian::native == std::endian::little) {
                w.u32(putBytes(c, e.backup.data(), e.backup.size() * 2));
            } else {
                Writer b;
                for (uint16_t v : e.backup) b.u16(v);
                w.u32(putBytes(c, b.b.data(), b.b.size()));
            }
        }
    }
    static void load(LoadCtx& c, Reader& r, GrBuffer& o) {
        const std::string path = c.pathOf(&o);
        std::string names = r.str();
        names += " " + r.str();
        if (!c.wasMade(&o)) c.sameAsStart("the SOURCE and DESTINY of " + path, names, o.sourceName + " " + o.destinyName);
        std::string source = r.str(), destiny = r.str();
        for (auto& e : o.entries) e.reset();
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
            int32_t slot = r.i32();
            GrBuffer::Entry e;
            e.x = r.i32(), e.y = r.i32();
            e.rect = getRect(r);
            bool has = r.flag();
            uint32_t id = r.u32();
            if (has) {
                std::vector<uint8_t> bytes = getBytes(c, id);
                Reader q(bytes);
                while (q.at + 2 <= q.size) e.backup.push_back(q.u16());
            }
            if (slot < 0 || slot >= (int32_t)o.entries.size()) {
                r.bad = true;
                return;
            }
            o.entries[(size_t)slot] = std::move(e);
        }
        GrBuffer* p = &o;
        LoadCtx* cp = &c;
        later(c, [cp, p, source, destiny] {
            p->source_ = drawableOf(*cp, source);
            p->destiny_ = drawableOf(*cp, destiny);
        });
    }
};

void registerGrBufferState(Registry& reg) { reg.type<GrBuffer>("GRBUFFER", 1, kObjs); }

}
