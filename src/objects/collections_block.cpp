// the list block behind CMC_Array +0x48 and CMC_Groupped +0x48, as each game's CXArray / CXVector body leaves it (read
// with rea ghidra, decompile and listing; engine/game.h ListKind names the class per game):
//   rikn N / rikwa W CXArray: ctor 0x1002c720 / 0x1002ca70 (every slot 0), add 0x1002c870 / 0x1002cbc0, doubleSize
//     0x1002c680 / 0x1002c9d0 (a zeroed block, every old slot copied), insertAt 0x1002c9c0 / 0x1002cd10, removeAt
//     0x1002caa0 / 0x1002cdf0, removeAll 0x1002caf0 / 0x1002ce40 (count 0 only), setAt 0x1002cd20 / 0x1002d070
//   riwc CXArray: ctor 0x100eaf30, add 0x100ebc50, doubleSize 0x100eaec0, insertAt 0x100eb020, removeAt 0x100ebe20,
//     removeAll 0x100eb0c0 (count 0 only), setAt 0x100eb2c0
//   CXVector: rikn 0x1002d050 / 0x1002cfd0 / 0x1002d0f0 / 0x1002d320 / 0x1002d370, riwc 0x100ebb80 / 0x100ebb20 /
//     0x100ebe20 / 0x100eb0c0 / 0x100ebef0, ric 0x100e2f20 / 0x100e2ec0 / insertAt 0x100e3080 / 0x100e3140 / removeAll
//     0x100e3170 (count 0 only) / setAt 0x100e3230, riu 0x100a61e0 / 0x100a5cb0 / 0x100a6350 / 0x100a6410 / removeAll
//     0x100a6440 (the counted slots cleared) / 0x100a6520, risp 0x10064080 / 0x10063b40 / 0x10064240 / 0x10064300 /
//     removeAll 0x10064340 (cleared) / 0x10063ed0 (getRealPosition 0x10063b90: -1 is count - 1)
// removeAt moves the slots after i one down and leaves the old last pointer in slot [count]: a function that reads a
// slot without testing the index there gets the live last element (rikn 0x1002caa0, riu 0x100a6410, riwc 0x100ebe20,
// ric 0x100e3140, risp 0x10064300 the same loop)
#include "objects/collections.h"

#include "engine/game.h"
#include "objects/behaviour.h"

#include <set>

