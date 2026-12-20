#include "engine/stringarray.h"

#include "script/xstring.h"

namespace bloomoo::engine {

void StringArray::add(const std::string& s) {
    if (noDup_ && contains(s)) return;
    items_.push_back(std::make_unique<std::string>(s));
}

void StringArray::remove(const std::string& s) {
    // the clone: the same pointers in the same order
    std::vector<std::string*> clone;
    for (auto& p : items_) clone.push_back(p.get());
    leaked_++;
    for (size_t i = 0; i < clone.size(); i++) {
        if (*clone[i] != s) continue;
        for (size_t j = 0; j < items_.size(); j++) {
            if (items_[j].get() == clone[i]) {
                items_.erase(items_.begin() + (ptrdiff_t)j);
                break;
            }
        }
    }
}

void StringArray::removeAll() { items_.clear(); }

bool StringArray::contains(const std::string& s) const {
    for (auto& p : items_)
        if (script::equalsIgnoreCase(*p, s)) return true;
    return false;
}

}
