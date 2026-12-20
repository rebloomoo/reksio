// CMC_Fifo / CMC_Lifo in a save state (engine/state/registry.h)
#include "objects/object_state.h"
#include "objects/queue.h"

namespace bloomoo::engine::state {

using objects::Queue;

template <>
struct StateIo<Queue> {
    // version 1: which end pop takes (told from the start's), +0x48 the elements in push order as Values, a null
    // one (a pushed object) with type 0
    static void save(SaveCtx& c, Writer& w, const Queue& o) {
        w.flag(o.lifoPop);
        w.u32((uint32_t)o.items.size());
        for (auto& v : o.items) putValue(c, w, v);
    }
    static void load(LoadCtx& c, Reader& r, Queue& o) {
        bool lifoPop = r.flag();
        std::deque<script::Value> items;
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) items.push_back(getValue(c, r));
        if (r.bad) return;
        if (lifoPop != o.lifoPop) {
            c.why.set(Refusal::GameChanged, "this state has " + c.pathOf(&o) + " as the other kind of queue than the game");
            return;
        }
        o.items = std::move(items);
    }
};

void registerQueueState(Registry& reg) { reg.type<Queue>("QUEUE", 1, kObjs); }

}
