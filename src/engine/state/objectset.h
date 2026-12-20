#pragma once
// the object set of a save state (g1b object model). the start makes the
// cnv's objects; the OSET section, loaded before any object's fields, brings the tree to the saved one: what scripts
// made is made again in the saved order (clones, class instances, CNVLOADER files and, for everything else, the
// type's maker), what scripts removed is removed (the type's remover, else dropObject), each object's own makings
// are put right (the type's shaper), and every container's vector, name table and riu / risp slot table get the
// saved order. this header is what a type's maker, remover and shaper use
#include "engine/state/registry.h"
#include "objects/container.h"

namespace bloomoo::engine::state {

// where the object of a path belongs
struct Place {
    objects::Container* box = nullptr;  // the container the path's parent is; null when that one is not there
    std::string name;                   // the object's own name (a "#2" left out)
};
Place placeOf(LoadCtx& c, const std::string& path);

// the default remover: the object out of every container of the tree that lists it, destroyed by its owner's
// unique_ptr (no done, no signal). a type whose objects are listed elsewhere too (and whose destructor does not
// take them out) registers its own remover and calls this last
bool dropObject(LoadCtx& c, objects::Object& o);

// a record of VARS / OBJS as the object set's part reads it ahead, the type's block already at this build's version
struct Record {
    std::string path, type;
    uint32_t section = 0;
    uint32_t version = 0;
    std::vector<uint8_t> base, own;
};
// null when the state has no object of that path
const Record* recordOf(LoadCtx& c, const std::string& path);

}
