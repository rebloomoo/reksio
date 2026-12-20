// CMC_Filter and its CGraphDynamicFilterIfc in a save state (engine/state/registry.h).
//
// FILTER, version 1:
//   str ACTION (told apart from the start's: the kind is made of it), flag +0x4c is set
//   the settings (+8): ONEATTIME, SPEED, START, END, the path's SPEED, PATHDEF, LOOPED, FACTOR, AMPLITUDE, DENSITY
//   u32 n, then the records in LINK order: str the graphics object's id (objects/gfx_state.h), str the object's
//     path, flag +0x1c running, i32 e +4 the step; Fade: f64 e +8, flag +0x10 and whether it was ever written;
//     Path: i32 e +8, +0xc, f64 +0x10, +0x18, i32 +0x20; Water: f64 e +0x10, then the sin table, the cos table and
//     the pixels at link (PIXL bytes ids; 0 for an empty one); Waving: i32 e +8, flag + the kept pixels and flag +
//     the kept alpha of an IMAGE (PIXL bytes ids), and for another graphics object flag set, i32 the frame, the
//     buffer held (a PIXL id: the object's own buffer has the same one)
// the 1 ms timer entry of the CGraphDynamicFilterIfc is the start's; TIMR finds it as "F:PATH"
#include "engine/runtime.h"
#include "engine/state/pixels.h"
#include "engine/timers_state.h"
#include "objects/filter.h"
#include "objects/gfx_state.h"
#include "objects/object_state.h"

#include <bit>

namespace bloomoo::engine::state {

using objects::DynamicFilter;
using objects::Filter;

template <>
struct StateIo<DynamicFilter> {
    // a vector of numbers as bytes, little endian
    template <class T>
    static uint32_t putVector(SaveCtx& c, const std::vector<T>& v) {
        if (v.empty()) return 0;
        if (std::endian::native == std::endian::little) return putBytes(c, v.data(), v.size() * sizeof(T));
        std::vector<uint8_t> b;
        for (const T& x : v)
            for (size_t i = 0; i < sizeof(T); i++) b.push_back(((const uint8_t*)&x)[sizeof(T) - 1 - i]);
        return putBytes(c, b.data(), b.size());
    }
    template <class T>
    static std::vector<T> getVector(LoadCtx& c, uint32_t id) {
        std::vector<T> v;
        if (!id) return v;
        std::vector<uint8_t> b = getBytes(c, id);
        v.resize(b.size() / sizeof(T));
        for (size_t k = 0; k < v.size(); k++)
            for (size_t i = 0; i < sizeof(T); i++)
                ((uint8_t*)&v[k])[std::endian::native == std::endian::little ? i : sizeof(T) - 1 - i] = b[k * sizeof(T) + i];
        return v;
    }

    static void save(SaveCtx& c, Writer& w, const DynamicFilter& f, const std::string& path) {
        const auto& s = f.settings;
        w.flag(s.oneAtTime);
        w.f64(s.speed), w.f64(s.start), w.f64(s.end);
        w.i32(s.pathSpeed), w.str(s.pathDef), w.flag(s.looped);
        w.f64(s.factor);
        w.i32(s.amplitude), w.f64(s.density);
        w.u32((uint32_t)f.records_.size());
        for (auto& r : f.records_) {
            putGfx(c, w, r->gfx, "a record of " + path);
            w.str(r->obj && !objects::Object::alive(r->obj, r->objUid) ? std::string("!") : pathFor(c, r->obj, "a record of " + path));
            w.flag(r->running);
            w.i32(r->step);
            w.f64(r->value), w.flag(r->dir), w.flag(r->dirWritten);
            w.i32(r->px), w.i32(r->py), w.f64(r->fx), w.f64(r->fy), w.i32(r->seg);
            w.f64(r->waterFactor);
            w.u32(putVector(c, r->wsin)), w.u32(putVector(c, r->wcos)), w.u32(putVector(c, r->orig));
            w.i32(r->counter);
            w.flag(r->savedPx.has_value());
            w.u32(r->savedPx ? putVector(c, *r->savedPx) : 0);
            w.flag(r->savedAlpha.has_value());
            w.u32(r->savedAlpha ? putVector(c, *r->savedAlpha) : 0);
            w.flag(r->kept.set);
            w.i32(r->kept.frame);
            w.u32(putPixels(c, r->kept.bmp.get()));
        }
        for (auto& n : f.notifiers_)
            if (n.dangling) c.notSerialized("a FILTER's filter whose CMC_Filter is gone (" + path + ")");
    }

