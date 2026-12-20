// CMC_StaticFilter in a save state (engine/state/registry.h). (the CANVAS_OBSERVER's part is dialog_state.cpp's: a
// second StateIo<CanvasObserver> here was one class defined twice, and each build's linker took its own: w4 web)
//
// STATICFILTER, version 1:
//   str ACTION (told apart from the start's: the kind is made of it), then what SETPROPERTY writes: ONEATTIME,
//     CANUNDO, CURRENTFRAME, ANGLE (+0x10), SMOOTH (+0x18), the channels, the blur size, the scale factors, BYCENTER,
//     the scale's SMOOTH, the jitter, the waves' amplitude, density and offset
//   u32 n, then the records in LINK order: str the graphics object's id (objects/gfx_state.h), str the object's
//     path, flag e +8 the backups exist, the done bytes (e +0x18), i32 e +0x1c the current image, i32 e +0x28, the
//     settings its last run had; u32 m + per image of an animation the kept state (a PIXL id: the same id as the
//     animation's own buffer when it is that one, flag + x, y, w, h); an IMAGE's kept pixels (a PIXL id), owned,
//     position; another graphics object's kept buffer (a PIXL id), the same-buffer flag, size and position
// a record of an animation observes its frame changes: that observer is added again here and named
// "S:PATH:I" for the animation's list (the record I of the filter PATH)
#include "engine/runtime.h"
#include "engine/state/pixels.h"
#include "objects/canvasobserver.h"
#include "objects/gfx_state.h"
#include "objects/misc.h"
#include "objects/object_state.h"

namespace bloomoo::engine::state {

using objects::Animo;
using objects::StaticFilter;

template <>
struct StateIo<StaticFilter> {
    static void putGeometry(Writer& w, const StaticFilter::Geometry& g) {
        w.f64(g.angle), w.i32(g.smooth), w.f64(g.factorX), w.f64(g.factorY), w.flag(g.byCenter), w.i32(g.scaleSmooth);
    }
    static StaticFilter::Geometry getGeometry(Reader& r) {
        StaticFilter::Geometry g;
        g.angle = r.f64(), g.smooth = r.i32(), g.factorX = r.f64(), g.factorY = r.f64(), g.byCenter = r.flag(), g.scaleSmooth = r.i32();
        return g;
    }

    static void save(SaveCtx& c, Writer& w, const StaticFilter& o) {
        const std::string path = c.pathOf(&o);
        w.str(o.action);
        w.flag(o.oneAtTime), w.flag(o.canUndo), w.flag(o.currentFrame);
        putGeometry(w, o.geometry());
        w.str(o.channels);
        w.i32(o.blurSize), w.i32(o.maxJitter), w.i32(o.amplitude);
        w.f64(o.density);
        w.i32(o.offset);
        w.u32((uint32_t)o.records_.size());
        for (auto& r : o.records_) {
            putGfx(c, w, r->gfx, "a record of " + path);
            w.str(c.pathOf(r->obj));
            w.flag(r->backups);
            w.bytes(r->done);
            w.i32(r->cur), w.i32(r->x28);
            putGeometry(w, r->ran);
            w.u32((uint32_t)r->saved.size());
            for (auto& st : r->saved) {
                w.u32(putPixels(c, st.bmp.get()));
                w.flag(st.geo);
                w.i32(st.x), w.i32(st.y), w.i32(st.w), w.i32(st.h);
            }
            w.u32(putPixels(c, r->imgBmp.get()));
            w.flag(r->imgOwned);
            w.i32(r->imgX), w.i32(r->imgY);
            w.u32(putPixels(c, r->gobjBmp.get()));
            w.flag(r->gobjSame);
            w.i32(r->gobjW), w.i32(r->gobjH), w.i32(r->gobjX), w.i32(r->gobjY);
        }
    }

    static void load(LoadCtx& c, Reader& r, StaticFilter& o) {
        const std::string path = c.pathOf(&o);
        c.sameAsStart("the ACTION of " + path, r.str(), o.action);
        o.oneAtTime = r.flag(), o.canUndo = r.flag(), o.currentFrame = r.flag();
        StaticFilter::Geometry g = getGeometry(r);
        o.angle = g.angle, o.smooth = g.smooth, o.factorX = g.factorX, o.factorY = g.factorY, o.byCenter = g.byCenter, o.scaleSmooth = g.scaleSmooth;
        o.channels = r.str();
        o.blurSize = r.i32(), o.maxJitter = r.i32(), o.amplitude = r.i32();
        o.density = r.f64();
        o.offset = r.i32();
        // the records anew (the start links nothing: a LINK is a script's call)
        o.records_.clear();
        StaticFilter* self = &o;
        LoadCtx* cp = &c;
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
            auto rec = std::make_unique<StaticFilter::Record>();
            StaticFilter::Record* p = rec.get();
            std::string gfx = r.str(), obj = r.str();
            rec->backups = r.flag();
            rec->done = r.bytes();
            rec->cur = r.i32(), rec->x28 = r.i32();
            rec->ran = getGeometry(r);
            for (uint32_t k = 0, m = r.u32(); k < m && !r.bad; k++) {
                Animo::ImageState st;
                st.bmp = getPixels(c, r.u32());
                st.geo = r.flag();
                st.x = r.i32(), st.y = r.i32(), st.w = r.i32(), st.h = r.i32();
                rec->saved.push_back(std::move(st));
            }
            rec->imgBmp = getPixels(c, r.u32());
            rec->imgOwned = r.flag();
            rec->imgX = r.i32(), rec->imgY = r.i32();
            rec->gobjBmp = getPixels(c, r.u32());
            rec->gobjSame = r.flag();
            rec->gobjW = r.i32(), rec->gobjH = r.i32(), rec->gobjX = r.i32(), rec->gobjY = r.i32();
            o.records_.push_back(std::move(rec));
            // its graphics object may be a player a later record makes; an animation's gets its frame observer
            // again, as link gave it (the animation's part puts its list in the saved order)
            later(c, [self, cp, p, gfx, obj] {
                p->gfx = drawableOf(*cp, gfx);
                p->obj = cp->object(obj);
                if (auto* an = dynamic_cast<Animo*>(p->gfx); an && p->obj && p->obj->type() == objects::TAnimo) self->observe(p, an);
            });
        }
    }

    // a record as the key of its animation's observer list
    static std::string recordName(Ctx& c, const void* key) {
        for (auto& [path, o] : c.index.list)
            if (auto* f = dynamic_cast<StaticFilter*>(o))
                for (size_t i = 0; i < f->records_.size(); i++)
                    if (f->records_[i].get() == key) return "S:" + path + ":" + std::to_string(i);
        return {};
    }
};

void registerStaticFilterState(Registry& reg) {
    reg.type<StaticFilter>("STATICFILTER", 1, kObjs);
    observerNames(StateIo<StaticFilter>::recordName);
}

}
