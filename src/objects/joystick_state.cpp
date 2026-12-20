// JOYSTICK in a save state (engine/state/registry.h): what scripts read of it. the device is the machine's (which
// controller opened, how many buttons) and is not stored.
//
// version 1: +0x64 / +0x68 / +0x6c the axes as last told, +0x70 / +0x74 / +0x78 the debounce counters, +0x60 the
// button bytes of the last tick (GETBUTTONSTATE; taken back only by a joystick with as many buttons), PORT as a
// text told apart from the start's. the event queue (+0x7c) is flushed in the pass that filled it
#include "objects/joystick.h"
#include "objects/object_state.h"

namespace bloomoo::engine::state {

template <>
struct StateIo<objects::Joystick> {
    static void save(SaveCtx& c, Writer& w, const objects::Joystick& o) {
        w.i32(o.x), w.i32(o.y), w.i32(o.z), w.i32(o.cx), w.i32(o.cy), w.i32(o.cz);
        w.bytes(o.prev);
        w.str(std::to_string(o.port));
        if (!o.events_.empty()) c.notSerialized("joystick events not yet flushed (" + c.pathOf(&o) + ")");
    }
    static void load(LoadCtx& c, Reader& r, objects::Joystick& o) {
        o.x = r.i32(), o.y = r.i32(), o.z = r.i32(), o.cx = r.i32(), o.cy = r.i32(), o.cz = r.i32();
        std::vector<uint8_t> prev = r.bytes();
        if (prev.size() == o.prev.size()) o.prev = std::move(prev);
        c.sameAsStart("the port of " + c.pathOf(&o), r.str(), std::to_string(o.port));
    }
};

void registerJoystickState(Registry& reg) { reg.type<objects::Joystick>("JOYSTICK", 1, kObjs); }

}
