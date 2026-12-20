// the CAnimationManager in a save state (engine/state/registry.h).
//
// ANIM, version 1:
//   u32 n, then the manager's entries in list order (the order they step in): str the playable's id
//     (objects/gfx_state.h; a sequence's group by its node's name, objects/sequence_state.h), u32 +0xc the tick of
//     its last step
// the list is put into the saved order whoever made its entries. a group's entry is its SEQUENCE's to fill (due,
// tick): one the start made is kept as that part left it. the animations' observer lists are put in order here
// too, once every owner (the objects, the unit, the sound players) has added its own again.
#include "engine/runtime.h"
#include "objects/gfx_state.h"
#include "objects/sequence_state.h"

namespace bloomoo::engine::state {

template <>
struct StateIo<AnimationManager> {
    static void save(SaveCtx& c, Writer& w) {
        AnimationManager& m = c.rt.anims();
        // (dead_ and passes_ are empty and 0 at the end of a pass)
        if (m.passes_) c.why.set(Refusal::Busy, "the animations are stepping");
        w.u32((uint32_t)m.list_.size());
        for (size_t i = 0; i < m.list_.size(); i++) {
            std::string id = seqPlayableName(c, m.list_[i]->playable);
            if (id.empty()) id = playableId(c, m.list_[i]->playable);
            if (id == "?") c.notSerialized("an animation of the CAnimationManager that is not in the scene tree (" + describe(m.list_[i]->playable) + ", entry " + std::to_string(i) + ")");
            w.str(id);
            w.u32(m.list_[i]->tick);
        }
    }

    static void load(LoadCtx& c, Reader& r) {
        AnimationManager& m = c.rt.anims();
        arrangeObservers(c);
        std::vector<AnimationManager::Entry*> old = m.list_, list;
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
            std::string id = r.str();
            uint32_t tick = r.u32();
            const bool group = id.rfind("Q:", 0) == 0;
            Playable* p = group ? seqPlayableNamed(c, id) : playableOf(c, id);
            if (!p) continue;
            // the entry the start made for it, or a new one
            auto it = std::find_if(old.begin(), old.end(), [p](auto* e) { return e && e->playable == p; });
            AnimationManager::Entry* e = it == old.end() ? new AnimationManager::Entry{p} : *it;
            if (it != old.end()) *it = nullptr;
            else if (group) c.notSerialized("a sequence's group in the animation manager that the start does not put there (" + id + ")");
            if (!group) e->tick = tick, e->due = false;
            list.push_back(e);
        }
        if (r.bad || c.why) {
            for (auto* e : list)
                if (std::find(m.list_.begin(), m.list_.end(), e) == m.list_.end()) delete e;
            return;
        }
        for (auto* e : old) delete e;
        m.list_ = std::move(list);
    }
};

void registerAnimState(Registry& reg) {
    SectionIo s;
    s.tag = tagOf("ANIM");
    s.version = 1;
    s.save = StateIo<AnimationManager>::save;
    s.load = StateIo<AnimationManager>::load;
    reg.section(std::move(s));
}

}
