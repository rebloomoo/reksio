// the application's own three in a save state (engine/state/registry.h): RANDOM (its draws are the crt's, RAND) and
// SYSTEM (the machine's date and time) have no field a script changes; CNVLOADER keeps the scene of its last LOAD
// (the objects a LOAD made are objects made at run time)
#include "objects/container.h"
#include "objects/misc.h"
#include "objects/object_state.h"
#include "objects/rand.h"
#include "objects/system.h"

namespace bloomoo::engine::state {

template <>
struct StateIo<objects::RandomObj> {
    static void save(SaveCtx&, Writer&, const objects::RandomObj&) {}
    static void load(LoadCtx&, Reader&, objects::RandomObj&) {}
};

template <>
struct StateIo<objects::SystemObj> {
    static void save(SaveCtx&, Writer&, const objects::SystemObj&) {}
    static void load(LoadCtx&, Reader&, objects::SystemObj&) {}
};

template <>
struct StateIo<objects::CnvLoader> {
    // version 1: +0x3c
    static void save(SaveCtx& c, Writer& w, const objects::CnvLoader& o) { w.str(c.pathOf(o.scene_)); }
    static void load(LoadCtx& c, Reader& r, objects::CnvLoader& o) { o.scene_ = dynamic_cast<objects::Container*>(c.object(r.str())); }
};

void registerMiscState(Registry& reg) {
    reg.type<objects::CnvLoader>("CNVLOADER", 1, kObjs);
    reg.type<objects::RandomObj>("RANDOM", 1, kObjs);
    reg.type<objects::SystemObj>("SYSTEM", 1, kObjs);
}

}
