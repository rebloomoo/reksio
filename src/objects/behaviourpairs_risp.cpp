// risp's CMC_Object behaviour table (RiSP-piklib61/PIKLib61.dll, read with rea ghidra on the p6 server): addBehaviour
// 0x10037730, getBehaviour 0x10037850, onSignal 0x10037280. riu's table (behaviourpairs_riu.cpp) with the key Upper'd
// as getBehaviour does (a signal sent as "onCollision^" finds "ONCOLLISION^"); addBehaviour asks getBehaviour first
// and puts nothing when the signal has a pair (riu's get answers the first pair of a key as well). the CHashtable's
// hash is GameProfile::stringHashCode (container_risp.cpp)
#include "engine/game.h"
#include "objects/behaviourpairs_riu_risp.h"
#include "objects/object.h"
#include "script/xstring.h"

namespace bloomoo::objects {

struct RispPairs {
    // addBehaviour 0x10037730: the table made on the first add, then getBehaviour (vt 0x34) of the signal; only when
    // it gives null a new pair is put. a second handler of the same signal (PIRACI.cnv's int_pochodnia, defined twice)
    // leaves the first in place: nothing is deleted
    static bool has(const Object& o, const std::string& key) { return o.riuPairs_ && o.riuPairs_->get(key) >= 0; }
};

namespace {
void addRisp(Object& o, const std::string& signal, Behaviour* beh, std::vector<std::string> params, Container* owner,
             bool withArray, Object* obj) {
    const std::string key = script::upper(signal);
    if (RispPairs::has(o, key)) return;
    engine::behaviourPairsRiu.add(o, key, beh, std::move(params), owner, withArray, obj);
}
bool onSignalRisp(Object& o, const std::string& signal, bool tail) {
    return engine::behaviourPairsRiu.onSignal(o, script::upper(signal), tail);
}
bool onSignalParamsRisp(Object& o, const std::string& signal, const std::vector<std::string>& params) {
    return engine::behaviourPairsRiu.onSignalParams(o, script::upper(signal), params);
}
void removeRisp(Object& o, const std::string& signal) { engine::behaviourPairsRiu.remove(o, script::upper(signal)); }
void cloneTableRisp(const Object& src, Object& dst) {
    if (auto f = engine::behaviourPairsRiu.cloneTable) f(src, dst);
}
}

extern const BehaviourPairs behaviourPairsRisp;
const BehaviourPairs behaviourPairsRisp = {
    .add = addRisp,
    .onSignal = onSignalRisp,
    .onSignalParams = onSignalParamsRisp,
    .remove = removeRisp,
    .cloneTable = cloneTableRisp,
};

}
