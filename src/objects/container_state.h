#pragma once
// CMC_ObjectsContainer's orders in a save state (engine/state/objectset.h): the object vector, the name table and
// the riu / risp slot table are the history of what was added and removed, so they are stored as they are
#include "engine/state/registry.h"
#include "objects/container.h"

namespace bloomoo::engine::state {

template <>
struct StateIo<objects::Container> {
    // +0x4c as paths in order, +0x54 (bucket count, load factor, count, each used bucket's chain of (key, path),
    // the element vector), the slot table (every used slot: index, key, path)
    static void save(SaveCtx& c, Writer& w, const objects::Container& box);
    // over a container that holds the saved objects (in any order, with any table): the saved orders. the lookup
    // map is the table's chains again. who owns what stays
    static void load(LoadCtx& c, Reader& r, objects::Container& box);
    // the container an object says it is in (+0x3c): a class method's behaviour is listed in one and runs in another
    static void setContainer(objects::Object& o, objects::Container* box) { o.setContainer(box); }
};

}
