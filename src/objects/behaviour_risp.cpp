// risp's CMC_Behaviour::run and CMC_Behaviour_Runner (RiSP-piklib61/PIKLib61.dll, read with rea ghidra on the p6
// server). GameProfile::lineInterpRisp
#include "engine/game.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "script/interp_risp.h"

namespace bloomoo::objects {

using namespace script;

// CMC_Behaviour::run 0x1002ab70 past its condition test (+0x6c's vt 0x3c(1), runRiu's): the lines, every one, and
// nothing answered (the run is void: no BREAK stops it). the ctors 0x1002a500 / 0x1002a7f0 make the line array
// (+0x70) only for a code of length > 0 as read (before the trim and the braces): without one the count (vt 0x5c)
// is read through null, by fillParams 0x1002a300 too when there are params
bool behaviourRunRisp(Behaviour& b, Object* source, const std::vector<std::string>* params) {
    if (b.noLineArray_) {
        if (strictMode()) strictCrash("CMC_Behaviour::run 0x1002abc9 (no code: a null line array)");
        return false;
    }
    runLinesRisp(b, source, b.riuLines_, params);
    return false;
}

// CMC_Behaviour_Runner::run 0x1002bbd0: "run" and "runC" (the chain's names, methodnames_risp.cpp) call getParams
// 0x1002ba80, toDebug (vt 0x24, nothing), the behaviour's run(null, params, runC) (vt 0x3c) and flushParams
// 0x1002bb60; the answer is null (no __RETURN__). getParams adds each argument's CMC_String::getValue copy to the
// argument vector itself while it walks it (ESI, not the new array it returns), so the count grows with the walk
// and the copies are read as CMC_Strings: with any argument it never ends well. without a vector it gives null
Value behaviourCallRisp(Behaviour& b, const std::string& m, script::Args& a) {
    if (!a.empty()) {
        if (strictMode()) strictCrash("CMC_Behaviour_Runner::getParams 0x1002bb31 (adds to the vector it walks)");
        return {};
    }
    b.run(nullptr, nullptr, m == "RUNC");
    return {};
}

}
