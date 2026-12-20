#pragma once
// riu's CMC_Object +0x24: PIKLIB71's CHashtable (RiU-piklib71/PIKLIB71.dll, read with rea ghidra) of one
// CXPair(behaviour +0x18, params +0x1c) per signal, made by addBehaviour 0x1005f2a0 with 0x65 slots. open
// addressing as the scene's name table (container_riu.cpp): CStringHashCode 0x10095ca0 is the sum of the signed
// chars, put 0x10027380 probes to the first free slot and never looks for the key, get 0x100273e0 stops at the
// first matching key or an empty slot, the element vector +0x30 keeps the values in put order and the count
// +0x10 only grows
#include "objects/object.h"

#include <string>
#include <vector>

namespace bloomoo::objects {

struct RiuPairTable {
    static constexpr int kSlots = 0x65;
    std::vector<std::string> keys = std::vector<std::string>(kSlots);  // +0x24
    std::vector<char> used = std::vector<char>(kSlots, 0);            // a key object in the slot
    std::vector<int> vals = std::vector<int>(kSlots, -1);              // +0x20, an index into pairs
    std::vector<int> order;                                            // +0x30
    int count = 0;                                                     // +0x10
    // every CXPair the table ever held; freed[i] once the dll deleted it (the slot keeps the pointer)
    std::vector<Handler> pairs;
    std::vector<char> freed;

    // CStringHashCode::hashCode (+0xc) % size; a negative sum indexes before the arrays
    static int home(const std::string& key);
    // CHashtable::put 0x10027380
    void put(const std::string& key, int pair);
    // CHashtable::get 0x100273e0: the pair index, -1 for a null value
    int get(const std::string& key) const;
    // CHashtable::getKeys 0x100274d0: null with a count of 0, else the keys of the used slots in slot order
    std::vector<std::string> slotKeys() const;
    // CHashtable::getFirst 0x10027580 / getNext 0x100275b0: the values of the slots in slot order (the cursor
    // +0x2c); getFirst stops after the last slot, getNext one slot earlier (both return the slot's value,
    // null or not, when they stop). no caller in riu (see the coverage doc)
    int first();
    int next();
    int cursor = -1;  // +0x2c
};

}
