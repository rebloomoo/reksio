#pragma once
// ARRAY (CMC_Array), MULTIARRAY (CMC_MultiArray), GROUP (CMC_Groupped)
#include "objects/archive.h"
#include "objects/object.h"

#include <map>

namespace bloomoo::objects {

// CMC_Integer / String / Bool / Double::store (vt 0xe0): << type id, << value (ARRAY SAVE's elements)
void storeValue(std::string& d, const Value& v);
// their restore (vt 0xe4) for a variable of type t at off: the value only, no type id
// boolDword: a BOOL's whole restored dword (CMC_Bool::restore's >> int over +0x50..+0x53)
void restoreValue(const std::string& d, size_t& off, VType t, Value& out, uint32_t* boolDword = nullptr);

// an element as CMC_Array::add stores it: the variable's own copy (clone, vcall +0x18)
Value arrayElem(const Value& v);

class Array : public Object {
public:
    Array(Container* c, const script::CnvElement* e);
    // getBehavioursList 0x1000308a (riu's 0x1007b810 has no ONCHANGED: GameProfile::arrayNoOnChanged)
    std::vector<std::string> signalNames() const override;
    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;
    // the run switch's later cases (_min on), a function of their own as Variable::callLater is (variable.h)
    virtual Value callLater(script::Ctx& ctx, const std::string& method, script::Args& args, Container* c, int size);
    // virtual as callLater is: an indirect call wasm-opt cannot fold back in (a noinline direct call it does)
    virtual Value callLast(script::Ctx& ctx, const std::string& method, script::Args& args, Container* c, int size);
    std::unique_ptr<Object> cloneObject() override;

    std::vector<Value> items;  // +0x48, each element keeps its own type
    bool valid(int i) const { return i >= 0 && i < (int)items.size(); }
    int marker = -1;            // +0x4c, -1 after the ctor and RESETMARKER
    bool sendOnChange = false;  // +0x50, SENDONCHANGE

    // add 0x100023b0: a copy goes to the end, then onChanged(size - 2)
    void add(const Value& v);
    // onChanged 0x10002702: with SENDONCHANGE and an ONCHANGED behaviour, ONCHANGED^index or
    // the plain signal when nobody took it
    void onChanged(int index);
    // CMC_Array::load 0x10007270 / save 0x10004c4b: u32 count, then per element its type id
    // (1 int, 2 string as u32 length + bytes, 3 bool as u32, 4 double as i32 v * 10000) and value
    bool load(const std::string& path);
    void save(const std::string& path) const;
    // CMC_Array::serialize 0x10004dd1 (vt 0x98, STOREBINARY's tree)
    void serialize(XArchive& ar);
    // vt 0x98: CMC_Object::serialize 0x100016bd first, then the body above
    void archive(XArchive& ar) override {
        serializeBase(ar);
        serialize(ar);
    }
    // compareArr N 0x1003a8a0 / W 0x1003acf0 (vt 0x134): false when the other's size (its vt 0xd8)
    // differs; else false at the first position whose element equals (vt 0xb4) the other's, true
    // when none does. a missing object or one that is no ARRAY is a call through its vtable
    bool compareArr(Object* other) const;
    int find(const Value& v) const;         // 0x100010d2
    int reverseFind(const Value& v) const;  // 0x10006000
    std::string toString() const;           // 0x10004057, elements joined with ','

