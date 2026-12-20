#pragma once
// the ice helpers of riwc's sekai.dll: Container, the matrices, the OBB and the small vector functions the
// opcode colliders call out of line. a sum of products is accumulated left to right in the x87, in the
// listing's order, and rounded once where the dll stores it
#include "sekai/num.h"
#include "opcode/base.h"

namespace bloomoo::riwc::opcode {
BLOOMOO_NUM_BEGIN

struct Matrix3x3 {  // 0x24
    fR m[9];
};
struct Matrix4x4 {  // 0x40
    fR m[16];
};
struct OBB {  // 0x3c (ctor 0x1003a480)
    Point center;    // +0x00
    Point extents;   // +0x0c
    Matrix3x3 rot;   // +0x18
};
struct AABBBox {  // the source tree's box (center, extents)
    Point center, extents;
};
// Container (0x10, ctor 0x10032610): a growing dword array
struct Container {
    uint32_t maxNb;      // +0x00
    uint32_t curNb;      // +0x04
    uint32_t* entries;   // +0x08
    fR growth;        // +0x0c (2.0)
};
// the containers' global counters: 0x10041154 the number alive, 0x10041158 the bytes they hold
inline int32_t g_10041154 = 0;
inline int32_t g_10041158 = 0;

// fabs / sqrt wrappers 0x100239f0 / 0x10025990: the float widened to double for the crt, the result left on
// st0 (also stored to a float local that is not used). fabs is exact; sqrt rounds to the precision control
inline X fn_100239f0(fR f) { return X(num::fabs((dR)f)); }
inline X fn_10025990(fR f) { return X::r(num::sqrt((dR)f)); }

// 0x10025930 zero a Point
inline Point* fn_10025930(Point* p) {
    p->z = 0;
    p->y = 0;
    p->x = 0;
    return p;
}
// 0x10036140 two empty dtors
inline void fn_10036140() {
    fn_10023630();
    fn_10023630();
}
// 0x100233c0 the dword-then-byte copy
void fn_100233c0(void* dst, const void* src, uint32_t n);

// container
Container* fn_10032610(Container* c);                            // ctor
void fn_10032732(Container* c);                                  // dtor
Container* fn_10032768(Container* c);                            // Empty
bool fn_100327c9(Container* c, uint32_t needed);                 // Resize
uint32_t fn_10032c59(const Container* c);                        // GetUsedRam
Container* fn_1002c080(Container* c, uint32_t entry);            // Add
inline uint32_t fn_100233a0c(const Container* c) { return c->curNb; }  // the +4 accessor 0x100233a0
inline void fn_100233e0(Container* c) {                                  // Reset
    if (c->curNb != 0) c->curNb = 0;
}
inline uint32_t fn_10023400(const Container* c, uint32_t i) { return c->entries[i]; }  // GetEntry

// points and matrices
inline Point* fn_100234e0(Point* t, const Point* p) {  // Point = Point
    *t = *p;
    return t;
}
X fn_10023520(const Point* a, const Point* b);                        // dot
Matrix3x3* fn_10023600(Matrix3x3* t, const Matrix3x3* m);             // copy
Matrix3x3* fn_10023680(const Matrix4x4* m, Matrix3x3* out);            // the 3x3 part
Matrix3x3* fn_100236e0(Matrix3x3* t, fR a, fR b, fR c, fR d, fR e, fR f, fR g, fR h,
                       fR i);
X fn_100259b0(const Point* a, const Point* b);                        // squared distance
Point* fn_10025a10(Point* p, const Matrix4x4* m);                      // p *= m
Point* fn_10028370(const Point* p, Point* out);                       // -p
Point* fn_100283b0(Point* p, fR s);                                // p *= s
Point* fn_100283f0(const Point* p, Point* out, const Matrix4x4* m);   // p * m
Matrix3x3* fn_100284b0(const Matrix3x3* a, Matrix3x3* out, const Matrix3x3* b);
Matrix4x4* fn_10028650(Matrix4x4* t, const Matrix4x4* m);             // copy
void fn_10028680(const Matrix4x4* m, Point* out);                     // GetTrans
void fn_100286b0(Matrix4x4* m, const Point* p);                       // SetTrans
Matrix4x4* fn_100286e0(const Matrix4x4* a, Matrix4x4* out, const Matrix4x4* b);
Matrix4x4* fn_10028a90(Matrix4x4* t, const fR v[16]);
OBB* fn_10028b30(OBB* o, const Point* center, const Point* extents, const Matrix3x3* rot);
void fn_10028b70();
void fn_10028ba0(Point* out, const Point* p, const Matrix3x3* rot, const Point* trans);
Point* fn_10029660(const Point* a, Point* out, const Point* b);      // cross
bool fn_100296d0(const Point* normal, fR d, const Point* maxbox);  // plane-box overlap
void fn_10033720(Matrix4x4* out, const Matrix4x4* m);                 // InvertPR
bool fn_1003a0ff(const OBB* o, const OBB* box);                        // ContainsBox
OBB* fn_1003a480(OBB* o);
void fn_1003a4b0(const OBB* o, const Matrix4x4* m, OBB* out);         // Rotate
Matrix4x4* fn_1003a560(const Matrix3x3* m, Matrix4x4* out);           // 3x3 to 4x4
AABBBox* fn_1003aec0(AABBBox* t, const AABBBox* b);                    // Add
template <class N>
inline N* fn_1003aec0(N* t, const N* b) {
    return (N*)fn_1003aec0((AABBBox*)t, (const AABBBox*)b);
}
// the plane (n, d) of a triangle and its transform (0x10023450, planes collider)
struct Plane {  // 0x10
    Point n;
    fR d;
};


Plane* fn_10038fc0(Plane* a, uint32_t flags);

#if OPCODE_PTR32
static_assert(sizeof(Container) == 0x10 && sizeof(OBB) == 0x3c);
#endif

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::opcode
