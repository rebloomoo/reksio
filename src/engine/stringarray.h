#pragma once
// CStringArray (N 0x1002bb40..0x1002bf20, W 0x1002be90..0x1002c270, the same code): +4 a CXArray(101,
// 0.75) of CXString pointers, +8 the no-duplicates flag. vtable N 0x10197c14: 0 the deleting
// destructor, 4 add, 8 remove, 0xc removeAll, 0x10 contains, 0x14 getSize. no dll or exe code
// makes one (Open 16 of the fourth reads: the ctors are exports only)
#include <memory>
#include <string>
#include <vector>

namespace bloomoo::engine {

class StringArray {
public:
    // CStringArray(bool) N 0x1002bb90
    explicit StringArray(bool noDuplicates) : noDup_(noDuplicates) {}
    // ~CStringArray N 0x1002bf20: removeAll, then the CXArray deleted
    ~StringArray() { removeAll(); }

    // add N 0x1002bc30: with the flag and contains (vt 0x10) true nothing, else a new CXString
    // appended (CXArray::add, vt 0x2c)
    void add(const std::string& s);
    // remove N 0x1002bd00: the CXArray's clone (vt 0x18, a new CXArray with the same pointers,
    // never freed) is walked to its count; every element operator== (case sensitive) the
    // argument is taken out of the array (CXArray::remove, vt 0x40: the first slot holding that
    // pointer, removeAt shifts the rest down) and deleted. the walk is on the clone, so no
    // element is skipped
    void remove(const std::string& s);
    // removeAll N 0x1002bdd0: each deleted, then CXArray::removeAll (vt 0x54)
    void removeAll();
    // contains N 0x1002be20: equalsIgnoreCase with one of them
    bool contains(const std::string& s) const;
    // getSize N 0x1002bf00: the count
    int getSize() const { return (int)items_.size(); }

    const std::string& at(int i) const { return *items_[(size_t)i]; }
    // the clones remove leaves behind (their pointers dangle once the strings are deleted)
    int leakedClones() const { return leaked_; }

private:
    bool noDup_;
    std::vector<std::unique_ptr<std::string>> items_;
    int leaked_ = 0;
};

}
