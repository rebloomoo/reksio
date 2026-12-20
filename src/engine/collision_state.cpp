// COLL of a save state (state/registry.h): the CCollisionInspector's three lists, each in its own order.
//
// version 1: the monitored objects (+0x10, add order: the order of the signals): the graphic as a name
// (objects/gfx_state.h; none once freed), +8 the alpha choice, +0xc the flags (1: queued), +0x14 active, the
// "deleted while listed" mark, riu's +5, and +0x10 the graphics it touches now, in contact order; the notifiers
// (+0x14, add order) as object paths, a deleted one as its mark; the queue of what moved since the last tick
// (+0x18, move order: a move from a mouse or key handler waits here over the pass end) as places in the first list.
// MONITORCOLLISION comes from ONINIT as a rule, which a load does not run: the lists are made from the state, not
// compared with the start's.
#include "engine/collision.h"
#include "engine/runtime.h"
#include "engine/state/registry.h"
#include "objects/gfx_state.h"
#include "objects/object.h"

namespace bloomoo::engine::state {

template <>
struct StateIo<CollisionInspector> {
    using Monitored = CollisionInspector::Monitored;

    static void save(SaveCtx& c, Writer& w, const CollisionInspector& ci) {
        if (ci.ticking_ || ci.moveDepth || !ci.removedDuringMove.empty()) c.notSerialized("a collision check under way (CCollisionInspector)");
        w.u32((uint32_t)ci.monitored_.size());
        for (auto& m : ci.monitored_) {
            w.flag(m->freed);
            putGfx(c, w, m->freed ? nullptr : m->gfx, "a monitored object of the CCollisionInspector");
            w.flag(m->alpha);
            w.u32(m->flags);
            w.flag(m->active), w.flag(m->colliding);
            w.u32((uint32_t)m->with.size());
            for (const gfx::Drawable* d : m->with) putGfx(c, w, d, "a contact of the CCollisionInspector");
        }
        w.u32((uint32_t)ci.notifiers_.size());
        for (auto& n : ci.notifiers_) {
            w.flag(n.freed);
            std::string path;
            if (!n.freed) {
                for (auto& [p, o] : c.index.list)
                    if (dynamic_cast<CollisionObserver*>(o) == n.o) path = p;
                if (path.empty()) c.notSerialized("a collision observer that is no object of the tree");
            }
            w.str(path);
        }
        w.u32((uint32_t)ci.dirty_.size());
        for (const Monitored* m : ci.dirty_) {
            uint32_t at = 0;
            while (at < ci.monitored_.size() && ci.monitored_[at].get() != m) at++;
            if (at == ci.monitored_.size()) c.notSerialized("a queued collision entry that left the monitored list");
            w.u32(at);
        }
    }

    static void load(LoadCtx& c, Reader& r, CollisionInspector& ci) {
        std::vector<std::unique_ptr<Monitored>> monitored;
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
            auto m = std::make_unique<Monitored>();
            m->freed = r.flag();
            m->gfx = getGfx(c, r);
            m->alpha = r.flag();
            m->flags = r.u32();
            m->active = r.flag(), m->colliding = r.flag();
            for (uint32_t k = 0, nk = r.u32(); k < nk && !r.bad; k++) m->with.push_back(getGfx(c, r));
            monitored.push_back(std::move(m));
        }
        std::vector<CollisionInspector::Notifier> notifiers;
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
            bool freed = r.flag();
            std::string path = r.str();
            auto* o = freed ? nullptr : dynamic_cast<CollisionObserver*>(c.object(path));
            if (!freed && !o && !r.bad) c.why.set(Refusal::GameChanged, "this state has " + path + " as a collision observer, which it no longer is");
            notifiers.push_back({o, freed});
        }
        std::vector<Monitored*> dirty;
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
            uint32_t at = r.u32();
            if (at >= monitored.size()) r.bad = true;
            else dirty.push_back(monitored[at].get());
        }
        if (r.bad || c.why) return;
        ci.dirty_ = std::move(dirty);
        ci.monitored_ = std::move(monitored);
        ci.notifiers_ = std::move(notifiers);
    }
};

void registerCollisionState(Registry& reg) {
    SectionIo s;
    s.tag = tagOf("COLL");
    s.save = [](SaveCtx& c, Writer& w) { StateIo<CollisionInspector>::save(c, w, c.rt.collisions()); };
    s.load = [](LoadCtx& c, Reader& r) { StateIo<CollisionInspector>::load(c, r, c.rt.collisions()); };
    reg.section(std::move(s));
}

}
