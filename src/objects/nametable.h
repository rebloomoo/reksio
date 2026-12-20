#pragma once
// CHashtable with CStringHashCode keys as CMC_ObjectsContainer+0x54 uses it (10001 buckets, load
// factor 1.0, ctor 0x10002978 called from CMC_ObjectsContainer 0x10002158). only what decides the
// order of getElements is kept: buckets of (name, value) in put order and the element vector +0x34
#include "engine/state/io.h"

#include <map>
#include <string>
#include <utility>
#include <vector>

namespace bloomoo::objects {

class Object;
// behaviour.h
bool& strictMode();
[[noreturn]] void strictCrash(const char* dllFunction);

class NameTable {
public:
    explicit NameTable(int buckets = 0x2711, double loadFactor = 1.0) : n_(buckets), lf_(loadFactor) {}

    // CStringHashCode::set 0x100078e2: sum of (1 << (i % 16)) + (i + 1) * c over the signed chars
    static int hash(const std::string& s) {
        unsigned h = 0;
        for (size_t i = 0; i < s.size(); i++)
            h += (1u << (i % 16)) + (unsigned)((int)(i + 1) * (int)(signed char)s[i]);
        return (int)h;
    }

    // CHashtable::put 0x1002aba0: checkSize first, then the bucket hash % size (signed: a
    // negative hash indexes before the arrays in the dll: folded into range, strict aborts), appended to
    // the bucket and to +0x34
    void put(const std::string& key, Object* v) {
        checkSize();
        b_[slot(key)].push_back({key, v});
        count_++;
        elements_.push_back(v);
    }

    // CHashtable::remove 0x10004c46 by value: the first bucket holding it, then +0x34 (vcall 0x40).
    // answers the name it was under, empty when it was under none
    std::string remove(Object* v) {
        for (auto& [idx, bucket] : b_)
            for (size_t i = 0; i < bucket.size(); i++)
                if (bucket[i].second == v) {
                    std::string key = std::move(bucket[i].first);
                    bucket.erase(bucket.begin() + (long)i);
                    if (bucket.empty()) b_.erase(idx);
                    count_--;
                    for (size_t k = 0; k < elements_.size(); k++)
                        if (elements_[k] == v) {
                            elements_.erase(elements_.begin() + (long)k);
                            break;
                        }
                    return key;
                }
        return {};
    }

    // getElements 0x10002efa: +0x34
    const std::vector<Object*>& elements() const { return elements_; }
    // getSize 0x10001fdc: +0x14
    int size() const { return count_; }

private:
    template <class T>
    friend struct engine::state::StateIo;
    int slot(const std::string& key) const {
        int s = hash(key) % n_;
        if (s >= 0) return s;
        // idiv keeps the sign: put / get index before the bucket arrays
        if (strictMode()) strictCrash("CHashtable::put 0x1002aba0 (negative hash)");
        return s + n_;
    }
    // checkSize 0x1000315c: past size * loadFactor the buckets double, +0x34 is emptied and every
    // entry is put again bucket by bucket, which reorders getElements
    void checkSize() {
        if (!((double)n_ * lf_ < (double)(count_ + 1))) return;
        auto old = std::move(b_);
        b_.clear();
        n_ *= 2;
        count_ = 0;
        elements_.clear();
        for (auto& [idx, bucket] : old)
            for (auto& e : bucket) put(e.first, e.second);
    }
    int n_;
    double lf_;
    int count_ = 0;
    // only the used buckets, in index order
    std::map<int, std::vector<std::pair<std::string, Object*>>> b_;
    std::vector<Object*> elements_;
};

// the keys of a CHashtable keyed by CStringHashCode, as getKeys 0x1002b030 lists them: buckets in
// index order, a chained bucket in put order; put 0x1002aba0 runs checkSize 0x1002a680 first,
// which doubles the buckets past size * load and puts every key again bucket by bucket; remove
// 0x1002ae60 takes the key out and never shrinks. the handler table +0x2c of CMC_Object is one
// (101 buckets, 0.75: addBehaviour 0x100790e0); exists() is whether +0x2c is non null
class KeyTable {
public:
    void create(int buckets, double loadFactor) {
        n_ = buckets;
        lf_ = loadFactor;
        count_ = 0;
        b_.clear();
        made_ = true;
    }
    void drop() {
        b_.clear();
        count_ = 0;
        made_ = false;
    }
    bool exists() const { return made_; }
    int size() const { return count_; }
    void put(const std::string& key) {
        checkSize();
        b_[slot(key)].push_back(key);
        count_++;
    }
    void remove(const std::string& key) {
        for (auto it = b_.begin(); it != b_.end(); ++it)
            for (size_t i = 0; i < it->second.size(); i++)
                if (it->second[i] == key) {
                    it->second.erase(it->second.begin() + (long)i);
                    if (it->second.empty()) b_.erase(it);
                    count_--;
                    return;
                }
    }
    std::vector<std::string> keys() const {
        std::vector<std::string> v;
        for (auto& [idx, bucket] : b_)
            for (auto& k : bucket) v.push_back(k);
        return v;
    }

private:
    template <class T>
    friend struct engine::state::StateIo;
    int slot(const std::string& key) const {
        int s = NameTable::hash(key) % n_;
        if (s >= 0) return s;
        if (strictMode()) strictCrash("CHashtable::put 0x1002aba0 (negative hash)");
        return s + n_;
    }
    void checkSize() {
        if (!((double)n_ * lf_ < (double)(count_ + 1))) return;
        auto old = std::move(b_);
        b_.clear();
        n_ *= 2;
        count_ = 0;
        for (auto& [idx, bucket] : old)
            for (auto& k : bucket) put(k);
    }
    int n_ = 0x65;
    double lf_ = 0.75;
    int count_ = 0;
    bool made_ = false;
    std::map<int, std::vector<std::string>> b_;
};

}
