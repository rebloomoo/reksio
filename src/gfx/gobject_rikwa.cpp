#include "gfx/gobject_rikwa.h"

namespace bloomoo::gfx {

HeapPtr& mmxArray() {
    static HeapPtr p = nullptr;
    return p;
}

void initializeMmxArray() {
    if (mmxArray()) return;
    const char* fn = "CGraphicsObject::__initialize_mmx_array W 0x100badf0";
    HeapPtr t = heapNew(0x800, fn);
    mmxArray() = t;
    // the loop counts a 64 bit index (ADD / ADC) from 0 while below 0x100; each entry is the
    // index shifted in by 16 three times (SHLD / SHL / OR): the low word in all four words
    for (uint32_t i = 0; i < 0x100; i++)
        for (int k = 0; k < 4; k++) heapWr16(t, (int64_t)i * 8 + k * 2, (uint16_t)i, fn);
}

HeapPtr getMmxArray() { return mmxArray(); }

void doneMmxArray() {
    if (mmxArray()) {
        heapDelete(mmxArray(), "CGraphicsObject::__done_mmx_array W 0x100baea0");
        mmxArray() = nullptr;
    }
}

void releaseGraphicsRikwa() {
    if (mulArray()) {
        heapDelete(mulArray(), "CGraphicsObject::ReleaseGraphics W 0x100bd1a0 (the mul array)");
        mulArray() = nullptr;
    }
    if (mmxArray()) {
        heapDelete(mmxArray(), "CGraphicsObject::ReleaseGraphics W 0x100bd1a0 (the mmx table)");
        mmxArray() = nullptr;
    }
}

}
