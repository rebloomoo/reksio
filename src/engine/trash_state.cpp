// TRSH of a save state (state/registry.h): CPublicTrash, the window's +0xa8. every behaviour RUNONTIMER started is
// in it, in add order, until the 10 s sweep after it retired; a retired one has left its container and is kept here
// whole (its record, as OBJS keeps one). loaded after the objects
#include "engine/runtime.h"
#include "objects/behaviour_state.h"

namespace bloomoo::engine::state {

using objects::Behaviour;

template <>
struct StateIo<PublicTrash> {
    // version 1: the retired behaviours (container, name, type version, CMC_Object's block, the behaviour's), then
    // the slots: 0 a behaviour of the tree by path, 1 a retired one by index, 2 one that was freed under the trash;
    // each with its setToDelete byte (+0xc)
    static void save(SaveCtx& c, Writer& w, const PublicTrash& t) {
        const TypeIo* io = Registry::get().typeNamed("BEHAVIOUR");
        w.u32((uint32_t)t.owned_.size());
        for (auto& o : t.owned_) {
            auto* b = dynamic_cast<const Behaviour*>(o.get());
            if (!b) {
                c.notSerialized("an object of the public trash that is no behaviour (" + o->name() + ")");
                return;
            }
            Writer base, own;
            StateIo<objects::Object>::save(c, base, *b);
            StateIo<Behaviour>::save(c, own, *b);
            w.str(c.pathOf(b->container()));
            w.str(b->name());
            w.u32(io->version);
            w.bytes(base.b);
            w.bytes(own.b);
        }
        w.u32((uint32_t)t.items_.size());
        for (auto& it : t.items_) {
            size_t k = 0;
            while (k < t.owned_.size() && t.owned_[k].get() != it.o) k++;
            auto path = c.index.paths.find(it.o);
            if (it.alive.expired()) {
                w.u8(2);
            } else if (k < t.owned_.size()) {
                w.u8(1);
                w.u32((uint32_t)k);
            } else if (path != c.index.paths.end()) {
                w.u8(0);
                w.str(path->second);
            } else {
                c.notSerialized("a behaviour of the public trash that is in no container (" + it.o->name() + ")");
                return;
            }
            w.flag(it.toDelete);
        }
    }

    static void load(LoadCtx& c, Reader& r, PublicTrash& t) {
        const Registry& reg = Registry::get();
        const TypeIo* io = reg.typeNamed("BEHAVIOUR");
        t.items_.clear();
        t.owned_.clear();
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
            auto* box = dynamic_cast<objects::Container*>(c.object(r.str()));
            std::string name = r.str();
            uint32_t version = r.u32();
            std::vector<uint8_t> base = r.bytes(), own = r.bytes();
            if (r.bad || !c.ok()) return;
            if (!reg.migrate(Registry::typeKey(io->name), "a retired behaviour (" + name + ")", version, io->version, own, c.why)) return;
            auto b = StateIo<Behaviour>::bare(box, name, own);
            if (!b) {
                r.bad = true;
                return;
            }
            c.made.insert(b.get());
            Reader rb(base), ro(own);
            StateIo<objects::Object>::load(c, rb, *b);
            // (one with lines would have to be parsed with its temp_N in its container: RUNONTIMER's copies have
            // none, and the block's check says so otherwise)
            StateIo<Behaviour>::load(c, ro, *b);
            t.owned_.push_back(std::move(b));
        }
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
            uint8_t kind = r.u8();
            PublicTrash::Item it{};
            if (kind == 0) it.o = c.object(r.str());
            else if (kind == 1) {
                uint32_t k = r.u32();
                if (k >= t.owned_.size()) {
                    r.bad = true;
                    return;
                }
                it.o = t.owned_[k].get();
            } else it.o = StateIo<objects::Object>::gone();
            it.toDelete = r.flag();
            if (auto* b = kind == 2 ? nullptr : dynamic_cast<Behaviour*>(it.o)) it.alive = StateIo<Behaviour>::alive(*b);
            else if (kind != 2) {
                c.why.set(Refusal::GameChanged, "this state has an object in the public trash that is no behaviour now");
                return;
            }
            t.items_.push_back(std::move(it));
        }
    }
};

void registerTrashState(Registry& reg) {
    SectionIo s;
    s.tag = tagOf("TRSH");
    s.version = 1;
    s.save = [](SaveCtx& c, Writer& w) { StateIo<PublicTrash>::save(c, w, c.rt.publicTrash); };
    s.load = [](LoadCtx& c, Reader& r) { StateIo<PublicTrash>::load(c, r, c.rt.publicTrash); };
    reg.section(std::move(s));
}

}
