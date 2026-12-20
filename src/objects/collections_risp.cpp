// risp's CMC_Array_Runner and CMC_Groupped_Runner (RiSP-piklib61/PIKLib61.dll, read with rea ghidra, decompile and
// instruction listing). CMC_Array holds clones (vt 0x10) of the variables in a CXVector (+0x48): add 0x10029840 (vt
// 0x28 add), insertAt 0x10029860 (vt 0x38), removeAt 0x10029890 and changeAt 0x100298c0 delete the old element they
// read through get 0x10029830 (CXVector::at 0x10064380: null at or past the count, no test below 0) first. no array
// signals a change (GameProfile::arrayNoOnChanged, getBehavioursList 0x10029760)
#include "script/interp_risp.h"
#include "engine/game_coll_risp.h"
#include "objects/behaviour.h"
#include "objects/collections.h"
#include "objects/container.h"
#include "script/interp.h"

namespace bloomoo::engine {

using objects::Array;
using objects::Group;
using objects::Object;
using script::Value;

namespace {
// getParameter / getParameterInteger (0x10038190 / 0x100381f0) of an index past the count: CXVector::at gives null,
// and the convert (vt 0x58) or clone (vt 0x10) after it is a call through null
bool nullParam(const script::Args& a, size_t n, const char* fn) {
    if (a.size() >= n) return false;
    if (objects::strictMode()) objects::strictCrash(fn);
    return true;
}
// CMC_Array::get 0x10029830 / CXVector::at 0x10064380 of i < 0: the slot before the block, the heap's; the delete
// (removeAt, changeAt) or clone (get) of it is the dll's crash
bool belowZero(int i, const char* fn) {
    if (i >= 0) return false;
    if (objects::strictMode()) objects::strictCrash(fn);
    return true;
}
}

bool arrayCallRisp(Array& arr, script::Ctx& ctx, const std::string& m, script::Args& a, Value& out) {
    out = {};
    const int size = (int)arr.items.size();
    if (m == "ADD") {
        // every parameter, in order, through CMC_Array::add (vt 0x40): a clone at the end
        for (size_t i = 0; i < a.size(); i++) arr.add(a[i].get());
        return true;
    }
    if (m == "GETSIZE") {
        // a new CMC_Integer("") of getSize (vt 0x54)
        out = Value::ofInt(size);
        return true;
    }
    if (m == "INSERTAT") {
        // getParameterInteger(0), getParameter(1), CMC_Array::insertAt: CXVector::insertAt 0x10064240 (listing):
        // getRealPosition (-1 is the count - 1), doubleSize while the capacity times the factor is below the count,
        // the slots from the count down to i + 1 moved up, slot i the clone, count + 1. so i == count appends; past
        // the count the clone goes to a slot the count does not reach and the slot [count] (what removeAt, removeAll or
        // new[] left there) becomes the last element (collections_block.cpp); below 0 it writes before the block:
        // strict stops, the guard drops that store and still counts
        if (nullParam(a, 2, "CMC_Array_Runner::run 0x10029c07 (insertAt of a null parameter)")) return true;
        const int i = a[0].toInt();
        arr.listInsertAt(i, objects::arrayElem(a[1]));
        return true;
    }
    if (m == "REMOVEAT") {
        // getParameterInteger(0), CMC_Array::removeAt: get(i) deleted when not null (vt 0), then CXVector::removeAt
        // 0x10064300 (getRealPosition, then only 0 <= i < count). past the count: nothing. below 0 the delete of the
        // slot before the block
        if (nullParam(a, 1, "CMC_Array_Runner::run 0x10029c89 (removeAt of a null parameter)")) return true;
        const int i = a[0].toInt();
        if (belowZero(i, "CMC_Array::removeAt 0x10029890 (delete of the slot before the block)")) return true;
        arr.removeAtElem(i, true);
        return true;
    }
    if (m == "CHANGEAT") {
        // getParameterInteger(0), getParameter(1), CMC_Array::changeAt: get(i) deleted, then CXVector::setAt
        // 0x10063ed0 of the clone, only 0 <= i < count (past it the clone is lost)
        if (nullParam(a, 2, "CMC_Array_Runner::run 0x10029cf6 (changeAt of a null parameter)")) return true;
        const int i = a[0].toInt();
        if (belowZero(i, "CMC_Array::changeAt 0x100298c0 (delete of the slot before the block)")) return true;
        arr.changeAtElem(i, objects::arrayElem(a[1]), true);
        return true;
    }
    if (m == "REMOVEALL") {
        // CMC_Array::removeAll 0x10029900: every element deleted, CXVector::removeAll 0x10064340 (the slots cleared)
        arr.removeAllElems();
        return true;
    }
    if (m == "GET") {
        // getParameterInteger(0), CMC_Array::get, its clone (vt 0x10) when not null: null past the count (no "NULL")
        if (nullParam(a, 1, "CMC_Array_Runner::run 0x10029dc3 (get of a null parameter)")) return true;
        const int i = a[0].toInt();
        if (belowZero(i, "CMC_Array::get 0x10029830 (the slot before the block)")) return true;
        if (i < size) out = arr.items[(size_t)i];
        return true;
    }
    script::runnerRunRisp(arr, ctx, m, a);
    return true;
}

bool groupCallRisp(Group& grp, script::Ctx& ctx, const std::string& m, script::Args& a, Value& out) {
    out = {};
    // CMC_Scene::getObject 0x10038c90 of the runner's scene (+0x18): the group's own, not the calling line's
    objects::Container* c = grp.container();
    // ADD and ADDCLONE: every parameter's getParameterString (vt 0x38), CMC_Scene::getObject of it, CMC_Groupped::add
    // 0x100321e0 of a found one (the CXVector's contains, then add: each object once). ADDCLONE is the same code: it
    // adds the named object, no clone
    if (m == "ADD" || m == "ADDCLONE") {
        for (size_t i = 0; i < a.size(); i++)
            if (Object* o = c ? c->getObject(a[i].toStr()) : nullptr) grp.add(o, c);
        return true;
    }
    if (m == "REMOVE") {
        // getParameterString(0) with no count test, getObject, CMC_Groupped::remove 0x10032210 (CXVector::remove
        // 0x100642b0: the first slot holding it)
        if (nullParam(a, 1, "CMC_Groupped_Runner::run 0x1003240d (remove of a null parameter)")) return true;
        if (Object* o = c ? c->getObject(a[0].toStr()) : nullptr)
            for (auto it = grp.members.begin(); it != grp.members.end(); ++it)
                if (it->obj == o) {
                    grp.members.erase(it);
                    break;
                }
        return true;
    }
    if (m == "REMOVEALL") {
        grp.members.clear();
        return true;
    }
    if (m == "GETSIZE") {
        out = Value::ofInt((int)grp.members.size());
        return true;
    }
    if (m == "GETNAME") {
        // getParameterInteger(0), CMC_Groupped::get 0x10032230 (i < getSize, then CXVector::at: no test below 0), a
        // new CMC_String of the member's name; null past the end
        if (nullParam(a, 1, "CMC_Groupped_Runner::run 0x10032579 (getName of a null parameter)")) return true;
        const int i = a[0].toInt();
        if (belowZero(i, "CMC_Groupped::get 0x10032230 (the slot before the block)")) return true;
        if (i < (int)grp.members.size()) out = Value::ofStr(grp.members[(size_t)i].name);
        return true;
    }
    // any other name, CMC_Runner's too: every member's runner (getRunner, +0x44) run(name, the vector), null
    grp.sendToMembers(ctx, m, a);
    return true;
}

}