    // ---- the list block (+0x48) as the dll's CXArray / CXVector leaves it (collections_block.cpp) ----
    // every slot of the block holds an element's id (its object pointer), 0 (null) or the heap's word; the slots
    // past the count keep what removeAt (the old last pointer), removeAll and the grows left there, so the
    // functions that read a slot without testing the index reach them. items stays the counted elements' values
    static constexpr uint32_t kSlotNull = 0, kSlotHeap = 0xffffffffu, kSlotFreed = 0x80000000u;
    struct Block {
        std::vector<uint32_t> slots;  // the block (past the capacity only what a store past it put there)
        int cap = 0;                  // +0x18
        size_t count = (size_t)-1;    // items.size() when the block was last in step with items
        std::map<uint32_t, Value> parked;  // elements alive only in slots past the count
        std::map<uint32_t, Value> gone;    // deleted elements still in a counted slot: what the freed memory held
        uint32_t next = 1;
        bool aliased = false;  // an element in more than one counted slot
    };
    Block blk;
    // what an unchecked read of slot i finds
    enum class SlotKind { Elem, Null, Freed, Heap };
    struct SlotRead {
        SlotKind kind = SlotKind::Heap;
        Value* v = nullptr;  // Elem: the element; Freed: what its memory held when known
        uint32_t id = 0;
    };
    void blockSync();
    SlotRead slotAt(int i);
    // after the element a read found was changed in place: its other counted slots and its parked copy follow
    void touched(const SlotRead& r);
    // CMC_Array::add's list add (vt 0x2c), the grow after it
    void listAdd(const Value& v);
    // the list's insertAt (vt 0x3c) of a new element at i, by the game's ListKind
    void listInsertAt(int i, const Value& v);
    // the list's removeAt (vt 0x44): only 0 <= i < count (risp: -1 is count - 1)
    void listRemoveAt(int i);
    // the list's setAt (vt 0x38) of an id at i, the old slot back (0 where nothing was stored)
    uint32_t listSetAt(int i, uint32_t id);
    // an element's delete (vt 0 (1)): its slots hold a freed pointer from then on
    void deleteElem(uint32_t id, const char* fn);
    // CMC_Array::removeAll: every counted slot's element deleted, then the list's removeAll
    void removeAllElems();
    // CMC_Array::removeAt(i): get(i) read first (unchecked, or null past the count where get tests it), the list's
    // removeAt, the element read deleted
    void removeAtElem(int i, bool getChecked);
    // CMC_Array::changeAt(i, v): get(i), the list's setAt of a clone (lost where setAt stores nothing), the element
    // read deleted. getChecked: get gives null past the count (risp)
    void changeAtElem(int i, const Value& v, bool getChecked);
    // CMC_Array::swap(i, j): setAt(j, slot i) read unchecked, setAt(i, the old j)
    void swapSlots(int i, int j);

private:
    uint32_t newId() { return blk.next++ & ~kSlotFreed; }
    std::map<uint32_t, Value> snapValues() const;
    void rebuild(const std::map<uint32_t, Value>& vals);
    void doubleSize();
    std::string resolve(const std::string& file) const;
};

class MultiArray : public Object {
public:
    MultiArray(Container* c, const script::CnvElement* e);
    std::vector<std::string> signalNames() const override { return {"ONINIT", "ONDONE", "ONSIGNAL"}; }
    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;

    ~MultiArray() override;  // 0x10070300: removeAll, both tables deleted

    int dimensions = 2;           // +0x4c, DIMENSIONS
    std::vector<int> sizes;       // +0x54, 16 per dimension at first, doubled on demand
    bool hasSizes = true;         // +0x54 is not null
    int totalCells = 0;           // +0x48, the product of the sizes (int, wrapping)
    // +0x50: the dll keeps a dense table of totalCells slots; only the set ones are kept here
    std::map<long long, Value> cells;
    bool hasTable = true;         // +0x50 is not null

