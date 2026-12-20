#pragma once
// the value and container classes of the dll's export surface that no code of either dll or exe
// calls: CXObject (and its static profile), CXPoint, CXSize, CXRect, CXPair, CXTriple, CInteger, CDataBuffer, CXArray /
// CXVector at, the default-ctor closures of CXArray, CSortedVector and CStringArray, CFifoQuene
// and CLifoQuene, CHashtable's removeAll and contains and CValidationQuene's walk. N and W the same
// code (masked). unreachable in RiKN/RiKwA: no reference but the export table
// (port wave 5)
#include "engine/stringarray.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace bloomoo::engine {

// CXObject() N 0x1000e790 / W 0x1000e7d0: +4 byte 0, +8 0, +0xc byte 0
struct XObject {
    uint8_t b4 = 0;
    int32_t error = 0;  // +8
    uint8_t bc = 0;
    void setErrorCode(int32_t e) { error = e; }  // N 0x1000e7e0
    int32_t LastError() const { return error; }   // N 0x1000e7f0
};

// static CXObject::profile(char* name, bool toLog) N 0x100fa5c0 / W 0x100fae10. name set: the
// start (0x10467d18) = CHiResTimer::GetTickCount, the byte 0x10467d16 = toLog (read by nothing),
// the pending name (0x10467d1c) = a new[] copy (an old one leaks). name null with a pending name:
// sprintf("Time spend in %s: %d ms.\n", the name, the tick - the start) into 1024 stack bytes
// (a longer text overruns them: strict stop), OutputDebugStringA of it (the debugger's channel,
// not written here: the text is returned), CWindow::toLog (empty) when this call's toLog is 1,
// the name deleted. returns the text, "" when none was made
struct Profile {
    std::string pending;
    bool hasPending = false;
    int32_t start = 0;
    uint8_t toLog = 0;
};
std::string profile(Profile& p, const char* name, bool toLog, int32_t tick);
// the tick profile reads, from the port's ms clock: N / W CHiResTimer::GetTickCount (the ms as they are);
// riwc's 0x100c9f60 Win32 GetTickCount (0x10330a18 the start), the game's animTick step. unreachable in riwc:
// no reference but the export table
int32_t profileTick(uint32_t ms);

// CXPoint: +0 x, +4 y
struct XPoint {
    int32_t x = 0, y = 0;
    explicit XPoint(int32_t v) : x(v), y(v) {}            // N 0x1000e900: both v
    XPoint(int32_t x_, int32_t y_) : x(x_), y(y_) {}      // N 0x1000e920
    XPoint operator+(int32_t d) const { return {x + d, y + d}; }  // N 0x100fb3a0
    XPoint operator-(int32_t d) const { return {x - d, y - d}; }  // N 0x100fb3f0
    bool operator==(const XPoint& o) const { return x == o.x && y == o.y; }  // N 0x100fb440
    bool operator!=(const XPoint& o) const { return !(x == o.x && y == o.y); }  // N 0x100fb470
};

// CXSize: +0 cx, +4 cy
struct XSize {
    int32_t cx = 0, cy = 0;
    explicit XSize(int32_t v) : cx(v), cy(v) {}            // N 0x1000e9a0
    XSize(int32_t a, int32_t b) : cx(a), cy(b) {}          // N 0x1000e9c0
    int32_t mul() const { return (int32_t)((uint32_t)cy * (uint32_t)cx); }  // N 0x1000ea00
    int32_t Sum() const { return (int32_t)((uint32_t)cy + (uint32_t)cx); }  // N 0x1000ea10
    // N 0x1000ea20: absolute(cy) + absolute(cx), the int abs (INT_MIN stays)
    int32_t AbsSum() const;
};

