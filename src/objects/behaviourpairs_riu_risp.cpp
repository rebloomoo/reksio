// riu's CMC_Object behaviour table (RiU-piklib71/PIKLIB71.dll, read with rea ghidra): addBehaviour 0x1005f2a0,
// getBehaviour 0x1005f5d0, onSignal 0x1005eb60, getSignalIndex 0x1005fd80 and the table part of clone(CMC_Object*)
// 0x1005faa0, over the CHashtable of behaviourpairs_riu.h. handlers_ (object.h) is kept equal to what getBehaviour
// answers for each key, so the shared code reads the same pairs
#include "objects/behaviourpairs_riu_risp.h"

#include "engine/game.h"
#include "objects/behaviour.h"

namespace bloomoo::objects {

int RiuPairTable::home(const std::string& key) {
    int h = 0;
    if (auto f = engine::game().stringHashCode) h = f(key);
    else
        for (char c : key) h += (int)(signed char)c;
    int s = h % kSlots;
    if (s < 0) {
        if (strictMode()) strictCrash("CHashtable::put 0x10027380 (a negative hash indexes before the slots)");
        s += kSlots;
    }
    return s;
}

void RiuPairTable::put(const std::string& key, int pair) {
    int s = home(key);
    int n = 0;
    while (used[s]) {
        s = s < kSlots - 1 ? s + 1 : 0;
        // a full table loops forever
        if (++n > kSlots) {
            if (strictMode()) strictCrash("CHashtable::put 0x10027380 (a full table)");
            return;
        }
    }
    used[s] = 1;
    keys[s] = key;
    vals[s] = pair;
    count++;
    order.push_back(pair);
}

int RiuPairTable::get(const std::string& key) const {
    int s = home(key);
    int n = 0;
    while (used[s]) {
        if (keys[s] == key) return vals[s];
        s = s < kSlots - 1 ? s + 1 : 0;
        if (++n > kSlots) return -1;
    }
    return vals[s];
}

std::vector<std::string> RiuPairTable::slotKeys() const {
    std::vector<std::string> out;
    for (int i = 0; i < kSlots; i++)
        if (used[i]) out.push_back(keys[i]);
    return out;
}

int RiuPairTable::first() {
    cursor = -1;
    for (;;) {
        cursor++;
        if (cursor >= kSlots) {
            // the last round reads the value one past the array
            if (strictMode()) strictCrash("CHashtable::getFirst 0x10027580 (reads past the values)");
            return -1;
        }
        if (vals[cursor] >= 0) return vals[cursor];
    }
}

int RiuPairTable::next() {
    for (;;) {
        cursor++;
        if (cursor >= kSlots) {
            if (strictMode()) strictCrash("CHashtable::getNext 0x100275b0 (reads past the values)");
            return -1;
        }
        if (vals[cursor] >= 0 || cursor >= kSlots - 1) return vals[cursor];
    }
}

struct RiuObject {
    // handlers_ answers for key what getBehaviour would
    static void sync(Object& o, const std::string& key) {
        int p = o.riuPairs_ ? o.riuPairs_->get(key) : -1;
        if (p < 0) o.handlers_.erase(key);
        else o.handlers_[key] = {o.riuPairs_->pairs[p]};
    }

    // getSignalIndex 0x1005fd80: the name before '^' against the names of +0x20 up to the first equal one; -1
    // when none or when +0x20 is null
    static int signalIndex(const Object& o, const std::string& signal) {
        if (o.noSignalList_) return -1;
        std::string base = signal.substr(0, signal.find('^'));
        auto names = o.signalNames();
        for (size_t i = 0; i < names.size(); i++)
            if (names[i] == base) return (int)i;
        return -1;
    }

    // addBehaviour 0x1005f2a0: vt 0x50 gates it (true here, as riwc's); the table made on the first add
    // (CHashtable(0x65, 0.75, true)); an old pair of the signal (getBehaviour, vt 0x58) is deleted, but the
    // remove after it is CHashtable::remove(the new key), which compares values, so nothing leaves the table:
    // the slot keeps the freed pair and get finds it before the new one. then flags[getSignalIndex] = 1
    // unchecked and a new CXPair(behaviour, params) put under the signal
    static void add(Object& o, const std::string& signal, Behaviour* beh, std::vector<std::string> params,
                    Container* owner, bool withArray, Object* obj) {
        if (!o.riuPairs_) o.riuPairs_ = std::make_shared<RiuPairTable>();
        auto& t = *o.riuPairs_;
        int old = t.get(signal);
        if (old >= 0) t.freed[old] = 1;
        int idx = signalIndex(o, signal);
        if (idx >= 0) o.flags_.insert(o.signalNames()[idx]);
        else if (strictMode()) strictCrash("CMC_Object::addBehaviour 0x1005f2a0 (flags[-1] written)");
        static uint32_t serial = 0xc0000000u;
        t.pairs.push_back(
            {beh, obj, std::move(params), owner, ++serial, beh ? beh->name() : "", withArray, obj ? obj->uid() : 0});
        t.freed.push_back(0);
        t.put(signal, (int)t.pairs.size() - 1);
        sync(o, signal);
    }

