// CMC_Vector in a save state (engine/state/registry.h)
#include "objects/object_state.h"
#include "objects/vector.h"

namespace bloomoo::engine::state {

using objects::Vector;

template <>
struct StateIo<Vector> {
    // version 1: +0x48 the count, +0x4c the doubles as their bits
    static void save(SaveCtx&, Writer& w, const Vector& o) {
        w.u32((uint32_t)o.v.size());
        for (double d : o.v) w.f64(d);
    }
    static void load(LoadCtx&, Reader& r, Vector& o) {
        std::vector<double> v;
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) v.push_back(r.f64());
        if (!r.bad) o.v = std::move(v);
    }
};

void registerVectorState(Registry& reg) { reg.type<Vector>("VECTOR", 1, kVars); }

}