    // getIndex 0x1000613b: c[1] * sizes[0] + c[0], whatever the dimension count
    int index(const std::vector<int>& c) const;
    void validateSize(const std::vector<int>& c);  // 0x100033e1
    void set(const std::vector<int>& c, const Value& v);  // 0x10005074
    const Value* get(const std::vector<int>& c) const;    // 0x10001523
    void load(const std::string& path);   // 0x10003ab2
    void save(const std::string& path) const;  // 0x1000271b
    // CMC_MultiArray::serialize 0x1000268f (vt 0x98): empty, not even CMC_Object's part
    void serialize(XArchive&) {}
    // vt 0x98 is the empty body itself: not even CMC_Object's part
    void archive(XArchive&) override {}

private:
    void reset();
    // removeAll 0x1006fc20: every set cell of the table deleted
    void removeAll();
    // a null +0x54 or +0x50 the dll reads through: strict mode stops, true for the guard
    bool noSizes(const char* fn) const;
    bool noTable(const char* fn) const;
};

class Group : public Object {
public:
    Group(Container* c, const script::CnvElement* e);
    // a group made by CNVLOADER (the CMC_Groupped(name, container) ctor 0x10004921)
    Group(Container* c, std::string name);
    std::vector<std::string> signalNames() const override { return {"ONINIT", "ONDONE", "ONSIGNAL"}; }
    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;
    Value callLacking(script::Ctx& ctx, const std::string& method, script::Args& args) override {
        return sendToMembers(ctx, method, args);
    }
    // the fan-out of run(CXString): every member's runner by name, the result dropped, null
    Value sendToMembers(script::Ctx& ctx, const std::string& method, script::Args& args);
    std::unique_ptr<Object> cloneObject() override;
    // toString N 0x10060c70 / W 0x100610f0 (vt 0x1c): CXString("") += each member's vt 0x1c
    // (operator+=(CXString&)), += "," (operator+=(char*)) before every one but the first.
    // unreachable in RiKN/RiKwA: the dll's only callers of a vt 0x1c on an object of any type are
    // this and CMC_Internet's VARSERVER; no GROUP is a member of a read group (the one group in a
    // group, RiKwA GRBOSS2, is never converted) and no object is named VARSERVER
    CxBuf toStringBuf() const override;

    // +0x48 holds object pointers; here the pointer with its name and the container it was
    // found in, so a member deleted since is noticed instead of dereferenced
    struct Member {
        Object* obj;
        std::string name;
        Container* where;
    };
    std::vector<Member> members;
    int marker = -1;  // +0x4c
    // the CXVector's slots past the count (collections_block.cpp): what remove (the old last pointer) and removeAll
    // left there; an empty name with no object is a null slot, heap marks the heap's word
    struct Stale {
        Member m{nullptr, "", nullptr};
        bool heap = true;
    };
    std::vector<Stale> stale;
    int cap = 0x65;
    size_t staleCount = (size_t)-1;  // members.size() when stale was last in step
    void staleSync();
    void staleAdd();          // a slot taken by an add at the count
    void removeMemberAt(size_t k);  // CXVector::removeAt / remove of member k
    void staleRemoveAll();    // CXVector::removeAll
    // slot i past the count as an unchecked read finds it: null for the heap's word or a null slot
    const Member* staleAt(int i) const;

    void add(Object* o, Container* where);  // 0x1000306c, once
    void append(Object* o, Container* where);
    void addGone(Object* o);  // a freed object's pointer: kept, its name never read
    Object* live(const Member& m) const;
    std::vector<std::string> names() const;
};

// CMC_CNVLoader::load 0x100065dc: the file's objects are created in c and gathered in a GROUP
// named like the file; nothing happens when an object of that name is already there.
// release 0x100059f7: the group's behaviours, then its other members and their clones, then
// the group itself leave c
void cnvLoaderLoad(Container* c, const std::string& file);
void cnvLoaderRelease(Container* c, const std::string& name);
// riu's (cnvloader_riu.cpp)
void cnvLoaderLoadRiu(Container* c, const std::string& file);
void cnvLoaderReleaseRiu(Container* c, const std::string& name);
// risp's (cnvloader_risp.cpp)
void cnvLoaderLoadRisp(Container* c, const std::string& file);
void cnvLoaderReleaseRisp(Container* c, const std::string& name);

// the target's vt 0xa4 called with one pointer (collections.cpp has the table by type): Clean
// returns as called, Unbalanced takes no argument (the caller's stack is 4 bytes off after it),
// Crash is a crash or a pointer the dll keeps
enum class A4 { Clean, Unbalanced, Crash };
A4 targetA4(Object* t, const Value& arg);

}
