// the ice helpers of riwc's sekai.dll that no riwc path reaches: OBB and AABB utilities, the random helpers,
// the homogeneous points. every function here is unreachable in riwc; the reference given is the reach
// table's ([S1]: no reference at all; [S5]: only unreachable callers). sums of products follow the listings'
// usual left to right accumulation
#include "sekai/num.h"
#include "opcode/ice.h"
#include "opcode/ice2.h"
#include "opcode/point.h"
#include "opcode/tree.h"

namespace bloomoo::riwc::opcode {
BLOOMOO_NUM_BEGIN

namespace {
inline X dot3(fR a0, fR b0, fR a1, fR b1, fR a2, fR b2) {
    return (X(a0) * X(b0) + X(a1) * X(b1)) + X(a2) * X(b2);
}
inline X dot4(fR a0, fR b0, fR a1, fR b1, fR a2, fR b2, fR a3, fR b3) {
    return dot3(a0, b0, a1, b1, a2, b2) + X(a3) * X(b3);
}
}  // namespace

// the data tables (initialised data, read with rea): 8 box vertex normals, 12 edges as vertex pairs, 12 edge
// normals; one set for the OBB (0x10040354..), one for the AABB (0x100404a4..), with the same values
static const fR kVertexNormals[24] = {
    -0.577350259f, -0.577350259f, -0.577350259f, 0.577350259f,  -0.577350259f, -0.577350259f,
    0.577350259f,  0.577350259f,  -0.577350259f, -0.577350259f, 0.577350259f,  -0.577350259f,
    -0.577350259f, -0.577350259f, 0.577350259f,  0.577350259f,  -0.577350259f, 0.577350259f,
    0.577350259f,  0.577350259f,  0.577350259f,  -0.577350259f, 0.577350259f,  0.577350259f};
static const uint32_t kEdges[24] = {0, 1, 1, 2, 2, 3, 3, 0, 7, 6, 6, 5, 5, 4, 4, 7, 1, 5, 6, 2, 3, 7, 4, 0};
static const fR kEdgeNormals[36] = {
    0,           -0.70710677f, -0.70710677f, 0.70710677f, 0,           -0.70710677f,
    0,           0.70710677f,  -0.70710677f, -0.70710677f, 0,          -0.70710677f,
    0,           0.70710677f,  0.70710677f,  0.70710677f, 0,           0.70710677f,
    0,           -0.70710677f, 0.70710677f,  -0.70710677f, 0,          0.70710677f,
    0.70710677f, -0.70710677f, 0,            0.70710677f, 0.70710677f, 0,
    -0.70710677f, 0.70710677f, 0,            -0.70710677f, -0.70710677f, 0};
const fR* const g_10040354 = kVertexNormals;
const uint32_t* const g_100403b4 = kEdges;
const fR* const g_10040414 = kEdgeNormals;
const fR* const g_100404a4 = kVertexNormals;
const uint32_t* const g_10040504 = kEdges;
const fR* const g_10040564 = kEdgeNormals;
// 0x1003d7f8: the box outlines seen from outside, by outcode (64 entries: up to 7 vertex indices, the count)
static const int8_t kHull[64][8] = {
    {-1, -1, -1, -1, -1, -1, -1, 0}, {0, 4, 7, 3, 0, -1, -1, 4}, {1, 2, 6, 5, 1, -1, -1, 4}, {-1, -1, -1, -1, -1, -1, -1, 0},
    {0, 1, 5, 4, 0, -1, -1, 4},     {0, 1, 5, 4, 7, 3, 0, 6},   {0, 1, 2, 6, 5, 4, 0, 6},   {-1, -1, -1, -1, -1, -1, -1, 0},
    {2, 3, 7, 6, 2, -1, -1, 4},     {0, 4, 7, 6, 2, 3, 0, 6},   {1, 2, 3, 7, 6, 5, 1, 6},   {-1, -1, -1, -1, -1, -1, -1, 0},
    {-1, -1, -1, -1, -1, -1, -1, 0}, {-1, -1, -1, -1, -1, -1, -1, 0}, {-1, -1, -1, -1, -1, -1, -1, 0}, {-1, -1, -1, -1, -1, -1, -1, 0},
    {0, 3, 2, 1, 0, -1, -1, 4},     {0, 4, 7, 3, 2, 1, 0, 6},   {0, 3, 2, 6, 5, 1, 0, 6},   {-1, -1, -1, -1, -1, -1, -1, 0},
    {0, 3, 2, 1, 5, 4, 0, 6},       {1, 5, 4, 7, 3, 2, 1, 6},   {0, 3, 2, 6, 5, 4, 0, 6},   {-1, -1, -1, -1, -1, -1, -1, 0},
    {0, 3, 7, 6, 2, 1, 0, 6},       {0, 4, 7, 6, 2, 1, 0, 6},   {0, 3, 7, 6, 5, 1, 0, 6},   {-1, -1, -1, -1, -1, -1, -1, 0},
    {-1, -1, -1, -1, -1, -1, -1, 0}, {-1, -1, -1, -1, -1, -1, -1, 0}, {-1, -1, -1, -1, -1, -1, -1, 0}, {-1, -1, -1, -1, -1, -1, -1, 0},
    {4, 5, 6, 7, 4, -1, -1, 4},     {0, 4, 5, 6, 7, 3, 0, 6},   {1, 2, 6, 7, 4, 5, 1, 6},   {-1, -1, -1, -1, -1, -1, -1, 0},
    {0, 1, 5, 6, 7, 4, 0, 6},       {0, 1, 5, 6, 7, 3, 0, 6},   {0, 1, 2, 6, 7, 4, 0, 6},   {-1, -1, -1, -1, -1, -1, -1, 0},
    {2, 3, 7, 4, 5, 6, 2, 6},       {0, 4, 5, 6, 2, 3, 0, 6},   {1, 2, 3, 7, 4, 5, 1, 6},   {-1, -1, -1, -1, -1, -1, -1, 0},
    {-1, -1, -1, -1, -1, -1, -1, 0}, {-1, -1, -1, -1, -1, -1, -1, 0}, {-1, -1, -1, -1, -1, -1, -1, 0}, {-1, -1, -1, -1, -1, -1, -1, 0},
    {-1, -1, -1, -1, -1, -1, -1, 0}, {-1, -1, -1, -1, -1, -1, -1, 0}, {-1, -1, -1, -1, -1, -1, -1, 0}, {-1, -1, -1, -1, -1, -1, -1, 0},
    {-1, -1, -1, -1, -1, -1, -1, 0}, {-1, -1, -1, -1, -1, -1, -1, 0}, {-1, -1, -1, -1, -1, -1, -1, 0}, {-1, -1, -1, -1, -1, -1, -1, 0},
    {-1, -1, -1, -1, -1, -1, -1, 0}, {-1, -1, -1, -1, -1, -1, -1, 0}, {-1, -1, -1, -1, -1, -1, -1, 0}, {-1, -1, -1, -1, -1, -1, -1, 0}};

// the crt's rand / srand (msvcrt.dll, outside sekai): hooks the integration sets; the default is msvcrt's
// per-thread lcg
static uint32_t s_holdrand = 1;
int (*g_crtRand)() = []() -> int {
    s_holdrand = s_holdrand * 214013u + 2531011u;
    return (int)((s_holdrand >> 16) & 0x7fff);
};
void (*g_crtSrand)(uint32_t) = [](uint32_t s) { s_holdrand = s; };

// ---- small Point / matrix helpers ----
// 0x10023560 out = p * m (3x3). [S5] refs 0x10023450, 0x10039cde, 0x10039d88
Point* fn_10023560(const Point* p, Point* out, const Matrix3x3* m) {
    const fR z = dot3(p->x, m->m[2], p->y, m->m[5], p->z, m->m[8]).f();
    const fR y = dot3(p->x, m->m[1], p->y, m->m[4], p->z, m->m[7]).f();
    const fR x = dot3(p->x, m->m[0], p->y, m->m[3], p->z, m->m[6]).f();
    return fn_100368f0(out, x, y, z);
}
// 0x10023660 a 4x4 row as a Point. [S5] ref 0x10023640
Point* fn_10023660(Matrix4x4* m, int row) { return (Point*)&m->m[row * 4]; }
// 0x10023640 GetTrans (row 3). [S5] ref 0x10023450
Point* fn_10023640(Matrix4x4* m) { return fn_10023660(m, 3); }
// 0x10023450 transform a plane: n * the 3x3 of m, d - (trans . n'). [S5] ref 0x10021fb9
void fn_10023450(Plane* out, const Plane* p, const Matrix4x4* m) {
    Matrix3x3 r, c;
    Point t, n;
    fn_10023680(m, &r);
    out->n = *fn_10023560(&p->n, &n, fn_10023600(&c, &r));
    fn_10023630();
    fn_10023630();
    fn_10023630();
    Point tr;
    fn_100234e0(&tr, fn_10023640((Matrix4x4*)m));
    out->d = (X(p->d) - fn_10023520(&tr, &out->n)).f();
    (void)t;
    fn_10023630();
}
// 0x10023ba0 a quantized count (low 4 bits + 1). [S5] refs 0x10022e28, 0x100254e7, 0x10027e29
int fn_10023ba0(const uint32_t* p) { return (int)(*p & 0xf) + 1; }
// 0x10023bc0 the rest of that dword (>> 4). [S5] the same refs
uint32_t fn_10023bc0(const uint32_t* p) { return *p >> 4; }
// 0x1003a460 a 3x3 row as a Point. [S5] refs 0x1002bf80, 0x1003956e, 0x100398bb, 0x10039dd4
const Point* fn_1003a460(const Matrix3x3* m, int i) { return (const Point*)&m->m[i * 3]; }
// 0x1002bf40 out = s * p. [S5] refs 0x1002a478, 0x1003bced
Point* fn_1002bf40(Point* out, fR s, const Point* p) { return fn_100368f0(out, s * p->x, s * p->y, s * p->z); }

// ---- the 4x4 inverse ----
// 0x10033846 cofactor (row, col): the 3x3 minor of rows row+1..row+3, columns col+1..col+3 (mod 4), the sign
// by row + col. [S5] refs 0x10033a8b, 0x10033af1
X fn_10033846(const Matrix4x4* mm, int row, int col) {
    auto e = [&](int r, int c) { return X(mm->m[((row + r) & 3) * 4 + ((col + c) & 3)]); };
    const X sign = ((row + col) & 1) == 0 ? X(1.0f) : X(-1.0f);
    // the products in the listing's order (the decompile prints each sum backwards)
    const X pos = (e(1, 1) * e(2, 2) * e(3, 3) + e(1, 2) * e(2, 3) * e(3, 1)) + e(1, 3) * e(2, 1) * e(3, 2);
    const X neg = (e(3, 1) * e(2, 2) * e(1, 3) + e(3, 2) * e(2, 3) * e(1, 1)) + e(3, 3) * e(2, 1) * e(1, 2);
    return (pos - neg) * sign;
}
// 0x10033a8b determinant: the first row against its cofactors, partial sums stored. [S5] ref 0x10033af1
X fn_10033a8b(const Matrix4x4* m) {
    const fR a = (fn_10033846(m, 0, 0) * X(m->m[0])).f();
    const fR b = (fn_10033846(m, 0, 1) * X(m->m[1]) + X(a)).f();
    const fR c = (fn_10033846(m, 0, 2) * X(m->m[2]) + X(b)).f();
    return fn_10033846(m, 0, 3) * X(m->m[3]) + X(c);
}
// 0x10033af1 Invert: unchanged when |det| < 1e-7 (0x1003d754); else the transposed cofactors / det. [S1]
Matrix4x4* fn_10033af1(Matrix4x4* m) {
    const X det = fn_10033a8b(m);
    Matrix4x4 t;
    if (!(fn_100239f0(det.f()) >= X(1.0e-7f))) {
        fn_10023630();
        return m;
    }
    const fR inv = 1.0f / det.f();
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++) t.m[j * 4 + i] = (fn_10033846(m, i, j) * X(inv)).f();
    *m = t;
    fn_10023630();
    return m;
}

