// ice helpers of riwc's sekai.dll: container, matrices, OBB
#include "sekai/num.h"
#include "opcode/ice.h"

#include "opcode/point.h"
#include "opcode/tree.h"

namespace bloomoo::riwc::opcode {
BLOOMOO_NUM_BEGIN

// the three-term sums, accumulated left to right (fld, fmul, fld, fmul, faddp, ...)
static inline X dot3(fR a0, fR b0, fR a1, fR b1, fR a2, fR b2) {
    return (X(a0) * X(b0) + X(a1) * X(b1)) + X(a2) * X(b2);
}

// 0x100233c0 copy n bytes: dwords, then the rest bytewise
void fn_100233c0(void* dst, const void* src, uint32_t n) {
    uint8_t* d = (uint8_t*)dst;
    const uint8_t* s = (const uint8_t*)src;
    for (uint32_t i = n >> 2; i != 0; i--) {
        std::memcpy(d, s, 4);
        d += 4;
        s += 4;
    }
    for (uint32_t i = n & 3; i != 0; i--) *d++ = *s++;
}

// ============================ container ============================

// 0x10032610 ctor: growth 2.0, the counters count it (0x10 bytes)
Container* fn_10032610(Container* c) {
    c->maxNb = 0;
    c->curNb = 0;
    c->entries = nullptr;
    c->growth = 2.0f;
    g_10041154 = g_10041154 + 1;
    g_10041158 = g_10041158 + 0x10;
    return c;
}
// 0x10032768 Empty
Container* fn_10032768(Container* c) {
    g_10041158 = g_10041158 + (int32_t)c->maxNb * -4;
    if (c->entries != nullptr) {
        opDelete(c->entries);
        c->entries = nullptr;
    }
    c->maxNb = 0;
    c->curNb = 0;
    return c;
}
// 0x10032c59 GetUsedRam
uint32_t fn_10032c59(const Container* c) { return c->maxNb * 4 + 0x10; }
// 0x10032732 dtor
void fn_10032732(Container* c) {
    fn_10032768(c);
    g_10041154 = g_10041154 - 1;
    g_10041158 = g_10041158 - (int32_t)fn_10032c59(c);
}
// 0x100327c9 Resize(needed): max = _ftol(max * growth) (0x10032808: fild qword of the unsigned max, fmul the
// float growth), 2 when max is 0, at least cur + needed; the entries copied over
bool fn_100327c9(Container* c, uint32_t needed) {
    g_10041158 = g_10041158 + (int32_t)c->maxNb * -4;
    c->maxNb = c->maxNb == 0 ? 2u : ftol(fild(c->maxNb) * X(c->growth));
    if (c->maxNb < c->curNb + needed) c->maxNb = c->curNb + needed;
    uint32_t* n = (uint32_t*)opNew(c->maxNb << 2);
    if (n == nullptr) return false;
    g_10041158 = g_10041158 + (int32_t)c->maxNb * 4;
    if (c->curNb != 0) fn_100233c0(n, c->entries, c->curNb << 2);
    if (c->entries != nullptr) {
        opDelete(c->entries);
        c->entries = nullptr;
    }
    c->entries = n;
    return true;
}
// 0x1002c080 Add
Container* fn_1002c080(Container* c, uint32_t entry) {
    if (c->curNb == c->maxNb) fn_100327c9(c, 1);
    c->entries[c->curNb] = entry;
    c->curNb = c->curNb + 1;
    return c;
}

// ============================ points and matrices ============================

// 0x10023520 dot: (x*x' + y*y') + z*z', left on st0
X fn_10023520(const Point* a, const Point* b) { return dot3(a->x, b->x, a->y, b->y, a->z, b->z); }
// 0x10023600 Matrix3x3 copy (0x100233c0, 0x24 bytes)
Matrix3x3* fn_10023600(Matrix3x3* t, const Matrix3x3* m) {
    fn_100233c0(t, m, 0x24);
    return t;
}
// 0x100236e0 Matrix3x3::Set
Matrix3x3* fn_100236e0(Matrix3x3* t, fR a, fR b, fR c, fR d, fR e, fR f, fR g, fR h,
                       fR i) {
    t->m[0] = a;
    t->m[1] = b;
    t->m[2] = c;
    t->m[3] = d;
    t->m[4] = e;
    t->m[5] = f;
    t->m[6] = g;
    t->m[7] = h;
    t->m[8] = i;
    return t;
}
// 0x10023680 the 3x3 part of a 4x4
Matrix3x3* fn_10023680(const Matrix4x4* m, Matrix3x3* out) {
    return fn_100236e0(out, m->m[0], m->m[1], m->m[2], m->m[4], m->m[5], m->m[6], m->m[8], m->m[9], m->m[10]);
}
// 0x100259b0 squared distance: ((dx*dx) + dy*dy) + dz*dz, each d at the x87's precision, left on st0
X fn_100259b0(const Point* a, const Point* b) {
    const X dx = X(a->x) - X(b->x);
    const X dy = X(a->y) - X(b->y);
    const X dz = X(a->z) - X(b->z);
    return (dx * dx + dy * dy) + dz * dz;
}
// 0x10025a10 p *= m (4x4, with the translation row added last), each component stored
Point* fn_10025a10(Point* p, const Matrix4x4* m) {
    const fR x = p->x, y = p->y, z = p->z;
    p->x = (dot3(x, m->m[0], y, m->m[4], z, m->m[8]) + X(m->m[12])).f();
    p->y = (dot3(x, m->m[1], y, m->m[5], z, m->m[9]) + X(m->m[13])).f();
    p->z = (dot3(x, m->m[2], y, m->m[6], z, m->m[10]) + X(m->m[14])).f();
    return p;
}
// 0x10028370 out = -p
Point* fn_10028370(const Point* p, Point* out) { return fn_100368f0(out, -p->x, -p->y, -p->z); }
// 0x100283b0 p *= s
Point* fn_100283b0(Point* p, fR s) {
    p->x = s * p->x;
    p->y = s * p->y;
    p->z = s * p->z;
    return p;
}
// 0x100283f0 out = p * m (4x4)
Point* fn_100283f0(const Point* p, Point* out, const Matrix4x4* m) {
    const fR z = (dot3(p->x, m->m[2], p->y, m->m[6], p->z, m->m[10]) + X(m->m[14])).f();
    const fR y = (dot3(p->x, m->m[1], p->y, m->m[5], p->z, m->m[9]) + X(m->m[13])).f();
    const fR x = (dot3(p->x, m->m[0], p->y, m->m[4], p->z, m->m[8]) + X(m->m[12])).f();
    return fn_100368f0(out, x, y, z);
}
// 0x100284b0 out = a * b (3x3), each element (a[i][0]*b[0][j] + a[i][1]*b[1][j]) + a[i][2]*b[2][j]
Matrix3x3* fn_100284b0(const Matrix3x3* a, Matrix3x3* out, const Matrix3x3* b) {
    fR r[9];
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++)
            r[i * 3 + j] = dot3(a->m[i * 3], b->m[j], a->m[i * 3 + 1], b->m[3 + j], a->m[i * 3 + 2], b->m[6 + j]).f();
    return fn_100236e0(out, r[0], r[1], r[2], r[3], r[4], r[5], r[6], r[7], r[8]);
}
// 0x10028650 Matrix4x4 copy (0x40 bytes)
Matrix4x4* fn_10028650(Matrix4x4* t, const Matrix4x4* m) {
    fn_100233c0(t, m, 0x40);
    return t;
}
// 0x10028680 GetTrans
void fn_10028680(const Matrix4x4* m, Point* out) {
    out->x = m->m[12];
    out->y = m->m[13];
    out->z = m->m[14];
}
// 0x100286b0 SetTrans
void fn_100286b0(Matrix4x4* m, const Point* p) {
    m->m[12] = p->x;
    m->m[13] = p->y;
    m->m[14] = p->z;
}
// 0x10028a90 Matrix4x4::Set
Matrix4x4* fn_10028a90(Matrix4x4* t, const fR v[16]) {
    for (int i = 0; i < 16; i++) t->m[i] = v[i];
    return t;
}
// 0x100286e0 out = a * b (4x4), four terms left to right
Matrix4x4* fn_100286e0(const Matrix4x4* a, Matrix4x4* out, const Matrix4x4* b) {
    fR r[16];
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++)
            r[i * 4 + j] = (((X(a->m[i * 4]) * X(b->m[j]) + X(a->m[i * 4 + 1]) * X(b->m[4 + j])) +
                             X(a->m[i * 4 + 2]) * X(b->m[8 + j])) +
                            X(a->m[i * 4 + 3]) * X(b->m[12 + j]))
                               .f();
    return fn_10028a90(out, r);
}
// 0x10028b30 OBB(center, extents, rot)
OBB* fn_10028b30(OBB* o, const Point* center, const Point* extents, const Matrix3x3* rot) {
    fn_100234e0(&o->center, center);
    fn_100234e0(&o->extents, extents);
    fn_10023600(&o->rot, rot);
    return o;
}
// 0x10028b70 OBB dtor (three empty dtors)
void fn_10028b70() {
    fn_10023630();
    fn_10023630();
    fn_10023630();
}
// 0x10028ba0 out = p * rot + trans: the translation goes in after the first product
// (fld, fmul, fadd trans, then the other two products)
void fn_10028ba0(Point* out, const Point* p, const Matrix3x3* r, const Point* t) {
    out->x = (((X(p->x) * X(r->m[0]) + X(t->x)) + X(p->y) * X(r->m[3])) + X(p->z) * X(r->m[6])).f();
    out->y = (((X(p->x) * X(r->m[1]) + X(t->y)) + X(p->y) * X(r->m[4])) + X(p->z) * X(r->m[7])).f();
    out->z = (((X(p->x) * X(r->m[2]) + X(t->z)) + X(p->y) * X(r->m[5])) + X(p->z) * X(r->m[8])).f();
}
// 0x10029660 out = a ^ b (each component a difference of two products)
Point* fn_10029660(const Point* a, Point* out, const Point* b) {
    const fR z = (X(a->x) * X(b->y) - X(a->y) * X(b->x)).f();
    const fR y = (X(a->z) * X(b->x) - X(a->x) * X(b->z)).f();
    const fR x = (X(a->y) * X(b->z) - X(a->z) * X(b->y)).f();
    return fn_100368f0(out, x, y, z);
}
// 0x100296d0 plane-box overlap: the box's two corners along the normal (n <= 0 picks +max for vmin); the
// plane misses when n.vmin + d > 0 or n.vmax + d < 0 (a nan in the first test passes on, in the second fails)
bool fn_100296d0(const Point* normal, fR d, const Point* maxbox) {
    Point vmin, vmax;
    if (fn_100214a0() == 0) {
        for (uint32_t q = 0; q < 3; q++) {
            const fR n = (&normal->x)[q];
            const fR m = (&maxbox->x)[q];
            if (n <= 0.0f) {  // test ah,0x41 against 0.0: a nan goes here too
                (&vmin.x)[q] = m;
                (&vmax.x)[q] = -m;
            } else {
                (&vmin.x)[q] = -m;
                (&vmax.x)[q] = m;
            }
        }
    }
    bool r;
    if (fn_10023520(normal, &vmin) + X(d) <= X(0.0)) {
        r = fn_10023520(normal, &vmax) + X(d) >= X(0.0);  // test ah,1: below 0 or nan misses
    } else {
        r = false;
    }
    fn_10023630();
    fn_10023630();
    return r;
}
// 0x10033720 InvertPR: the transpose of the rotation, the translation -(t . row) for each, last column 0 0 0 1
void fn_10033720(Matrix4x4* o, const Matrix4x4* m) {
    const fR* p = m->m;
    o->m[0] = p[0];
    o->m[4] = p[1];
    o->m[8] = p[2];
    o->m[12] = (-dot3(p[12], p[0], p[13], p[1], p[14], p[2])).f();
    o->m[1] = p[4];
    o->m[5] = p[5];
    o->m[9] = p[6];
    o->m[13] = (-dot3(p[12], p[4], p[13], p[5], p[14], p[6])).f();
    o->m[2] = p[8];
    o->m[6] = p[9];
    o->m[10] = p[10];
    o->m[14] = (-dot3(p[12], p[8], p[13], p[9], p[14], p[10])).f();
    o->m[3] = 0.0f;
    o->m[7] = 0.0f;
    o->m[11] = 0.0f;
    o->m[15] = 1.0f;
}
// 0x1003a480 OBB ctor (empty Points)
OBB* fn_1003a480(OBB* o) { return o; }
// 0x1003a560 the 3x3 into a 4x4: zero column and translation, 1 in the corner
Matrix4x4* fn_1003a560(const Matrix3x3* m, Matrix4x4* out) {
    const fR v[16] = {m->m[0], m->m[1], m->m[2], 0, m->m[3], m->m[4], m->m[5], 0,
                         m->m[6], m->m[7], m->m[8], 0, 0,       0,       0,       1.0f};
    return fn_10028a90(out, v);
}
// 0x1003a4b0 Rotate(mtx, out): extents copied, center * mtx, rot * the 3x3 of mtx
void fn_1003a4b0(const OBB* o, const Matrix4x4* m, OBB* out) {
    out->extents = o->extents;
    Point c;
    out->center = *fn_100283f0(&o->center, &c, m);
    fn_10023630();
    Matrix3x3 a, b, r;
    fn_10023680(m, &a);
    fn_10023600(&b, &a);
    out->rot = *fn_100284b0(&o->rot, &r, &b);
    fn_10023630();
    fn_10023630();
    fn_10023630();
}
// 0x1003a0ff ContainsBox(box): this OBB rotated into the box's frame; for each axis the projected radius,
// summed through stored floats, minus the box's extent, must hold the center on both sides
bool fn_1003a0ff(const OBB* o, const OBB* box) {
    Matrix4x4 tmp, m, inv;
    fn_1003a560(&box->rot, &tmp);
    fn_10028650(&m, &tmp);
    fn_10023630();
    fn_100286b0(&m, &box->center);
    fn_10033720(&inv, &m);
    fn_10023630();
    OBB t;
    fn_1003a480(&t);
    fn_1003a4b0(o, &inv, &t);
    const fR* r = t.rot.m;
    const fR* e = &o->extents.x;
    bool res = true;
    for (int i = 0; i < 3 && res; i++) {
        const fR a = fn_100239f0(r[i] * e[0]).f();
        const fR s = (fn_100239f0(r[3 + i] * e[1]) + X(a)).f();
        const fR c = ((fn_100239f0(r[6 + i] * e[2]) + X(s)) - X((&box->extents.x)[i])).f();
        const fR ctr = (&t.center.x)[i];
        if (c > ctr) res = false;            // test ah,0x41
        else if (!(-c >= ctr)) res = false;  // test ah,1
    }
    fn_10028b70();
    fn_10023630();
    return res;
}
// 0x1003aec0 AABB Add: min of the mins, the max taken into the second min local (the dll's own order)
AABBBox* fn_1003aec0(AABBBox* t, const AABBBox* b) {
    Point mn, mn2, mx;
    fn_10038dd0((const AABBTreeNode*)t, &mn);
    fn_10038dd0((const AABBTreeNode*)b, &mn2);
    fn_10036320(&mn, &mn2);
    fn_10038e10((const AABBTreeNode*)t, &mx);
    fn_10038e10((const AABBTreeNode*)b, &mn2);
    fn_100363d0(&mx, &mn2);
    fn_10038e50((AABBTreeNode*)t, &mn, &mx);
    fn_10023630();
    fn_10023630();
    fn_10023630();
    return t;
}

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::opcode
