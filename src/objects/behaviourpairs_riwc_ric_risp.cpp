// riwc's and ric's CMC_Object behaviour table (riwc's BlooMooDLL.dll and ric's PIKLIB8.dll, read with rea ghidra): +0x2c
// is a CHashtable of one CXPair(behaviour +0x20, params +0x24) per signal, where rikn and rikwa keep a CXVector of
// CXTriples. the shared table (object.cpp) stands for it with a list of at most one entry; GameProfile::behaviourPairs
// sends addBehaviour and both onSignal here. ric's functions are riwc's once the offsets are masked (addBehaviour
// 0x10085180, onSignal 0x100847c0, CStringHashCode 0x100d63d0), but onSignal(CXString) 0x100846f0, which calls the
// pair's behaviour without riwc's +0x20 test (signalNullBehaviourCalls)
#include "engine/game.h"
#include "objects/behaviour.h"
#include "objects/object.h"

namespace bloomoo::objects {

struct RiwcObject {
    // CStringHashCode(CXString) 0x100df690, the key every table call below makes: a first buffer of 0x40 bytes
    // (rikn len + 0x41), a new one of len + 0x40 only above 0x40 characters, then strcpy: a key of exactly 64
    // characters writes its nul one byte past the block
    static void hashKey(const std::string& signal) {
        if (signal.size() == 0x40 && strictMode())
            strictCrash("CStringHashCode::CStringHashCode(CXString) 0x100df690 (a 64-character key: one byte past)");
    }

    // CMC_Object::getSignalIndex 0x1008d920: the name before '^' against every name of +0x28 (the last equal one
    // counts), -1 when none or when +0x28 is null (removeAllBehaviours)
    static int signalIndex(const Object& o, const std::string& signal) {
        if (o.noSignalList_) return -1;
        std::string base = signal.substr(0, signal.find('^'));
        auto names = o.signalNames();
        int idx = -1;
        for (size_t i = 0; i < names.size(); i++)
            if (names[i] == base) idx = (int)i;
        return idx;
    }

    // CMC_Object::addBehaviour 0x1008ce40 (vt 0x68): verifyBehaviour (vt 0x64) gates it, which is true for every
    // class (CMC_Object's 0x100142b0, ANIMO 0x10039370 and IMAGE 0x10076ed0 register their mouse listener and
    // return 1); the table made on the first add (CHashtable(0x65, 0.75)); removeBehaviour (vt 0x6c) drops the
    // signal's pair whatever +0x26 would say (riwc's CMC_Object has no such byte); flags[getSignalIndex] = 1
    // unchecked; a new CXPair(behaviour, params) put under the signal
    static void add(Object& o, const std::string& signal, Behaviour* beh, std::vector<std::string> params,
                    Container* owner, bool withArray, Object* obj) {
        if (!o.handlerKeys_.exists()) o.handlerKeys_.create(0x65, 0.75);
        remove(o, signal);
        hashKey(signal);
        int idx = signalIndex(o, signal);
        if (idx >= 0) o.flags_.insert(o.signalNames()[idx]);
        else if (strictMode()) strictCrash("CMC_Object::addBehaviour 0x1008ce40 (flags[-1] written)");
        o.keyPut(signal);
        static uint32_t serial = 0x80000000u;
        o.handlers_[signal].push_back(
            {beh, obj, std::move(params), owner, ++serial, beh ? beh->name() : "", withArray, obj ? obj->uid() : 0});
    }

    // CMC_Object::removeBehaviour(CXString) 0x1008d0a0 (vt 0x6c): getBehaviour (vt 0x74, a key made when the table
    // exists), then for a pair a second key, the pair out of the table and deleted
    static void remove(Object& o, const std::string& signal) {
        if (o.handlerKeys_.exists()) hashKey(signal);
        if (o.handlers_.count(signal)) hashKey(signal);
        o.removeHandlers(signal);
    }

    // CMC_Object::onSignal(CXString) 0x1008c3b0 (vt 0x88): the signal's pair (getBehaviour, vt 0x74); with a
    // behaviour (+0x20) its vt 0x90 (this, +0x24, 1) runs once (ric 0x100846f0: vt 0x70, 0x8c, no +0x20 test). true when there is a pair, whatever the run did
    static bool onSignal(Object& o, const std::string& signal, bool tail) {
        if (dllTraceOn()) dllTrace("sig", o.name_ + " " + signal);
        if (o.handlerKeys_.exists()) hashKey(signal);
        auto it = o.handlers_.find(signal);
        if (it == o.handlers_.end() || it->second.empty()) return false;
        Handler h = it->second[0];
        if (!h.obj) {
            // ric 0x100846f0: vt 0x8c of the pair's +0x20 with no test, a null behaviour is an access violation
            if (engine::game().signalNullBehaviourCalls && strictMode())
                strictCrash("CMC_Object::onSignal 0x100846f0 (vt 0x8c of a null behaviour)");
            return true;
        }
        if (!Object::alive(h.obj, h.objUid)) {
            // nothing takes a scene's pairs off the objects of its parents (no onSubSceneDone): the behaviour
            // was deleted with its scene and its vt 0x90 is called through freed memory. the same after CNVLOADER
            // RELEASE 0x100614c0 (ric 0x1005c140), which deletes the group's behaviours before its members' done
            if (strictMode()) strictCrash("CMC_Object::onSignal 0x1008c3b0 (vt 0x90 of a freed behaviour)");
            return true;
        }
        if (!h.beh) {
            // +0x90 of another kind of object: an unrelated slot
            if (strictMode()) strictCrash("CMC_Object::onSignal 0x1008c3b0 (vt 0x90 of a non behaviour)");
            return true;
        }
        if (tail) Behaviour::armTail();
        h.beh->run(&o, h.hasParams ? &h.params : nullptr, true);
        if (Behaviour::hopPending()) Behaviour::hopPassedSignal();
        return true;
    }

    // CMC_Object::onSignal(CXString, CXArray*) 0x1008c480 (vt 0x84): the pair's params (+0x24) swapped for the
    // given ones, onSignal (vt 0x88, the class's own) raised once, the old params written back into that pair.
    // true when there is a pair
    static bool onSignalParams(Object& o, const std::string& signal, const std::vector<std::string>& params) {
        if (o.handlerKeys_.exists()) hashKey(signal);
        auto it = o.handlers_.find(signal);
        if (it == o.handlers_.end() || it->second.empty()) return false;
        Handler& h = it->second[0];
        uint32_t id = h.serial;
        std::vector<std::string> own = h.params;
        bool ownHas = h.hasParams;
        h.params = params;
        h.hasParams = true;
        o.onSignal(signal);
        it = o.handlers_.find(signal);
        if (it == o.handlers_.end() || it->second.empty() || it->second[0].serial != id) {
            // the handler replaced or removed the pair: the dll writes +0x24 of the deleted one
            if (strictMode()) strictCrash("CMC_Object::onSignal 0x1008c480 (params put back into a freed pair)");
            return true;
        }
        it->second[0].params = std::move(own);
        it->second[0].hasParams = ownHas;
        return true;
    }
};

}

namespace bloomoo::engine {

const objects::BehaviourPairs behaviourPairsRiwc = {
    .add = objects::RiwcObject::add,
    .onSignal = objects::RiwcObject::onSignal,
    .onSignalParams = objects::RiwcObject::onSignalParams,
    .remove = objects::RiwcObject::remove,
};

}