// ---- OBB utilities (this an OBB) ----
// 0x100393e0 ContainsPoint: the offset projected on each axis strictly inside the extents. [S1]
bool fn_100393e0(const OBB* o, const Point* p) {
    Point d;
    fn_100258e0(p, &d, &o->center);
    const fR* r = o->rot.m;
    const fR* e = &o->extents.x;
    for (int i = 0; i < 3; i++) {
        const fR t = dot3(d.x, r[i * 3], d.y, r[i * 3 + 1], d.z, r[i * 3 + 2]).f();
        if (e[i] <= t || t <= -e[i]) return false;
    }
    return true;
}
// 0x10039510 Create(aabb, mtx): center and extents from the box, center * mtx, rot the 3x3 of mtx. [S1]
void fn_10039510(OBB* o, const AABBTreeNode* box, const Matrix4x4* m) {
    fn_10025fe0(box, &o->center);
    fn_10026010(box, &o->extents);
    fn_10025a10(&o->center, m);
    Matrix3x3 r;
    o->rot = *fn_10023680(m, &r);
}
// 0x1003956e ComputePlanes: the 6 face planes (n = +-axis, d = -(n . face center)). [S1]
bool fn_1003956e(const OBB* o, Plane* planes) {
    if (planes == nullptr) return false;
    Point ax[3];
    for (int i = 0; i < 3; i++) fn_100234e0(&ax[i], fn_1003a460(&o->rot, i));
    Point t;
    for (int i = 0; i < 3; i++) {
        planes[i * 2].n = ax[i];
        planes[i * 2 + 1].n = *fn_10028370(&ax[i], &t);
    }
    Point f[6], s;
    const fR* e = &o->extents.x;
    for (int i = 0; i < 3; i++) {
        fn_1002beb0(&o->center, &f[i * 2], fn_1002bf00(&ax[i], &s, e[i]));
        fn_100258e0(&o->center, &f[i * 2 + 1], fn_1002bf00(&ax[i], &s, e[i]));
    }
    for (int i = 0; i < 6; i++) planes[i].d = (-fn_10023520(&planes[i].n, &f[i])).f();
    return true;
}
// 0x100398bb ComputePoints: the 8 corners (center -+ the scaled axes, in the dll's order). [S1]
bool fn_100398bb(const OBB* o, Point* pts) {
    if (pts == nullptr) return false;
    Point a, b, c;
    fn_100234e0(&a, fn_1003a460(&o->rot, 0));
    fn_100234e0(&b, fn_1003a460(&o->rot, 1));
    fn_100234e0(&c, fn_1003a460(&o->rot, 2));
    fn_100283b0(&a, o->extents.x);
    fn_100283b0(&b, o->extents.y);
    fn_100283b0(&c, o->extents.z);
    // signs of a, b, c per corner
    static const int8_t sg[8][3] = {{-1, -1, -1}, {1, -1, -1}, {1, 1, -1}, {-1, 1, -1},
                                    {-1, -1, 1},  {1, -1, 1},  {1, 1, 1},  {-1, 1, 1}};
    for (int k = 0; k < 8; k++) {
        Point t1, t2, t3;
        const Point* p = sg[k][0] < 0 ? fn_100258e0(&o->center, &t1, &a) : fn_1002beb0(&o->center, &t1, &a);
        p = sg[k][1] < 0 ? fn_100258e0(p, &t2, &b) : fn_1002beb0(p, &t2, &b);
        p = sg[k][2] < 0 ? fn_100258e0(p, &t3, &c) : fn_1002beb0(p, &t3, &c);
        pts[k] = *p;
    }
    return true;
}
// 0x10039cde ComputeVertexNormals: the table 0x10040354 * rot. [S1]
bool fn_10039cde(const OBB* o, Point* out) {
    if (out == nullptr) return false;
    if (fn_100214a0() == 0) {
        for (uint32_t i = 0; i < 8; i++) {
            Point t;
            out[i] = *fn_10023560((const Point*)&g_10040354[i * 3], &t, &o->rot);
        }
    }
    return true;
}
// 0x10039d68 GetEdges. [S1]
const uint32_t* fn_10039d68() { return g_100403b4; }
// 0x10039d78 GetLocalEdgeNormals. [S5] ref 0x10039d88
const fR* fn_10039d78() { return g_10040414; }
// 0x10039d88 ComputeWorldEdgeNormal(i): table * rot. [S1]
void fn_10039d88(const OBB* o, uint32_t i, Point* out) {
    Point t;
    *out = *fn_10023560((const Point*)&fn_10039d78()[i * 3], &t, &o->rot);
}
// 0x10039dd4 ComputeLSS: the segment along the longest extent, radius the mean of the other two. [S1]
void fn_10039dd4(const OBB* o, fR* lss) {
    Point ax[3];
    for (int i = 0; i < 3; i++) fn_100234e0(&ax[i], fn_1003a460(&o->rot, i));
    const uint32_t k = fn_100361d0(&o->extents);
    if (k > 2) return;
    const fR* e = &o->extents.x;
    const int i1 = k == 0 ? 1 : 0, i2 = k == 2 ? 1 : 2;
    lss[6] = ((X(e[i1]) + X(e[i2])) * X(0.5f)).f();
    Point s, r;
    *(Point*)&lss[0] = *fn_1002beb0(&o->center, &r, fn_1002bf00(&ax[k], &s, e[k] - lss[6]));
    *(Point*)&lss[3] = *fn_100258e0(&o->center, &r, fn_1002bf00(&ax[k], &s, e[k] - lss[6]));
}

