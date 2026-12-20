// riu's CXArray / CXVector code that differs from the other games' (RiU-piklib71/PIKLIB71.dll, read with rea ghidra).
// the rest is xvalues.cpp's
#include "engine/game_coll_riu.h"
#include "engine/xvalues.h"
#include "objects/behaviour.h"

#include <algorithm>

namespace bloomoo::engine {

// CXArray::insertAt(i, p) 0x100a5ef0 (vt 0x34; CXVector::insertAt 0x100a6350 the same body): doubleSize (vt 0x20)
// while the int capacity (+0xc) times the float factor (+0x14) is below the count (+0x10) as a float, so the grow is
// for the count, not for i (rikn 0x1002c9c0 and riwc 0x100eb020 test i). the shift starts at getSize (vt 0x54, the
// count): while i < k, arr[k] = arr[k - 1], k - 1; then arr[i] = p and count + 1, no grow test after. i above the
// count shifts nothing and writes past the elements (outside the slots past the capacity), i below 0 reads and
// writes before the slots: strict stops there, the guard leaves those slots and still counts
void xarrayInsertAtRiu(XArraySlots& a, int32_t i, void* p) {
    // the x87 product of an int and a float is exact; a double holds it for capacities under 2^29
    while ((double)a.capacity() * (double)a.factor < (double)(float)a.count) {
        if (a.capacity() == 0) {
            if (objects::strictMode()) objects::strictCrash("CXArray::insertAt 0x100a5ef0 (capacity 0: doubleSize forever)");
            return;
        }
        a.doubleSize();
    }
    for (int32_t k = a.count; i < k; k--) {
        if (k - 1 < 0) {
            if (objects::strictMode()) objects::strictCrash("CXArray::insertAt 0x100a5ef0 (reads before the slots)");
            break;
        }
        if (k >= a.capacity()) {
            if (objects::strictMode()) objects::strictCrash("CXArray::insertAt 0x100a5ef0 (a slot past the buffer)");
            continue;
        }
        a.slots[(size_t)k] = a.slots[(size_t)(k - 1)];
    }
    if (i < 0 || i >= a.capacity()) {
        if (objects::strictMode()) objects::strictCrash("CXArray::insertAt 0x100a5ef0 (writes outside the slots)");
    } else {
        a.slots[(size_t)i] = p;
    }
    a.count++;
}

namespace {
// CXRect::IsInRect(CXPoint) 0x10089ae0 (listing): l <= x <= r and t <= y <= b, the right and bottom edges inside
bool inRectRiu(const XRect& q, int32_t x, int32_t y) { return q.l <= x && x <= q.r && q.t <= y && y <= q.b; }
// CXRect::addRect 0x1008a3b0 (listing): a new CXRect(l, t, r, b) added (vt 0x24) when t < b and l < r
void addRectRiu(std::vector<XRect>& a, int32_t l, int32_t t, int32_t r, int32_t b) {
    if (t < b && l < r) a.emplace_back(l, t, r, b);
}
}

bool xrectIsInRectRiu(const XRect& q, int32_t x, int32_t y) { return inRectRiu(q, x, y); }

// CXRect::sub(CXRect) 0x10089d60, the listing block by block (the labels are its addresses): a new CXArray(5, 0.75);
// Common(o) (0x10089c50) empty either way gives it back empty; else the cases below, each adding its pieces with
// addRect and returning. the points tested go through IsInRect, which takes the right and bottom edges as inside: o
// against this's BottomRight (0x10089870), this against o's RightTop (0x1008a370), BottomRight and LeftBottom
// (0x1008a390). the rest compares the edges as rikn's 0x100fbf00 does, in its own order. unreachable in riu: no caller
// is reached
std::vector<XRect> xrectSubRiu(const XRect& s, const XRect& o) {
    std::vector<XRect> a;
    const int32_t l = s.l, t = s.t, r = s.r, b = s.b;
    const int32_t ol = o.l, ot = o.t, orr = o.r, ob = o.b;
    {
        int32_t cl = std::max(l, ol), ct = std::max(t, ot), cr = std::min(r, orr), cb = std::min(b, ob);
        if (cr < cl || cb < ct) cl = ct = cr = cb = 0;
        if (cr - cl == 0 || cb - ct == 0) return a;
    }
    if (l > ol || t > ot) goto x9e7e;
    if (!inRectRiu(o, r, b)) goto x9e7e;
    addRectRiu(a, l, t, ol, b);
    addRectRiu(a, ol, t, r, ot);
    return a;
x9e7e:
    if (l < ol) goto x9f69;
    if (!inRectRiu(s, orr, ot) || b > ob) goto x9eed;
    addRectRiu(a, l, t, r, ot);
    addRectRiu(a, orr, ot, r, b);
    return a;
x9eed:
    if (l < ol) goto x9f69;
    if (t < ot) goto x9fe7;
    if (!inRectRiu(s, orr, ob)) goto x9f69;
    addRectRiu(a, l, ob, r, b);
    addRectRiu(a, orr, t, r, ob);
    return a;
x9f69:
    if (t < ot) goto x9fe7;
    if (r > orr) goto x9fe7;
    if (!inRectRiu(s, ol, ob)) goto x9fe7;
    addRectRiu(a, l, t, ol, b);
    addRectRiu(a, ol, ob, r, b);
    return a;
x9fe7:
    if (l < ol) goto xa016;
    if (t < ot || r > orr || b < ob) goto xa012;
    addRectRiu(a, l, ob, r, b);
    return a;
xa012:
    if (l > ol) goto xa054;
xa016:
    if (t < ot || r < orr || b < ob) goto xa050;
    addRectRiu(a, l, t, ol, b);
    addRectRiu(a, ol, ob, orr, b);
    addRectRiu(a, orr, t, r, b);
    return a;
xa050:
    if (l < ol) goto xa0c0;
xa054:
    if (t > ot || r > orr || b < ot) goto xa0b8;
    if (b > ob) goto xa0b8;
    // a new CXRect(l, t, r, o.t) added (vt 0x24) as it is, no size test
    a.emplace_back(l, t, r, ot);
    return a;
xa0b8:
    if (l > ol) goto xa161;
xa0c0:
    if (t > ot || r < orr || b < ot || b > ob) goto xa11b;
    addRectRiu(a, l, t, ol, b);
    addRectRiu(a, ol, t, orr, ot);
    addRectRiu(a, orr, t, r, b);
    return a;
xa11b:
    if (l > ol) goto xa161;
    if (t < ot || r < orr || b > ob) goto xa15d;
    addRectRiu(a, l, t, ol, b);
    addRectRiu(a, orr, t, r, b);
    return a;
xa15d:
    if (l < ol) goto xa19e;
xa161:
    if (t > ot || r > orr || b < ob) goto xa19a;
    addRectRiu(a, l, t, r, ot);
    addRectRiu(a, l, ob, r, b);
    return a;
xa19a:
    if (l >= ol) goto xa20e;
xa19e:
    if (t >= ot || r <= orr || b <= ob) goto xa20e;
    addRectRiu(a, l, t, ol, ot);
    addRectRiu(a, ol, t, r, ot);
    addRectRiu(a, ol, ob, r, b);
    addRectRiu(a, orr, ot, r, ob);
    return a;
xa20e:
    if (l > ol) goto xa2ab;
    if (t < ot || r < ol || r > orr || b < ot || b > ob) goto xa242;
    addRectRiu(a, l, t, ol, b);
    return a;
xa242:
    if (l > ol) goto xa2ab;
    if (t > ot || r < ol || r > orr || b < ob) goto xa2a3;
    addRectRiu(a, l, t, r, ot);
    addRectRiu(a, l, ot, ol, ob);
    addRectRiu(a, l, ob, r, b);
    return a;
xa2a3:
    if (l < ol) return a;
xa2ab:
    if (l > orr || t < ot || r < orr || b > ob) goto xa2d7;
    addRectRiu(a, orr, t, r, b);
    return a;
xa2d7:
    if (l < ol) return a;
    if (l > orr || t > ot || r < orr || b < ob) goto xa308;
    addRectRiu(a, orr, t, r, b);
    return a;
xa308:
    if (l < ol || l > orr || t < ot || t > ob || r < orr || b < ob) return a;
    addRectRiu(a, ol, ot, l, ob);
    addRectRiu(a, l, ot, t, ob);
    return a;
}

}
