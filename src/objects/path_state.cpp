// CMC_Path in a save state (engine/state/registry.h).
//
// PATH, version 1: u32 n, then the nodes (+0x48) in order as paths ("" a null node, "!" one deleted since), f64
// +0x50 DENSITY
#include "engine/state/pixels.h"
#include "objects/object_state.h"
#include "objects/path.h"

namespace bloomoo::engine::state {

using objects::Path;

template <>
struct StateIo<Path> {
    static void save(SaveCtx& c, Writer& w, const Path& o) {
        w.u32((uint32_t)o.nodes.size());
        for (auto& n : o.nodes) w.str(n.p && !n.live() ? std::string("!") : pathFor(c, n.p, "a node of " + c.pathOf(&o)));
        w.f64(o.density);
    }
    static void load(LoadCtx& c, Reader& r, Path& o) {
        std::vector<std::string> nodes;
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) nodes.push_back(r.str());
        o.density = r.f64();
        if (r.bad) return;
        // (a node may be an object a later record's load makes)
        Path* p = &o;
        LoadCtx* cp = &c;
        later(c, [cp, p, nodes] {
            p->nodes.clear();
            for (auto& n : nodes) {
                if (n == "!") {
                    // gone: the pointer is only told from null and never alive
                    objects::ObjRef ref;
                    ref.p = StateIo<objects::Object>::gone();
                    p->nodes.push_back(ref);
                } else {
                    p->nodes.emplace_back(cp->object(n));
                }
            }
        });
    }
};

void registerPathState(Registry& reg) { reg.type<Path>("PATH", 1, kObjs); }

}
