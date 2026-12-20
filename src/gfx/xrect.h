#pragma once
// CXRect's overloads that do nothing with their argument (Difference 8B). the engine's own rect
// maths is gfx::Rect's and the callers', these are what the dll's exported bodies do. all
// unreachable in RiKN/RiKwA: no reference but the export table
#include "gfx/surface.h"

namespace bloomoo::gfx::xrect {

struct Point {
    int x = 0, y = 0;
};
struct Size {
    int cx = 0, cy = 0;
};

// operator+(CXSize) N 0x100fb8d0 / W 0x100fc120, operator+(CXRect) 0x100fb910 / 0x100fc160,
// operator-(CXSize) 0x100fb9b0 / 0x100fc200, operator-(CXRect) 0x100fb9f0 / 0x100fc240,
// operator& 0x100fba30 / 0x100fc280, operator| 0x100fba70 / 0x100fc2c0: the result is a copy of
// this (the vtable and +4..+0x10), the argument unread
inline Rect plus(const Rect& r, Size) { return r; }
inline Rect plus(const Rect& r, const Rect&) { return r; }
inline Rect minus(const Rect& r, Size) { return r; }
inline Rect minus(const Rect& r, const Rect&) { return r; }
inline Rect intersect(const Rect& r, const Rect&) { return r; }
inline Rect unite(const Rect& r, const Rect&) { return r; }

// Set(CXPoint, CXPoint) N 0x100fb700 / W 0x100fbf50, Set(int, int, int, int) 0x100fb710 /
// 0x100fbf60, Set(CXPoint, CXSize) 0x100fb720 / 0x100fbf70: a bare RET 0x10, nothing set
inline void set(Rect&, Point, Point) {}
inline void set(Rect&, int, int, int, int) {}
inline void set(Rect&, Point, Size) {}
// operator+=(CXSize) 0x100fb7f0 / 0x100fc040, +=(CXRect) 0x100fb800 / 0x100fc050, -=(CXSize)
// 0x100fb830 / 0x100fc080, -=(CXRect) 0x100fb840 / 0x100fc090, &= 0x100fb850 / 0x100fc0a0, |=
// 0x100fb860 / 0x100fc0b0: a bare RET n, nothing changed (and nothing returned in EAX)
inline void plusAssign(Rect&, Size) {}
inline void plusAssign(Rect&, const Rect&) {}
inline void minusAssign(Rect&, Size) {}
inline void minusAssign(Rect&, const Rect&) {}
inline void intersectAssign(Rect&, const Rect&) {}
inline void uniteAssign(Rect&, const Rect&) {}

}
