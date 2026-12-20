// CMC_Timer in a save state (engine/state/registry.h): its own fields. its CXTimer entry (how far it is to the next
// tick) is the timer list's, TIMR
#include "objects/object_state.h"
#include "objects/timer.h"

namespace bloomoo::engine::state {

using objects::Timer;

template <>
struct StateIo<Timer> {
    // version 1: +0x50 enabled, +0x54 ticks, +0x58 TICKS, +0x5c ELAPSE
    static void save(SaveCtx&, Writer& w, const Timer& t) {
        w.flag(t.enabled);
        w.i32(t.ticks);
        w.i32(t.tickLimit);
        w.str(t.elapse);
    }
    static void load(LoadCtx&, Reader& r, Timer& t) {
        t.enabled = r.flag();
        t.ticks = r.i32();
        t.tickLimit = r.i32();
        t.elapse = r.str();
    }
};

void registerTimerObjectState(Registry& reg) { reg.type<Timer>("TIMER", 1, kObjs); }

}
