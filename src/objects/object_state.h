#pragma once
// CMC_Object's own part of a save state, written in front of every object's block (engine/state/savestate.cpp), and
// a script value's bytes, for every type that holds one
#include "engine/state/registry.h"
#include "objects/object.h"

namespace bloomoo::engine::state {

// the object block's version (the one VARS and OBJS carry). 1 is the first released layout: every section and
// every type of a state starts there, and a later change of any of them needs its migration
constexpr uint32_t kObjectBlock = 1;

template <>
struct StateIo<objects::Object> {
    static void save(SaveCtx& c, Writer& w, const objects::Object& o);
    static void load(LoadCtx& c, Reader& r, objects::Object& o);
    // one entry of a signal's list (CXTriple / CXPair): the object by path ("!" for one that is gone), whether it
    // is the behaviour too, the params, the container that attached it
    static void saveHandler(SaveCtx& c, Writer& w, const objects::Handler& h, const std::string& what);
    static objects::Handler loadHandler(LoadCtx& c, Reader& r);
    // an object that is gone but still pointed at: never read, only told from null
    static objects::Object* gone();
    // the handler table as a text: every signal in the table's own order with its entries
    static std::string handlersText(Ctx& c, const objects::Object& o);
    // the whole part as a text, for an object that has no record of its own (a structure's field, a database's
    // row): told from a new one's on the load
    static std::string text(Ctx& c, const objects::Object& o);
};

// a CHashtable of string keys as +0x2c keeps it: made or not, the bucket count after its rehashes, each used
// bucket's chain in put order
template <>
struct StateIo<objects::KeyTable> {
    static void save(Writer& w, const objects::KeyTable& t);
    static void load(Reader& r, objects::KeyTable& t);
};

// an object as its path like Ctx::pathOf, the refusal for one outside the tree saying whose pointer it is
std::string pathFor(Ctx& c, const objects::Object* o, const std::string& what);

// a Value as CMC_Integer / CMC_String / CMC_Bool / CMC_Double keep it: the type, the int, the double's bits, the
// bool's byte, the text with its CXString length and capacity, and the variable it was read from (Value::var, which
// an ARRAY's own element keeps): that object's path or a structure field's place (objects/structure_state.h); one
// that is gone refuses the save. a value not calculated yet is no stored value
void putValue(SaveCtx& c, Writer& w, const script::Value& v);
script::Value getValue(LoadCtx& c, Reader& r);

}
