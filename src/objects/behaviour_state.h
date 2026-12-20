#pragma once
// CMC_Behaviour in a save state (engine/state/registry.h), for the parts of the state that hold one outside the
// tree (the public trash, engine/trash_state.cpp)
#include "objects/behaviour.h"
#include "objects/object_state.h"

namespace bloomoo::engine::state {

template <>
struct StateIo<objects::Behaviour> {
    static void save(SaveCtx& c, Writer& w, const objects::Behaviour& b);
    static void load(LoadCtx& c, Reader& r, objects::Behaviour& b);
    // a behaviour as a script call left it before any init: the code as it is kept (+0x48), no lines. the block's
    // parse comes with shape
    static std::unique_ptr<objects::Behaviour> bare(objects::Container* box, const std::string& name, const std::vector<uint8_t>& block);
    // before anything is made: lines parsed another way than the saved ones go, with the temp_N they made (block
    // null: the state has no such behaviour)
    static void unshape(LoadCtx& c, objects::Behaviour& b, const std::vector<uint8_t>* block);
    // the lines parsed as the saved ones were: the same parameters filled in, the same temp_N counter
    static void shape(LoadCtx& c, objects::Behaviour& b, const std::vector<uint8_t>& block);
    // what tells the public trash that the behaviour is gone
    static std::weak_ptr<int> alive(const objects::Behaviour& b) { return b.alive_; }
};

// a parsed line as a text, for what holds lines of its own and only tells them apart from the start's (a
// condition's operands): what the parse decided and every object it bound, by path
std::string boundText(Ctx& c, const script::Entry& e);

}