// CXRect: the vtable, +4 left, +8 top, +0xc right, +0x10 bottom
struct XRect {
    int32_t l = 0, t = 0, r = 0, b = 0;
    // the default-ctor closure N 0x1000ec10: all 0; CXRect(int) N 0x1000ea90: all v
    XRect() = default;
    explicit XRect(int32_t v) : l(v), t(v), r(v), b(v) {}
    XRect(int32_t l_, int32_t t_, int32_t r_, int32_t b_) : l(l_), t(t_), r(r_), b(b_) {}  // N 0x1000eaf0
    int32_t Width() const { return r - l; }   // N 0x1000eb60
    int32_t Height() const { return b - t; }  // N 0x1000eb70
    // Explode(int, int) N 0x100fbb10: l -= dx, r += dx, t -= dy, b += dy; Explode(CXPoint) N
    // 0x1000ebd0 and Explode(CXSize) N 0x1000ebf0 pass their two ints to it; Explode(int) N
    // 0x100fbb50: every side by n, this back
    void Explode(int32_t dx, int32_t dy);
    void Explode(const XPoint& p) { Explode(p.x, p.y); }
    void Explode(const XSize& s) { Explode(s.cx, s.cy); }
    XRect& Explode(int32_t n);
    XPoint TopLeft() const { return {l, t}; }       // N 0x100fb680
    XPoint BottomRight() const { return {r, b}; }   // N 0x100fb6a0
    XPoint RightBottom() const { return {r, b}; }   // N 0x100fbe00
    XPoint RightTop() const { return {r, t}; }      // N 0x100fbe20
    XPoint LeftBottom() const { return {l, b}; }    // N 0x100fbe40
    // N 0x100fb6c0: ((r - l) / 2 + l, (b - t) / 2 + t), signed division
    XPoint CenterPoint() const { return {(r - l) / 2 + l, (b - t) / 2 + t}; }
    bool operator==(const XRect& o) const { return l == o.l && t == o.t && r == o.r && b == o.b; }  // N 0x100fb750
    // IsPartOf(CXRect) N 0x100fbbd0: o.l <= l, r <= o.r, o.t <= t, b <= o.b
    bool IsPartOf(const XRect& o) const { return o.l <= l && r <= o.r && o.t <= t && b <= o.b; }
    // isInside(CXRect) N 0x100fbdc0: o.l <= l, o.t <= t, r <= o.r, b <= o.b
    bool isInside(const XRect& o) const { return o.l <= l && o.t <= t && r <= o.r && b <= o.b; }
    // GetCenteredPosition(CGraphicsObject*) N 0x100fbd40: the object's width (vt 0xc4) and height
    // (vt 200) asked in that order
    XPoint GetCenteredPosition(const std::function<int32_t()>& width, const std::function<int32_t()>& height) const;
    // sub(CXRect) N 0x100fbf00 / W 0x100fc750: this minus o as up to four rects in a new
    // CXArray(5, 0.75). Common(o) of zero width or zero height: the array empty. else a chain of
    // tests of o's edges against this one's, the first that holds adds its pieces (addRect, one
    // case a CXRect added as it is) and returns; none: empty. ported from the listing (the
    // decompile is a goto chain); the cases are the dll's, odd ones included (the last case adds
    // (o.l, o.t, l, o.b) and (l, o.t, t, o.b))
    std::vector<XRect> sub(const XRect& o) const;
};

// CXRect::addRect(CXArray*, l, t, r, b) N 0x100fbe80 / W 0x100fc6d0: t < b and l < r: a new
// CXRect(l, t, r, b) added (the array's vt 0x2c, CXArray::add); else nothing
void addRect(std::vector<XRect>& arr, int32_t l, int32_t t, int32_t r, int32_t b);

// CXPair: +0x10 the name, +0x20 first, +0x24 second
struct XPair {
    std::string name;
    void* first = nullptr;
    void* second = nullptr;
    std::string getName() const { return name; }  // N 0x1001bc90
    void* getFirst() const { return first; }      // N 0x1001bcc0
    void* getSecond() const { return second; }    // N 0x1001bcd0
    void setFirst(void* p) { first = p; }         // N 0x1001bce0
    void setSecond(void* p) { second = p; }       // N 0x1001bcf0
    // port-rikn-2: CXPair(void* a, void* b) N 0x1002ce50 / W 0x1002d1a0: the CXObject bytes 0, +0x10 CXString(""),
    // +0x20 a, +0x24 b (its one caller CMC_BasicCondition::serialize, unreachable)
    static XPair make(void* a, void* b) { return XPair{"", a, b}; }
    // clone N 0x1002cea0 / W 0x1002d1f0 (vt only): new CXPair(CXString("cloned"), +0x20), which lowers the name and
    // sets both +0x20 and +0x24 to it (0x1002cda0), then +0x24 = this +0x24
    XPair clone() const { return XPair{"cloned", first, second}; }
};

