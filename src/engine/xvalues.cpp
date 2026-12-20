#include "engine/xvalues.h"

#include "engine/game.h"

#include "objects/behaviour.h"
#include "script/xstring.h"

#include <algorithm>
#include <cstring>

namespace bloomoo::engine {

static int32_t absInt(int32_t v) { return v < 0 ? (int32_t)(0u - (uint32_t)v) : v; }

std::string profile(Profile& p, const char* name, bool toLog, int32_t tick) {
    if (name) {
        p.start = tick;
        p.toLog = toLog ? 1 : 0;
        p.pending = name;
        p.hasPending = true;
        return "";
    }
    if (!p.hasPending) return "";
    std::string t = "Time spend in " + p.pending + ": " + script::intToString((int32_t)((uint32_t)tick - (uint32_t)p.start)) + " ms.\n";
    if (t.size() + 1 > 1024 && objects::strictMode()) objects::strictCrash("CXObject::profile 0x100fa5c0 (sprintf past the 1024 byte buffer)");
    p.pending.clear();
    p.hasPending = false;
    return t;
}

int32_t profileTick(uint32_t ms) {
    const auto tick = game().animTick;
    return (int32_t)(tick ? tick(ms) : ms);
}

int32_t XSize::AbsSum() const { return (int32_t)((uint32_t)absInt(cx) + (uint32_t)absInt(cy)); }

void XRect::Explode(int32_t dx, int32_t dy) {
    l -= dx;
    r += dx;
    t -= dy;
    b += dy;
}

XRect& XRect::Explode(int32_t n) {
    l -= n;
    t -= n;
    r += n;
    b += n;
    return *this;
}

XPoint XRect::GetCenteredPosition(const std::function<int32_t()>& width, const std::function<int32_t()>& height) const {
    XPoint p(0, 0);
    p.x = ((r - l) - width()) / 2 + l;
    p.y = ((b - t) - height()) / 2 + t;
    return p;
}

void addRect(std::vector<XRect>& arr, int32_t l, int32_t t, int32_t r, int32_t b) {
    if (t < b && l < r) arr.emplace_back(l, t, r, b);
}

// the listing N 0x100fbf00 block by block: the labels are its addresses. ebx o.l, ebp o.t, edx
// the reloaded o.r (or o.b where the listing loads it), eax this left
std::vector<XRect> XRect::sub(const XRect& o) const {
    if (auto own = game().xrectSub) return own(*this, o);
    std::vector<XRect> a;  // CXArray(5, 0.75)
    const int32_t ol = o.l, ot = o.t, orr = o.r, ob = o.b;
    // Common(o): the max of the lefts and tops, the min of the rights and bottoms, all 0 when it
    // turns inside out
    {
        int32_t cl = std::max(l, ol), ct = std::max(t, ot), cr = std::min(r, orr), cb = std::min(b, ob);
        if (cr < cl || cb < ct) cl = ct = cr = cb = 0;
        if (cr - cl == 0 || cb - ct == 0) return a;
    }
    int32_t edx;
    if (l > ol || t > ot || r < ol) goto bff5;
    edx = orr;
    if (r >= edx) goto bff9;
    if (b < ot) goto bff9;
    if (b >= ob) goto bff5;
    addRect(a, l, t, ol, b);
    addRect(a, ol, t, r, ot);
    return a;
bff5:
    edx = orr;
bff9:
    if (l < ol) goto c095;
    if (edx < l || edx >= r || ot < t || ot >= b) goto c045;
    if (b > ob) goto c041;
    addRect(a, l, t, r, ot);
    addRect(a, orr, ot, r, b);
    return a;
c041:
    edx = orr;
c045:
    if (l < ol) goto c095;
    if (t < ot) goto c0e8;
    if (edx < l || edx >= r) goto c095;
    if (ob < t || ob >= b) goto c091;
    addRect(a, l, ob, r, b);
    addRect(a, orr, t, r, ob);
    return a;
c091:
    edx = orr;
c095:
    if (t < ot || r > edx) goto c0e8;
    // IsInRect(CXPoint(o.l, o.b)): l <= x < r, t <= y < b
    if (!(l <= ol && ol < r && t <= ob && ob < b)) goto c0e4;
    addRect(a, l, t, ol, b);
    addRect(a, ol, ob, r, b);
    return a;
c0e4:
    edx = orr;
c0e8:
    if (l < ol) goto c11a;
    if (t < ot || r > edx) goto c116;
    if (b < ob) goto c112;
    addRect(a, l, ob, r, b);
    return a;
c112:
    edx = orr;
c116:
    if (l > ol) goto c16d;
c11a:
    if (t < ot || r < edx) goto c169;
    if (b < ob) goto c165;
    addRect(a, l, t, ol, b);
    addRect(a, ol, ob, orr, b);
    addRect(a, orr, t, r, b);
    return a;
c165:
    edx = orr;
c169:
    if (l < ol) goto c1d2;
c16d:
    if (t > ot || r > edx || b < ot) goto c1ca;
    if (b > ob) goto c1c6;
    // a CXRect(l, t, r, o.t) added as it is (vt 0x2c), no size test
    a.emplace_back(l, t, r, ot);
    return a;
c1c6:
    edx = orr;
c1ca:
    if (l > ol) goto c264;
c1d2:
    if (t > ot || r < edx || b < ot) goto c221;
    if (b > ob) goto c21d;
    addRect(a, l, t, ol, b);
    addRect(a, ol, t, orr, ot);
    addRect(a, orr, t, r, b);
    return a;
c21d:
    edx = orr;
c221:
    if (l > ol) goto c264;
    if (t < ot || r < edx) goto c260;
    if (b > ob) goto c25c;
    addRect(a, l, t, ol, b);
    addRect(a, orr, t, r, b);
    return a;
c25c:
    edx = orr;
c260:
    if (l < ol) goto c2a6;
c264:
    if (t > ot || r > edx) goto c2a2;
    if (b < ob) goto c29e;
    addRect(a, l, t, r, ot);
    addRect(a, l, ob, r, b);
    return a;
c29e:
    edx = orr;
c2a2:
    if (l >= ol) goto c309;
c2a6:
    if (t >= ot || r <= edx) goto c307;
    if (b <= ob) goto c303;
    addRect(a, l, t, ol, ot);
    addRect(a, ol, t, r, ot);
    addRect(a, ol, ob, r, b);
    addRect(a, orr, ot, r, ob);
    return a;
c303:
    edx = orr;
c307:
c309:
    if (l > ol) goto c338;
    if (t < ot || r < ol || r > edx || b < ot) goto c338;
    if (b > ob) goto c334;
    addRect(a, l, t, ol, b);
    return a;
c334:
    edx = orr;
c338:
    if (l > ol) goto c395;
    if (t > ot || r < ol || r > edx) goto c38d;
    if (b < ob) goto c389;
    addRect(a, l, t, r, ot);
    addRect(a, l, ot, ol, ob);
    addRect(a, l, ob, r, b);
    return a;
c389:
    edx = orr;
c38d:
    if (l < ol) return a;
c395:
    if (l > edx || t < ot || r < edx) goto c3c0;
    if (b > ob) goto c3bc;
    addRect(a, orr, t, r, b);
    return a;
c3bc:
    edx = orr;
c3c0:
    if (l < ol) return a;
    if (l > edx || t > ot || r < edx) goto c3ef;
    if (b < ob) goto c3eb;
    addRect(a, orr, t, r, b);
    return a;
c3eb:
    edx = orr;
c3ef:
    if (l < ol || l > edx || t < ot || t > ob || r < orr || b < ob) return a;
    addRect(a, ol, ot, l, ob);
    addRect(a, l, ot, t, ob);
    return a;
}

Integer::Integer(const std::string& s) { parse(s); }

void Integer::parse(const std::string& s) { value = script::toNumber(s); }

std::string Integer::toString(int32_t v) { return script::intToString(v); }

void DataBuffer::zero() {
    int64_t n = (int64_t)elemSize * count;
    if (n > (int64_t)buffer.size()) {
        if (objects::strictMode()) objects::strictCrash("CDataBuffer::zero 0x1002a350 (memset past the buffer)");
        n = (int64_t)buffer.size();
    }
    if (n > 0) std::memset(buffer.data(), 0, (size_t)n);
}

void* XArray::at(int32_t i) const {
    if (i < 0 || i >= (int32_t)items.size()) {
        if (objects::strictMode()) objects::strictCrash("CXArray::at 0x10017dd0 (past the slots)");
        return nullptr;
    }
    return items[(size_t)i];
}

void XArraySlots::doubleSize() {
    std::vector<void*> n((size_t)capacity() * 2, nullptr);
    for (size_t i = 0; i < slots.size(); i++) n[i] = slots[i];
    slots = std::move(n);
}

void XArraySlots::add(void* p) {
    if (count < 0 || count >= capacity()) {
        if (objects::strictMode()) objects::strictCrash("CXArray::add 0x1002c870 (past the slots)");
    } else {
        slots[(size_t)count] = p;
    }
    count++;
    // FILD capacity, FMUL the float, FILD count, FCOMPP: grows when count > capacity * factor
    if ((double)count > (double)capacity() * (double)factor) doubleSize();
}

void XArraySlots::insertAt(int32_t i, void* p) {
    if (auto own = game().xarrayInsertAt) return own(*this, i, p);
    // the x87 product of an int and a float is exact; a double holds it for capacities under 2^29
    while ((double)capacity() * (double)factor < (double)i) {
        if (capacity() == 0) {
            if (objects::strictMode()) objects::strictCrash("CXArray::insertAt 0x1002c9c0 (capacity 0: doubleSize forever)");
            return;
        }
        doubleSize();
    }
    for (int32_t k = capacity() - 1; i < k; k--) {
        if (k - 1 < 0) {
            if (objects::strictMode()) objects::strictCrash("CXArray::insertAt 0x1002c9c0 (reads before the slots)");
            break;
        }
        slots[(size_t)k] = slots[(size_t)(k - 1)];
    }
    if (i < 0 || i >= capacity()) {
        if (objects::strictMode()) objects::strictCrash("CXArray::insertAt 0x1002c9c0 (writes outside the slots)");
    } else {
        slots[(size_t)i] = p;
    }
    count++;
}

void XArraySlots::remove(void* p) {
    for (int32_t i = 0; i < count && i < capacity(); i++)
        if (slots[(size_t)i] == p) {
            removeAt(i);
            return;
        }
}

void XArraySlots::removeAt(int32_t i) {
    if (i < 0 || i >= count) return;
    count--;
    for (; i < count && i + 1 < capacity(); i++) slots[(size_t)i] = slots[(size_t)(i + 1)];
}

ResourceEntry* ResourcesManager::insertAt(const std::string& resolverName, void* resolver, int32_t i) {
    if (auto own = game().resourcesInsertAt) return own(*this, resolverName, resolver, i);
    auto e = std::make_unique<ResourceEntry>();
    e->name = resolverName;
    e->resolver = resolver;
    e->uses = 1;
    ResourceEntry* r = e.get();
    owned.push_back(std::move(e));
    entries.insertAt(i, r);
    return r;
}

bool Hashtable::contains(void* key) const {
    for (void* k : keys)
        if (k == key) return true;
    return false;
}

int32_t ValidationQuene::getIndex(void* o) const {
    for (size_t i = 0; i < entries.size(); i++)
        if (entries[i]->object == o) return (int32_t)i;
    return -1;
}

ValidationEntry* ValidationQuene::first() {
    cursor = 0;
    return entries.empty() ? nullptr : entries[0];
}

ValidationEntry* ValidationQuene::next() {
    cursor++;
    return cursor < (int32_t)entries.size() ? entries[(size_t)cursor] : nullptr;
}

ValidationEntry* ValidationQuene::prev() {
    cursor--;
    return (cursor > -1 && cursor < (int32_t)entries.size()) ? entries[(size_t)cursor] : nullptr;
}

void ValidationQuene::clearMarks() {
    for (auto* e : entries) e->mark = 0;
}

}
