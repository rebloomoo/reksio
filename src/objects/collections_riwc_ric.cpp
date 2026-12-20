// the CMC_Array_Runner handlers riwc's and ric's dlls share and rikn / rikwa's do not (RiWC-Patched/BlooMooDLL.dll,
// read with rea ghidra; the addresses below are riwc's). ric's PIKLIB8.dll inlines them in run 0x10044880 with the
// same CMC_Array::insertAt 0x10041eb0, removeAt 0x10041ee0 and CXVector bodies, mind 0x100463c0 the same. the handlers
// check no index, unlike rikn / rikwa's: what an index does is CMC_Array's and CXVector's. the rikn / rikwa ones are
// in collections.cpp, riwc's own changeAt in collections_riwc.cpp, ric's in collections_ric.cpp
#include "engine/runners_riwc_ric.h"
#include "objects/behaviour.h"
#include "objects/collections.h"

namespace bloomoo::engine {

using objects::Array;
using script::Value;

static bool missingArg(const script::Args& a, size_t n, const char* fn) {
    if (a.size() >= n) return false;
    if (objects::strictMode()) objects::strictCrash(fn);
    return true;
}

bool arrayCallRiwcRic(Array& arr, const std::string& m, script::Args& a, Value& out) {
    out = {};
    // insertAt 0x1004aff0: getParameterInteger(0), getParameter(1), CMC_Array::insertAt 0x10047e50 (vt 0x9c) with the
    // clone, no bounds check, then onChanged(i). riwc's +0x48 is a plain CXArray (ctor 0x100476b0 calls CXArray::CXArray
    // 0x100eaf30), so vt 0x3c is CXArray::insertAt 0x100eb020: the grow for i, the shift from slot [capacity] (one past
    // the block) down to i + 1, slot i, count + 1. ric's (0x10041eb0) and riu's (0x10037420, vt 0x34) list is a
    // CXVector: CXVector::insertAt 0x100e3080 / 0x100a6350, the grow for the count, the shift from the count. either
    // way i == size appends and i past the size stores in a slot the count does not reach while the count still grows
    // by one, the slot [size] (0, the old last element after a removal, the heap's) the new last element
    // (collections_block.cpp). below 0 it writes before the block: strict stops, the guard drops that store
    if (m == "INSERTAT") {
        if (missingArg(a, 2, "CMC_Array_Runner::insertAt 0x1004aff0")) return true;
        const int i = a[0].toInt();
        arr.listInsertAt(i, objects::arrayElem(a[1]));
        arr.onChanged(i);
        return true;
    }
    // removeAt 0x1004b040: getParameterInteger(0), CMC_Array::removeAt 0x10047e80 (vt 0xa4): get(i) 0x10047af0
    // reads the slot without a check, CXArray::removeAt 0x100ebe20 takes only 0 <= i < size, then the
    // slot's object is deleted (ric 0x10041ee0 / 0x100e3140, riu 0x10037450 / 0x100a6410 the same). at the size
    // after a removal the slot is the old last element: deleted while it is still counted (its slot dangles,
    // collections_block.cpp); a null slot deletes nothing; a pointer deleted already or the heap's word is the
    // dll's fault (strict stops). no onChanged
    if (m == "REMOVEAT") {
        if (missingArg(a, 1, "CMC_Array_Runner::removeAt 0x1004b040")) return true;
        arr.removeAtElem(a[0].toInt(), false);
        return true;
    }
    // mind 0x1004be90: the DOUBLE elements from 1000000.0 as rikn's, but the test is fcom v, [min] / test ah, 1 /
    // jz (0x1004beea): the minimum taken when v < min or the two are unordered, so a NaN element becomes the
    // minimum and the next double after it replaces it. rikn's (fcomp of min against v, test ah, 0x41) skips a NaN.
    // unreachable in riwc and ric: no reached script of either calls MIND
    if (m == "MIND") {
        double r = 1000000.0;
        for (auto& v : arr.items)
            if (v.type == script::VType::Dbl && !(v.d >= r)) r = v.d;
        out = Value::ofDbl(r);
        return true;
    }
    return false;
}

}