// CXTriple: +0x10, +0x14, +0x18
struct XTriple {
    void* first = nullptr;
    void* second = nullptr;
    void* third = nullptr;
    void* getFirst() const { return first; }    // N 0x1001bea0
    void* getSecond() const { return second; }  // N 0x1001beb0
    void* getThird() const { return third; }    // N 0x1001bec0
    void setFirst(void* p) { first = p; }       // N 0x1001bed0
    void setSecond(void* p) { second = p; }     // N 0x1001bee0
    void setThird(void* p) { third = p; }       // N 0x1001bef0
    // clone N 0x1002cf80 / W 0x1002d2d0 (vt only, port-rikn-2): new(0x1c), the CXObject bytes 0, the vtable, +0x10,
    // +0x14, +0x18 copied; a failed new gives null
    XTriple clone() const { return *this; }
};

// CInteger: the CXObject members, +0x10 the value
struct Integer {
    XObject base;
    int32_t value = 0;
    Integer() = default;  // N 0x100f8e30: +0x10 0
    // CInteger(CXString) N 0x100f9000: parse, +0x10 its toNumber
    explicit Integer(const std::string& s);
    // parse(CXString) N 0x100f8ec0 / W 0x100f9600: +0x10 = toNumber of the copy, the copy freed.
    // unreachable in RiKN/RiKwA: its one caller is CInteger(CXString), export only
    void parse(const std::string& s);
    void increment() { value = (int32_t)((uint32_t)value + 1u); }  // N 0x100f8e90
    void decrement() { value = (int32_t)((uint32_t)value - 1u); }  // N 0x100f8ea0
    // static toString(int) N 0x100f8f70: CXString("") += the int (_itoa)
    static std::string toString(int32_t v);
};

// CDataBuffer: +0x10 the buffer, +0x18 the cursor, +0x1c the count, +0x20 the element size
struct DataBuffer {
    std::vector<uint8_t> buffer;
    int64_t cursor = 0;  // +0x18, as an offset into the buffer (it may leave it)
    int32_t count = 0;
    int32_t elemSize = 0;
    int32_t getMemoryUsage() const { return (int32_t)((uint32_t)elemSize * (uint32_t)count); }  // N 0x10029e10
    void start() { cursor = 0; }                              // N 0x10029e20: +0x18 = +0x10
    void operator++() { cursor += elemSize; }                 // N 0x10029e30
    void operator--() { cursor -= elemSize; }                 // N 0x10029e40
    void operator+=(int32_t n) { cursor += (int64_t)elemSize * n; }  // N 0x10029e50
    void operator-=(int32_t n) { cursor -= (int64_t)elemSize * n; }  // N 0x10029e70
    // operator char* N 0x10029e90, operator short* N 0x10029ea0, getPtr N 0x10029eb0: +0x18 (the
    // cursor as it is, no check); getBuffer N 0x10029ec0: +0x10
    uint8_t* getPtr() { return buffer.data() + cursor; }
    uint8_t* getBuffer() { return buffer.data(); }
    // zero N 0x1002a350: memset(+0x10, 0, +0x20 * +0x1c), no bound (strict stops past the buffer)
    void zero();
};

// a CXArray / CXVector: +0x14 the slots, +0x1c the count (the ctor's size and factor kept)
struct XArray {
    int32_t initial = 0x65;
    double factor = 0.75;
    std::vector<void*> items;
    // the default-ctor closure N 0x10017ea0: CXArray(0x65, 0.75)
    XArray() = default;
    XArray(int32_t n, double f) : initial(n), factor(f) {}
    // CXArray::at N 0x10017dd0 / CXVector::at N 0x1000fd80: +0x14[i], no bound (strict stops past
    // the count, the guard gives null)
    void* at(int32_t i) const;
};

