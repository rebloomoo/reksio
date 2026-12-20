// CXArray::insertAt of the vc6 dlls (RiWC-Patched/BlooMooDLL.dll 0x100eb020, listing read with rea ghidra; ric's
// PIKLIB8.dll 0x100e24d0 decompiles the same). the addresses below are riwc's
#include "engine/runners_riwc_ric.h"
#include "engine/xvalues.h"
#include "objects/behaviour.h"

namespace bloomoo::engine {

// CXArray::insertAt(i, p) 0x100eb020 (vt 0x3c). i goes on the x87 stack (fild) and is kept as a float
// (fst float [esp + 4], 0x100eb028). the first test is against the exact i: fcompp of i with the int
// capacity (+0x18) times the float factor (+0x10), test ah, 0x41: no grow when i is below or equal. then
// vt 0x28 (doubleSize) and again while capacity * factor < the float i (fcomp float, test ah, 1), so an
// i that its float rounds up grows once more than rikn's double compare would. the shift starts at
// k = capacity: while capacity > i, arr[k] = arr[k - 1] and --k > i (0x100eb061..0x100eb070), so the
// first store is arr[capacity], one slot past the buffer (rikn 0x1002c9c0 starts at capacity - 1). then
// arr[i] = p and count + 1 with no grow test. the store past the buffer is a strict stop; the guard drops
// it and goes on with the rest of the shift
void xarrayInsertAtRiwcRic(XArraySlots& a, int32_t i, void* p) {
    const float fi = (float)i;
    // the x87 product of an int and a float is exact; a double holds it for capacities under 2^29
    if ((double)a.capacity() * (double)a.factor < (double)i) {
        do {
            if (a.capacity() == 0) {
                if (objects::strictMode()) objects::strictCrash("CXArray::insertAt 0x100eb020 (capacity 0: doubleSize forever)");
                return;
            }
            a.doubleSize();
        } while ((double)a.capacity() * (double)a.factor < (double)fi);
    }
    int32_t k = a.capacity();
    if (k > i) {
        do {
            if (k - 1 < 0) {
                if (objects::strictMode()) objects::strictCrash("CXArray::insertAt 0x100eb020 (reads before the slots)");
                break;
            }
            if (k >= a.capacity()) {
                if (objects::strictMode()) objects::strictCrash("CXArray::insertAt 0x100eb020 (arr[cap]: one slot past the buffer)");
            } else {
                a.slots[(size_t)k] = a.slots[(size_t)(k - 1)];
            }
            --k;
        } while (k > i);
    }
    if (i < 0 || i >= a.capacity()) {
        if (objects::strictMode()) objects::strictCrash("CXArray::insertAt 0x100eb020 (writes outside the slots)");
    } else {
        a.slots[(size_t)i] = p;
    }
    a.count++;
}

}
