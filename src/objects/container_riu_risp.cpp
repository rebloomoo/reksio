// riu's CMC_Scene name table: PIKLIB71's CHashtable (RiU-piklib71/PIKLIB71.dll, read with rea ghidra), made with
// 0x2711 slots by CMC_Scene::initialize 0x10064710. GameProfile::lineInterp
#include "engine/game.h"
#include "objects/behaviour.h"
#include "objects/container.h"

namespace bloomoo::objects {

namespace {
constexpr int kSlots = 0x2711;

// CStringHashCode(CXString) 0x10095ca0: the sum of the signed chars; CHashtable takes it % size (signed)
int slotOf(const std::string& key) {
    int h = 0;
    if (auto f = engine::game().stringHashCode) h = f(key);
    else
        for (char c : key) h += (int)(signed char)c;
    int s = h % kSlots;
    if (s < 0) {
        // a negative sum indexes before the arrays
        if (strictMode()) strictCrash("CHashtable 0x10027380 (a negative hash indexes before the slots)");
        s += kSlots;
    }
    return s;
}
}

// CHashtable::put 0x10027380: checkSize (0x100a52e0) is empty, no look for the key: from its slot on to the first
// free one (wrapping), key and value stored, the value added to the element vector (+0x30)
void Container::RiuTable::put(const std::string& key, Object* o) {
    if (used.empty()) reset();
    int s = slotOf(key);
    int n = 0;
    while (used[s]) {
        s = s < kSlots - 1 ? s + 1 : 0;
        // a full table loops forever
        if (++n > kSlots) {
            if (strictMode()) strictCrash("CHashtable::put 0x10027380 (a full table)");
            return;
        }
    }
    used[s] = true;
    keys[s] = key;
    values[s] = o;
}

// CHashtable::get 0x100273e0: from the key's slot until an empty one; the value of the slot it stops at (an empty
// slot's is null)
Object* Container::RiuTable::get(const std::string& key) const {
    if (used.empty()) return nullptr;
    int s = slotOf(key);
    int n = 0;
    while (used[s]) {
        if (keys[s] == key) return values[s];
        s = s < kSlots - 1 ? s + 1 : 0;
        if (++n > kSlots) return nullptr;
    }
    return values[s];
}

// CHashtable::remove 0x10027450: every slot whose value is the object is emptied (key and value), so a key that
// probed past it is not found again
void Container::RiuTable::remove(Object* o) {
    for (size_t i = 0; i < used.size(); i++)
        if (used[i] && values[i] == o) {
            used[i] = false;
            values[i] = nullptr;
            keys[i].clear();
        }
}

void Container::RiuTable::reset() {
    keys.assign(kSlots, std::string());
    values.assign(kSlots, nullptr);
    used.assign(kSlots, false);
}

}
