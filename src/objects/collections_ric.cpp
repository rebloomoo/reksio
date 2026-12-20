// ric's CMC_Array_Runner handlers that differ from the other games' (RiC-Patched/PIKLIB8.dll, read with rea ghidra,
// decompile and instruction listing). insertAt, removeAt and mind are riwc's (collections_riwc_ric.cpp), the rest rikn /
// rikwa's (collections.cpp)
#include "engine/game_coll_ric.h"
#include "engine/runners_riwc_ric.h"
#include "objects/behaviour.h"
#include "objects/collections.h"

namespace bloomoo::engine {

using objects::Array;
using script::Value;

static bool missingArgRic(const script::Args& a, size_t n, const char* fn) {
    if (a.size() >= n) return false;
    if (objects::strictMode()) objects::strictCrash(fn);
    return true;
}

bool arrayCallRic(Array& arr, const std::string& m, script::Args& a, Value& out) {
    out = {};
    const int size = (int)arr.items.size();
    // changeAt 0x10045570 (inlined in run 0x10044880 case 5): getParameterInteger(0), getParameter(1), then
    // CMC_Array::changeAt 0x10041f10 (vt 0x9c) with no index test: get 0x10041b50 reads the slot (+0x48's data
    // + i * 4) unchecked, CXVector::setAt 0x100e3230 stores the clone for 0 <= i < size only, the slot read first is
    // deleted when it is not null (vt 0 (1)), and onChanged(i) always. riwc's 0x10047eb0 tests i < size first. a
    // slot past the elements holds the heap's word where new[] left it (the CXVector ctor 0x100e2f20 clears nothing),
    // or a pointer removeAt 0x100e3140 left there; before the block it is the heap's
    if (m == "CHANGEAT") {
        if (missingArgRic(a, 2, "CMC_Array_Runner::changeAt 0x10045570")) return true;
        const int i = a[0].toInt();
        if (i < 0) {
            if (objects::strictMode()) objects::strictCrash("CMC_Array::changeAt 0x10041f10 (delete of a slot before the elements)");
            return true;
        }
        // past the size the slot read is what the list left there (collections_block.cpp): 0 deletes nothing, the old
        // last element after a REMOVEAT / REMOVE of one before it is deleted while it is still counted, a pointer
        // deleted already or the heap's word is the dll's fault (strict stops). the clone is not stored there.
        // riu's changeAt 0x10037480 is this body too
        arr.changeAtElem(i, objects::arrayElem(a[1]), false);
        arr.onChanged(i);
        return true;
    }
    // get 0x100455e0 (from run 0x10044880 case 7): getParameterInteger(0) and only i < getSize (vt 0xc4) tested, no
    // lower bound (riwc 0x1004b0f0 and rikn / rikwa also test -1 < i): a negative i reads a pointer before the block
    // and copyVariable reads through it. strict stops; the guard gives what an index outside gives, "NULL"
    if (m == "GET") {
        if (missingArgRic(a, 1, "CMC_Array_Runner::get 0x100455e0")) {
            out = Value::ofStr("NULL");
            return true;
        }
        const int i = a[0].toInt();
        if (i < 0) {
            if (objects::strictMode()) objects::strictCrash("CMC_Array_Runner::get 0x100455e0 (a slot before the elements)");
            out = Value::ofStr("NULL");
            return true;
        }
        out = i < size ? arr.items[i] : Value::ofStr("NULL");
        return true;
    }
    return arrayCallRiwcRic(arr, m, a, out);
}

// CMC_MultiArray_Runner::safeGet 0x1007f9b0: the indices, get (vt 0x94); a null cell gives an INTEGER 0 (the shared
// code), a set one a new DOUBLE of CMC_Double::getValue 0x10062610 on it: its +0x50..+0x57 read as a double, whatever
// the cell's type (riwc 0x10086bc0 copies the cell). a DOUBLE gives its value; an INTEGER its value in the low dword
// and +0x54 in the high one, 0 (the clone 0x10078c40 makes it with CMC_Integer(CXString) 0x10078500, which clears it);
// a STRING its CXString, the vtable 0x1010725c low and the length high; a BOOL its two bytes, then two bytes of
// padding and four past the 0x54 byte object, the heap's: strict stops, the guard takes them as 0. unreachable in
// ric: no ric script calls SAFEGET
Value multiArraySafeGetRic(const Value& cell) {
    uint32_t lo = 0, hi = 0;
    switch (cell.type) {
    case script::VType::Dbl: return Value::ofDbl(cell.d);
    case script::VType::Int: lo = (uint32_t)cell.i; break;
    case script::VType::Str:
        lo = 0x1010725cu;
        hi = (uint32_t)cell.s.size();
        break;
    case script::VType::Bool:
        if (objects::strictMode()) objects::strictCrash("CMC_MultiArray_Runner::safeGet 0x1007f9b0 (a BOOL cell: heap bytes)");
        lo = cell.b ? 1u : 0u;
        break;
    default: break;
    }
    const uint64_t bits = (uint64_t)hi << 32 | lo;
    double d;
    __builtin_memcpy(&d, &bits, 8);
    return Value::ofDbl(d);
}

}