namespace bloomoo::objects {

using engine::ListKind;

namespace {
bool isCXArray(ListKind k) { return k == ListKind::CXArrayN || k == ListKind::CXArrayWC; }
bool normalSlot(uint32_t s) { return s != Array::kSlotNull && s != Array::kSlotHeap && !(s & Array::kSlotFreed); }
}

// a block in step with items: a fresh one (the ctor's 0x65 slots, doubled as add grows them) when items changed
// outside the array's own functions (a save state, a load)
void Array::blockSync() {
    if (blk.count == items.size() && blk.slots.size() >= items.size()) return;
    const bool arr = isCXArray(engine::game().arrayList);
    blk.cap = 0x65;
    while ((double)items.size() > (double)blk.cap * 0.75) blk.cap *= 2;
    blk.slots.assign((size_t)blk.cap, arr ? kSlotNull : kSlotHeap);
    for (size_t k = 0; k < items.size(); k++) blk.slots[k] = newId();
    blk.parked.clear();
    blk.gone.clear();
    blk.aliased = false;
    blk.count = items.size();
}

Array::SlotRead Array::slotAt(int i) {
    blockSync();
    SlotRead r;
    if (i < 0 || (size_t)i >= blk.slots.size()) return r;
    const uint32_t s = blk.slots[(size_t)i];
    r.id = s;
    if (s == kSlotNull) return r.kind = SlotKind::Null, r;
    if (s == kSlotHeap) return r;
    if (s & kSlotFreed) {
        r.kind = SlotKind::Freed;
        if ((size_t)i < items.size()) r.v = &items[(size_t)i];
        return r;
    }
    r.kind = SlotKind::Elem;
    if ((size_t)i < items.size()) return r.v = &items[(size_t)i], r;
    for (size_t k = 0; k < items.size(); k++)
        if (blk.slots[k] == s) return r.v = &items[k], r;
    auto it = blk.parked.find(s);
    if (it != blk.parked.end()) return r.v = &it->second, r;
    r.kind = SlotKind::Freed;
    return r;
}

void Array::touched(const SlotRead& r) {
    if (r.kind != SlotKind::Elem || !r.v) return;
    const Value v = *r.v;
    if (blk.aliased)
        for (size_t k = 0; k < items.size(); k++)
            if (blk.slots[k] == r.id && &items[k] != r.v) items[k] = v;
    auto it = blk.parked.find(r.id);
    if (it != blk.parked.end() && &it->second != r.v) it->second = v;
}

std::map<uint32_t, Value> Array::snapValues() const {
    std::map<uint32_t, Value> vals;
    for (size_t k = 0; k < items.size() && k < blk.slots.size(); k++)
        if (blk.slots[k] != kSlotNull && blk.slots[k] != kSlotHeap) vals.emplace(blk.slots[k], items[k]);
    for (auto& [id, v] : blk.parked) vals.emplace(id, v);
    for (auto& [id, v] : blk.gone) vals.emplace(id | kSlotFreed, v);
    return vals;
}

// items again from the slots after the slots moved: the counted ones' values, the elements left only past the count
// parked, a null or the heap's word in a counted slot an empty value (every use of it is the dll's fault)
void Array::rebuild(const std::map<uint32_t, Value>& vals) {
    const size_t c = blk.count;
    items.assign(c, Value{});
    blk.parked.clear();
    blk.gone.clear();
    blk.aliased = false;
    std::set<uint32_t> seen;
    for (size_t k = 0; k < c; k++) {
        const uint32_t s = k < blk.slots.size() ? blk.slots[k] : kSlotHeap;
        auto it = vals.find(s);
        if (it != vals.end()) items[k] = it->second;
        if (s == kSlotNull || s == kSlotHeap) continue;
        if (s & kSlotFreed) {
            blk.gone[s & ~kSlotFreed] = items[k];
            continue;
        }
        if (!seen.insert(s).second) blk.aliased = true;
    }
    for (size_t k = c; k < blk.slots.size(); k++) {
        const uint32_t s = blk.slots[k];
        if (!normalSlot(s) || seen.count(s)) continue;
        auto it = vals.find(s);
        if (it != vals.end()) blk.parked[s] = it->second;
    }
}

// doubleSize: the capacity doubled; CXArray a zeroed block with every old slot, CXVector the new[] block (the heap's
// words) with the counted slots only. a counted slot past the old capacity (only an INSERTAT past it puts one there)
// is not copied by a CXArray: its element is null from then on
void Array::doubleSize() {
    const bool arr = isCXArray(engine::game().arrayList);
    const int old = blk.cap;
    const bool lost = blk.count > (size_t)old;
    auto vals = lost ? snapValues() : std::map<uint32_t, Value>{};
    std::vector<uint32_t> n((size_t)old * 2, arr ? kSlotNull : kSlotHeap);
    const size_t keep = arr ? (size_t)old : blk.count;
    for (size_t k = 0; k < keep && k < blk.slots.size() && k < n.size(); k++) n[k] = blk.slots[k];
    blk.slots = std::move(n);
    blk.cap = old * 2;
    if (lost) rebuild(vals);
    else
        for (auto it = blk.parked.begin(); it != blk.parked.end();) {
            bool in = false;
            for (size_t k = blk.count; k < blk.slots.size() && !in; k++) in = blk.slots[k] == it->first;
            it = in ? std::next(it) : blk.parked.erase(it);
        }
}

// add (vt 0x2c): slot [count] the new pointer, count + 1, then doubleSize when count > capacity * 0.75
void Array::listAdd(const Value& v) {
    blockSync();
    const size_t c = items.size();
    if (c >= blk.slots.size()) blk.slots.resize(c + 1, kSlotHeap);
    const uint32_t s = blk.slots[c];
    blk.slots[c] = newId();
    items.push_back(v);
    blk.count = c + 1;
    if (normalSlot(s)) blk.parked.erase(s);
    if ((double)(c + 1) > (double)blk.cap * 0.75) doubleSize();
}

namespace {
// a slot read by a shift: before the block or past what was ever stored the heap's word
uint32_t rawSlot(const std::vector<uint32_t>& sl, int k) {
    return k < 0 || (size_t)k >= sl.size() ? Array::kSlotHeap : sl[(size_t)k];
}
}

// insertAt (vt 0x3c), by ListKind:
// - CXArrayN 0x1002c9c0: doubleSize while capacity * 0.75 < i; k from capacity - 1 down to i + 1 takes slot k - 1 (the
//   whole block: slot capacity - 1 is dropped); slot i the pointer; count + 1
// - CXArrayWC 0x100eb020: the grow tested against i, then again against i as a float; k from capacity down: the first
//   store is slot [capacity], one past the block, on every insert. the shipped riwc scripts INSERTAT without a fault,
//   so the store is kept as a slot past the block and strict mode does not stop on it
// - CXVector (ric 0x100e3080, riu 0x100a6350, risp 0x10064240 after getRealPosition): doubleSize while capacity * 0.75 <
//   count; k from count down to i + 1; slot i the pointer; count + 1. so i past the count stores past the counted
//   slots and the slot [count] (what removeAt, removeAll or new[] left) becomes the last element
// a write before the block (i < 0) is a strict stop, the guard drops it and still counts
void Array::listInsertAt(int i, const Value& v) {
    blockSync();
    const ListKind kind = engine::game().arrayList;
    auto vals = snapValues();
    const uint32_t id = newId();
    vals[id] = v;
    const int c = (int)blk.count;
    auto grow = [&]() {
        if (blk.cap <= 0) {
            if (strictMode()) strictCrash("CXArray::insertAt (capacity 0: doubleSize forever)");
            return false;
        }
        doubleSize();
        return true;
    };
    auto store = [&](int k, uint32_t s, bool pastOk) {
        if (k < 0) {
            if (strictMode()) strictCrash("CXArray / CXVector::insertAt (a store before the block)");
            return;
        }
        if (k >= blk.cap && !pastOk && strictMode()) strictCrash("CXArray / CXVector::insertAt (a store past the block)");
        if ((size_t)k >= blk.slots.size()) blk.slots.resize((size_t)k + 1, kSlotHeap);
        blk.slots[(size_t)k] = s;
    };
    if (kind == ListKind::CXArrayN) {
        while ((double)blk.cap * 0.75 < (double)i)
            if (!grow()) return;
        for (int k = blk.cap - 1; i < k; k--) store(k, rawSlot(blk.slots, k - 1), false);
    } else if (kind == ListKind::CXArrayWC) {
        if ((double)blk.cap * 0.75 < (double)i) {
            do
                if (!grow()) return;
            while ((double)blk.cap * 0.75 < (double)(float)i);
        }
        for (int k = blk.cap; i < k; k--) store(k, rawSlot(blk.slots, k - 1), k == blk.cap);
    } else {
        if (kind == ListKind::CXVectorRisp && i == -1) i = c - 1;
        while ((double)blk.cap * 0.75 < (double)(float)c)
            if (!grow()) return;
        for (int k = c; i < k; k--) store(k, rawSlot(blk.slots, k - 1), false);
    }
    store(i, id, false);
    blk.count = (size_t)c + 1;
    rebuild(vals);
}

void Array::listRemoveAt(int i) {
    blockSync();
    const int c = (int)blk.count;
    if (engine::game().arrayList == ListKind::CXVectorRisp && i == -1) i = c - 1;
    if (i < 0 || i >= c) return;
    for (int k = i; k < c - 1; k++) blk.slots[(size_t)k] = blk.slots[(size_t)k + 1];
    items.erase(items.begin() + i);
    blk.count = (size_t)c - 1;
}

// setAt (vt 0x38): CXArray doubleSize while capacity * 0.75 < i, then stores for 0 <= i < capacity; CXVector stores for
// 0 <= i < count. the old slot back, 0 where nothing was stored. the caller rebuilds items
uint32_t Array::listSetAt(int i, uint32_t id) {
    if (isCXArray(engine::game().arrayList)) {
        while ((double)blk.cap * 0.75 < (double)i) {
            if (blk.cap <= 0) return 0;
            doubleSize();
        }
        if (i < 0 || i >= blk.cap) return 0;
    } else if (i < 0 || (size_t)i >= blk.count) {
        return 0;
    }
    const uint32_t old = blk.slots[(size_t)i];
    blk.slots[(size_t)i] = id;
    return old;
}

void Array::deleteElem(uint32_t id, const char* fn) {
    if (id == kSlotNull) return;
    if (id == kSlotHeap || (id & kSlotFreed)) {
        // the heap's word or a pointer deleted already: the dll's delete faults or frees twice
        if (strictMode()) strictCrash(fn);
        return;
    }
    Value last;
    bool have = false;
    for (size_t k = 0; k < items.size(); k++)
        if (blk.slots[k] == id) last = items[k], have = true;
    if (!have) {
        auto it = blk.parked.find(id);
        if (it != blk.parked.end()) last = it->second, have = true;
    }
    blk.parked.erase(id);
    bool counted = false;
    for (size_t k = 0; k < blk.slots.size(); k++)
        if (blk.slots[k] == id) {
            blk.slots[k] = id | kSlotFreed;
            counted = counted || k < items.size();
        }
    if (counted && have) blk.gone[id] = last;
}

void Array::removeAllElems() {
    blockSync();
    const size_t c = blk.count;
    for (size_t k = 0; k < c; k++)
        deleteElem(blk.slots[k], "CMC_Array::removeAll (delete of a freed or foreign pointer)");
    const ListKind kind = engine::game().arrayList;
    if (kind == ListKind::CXVectorClear || kind == ListKind::CXVectorRisp)
        for (size_t k = 0; k < c; k++) blk.slots[k] = kSlotNull;
    items.clear();
    blk.count = 0;
    blk.gone.clear();
    blk.aliased = false;
}

void Array::removeAtElem(int i, bool getChecked) {
    blockSync();
    const int c = (int)blk.count;
    const uint32_t old = getChecked ? (i < c ? rawSlot(blk.slots, i) : kSlotNull) : rawSlot(blk.slots, i);
    listRemoveAt(i);
    deleteElem(old, "CMC_Array::removeAt (delete of a freed or foreign pointer)");
}

void Array::changeAtElem(int i, const Value& v, bool getChecked) {
    blockSync();
    const int c = (int)blk.count;
    const uint32_t old = getChecked ? (i < c ? rawSlot(blk.slots, i) : kSlotNull) : rawSlot(blk.slots, i);
    const uint32_t id = newId();
    if (i >= 0 && i < c && i < blk.cap && (double)blk.cap * 0.75 >= (double)i) {
        // a counted slot inside the block: setAt stores there without a grow
        blk.slots[(size_t)i] = id;
        items[(size_t)i] = v;
        deleteElem(old, "CMC_Array::changeAt (delete of a freed or foreign pointer)");
        return;
    }
    auto vals = snapValues();
    vals[id] = v;
    listSetAt(i, id);
    rebuild(vals);
    deleteElem(old, "CMC_Array::changeAt (delete of a freed or foreign pointer)");
}

void Array::swapSlots(int i, int j) {
    blockSync();
    if (i < 0 || i >= blk.cap) {
        // slot i read outside the block
        if (strictMode()) strictCrash("CMC_Array::swap (a slot read outside the block)");
    }
    auto vals = snapValues();
    const uint32_t v = rawSlot(blk.slots, i);
    const uint32_t old = listSetAt(j, v);
    listSetAt(i, old);
    rebuild(vals);
}

// ---- GROUP ------------------------------------------------------------------

void Group::staleSync() {
    if (staleCount == members.size()) return;
    cap = 0x65;
    while ((double)members.size() > (double)cap * 0.75) cap *= 2;
    stale.assign((size_t)cap - members.size(), Stale{});
    staleCount = members.size();
}

// add (vt 0x2c) after members took the new one: slot [count] taken; past capacity * 0.75 CXVector::doubleSize copies
// the counted slots only, the rest is the new block's heap words
void Group::staleAdd() {
    if (staleCount + 1 != members.size()) return staleSync();
    if (!stale.empty()) stale.erase(stale.begin());
    staleCount = members.size();
    if ((double)members.size() > (double)cap * 0.75) {
        cap *= 2;
        stale.assign((size_t)cap - members.size(), Stale{});
    }
}

// CXVector::remove / removeAt: the slots after k one down, the old last pointer stays in slot [count]
void Group::removeMemberAt(size_t k) {
    staleSync();
    Stale s;
    s.m = members.back();
    s.heap = false;
    stale.insert(stale.begin(), s);
    members.erase(members.begin() + (long)k);
    staleCount = members.size();
}

// CXVector::removeAll: the count 0 (rikn 0x1002d370, riwc 0x100eb0c0, ric 0x100e3170: every pointer stays), riu
// 0x100a6440 and risp 0x10064340 clear the counted slots first
void Group::staleRemoveAll() {
    staleSync();
    const ListKind kind = engine::game().groupList;
    const bool clear = kind == ListKind::CXVectorClear || kind == ListKind::CXVectorRisp;
    std::vector<Stale> head;
    for (auto& m : members) {
        Stale s;
        if (!clear) s.m = m;
        s.heap = false;
        head.push_back(s);
    }
    stale.insert(stale.begin(), head.begin(), head.end());
    members.clear();
    staleCount = 0;
}

const Group::Member* Group::staleAt(int i) const {
    if (staleCount != members.size() || i < (int)members.size()) return nullptr;
    const size_t k = (size_t)i - members.size();
    if (k >= stale.size() || stale[k].heap || !stale[k].m.obj) return nullptr;
    return &stale[k].m;
}

}