    static void load(LoadCtx& c, Reader& r, DynamicFilter& f) {
        auto& s = f.settings;
        s.oneAtTime = r.flag();
        s.speed = r.f64(), s.start = r.f64(), s.end = r.f64();
        s.pathSpeed = r.i32(), s.pathDef = r.str(), s.looped = r.flag();
        s.factor = r.f64();
        s.amplitude = r.i32(), s.density = r.f64();
        // the records anew (the start links nothing: a LINK is a script's call)
        f.records_.clear();
        LoadCtx* cp = &c;
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
            auto rec = std::make_unique<DynamicFilter::Record>();
            DynamicFilter::Record* p = rec.get();
            std::string gfx = r.str(), obj = r.str();
            p->running = r.flag();
            p->step = r.i32();
            p->value = r.f64(), p->dir = r.flag(), p->dirWritten = r.flag();
            p->px = r.i32(), p->py = r.i32(), p->fx = r.f64(), p->fy = r.f64(), p->seg = r.i32();
            p->waterFactor = r.f64();
            uint32_t wsin = r.u32(), wcos = r.u32(), orig = r.u32();
            p->wsin = getVector<float>(c, wsin), p->wcos = getVector<float>(c, wcos), p->orig = getVector<uint16_t>(c, orig);
            p->counter = r.i32();
            bool hasPx = r.flag();
            uint32_t px = r.u32();
            if (hasPx) p->savedPx = getVector<uint16_t>(c, px);
            bool hasAlpha = r.flag();
            uint32_t alpha = r.u32();
            if (hasAlpha) p->savedAlpha = getVector<uint8_t>(c, alpha);
            p->kept.set = r.flag();
            p->kept.frame = r.i32();
            p->kept.bmp = getPixels(c, r.u32());
            f.records_.push_back(std::move(rec));
            // its graphics object may be a player a later record makes
            later(c, [cp, p, gfx, obj] {
                p->gfx = drawableOf(*cp, gfx);
                p->obj = obj == "!" ? StateIo<objects::Object>::gone() : cp->object(obj);
                p->objUid = p->obj && obj != "!" ? p->obj->uid() : 0;
                p->owner = dynamic_cast<objects::Object*>(p->gfx);
                p->ownerUid = p->owner ? p->owner->uid() : 0;
            });
        }
    }
};

template <>
struct StateIo<Filter> {
    static void save(SaveCtx& c, Writer& w, const Filter& o) {
        const std::string path = c.pathOf(&o);
        w.str(o.action);
        w.flag(o.filter_ != nullptr);
        if (o.filter_) StateIo<DynamicFilter>::save(c, w, *o.filter_, path);
        if (size_t n = objects::leakedFilterCount()) c.notSerialized("filters a binary scene's load replaced, still ticking (" + std::to_string(n) + ")");
    }
    static void load(LoadCtx& c, Reader& r, Filter& o) {
        const std::string path = c.pathOf(&o);
        std::string action = r.str();
        bool has = r.flag();
        // (an object the load made, a clone, is made of the same element)
        c.sameAsStart("the ACTION of " + path, action + (has ? " 1" : " 0"), o.action + (o.filter_ ? " 1" : " 0"));
        if (!c.ok() || !has || !o.filter_) return;
        StateIo<DynamicFilter>::load(c, r, *o.filter_);
    }
    // a filter's timer entry, by its FILTER
    static std::string timerName(Ctx& c, const void* id) {
        for (auto& [path, o] : c.index.list)
            if (auto* f = dynamic_cast<Filter*>(o); f && f->filter_ == id) return "F:" + path;
        return {};
    }
};

void registerFilterState(Registry& reg) {
    reg.type<Filter>("FILTER", 1, kObjs);
    timerOwnerNames(StateIo<Filter>::timerName);
}

}
