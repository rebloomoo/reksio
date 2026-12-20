#pragma once
// CMC_Integer / CMC_String / CMC_Bool / CMC_Double in a save state (variable_state.cpp), for the types that hold
// variables of their own (a structure's fields)
#include "objects/object_state.h"
#include "objects/variable.h"

namespace bloomoo::engine::state {

template <>
struct StateIo<objects::Variable> {
    static void save(SaveCtx& c, Writer& w, const objects::Variable& o);
    static void load(LoadCtx& c, Reader& r, objects::Variable& o);
    // the value and the default, for the links to put a stand-in's variable into (object_state.h)
    static std::pair<script::Value*, script::Value*> values(objects::Variable& o) { return {&o.v_, &o.def_}; }
};

}
