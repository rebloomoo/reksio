#pragma once
// the small point and box helpers the debug build calls out of line. each takes or returns floats through
// memory or the stack, so every result is a float
#include "sekai/num.h"
#include "opcode/base.h"

namespace bloomoo::riwc::opcode {
BLOOMOO_NUM_BEGIN

// 0x100368f0 Point::Set(x, y, z), args as raw dwords
inline Point* fn_100368f0(Point* p, fR x, fR y, fR z) {
    p->x = x;
    p->y = y;
    p->z = z;
    return p;
}
// 0x1002beb0 out = *this + q
inline Point* fn_1002beb0(const Point* t, Point* out, const Point* q) {
    return fn_100368f0(out, t->x + q->x, t->y + q->y, t->z + q->z);
}
// 0x100258e0 out = *this - q
inline Point* fn_100258e0(const Point* t, Point* out, const Point* q) {
    return fn_100368f0(out, t->x - q->x, t->y - q->y, t->z - q->z);
}
// 0x1002bf00 out = *this * s
inline Point* fn_1002bf00(const Point* t, Point* out, fR s) {
    return fn_100368f0(out, s * t->x, s * t->y, s * t->z);
}
// 0x10036320 per component min. x is compared this against p (test ah,1), y and z p against this with fcompp
// (test ah,0x41): a nan keeps this's x but p's y and z. x moves as a dword, y and z through the x87
inline Point* fn_10036320(Point* t, const Point* p) {
    t->x = t->x >= p->x ? p->x : t->x;
    t->y = p->y > t->y ? t->y : p->y;
    t->z = p->z > t->z ? t->z : p->z;
    return t;
}
// 0x100363d0 per component max, the same shapes: a nan takes p's x but keeps this's y and z
inline Point* fn_100363d0(Point* t, const Point* p) {
    t->x = t->x > p->x ? t->x : p->x;
    t->y = p->y >= t->y ? p->y : t->y;
    t->z = p->z >= t->z ? p->z : t->z;
    return t;
}
// 0x10036230 *this *= 1 / s: the reciprocal is stored first
inline Point* fn_10036230(Point* t, fR s) {
    const fR r = 1.0f / s;
    t->x = r * t->x;
    t->y = r * t->y;
    t->z = r * t->z;
    return t;
}
// 0x100361d0 index of the largest component: y over x when x < y, z over that when it is < z
inline uint32_t fn_100361d0(const Point* p) {
    const fR* f = &p->x;
    uint32_t m = f[0] < f[1] ? 1u : 0u;
    if (f[m] < f[2]) m = 2;
    return m;
}

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::opcode
