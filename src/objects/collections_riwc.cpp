// riwc's CMC_Array_Runner::changeAt (RiWC-Patched/BlooMooDLL.dll, read with rea ghidra), which differs from rikn /
// rikwa's and from ric's (collections_ric.cpp). insertAt, removeAt and mind, which ric shares, are in
// collections_riwc_ric.cpp, the rikn / rikwa ones in collections.cpp
#include "engine/game_riwc.h"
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

bool arrayCallRiwc(Array& arr, const std::string& m, script::Args& a, Value& out) {
    out = {};
    const int size = (int)arr.items.size();
    // changeAt 0x1004b080: getParameterInteger(0), getParameter(1), CMC_Array::changeAt 0x10047eb0 (vt 0xa0):
    // only i < size (signed, no lower bound): get(i), CXVector::setAt 0x100ebef0 (stores for 0 <= i < size)
    // with the clone, the old object deleted, onChanged(i). a negative i deletes what lies before the
    // block; i >= size does nothing
    if (m == "CHANGEAT") {
        if (missingArg(a, 2, "CMC_Array_Runner::changeAt 0x1004b080")) return true;
        const int i = a[0].toInt();
        if (i >= size) return true;
        if (i < 0) {
            if (objects::strictMode()) objects::strictCrash("CMC_Array::changeAt 0x10047eb0 (delete of a slot before the elements)");
            return true;
        }
        arr.changeAtElem(i, objects::arrayElem(a[1]), false);
        arr.onChanged(i);
        return true;
    }
    return arrayCallRiwcRic(arr, m, a, out);
}

}