    // a pair getBehaviour returns that addBehaviour deleted: its +0x18 / +0x1c are read from freed memory. the
    // freed block is not modelled: outside strict mode the pair answers as it was
    static bool freedPair(const Object& o, const std::string& signal, const char* where) {
        if (!o.riuPairs_) return false;
        int p = o.riuPairs_->get(signal);
        if (p < 0 || !o.riuPairs_->freed[p]) return false;
        if (strictMode()) strictCrash(where);
        return true;
    }

    // onSignal(CXString) 0x1005eb60 (vt 0x5c): getBehaviour, then the pair's +0x18 vt 0x60 (this, +0x1c, 1) with
    // no null test (signalNullBehaviourCalls); true when there is a pair. the run itself is riwc's
    static bool onSignal(Object& o, const std::string& signal, bool tail) {
        freedPair(o, signal, "CMC_Object::onSignal 0x1005eb60 (a pair addBehaviour deleted)");
        return behaviourPairsRiwcOnSignal(o, signal, tail);
    }

    static bool onSignalParams(Object& o, const std::string& signal, const std::vector<std::string>& params) {
        freedPair(o, signal, "CMC_Object::onSignal 0x1005eb60 (a pair addBehaviour deleted)");
        bool r = engine::behaviourPairsRiwc.onSignalParams(o, signal, params);
        // riwc's swaps the params of handlers_' copy: the table's pair takes them back
        if (o.riuPairs_) {
            int p = o.riuPairs_->get(signal);
            auto it = o.handlers_.find(signal);
            if (p >= 0 && it != o.handlers_.end() && !it->second.empty()) {
                o.riuPairs_->pairs[p].params = it->second[0].params;
                o.riuPairs_->pairs[p].hasParams = it->second[0].hasParams;
            }
        }
        return r;
    }

    // PIKLIB71's CMC_Object has no removeBehaviour (no vtable slot, no export) and its runner no REMOVEBEHAVIOUR
    // (runnerLacksRiuScene): never called
    static void remove(Object& o, const std::string& signal) {
        (void)o;
        (void)signal;
    }

    // clone(CMC_Object*) 0x1005faa0, the table: with a count above 0, getKeys 0x100274d0 (the keys of the used
    // slots, in slot order) and the element vector +0x30 (the values in put order) are walked by one index, so
    // key i goes with value i whatever slot that value is in; a new CHashtable(0x65, 0.75, true), each key but
    // ONINIT (its value index skipped with it) a new CStringHashCode put with the value's clone (vt 0x10,
    // CXPair::clone 0x100a61a0: "cloned", +0x18 and +0x1c shared); a table left with a count of 0 is deleted
    static void cloneTable(const Object& src, Object& dst) {
        dst.riuPairs_.reset();
        if (!src.riuPairs_ || src.riuPairs_->count <= 0) return;
        const auto& s = *src.riuPairs_;
        std::vector<std::string> keys = s.slotKeys();
        auto t = std::make_shared<RiuPairTable>();
        for (size_t i = 0; i < s.order.size(); i++) {
            if (i >= keys.size()) {
                // the keys' vector is shorter than the values': its array is read past the end
                if (strictMode()) strictCrash("CMC_Object::clone 0x1005faa0 (getKeys shorter than the values)");
                break;
            }
            if (keys[i] == "ONINIT") continue;
            int p = s.order[i];
            if (s.freed[p] && strictMode()) strictCrash("CMC_Object::clone 0x1005faa0 (vt 0x10 of a deleted pair)");
            t->pairs.push_back(s.pairs[p]);
            t->freed.push_back(0);
            t->put(keys[i], (int)t->pairs.size() - 1);
        }
        if (t->count == 0) return;
        dst.riuPairs_ = t;
        dst.handlers_.clear();
        for (const auto& k : t->slotKeys()) sync(dst, k);
    }

    static bool behaviourPairsRiwcOnSignal(Object& o, const std::string& signal, bool tail) {
        return engine::behaviourPairsRiwc.onSignal(o, signal, tail);
    }
};

}

namespace bloomoo::engine {

const objects::BehaviourPairs behaviourPairsRiu = {
    .add = objects::RiuObject::add,
    .onSignal = objects::RiuObject::onSignal,
    .onSignalParams = objects::RiuObject::onSignalParams,
    .remove = objects::RiuObject::remove,
    .cloneTable = objects::RiuObject::cloneTable,
};

}