// ---- AABB utilities (this a box: center, extents) ----
// 0x1003ba00 the largest extent component (the dll's comparisons). [S5] ref 0x1003af60
X fn_1003ba00(const Point* p) {
    const fR m = p->y <= p->z ? p->z : p->y;
    if (p->x <= m) return X(p->y <= p->z ? p->z : p->y);
    return X(p->x);
}
// 0x1003ba90 SetCenterExtents. [S5] ref 0x1003af60
void fn_1003ba90(AABBBox* b, const Point* c, const Point* e) {
    b->center = *c;
    b->extents = *e;
}
// 0x1003af60 MakeCube: the cube of the largest extent around the center, the extent returned. [S1]
X fn_1003af60(const AABBBox* b, AABBBox* cube) {
    Point e, c, t;
    fn_10026010((const AABBTreeNode*)b, &e);
    const fR m = fn_1003ba00(&e).f();
    fn_10025fe0((const AABBTreeNode*)b, &c);
    fn_1003ba90(cube, &c, fn_100368f0(&t, m, m, m));
    return X(m);
}
// 0x1003bad0 Magnitude: sqrt of the stored ((x*x + y*y) + z*z). [S5] ref 0x1003afe4
X fn_1003bad0(const Point* p) { return fn_10025990(dot3(p->x, p->x, p->y, p->y, p->z, p->z).f()); }
// 0x1003afe4 MakeSphere: radius |extents| * 1.00001 (0x1003d9f8), center. [S1]
void fn_1003afe4(const AABBBox* b, fR* sphere) {
    fn_10026010((const AABBTreeNode*)b, (Point*)sphere);
    sphere[3] = (fn_1003bad0((const Point*)sphere) * X(1.00001001f)).f();
    fn_10025fe0((const AABBTreeNode*)b, (Point*)sphere);
}
// 0x1003bb10 GetMin(axis) / 0x1003bb40 GetMax(axis), left on st0. [S5] ref 0x1003b01d
X fn_1003bb10(const AABBBox* b, int i) { return X((&b->center.x)[i]) - X((&b->extents.x)[i]); }
X fn_1003bb40(const AABBBox* b, int i) { return X((&b->center.x)[i]) + X((&b->extents.x)[i]); }
// 0x1003b01d IsInside(box): the box's min / max stored to floats, this one's not. [S1]
bool fn_1003b01d(const AABBBox* t, const AABBBox* box) {
    for (int i = 0; i < 3; i++) {
        const X o = X(fn_1003bb10(box, i).f());
        if (!(fn_1003bb10(t, i) >= o)) return false;
    }
    for (int i = 0; i < 3; i++) {
        const X o = X(fn_1003bb40(box, i).f());
        if (!(fn_1003bb40(t, i) <= o)) return false;
    }
    return true;
}
// 0x1003b112 ComputePlanes: +-x, +-y, +-z, d = -(n . face center). [S1]
bool fn_1003b112(const AABBBox* b, Plane* planes) {
    if (planes == nullptr) return false;
    const Point c = b->center, e = b->extents;
    static const fR n[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    for (int i = 0; i < 6; i++) fn_100368f0(&planes[i].n, n[i][0], n[i][1], n[i][2]);
    Point f[6];
    fn_100368f0(&f[0], c.x + e.x, c.y, c.z);
    fn_100368f0(&f[1], c.x - e.x, c.y, c.z);
    fn_100368f0(&f[2], c.x, c.y + e.y, c.z);
    fn_100368f0(&f[3], c.x, c.y - e.y, c.z);
    fn_100368f0(&f[4], c.x, c.y, c.z + e.z);
    fn_100368f0(&f[5], c.x, c.y, c.z - e.z);
    for (int i = 0; i < 6; i++) planes[i].d = (-fn_10023520(&planes[i].n, &f[i])).f();
    return true;
}
// 0x1003b401 ComputePoints: the 8 corners from min and max. [S5] ref 0x1003b77a
bool fn_1003b401(const AABBBox* b, Point* p) {
    if (p == nullptr) return false;
    Point mn, mx;
    fn_10038dd0((const AABBTreeNode*)b, &mn);
    fn_10038e10((const AABBTreeNode*)b, &mx);
    fn_100368f0(&p[0], mn.x, mn.y, mn.z);
    fn_100368f0(&p[1], mx.x, mn.y, mn.z);
    fn_100368f0(&p[2], mx.x, mx.y, mn.z);
    fn_100368f0(&p[3], mn.x, mx.y, mn.z);
    fn_100368f0(&p[4], mn.x, mn.y, mx.z);
    fn_100368f0(&p[5], mx.x, mn.y, mx.z);
    fn_100368f0(&p[6], mx.x, mx.y, mx.z);
    fn_100368f0(&p[7], mn.x, mx.y, mx.z);
    return true;
}
// 0x1003b5ec / 0x1003b5fc / 0x1003b60c the AABB's vertex normals, edges, edge normals. [S1]
const fR* fn_1003b5ec() { return g_100404a4; }
const uint32_t* fn_1003b5fc() { return g_10040504; }
const fR* fn_1003b60c() { return g_10040564; }
// 0x1003b61c ComputeOutline(eye, &num): the outcode of the eye picks a row of the hull table 0x1003d7f8. [S5]
// ref 0x1003b77a
const int8_t* fn_1003b61c(const AABBBox* b, const Point* eye, int* num) {
    Point mn, mx;
    fn_10038dd0((const AABBTreeNode*)b, &mn);
    fn_10038e10((const AABBTreeNode*)b, &mx);
    const int pos = (eye->x < mn.x ? 1 : 0) + (eye->x <= mx.x ? 0 : 2) + (mn.y <= eye->y ? 0 : 4) +
                    (eye->y <= mx.y ? 0 : 8) + (mn.z <= eye->z ? 0 : 0x10) + (eye->z <= mx.z ? 0 : 0x20);
    *num = kHull[pos][7];
    return *num == 0 ? nullptr : kHull[pos];
}
// 0x1003bd36 ProjectToScreen(halfwidth, halfheight, mat, out): (p, 1) * mat, divided by w, scaled. [S5] ref
// 0x1003b77a
void fn_1003bd36(const Point* p, fR hw, fR hh, const Matrix4x4* m, fR* out) {
    fR h[4], r[4];
    fn_1003bf40(h, p->x, p->y, p->z, 1.0f);
    fn_1003c128(h, r, m);
    out[0] = r[0];
    out[1] = r[1];
    out[2] = r[2];
    out[3] = r[3];
    fn_10039030();
    fn_10039030();
    out[3] = 1.0f / out[3];
    out[0] = out[0] * out[3];
    out[1] = out[1] * out[3];
    out[2] = out[2] * out[3];
    out[0] = hw * out[0];
    out[0] = hw + out[0];
    out[1] = -hh * out[1];
    out[1] = hh + out[1];
}
// 0x1003b77a ComputeBoxArea(eye, mat, width, height, &num): the projected outline's area, -1 without one. [S1]
X fn_1003b77a(const AABBBox* b, const Point* eye, const Matrix4x4* m, fR w, fR h, int* num) {
    const int8_t* outline = fn_1003b61c(b, eye, num);
    if (outline == nullptr) return X(-1.0f);
    Point v[8];
    fn_1003b401(b, v);
    fR dst[8][3];
    if (fn_100214a0() == 0) {
        for (int i = 0; i < *num; i++) {
            fR hp[4];
            fn_10023430((Point*)hp);
            fn_1003bd36(&v[(int)outline[i]], w, h, m, hp);
            dst[i][0] = hp[0];
            dst[i][1] = hp[1];
            dst[i][2] = hp[2];
            fn_10039030();
        }
    }
    const int n = *num;
    const fR dx = dst[n - 1][0] - dst[0][0];
    fR sum = ((X(dst[n - 1][1]) + X(dst[0][1])) * X(dx)).f();
    if (fn_100214a0() == 0) {
        for (int i = 0; i < n - 1; i++) {
            const fR d = dst[i][0] - dst[i + 1][0];
            sum = ((X(dst[i][1]) + X(dst[i + 1][1])) * X(d) + X(sum)).f();
        }
    }
    const fR r = sum * 0.5f;
    return X(r);
}

// ---- points, homogeneous points, random ----
// 0x1003bfc0 srand. [S1]
void fn_1003bfc0(uint32_t seed) { g_crtSrand(seed); }
// 0x1003bfd1 rand (the result left in eax). [S5] ref 0x1003be80
int fn_1003bfd1() { return g_crtRand(); }
// 0x1003be80 UnitRandomFloat: rand * 3.0518509e-05 (0x1003da04), left on st0. [S5] refs 0x1003bb70, 0x1003bba6
X fn_1003be80() { return fildi(fn_1003bfd1()) * X(3.05185094e-05f); }
// 0x1003beb0 Normalize: m = (x*x + y*y) + z*z stored; unless 0, each component * (1 / sqrt m) stored. [S5]
Point* fn_1003beb0(Point* p) {
    const fR m = dot3(p->x, p->x, p->y, p->y, p->z, p->z).f();
    if (m != 0.0f) {
        const fR r = (X(1.0f) / fn_10025990(m)).f();
        p->x = r * p->x;
        p->y = r * p->y;
        p->z = r * p->z;
    }
    return p;
}
// 0x1003bb70 a random unit vector. [S1]
Point* fn_1003bb70(Point* p) {
    p->x = fn_1003be80().f();
    p->y = fn_1003be80().f();
    p->z = fn_1003be80().f();
    return fn_1003beb0(p);
}
// 0x1003bba6 a random unit vector, components in -0.5..0.5 first. [S1]
Point* fn_1003bba6(Point* p) {
    p->x = (fn_1003be80() - X(0.5f)).f();
    p->y = (fn_1003be80() - X(0.5f)).f();
    p->z = (fn_1003be80() - X(0.5f)).f();
    return fn_1003beb0(p);
}
// 0x1003bf40 HPoint::Set. [S5] refs 0x1003bbee, 0x1003bd36, 0x1003c128
fR* fn_1003bf40(fR* h, fR x, fR y, fR z, fR w) {
    fn_100368f0((Point*)h, x, y, z);
    h[3] = w;
    return h;
}
// 0x1003bbee HPoint from a Point (w 0). [S1]
fR* fn_1003bbee(const Point* p, fR* out) { return fn_1003bf40(out, p->x, p->y, p->z, 0.0f); }
// 0x1003bc1c the closest-point term of p on a ray (dir, length): (dir * (dir . d / len)) - d * (dir . dir),
// d = p - this. [S1]
Point* fn_1003bc1c(const Point* t, const Point* p, const Point* dir, fR len, Point* out) {
    Point d;
    d.x = p->x - t->x;
    d.y = p->y - t->y;
    d.z = p->z - t->z;
    fR k = fn_10023520(dir, &d).f();
    const fR dd = fn_10023520(dir, dir).f();
    k = k / len;
    Point a, b, c;
    const Point* pa = fn_1002bf00(&d, &a, dd);
    const Point* pb = fn_1002bf00(dir, &b, k);
    *out = *fn_100258e0(pb, &c, pa);
    return out;
}
// 0x1003bf70 p -= q. [S5] ref 0x1003bced
Point* fn_1003bf70(Point* p, const Point* q) {
    p->x = p->x - q->x;
    p->y = p->y - q->y;
    p->z = p->z - q->z;
    return p;
}
// 0x1003bced ProjectToPlane: p -= (p . n + d) * n. [S1]
Point* fn_1003bced(Point* p, const Plane* pl) {
    const fR s = (fn_10023520(p, &pl->n) + X(pl->d)).f();
    Point t;
    fn_1003bf70(p, fn_1002bf40(&t, s, &pl->n));
    return p;
}
// 0x1003be1e an indexed triangle set to -1 -1 -1. [S1]
void fn_1003be1e(uint32_t* t) {
    t[0] = 0xffffffffu;
    t[1] = 0xffffffffu;
    t[2] = 0xffffffffu;
}
// 0x1003be46 all three -1. [S1]
bool fn_1003be46(const int32_t* t) { return t[0] == -1 && t[1] == -1 && t[2] == -1; }
// 0x1003c090 out = p * m (3x3). [S1]
Point* fn_1003c090(const Point* p, Point* out, const Matrix3x3* m) {
    const fR z = dot3(p->x, m->m[2], p->y, m->m[5], p->z, m->m[8]).f();
    const fR y = dot3(p->x, m->m[1], p->y, m->m[4], p->z, m->m[7]).f();
    const fR x = dot3(p->x, m->m[0], p->y, m->m[3], p->z, m->m[6]).f();
    return fn_100368f0(out, x, y, z);
}
// 0x1003c128 out = h * m (4x4). [S5] ref 0x1003bd36
fR* fn_1003c128(const fR* h, fR* out, const Matrix4x4* m) {
    fR r[4];
    for (int j = 3; j >= 0; j--) r[j] = dot4(h[0], m->m[j], h[1], m->m[4 + j], h[2], m->m[8 + j], h[3], m->m[12 + j]).f();
    return fn_1003bf40(out, r[0], r[1], r[2], r[3]);
}
// 0x1003c223 h *= m (4x4): the four sums go to stack temporaries first (rea listing), then into h. [S1]
fR* fn_1003c223(fR* h, const Matrix4x4* m) {
    fR r[4];
    for (int j = 0; j < 4; j++) r[j] = dot4(h[0], m->m[j], h[1], m->m[4 + j], h[2], m->m[8 + j], h[3], m->m[12 + j]).f();
    for (int j = 0; j < 4; j++) h[j] = r[j];
    return h;
}
// 0x1003c01c a random number below n from the id 0x10041df8 (0x1003c060). [S1]
uint32_t fn_1003c01c(uint32_t n) { return (uint32_t)fn_1003c060((int32_t*)&g_10041df8) % n; }
// 0x1003c060 the id's lcg step: s * 0x7ff8a3ed + 0x2aa01d31. [S5] ref 0x1003c01c
int32_t fn_1003c060(int32_t* s) {
    *s = (int32_t)((uint32_t)*s * 0x7ff8a3edu + 0x2aa01d31u);
    return *s;
}

// ---- container leftovers ----
// 0x10032663 ctor(size, growth). [S1]
Container* fn_10032663(Container* c, uint32_t size, fR growth) {
    c->maxNb = 0;
    c->curNb = 0;
    c->entries = nullptr;
    c->growth = growth;
    g_10041154 = g_10041154 + 1;
    g_10041158 = g_10041158 + 0x10;
    fn_100328d5(c, size);
    return c;
}
// 0x100326c1 copy ctor: the counters, then the four dwords copied (the pointer shared). [S1]
Container* fn_100326c1(Container* c, const Container* o) {
    c->maxNb = 0;
    c->curNb = 0;
    c->entries = nullptr;
    c->growth = 2.0f;
    g_10041154 = g_10041154 + 1;
    g_10041158 = g_10041158 + 0x10;
    *c = *o;
    return c;
}
// 0x100328d5 SetSize. [S5] ref 0x10032663
bool fn_100328d5(Container* c, uint32_t size) {
    fn_10032768(c);
    if (size == 0) return false;
    c->maxNb = size;
    c->entries = (uint32_t*)opNew(c->maxNb << 2);
    if (c->entries == nullptr) return false;
    g_10041158 = g_10041158 + (int32_t)c->maxNb * 4;
    return true;
}
// 0x1003293d Refit: max = cur, the entries copied to a fitting array. [S1]
bool fn_1003293d(Container* c) {
    g_10041158 = g_10041158 + (int32_t)c->maxNb * -4;
    c->maxNb = c->curNb;
    if (c->maxNb == 0) return false;
    uint32_t* n = (uint32_t*)opNew(c->maxNb << 2);
    if (n == nullptr) return false;
    g_10041158 = g_10041158 + (int32_t)c->maxNb * 4;
    fn_100233c0(n, c->entries, c->curNb << 2);
    if (c->entries != nullptr) {
        opDelete(c->entries);
        c->entries = nullptr;
    }
    c->entries = n;
    return true;
}
// 0x10032a01 Contains(entry, &location). [S5] refs 0x10032b78, 0x10032beb
bool fn_10032a01(const Container* c, uint32_t entry, uint32_t* location) {
    if (fn_100214a0() == 0) {
        for (uint32_t i = 0; i < c->curNb; i++) {
            if (c->entries[i] == entry) {
                if (location != nullptr) *location = i;
                return true;
            }
        }
    }
    return false;
}
// 0x10032c70 DeleteIndex: the last entry moves into the slot. [S5] ref 0x10032a64
void fn_10032c70(Container* c, uint32_t i) {
    c->curNb = c->curNb - 1;
    c->entries[i] = c->entries[c->curNb];
}
// 0x10032a64 Delete(entry). [S1]
bool fn_10032a64(Container* c, uint32_t entry) {
    if (fn_100214a0() == 0) {
        for (uint32_t i = 0; i < c->curNb; i++) {
            if (c->entries[i] == entry) {
                fn_10032c70(c, i);
                return true;
            }
        }
    }
    return false;
}
// 0x10032ac5 DeleteKeepingOrder(entry). [S1]
bool fn_10032ac5(Container* c, uint32_t entry) {
    if (fn_100214a0() == 0) {
        for (uint32_t i = 0; i < c->curNb; i++) {
            if (c->entries[i] == entry) {
                c->curNb = c->curNb - 1;
                if (fn_100214a0() == 0) {
                    for (uint32_t j = i; j < c->curNb; j++) c->entries[j] = c->entries[j + 1];
                }
                return true;
            }
        }
    }
    return false;
}
// 0x10032b78 FindNext(&entry, wrap): wrap 1 goes to the first, else stays at the last. [S1]
Container* fn_10032b78(Container* c, uint32_t* entry, int wrap) {
    uint32_t loc;
    if (fn_10032a01(c, *entry, &loc)) {
        loc++;
        if (loc == c->curNb) loc = wrap == 1 ? 0 : c->curNb - 1;
        *entry = c->entries[loc];
    }
    return c;
}
// 0x10032beb FindPrev(&entry, wrap). [S1]
Container* fn_10032beb(Container* c, uint32_t* entry, int wrap) {
    uint32_t loc;
    if (fn_10032a01(c, *entry, &loc)) {
        loc--;
        if (loc == 0xffffffffu) loc = wrap == 1 ? c->curNb - 1 : 0;
        *entry = c->entries[loc];
    }
    return c;
}
// 0x10025f80 Add(entries, nb). [S5] refs 0x100253a3, 0x1002b3e0, 0x1002bd7d
Container* fn_10025f80(Container* c, const uint32_t* entries, uint32_t nb) {
    if (c->maxNb < c->curNb + nb) fn_100327c9(c, nb);
    fn_100233c0(c->entries + c->curNb, entries, nb << 2);
    c->curNb = c->curNb + nb;
    return c;
}

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::opcode