// a CXArray with its whole buffer: +0x10 the factor (a float), +0x14 the slots, +0x18 the
// capacity (the slots' size), +0x1c the count. N and W the same code (masked)
struct XArraySlots {
    float factor;
    std::vector<void*> slots;
    int32_t count = 0;
    // CXArray(int, float) N 0x1002c720 / W 0x1002ca70: n slots, all null
    XArraySlots(int32_t n, float f) : factor(f), slots((size_t)std::max(n, 0), nullptr) {}
    int32_t capacity() const { return (int32_t)slots.size(); }
    // doubleSize N 0x1002c680 / W 0x1002c9d0 (vt 0x28): the capacity doubled, a new zeroed buffer,
    // the old slots copied
    void doubleSize();
    // add N 0x1002c870 / W 0x1002cbc0 (vt 0x2c): stored at the count, count + 1, then vt 0x28
    // when (float)count > capacity * factor
    void add(void* p);
    // insertAt(i, p) N 0x1002c9c0 / W 0x1002cd10 (vt 0x3c): vt 0x28 while capacity * factor < i
    // (x87: the int capacity times the float, against i as a double); every slot from capacity - 1
    // down to i + 1 takes the one before it (the whole buffer, not the count: the last slot's
    // pointer is lost); slot i = p; count + 1 with no grow test. a capacity of 0 grows to 0 forever
    // (strict stop, the guard leaves it); i outside the slots writes outside the buffer (strict
    // stop, the guard writes nothing but still counts). a game whose dll has its own takes
    // GameProfile::xarrayInsertAt (riwc 0x100eb020, xvalues_riwc.cpp)
    void insertAt(int32_t i, void* p);
    // remove(p) N 0x1002ca60 / W 0x1002cdb0 (vt 0x40): the first slot below the count holding p,
    // then a tail jump into vt 0x44 (removeAt) with its index; none: nothing
    void remove(void* p);
    // removeAt(i) N 0x1002caa0 / W 0x1002cdf0 (vt 0x44): 0 <= i < count: count - 1, the slots after
    // i up to the new count one down
    void removeAt(int32_t i);
};

// CResourcesManager: +0x10 a CXArray(0x65, 0.75) of entries (ctor N 0x100dec00), each 0x18
// bytes: the resolver's name (vt 8), +0x10 the resolver, +0x14 its use count
struct ResourceEntry {
    std::string name;
    void* resolver = nullptr;
    int32_t uses = 0;
};
struct ResourcesManager {
    XArraySlots entries{0x65, 0.75f};
    std::vector<std::unique_ptr<ResourceEntry>> owned;
    // insertAt(resolver, i) N 0x100dee10 / W 0x100dee90: a new entry (its name the resolver's vt 8,
    // +0x10 the resolver, +0x14 1), then +0x10's vt 0x3c (CXArray::insertAt) at i. the port's
    // live manager (objects/sequence.h UnitResources) keeps no capacity; this is the dll's array.
    // unreachable in RiKN/RiKwA: no reference but the export table
    ResourceEntry* insertAt(const std::string& resolverName, void* resolver, int32_t i);
};

// CSortedVector: the default-ctor closure N 0x1001ca00: CSortedVector(0x65)
struct SortedVector {
    int32_t initial;
    explicit SortedVector(int32_t n = 0x65) : initial(n) {}
};

// the default-ctor closure of CStringArray N 0x1002bf10: CStringArray(false)
inline StringArray makeStringArray() { return StringArray(false); }

// CQuene() N 0x1002b850: a CXArray(0x65, 0.75); CFifoQuene() N 0x1001b2e0 / CLifoQuene() N
// 0x1001b460: CQuene, then their vtable (pop N 0x1002b890 / 0x1002b8b0)
struct Quene {
    XArray arr;
    bool lifo;
    explicit Quene(bool lifo_) : lifo(lifo_) {}
};

// CHashtable::removeAll N 0x1002b010 / W 0x1002b360: nothing. contains(CXObject*) N 0x1002b020 /
// W 0x1002b370: a tail jump into the key CXVector's (+0x34) vt 0x4c, CXVector::contains N
// 0x1002d3c0 (thunk 0x10004ca5, the vtable N 0x101918e4 + 0x4c): find (vt 0x48, N 0x1002d380, the
// first slot holding that pointer) != -1, so the key object itself, not an equal one
struct Hashtable {
    std::vector<void*> keys;  // +0x34
    void removeAll() {}
    bool contains(void* key) const;
};

// CValidationQuene: +0x14 the entries (each with its object at +0x14 and its mark at +0x11),
// +0x1c the count, +0x20 the cursor
struct ValidationEntry {
    uint8_t mark = 0;      // +0x11
    void* object = nullptr;  // +0x14
};
struct ValidationQuene {
    std::vector<ValidationEntry*> entries;
    int32_t cursor = 0;
    // getIndex N 0x100cba70: the first entry whose object is o, -1 for none
    int32_t getIndex(void* o) const;
    // first N 0x100cbac0: cursor 0, the first entry (null for none)
    ValidationEntry* first();
    // next N 0x100cbae0: cursor + 1, the entry there while below the count, else null
    ValidationEntry* next();
    // prev N 0x100cbb00: cursor - 1, the entry while 0 <= cursor < count, else null
    ValidationEntry* prev();
    // clearMarks N 0x100cbb20: every entry's +0x11 0
    void clearMarks();
};

}
