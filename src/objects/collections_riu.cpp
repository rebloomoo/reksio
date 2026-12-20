// riu's CMC_Array_Runner handlers that differ from the other games' (RiU-piklib71/PIKLIB71.dll, read with rea ghidra,
// decompile and instruction listing). changeAt is ric's (collections_ric.cpp: CMC_Array::changeAt 0x10037480 also
// reads its slot unchecked), insertAt and removeAt riwc's and ric's (collections_riwc_ric.cpp), the rest rikn / rikwa's
// (collections.cpp). no riu array signals a change (GameProfile::arrayNoOnChanged)
#include "engine/game_coll_riu.h"
#include "objects/behaviour.h"
#include "objects/collections.h"
#include "script/interp.h"

namespace bloomoo::engine {

using objects::Array;
using script::Value;

bool arrayCallRiu(Array& arr, script::Ctx& ctx, const std::string& m, script::Args& a, Value& out) {
    out = {};
    // get 0x10039080: getParameterInteger(0) (read past the vector without one), CMC_Array::get 0x10037200 (vt 0x60):
    // the slot (+0x38's data + i * 4) with no test at all (rikn / riwc test both ends, ric i < size), copyVariable of a
    // non null slot, null for a null one (no "NULL" text). a slot at or past the size holds 0 after REMOVEALL (CXArray
    // removeAll 0x100a6440 clears every slot), the element that was last before a REMOVEAT / REMOVE (removeAt 0x100a6410
    // moves the rest down and leaves the old last slot), or the heap's (the CXArray block of operator new is not
    // cleared); before 0 the heap's: strict stops, the guard gives the null of a cleared slot
    if (m == "GET") {
        if (a.empty()) {
            if (objects::strictMode()) objects::strictCrash("CMC_Array_Runner::get 0x10039080 (no argument: read past the vector)");
            return true;
        }
        // the slot as the list left it (collections_block.cpp): an element (the old last one at the size after a
        // REMOVEAT / REMOVE of one before it) gives its copy, a null slot null; a deleted element's or the heap's
        // word is the dll's fault: strict stops, the guard gives null
        const Array::SlotRead r = arr.slotAt(a[0].toInt());
        if (r.kind == Array::SlotKind::Elem) {
            out = *r.v;
            return true;
        }
        if (r.kind != Array::SlotKind::Null && objects::strictMode())
            objects::strictCrash("CMC_Array::get 0x10037200 (a slot with a freed pointer or the heap's word, read unchecked)");
        return true;
    }
    // prepareMthHashSet 0x1003a170 puts id 13 (prev 0x100391d0) under "PREF" and id 15 (addClones 0x10038e80) under
    // "ADDCOLNES": PREV and ADDCLONES are not names of a riu array (runnerLacksRiuColl), these two run the shared bodies.
    // CMC_Array::prev 0x10051160 (listing): marker - n, then while it is below 0 the size added (an empty array loops for
    // ever), the shared PREV's. unreachable in riu: no riu script calls PREF or ADDCOLNES
    if (m == "PREF") {
        out = arr.call(ctx, "PREV", a);
        return true;
    }
    if (m == "ADDCOLNES") {
        out = arr.call(ctx, "ADDCLONES", a);
        return true;
    }
    return false;
}

}
