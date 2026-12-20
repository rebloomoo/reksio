// the tree-tree collider of riwc's sekai.dll (opcode part): Collide 0x1002e00c and everything under it.
// unreachable in riwc: 0x1002e00c has no reference ([S1]); its static 0x10040fd8 is only built and destroyed.
// sums of products follow the dll's left to right accumulation (the decompile prints them backwards)
#include "sekai/num.h"
#include <utility>

#include "opcode/collider.h"
#include "opcode/ice2.h"
#include "opcode/point.h"

namespace bloomoo::riwc::opcode {
BLOOMOO_NUM_BEGIN

// the pair cache: the last pair, then the two models
struct BVTCache {
    uint32_t id0, id1;     // +0x00
    const Model* model0;   // +0x08
    const Model* model1;   // +0x0c
};

// 0x10030670 zero n bytes (dwords, then bytes). [S5] ref 0x10030650
void fn_10030670(void* p, uint32_t n) {
    uint8_t* d = (uint8_t*)p;
    for (uint32_t i = n >> 2; i != 0; i--, d += 4) std::memset(d, 0, 4);
    for (uint32_t i = n & 3; i != 0; i--) *d++ = 0;
}
// 0x10030650 Matrix4x4::Zero. [S5] ref 0x10030610
void fn_10030650(Matrix4x4* m) { fn_10030670(m, 0x40); }
// 0x10030610 Matrix4x4::Identity. [S5] ref 0x1002e1d0
void fn_10030610(Matrix4x4* m) {
    fn_10030650(m);
    m->m[15] = 1.0f;
    m->m[10] = 1.0f;
    m->m[5] = 1.0f;
    m->m[0] = 1.0f;
}
// 0x100305d0 Setup(imesh0, imesh1). [S5] ref 0x1002e00c
bool fn_100305d0(AABBTreeCollider* c, const MeshInterface* m0, const MeshInterface* m1) {
    c->imesh0 = m0;
    c->imesh1 = m1;
    return c->imesh0 != nullptr && c->imesh1 != nullptr;
}
// 0x100325a0 the largest quantized extent of a node. [S5] ref 0x1002f3ab
uint16_t fn_100325a0(const AABBQuantizedNode* n) {
    uint16_t m = n->extents[0];
    if (m < n->extents[1]) m = n->extents[1];
    if (m < n->extents[2]) m = n->extents[2];
    return m;
}

// 0x1002c8f0 coplanar triangle - triangle (from its rea listing): the two axes of the largest |N| component
// dropped (a > b, then a > c / c > b, a nan taking the else side), each edge of V against the edges of U, then
// each triangle's first vertex inside the other. [S5] ref 0x10030dd0
bool fn_1002c8f0(const Point* N, const Point* V0, const Point* V1, const Point* V2, const Point* U0, const Point* U1,
                 const Point* U2) {
    const fR a = fn_100239f0(N->x).f();
    const fR b = fn_100239f0(N->y).f();
    const fR c = fn_100239f0(N->z).f();
    int16_t i0, i1;
    if (a > b) {
        if (a > c) {
            i0 = 1;
            i1 = 2;
        } else {
            i0 = 0;
            i1 = 1;
        }
    } else if (c > b) {
        i0 = 0;
        i1 = 1;
    } else {
        i0 = 0;
        i1 = 2;
    }
    auto P = [](const Point* p, int i) { return (&p->x)[i]; };
    // one edge (Ax, Ay from V) against the edge U0 U1 (fcomp shapes of 0x1002ca90..0x1002cb5a)
    auto edgeEdge = [&](fR Ax, fR Ay, const Point* V, const Point* A, const Point* B) {
        const fR Bx = P(A, i0) - P(B, i0);
        const fR By = P(A, i1) - P(B, i1);
        const fR Cx = P(V, i0) - P(A, i0);
        const fR Cy = P(V, i1) - P(A, i1);
        const fR f = (X(Ay) * X(Bx) - X(Ax) * X(By)).f();
        const fR d = (X(By) * X(Cx) - X(Bx) * X(Cy)).f();
        bool in;
        if (f > 0.0f) {
            in = d >= 0.0f && !(d > f);
            if (!in) in = !(f >= 0.0f) && !(d > 0.0f) && d >= f;
        } else {
            in = !(f >= 0.0f) && !(d > 0.0f) && d >= f;
        }
        if (!in) return false;
        const fR e = (X(Ax) * X(Cy) - X(Ay) * X(Cx)).f();
        if (f > 0.0f) return e >= 0.0f && !(e > f);
        return !(e > 0.0f) && e >= f;
    };
    auto edgeTri = [&](const Point* A, const Point* B) {
        const fR Ax = P(B, i0) - P(A, i0);
        const fR Ay = P(B, i1) - P(A, i1);
        return edgeEdge(Ax, Ay, A, U0, U1) || edgeEdge(Ax, Ay, A, U1, U2) || edgeEdge(Ax, Ay, A, U2, U0);
    };
    if (edgeTri(V0, V1) || edgeTri(V1, V2) || edgeTri(V2, V0)) return true;
    // the point-in-triangle sides: a = Q1 - Q0 on i1, b = -(Q1 - Q0) on i0, c = (-a * Q0[i0], stored) -
    // b * Q0[i1], d = (b * P[i1] + (a * P[i0], stored)) + c
    auto side = [&](const Point* p, const Point* q0, const Point* q1) {
        const fR sa = P(q1, i1) - P(q0, i1);
        const fR sb = (-(X(P(q1, i0)) - X(P(q0, i0)))).f();
        const fR na = -sa;
        const fR t = na * P(q0, i0);
        const fR sc = (X(t) - X(sb) * X(P(q0, i1))).f();
        const fR t3 = sa * P(p, i0);
        return ((X(sb) * X(P(p, i1)) + X(t3)) + X(sc)).f();
    };
    auto inTri = [&](const Point* p, const Point* q0, const Point* q1, const Point* q2) {
        const fR d0 = side(p, q0, q1);
        const fR d1 = side(p, q1, q2);
        const fR d2 = side(p, q2, q0);
        return X(d0) * X(d1) > X(0.0) && X(d0) * X(d2) > X(0.0);
    };
    if (inTri(V0, U0, U1, U2)) return true;
    return inTri(U0, V0, V1, V2);
}

// 0x10030dd0 triangle - triangle (from its rea listing), counting a primitive-primitive test: each triangle's
// vertices against the other's plane (|d| < 1e-6 taken as 0), the interval of each on the line of the two
// planes projected on its largest axis, coplanar triangles to 0x1002c8f0
bool fn_10030dd0(AABBTreeCollider* c, const Point* V0, const Point* V1, const Point* V2, const Point* U0,
                 const Point* U1, const Point* U2) {
    c->nbPrimPrimTests++;
    Point E1, E2, N1, N2, nn, D;
    fn_100258e0(V1, &E1, V0);
    fn_100258e0(V2, &E2, V0);
    fn_10029660(&E1, &N1, &E2);
    const fR d1 = fn_10023520(fn_10028370(&N1, &nn), V0).f();
    fR du0 = (fn_10023520(&N1, U0) + X(d1)).f();
    fR du1 = (fn_10023520(&N1, U1) + X(d1)).f();
    fR du2 = (fn_10023520(&N1, U2) + X(d1)).f();
    const X eps(1.0e-6f);  // 0x1003d718
    if (!(fn_100239f0(du0) >= eps)) du0 = 0.0f;
    if (!(fn_100239f0(du1) >= eps)) du1 = 0.0f;
    if (!(fn_100239f0(du2) >= eps)) du2 = 0.0f;
    const fR du0du1 = du0 * du1;
    const fR du0du2 = du0 * du2;
    if (du0du1 > 0.0f && du0du2 > 0.0f) return false;
    E1 = *fn_100258e0(U1, &nn, U0);
    E2 = *fn_100258e0(U2, &nn, U0);
    fn_10029660(&E1, &N2, &E2);
    const fR d2 = fn_10023520(fn_10028370(&N2, &nn), U0).f();
    fR dv0 = (fn_10023520(&N2, V0) + X(d2)).f();
    fR dv1 = (fn_10023520(&N2, V1) + X(d2)).f();
    fR dv2 = (fn_10023520(&N2, V2) + X(d2)).f();
    if (!(fn_100239f0(dv0) >= eps)) dv0 = 0.0f;
    if (!(fn_100239f0(dv1) >= eps)) dv1 = 0.0f;
    if (!(fn_100239f0(dv2) >= eps)) dv2 = 0.0f;
    const fR dv0dv1 = dv0 * dv1;
    const fR dv0dv2 = dv0 * dv2;
    if (dv0dv1 > 0.0f && dv0dv2 > 0.0f) return false;
    fn_10029660(&N1, &D, &N2);
    fR mx = fn_100239f0(D.x).f();
    int16_t index = 0;
    const fR bb = fn_100239f0(D.y).f();
    const fR cc = fn_100239f0(D.z).f();
    if (bb > mx) {
        mx = bb;
        index = 1;
    }
    if (cc > mx) {
        mx = cc;
        index = 2;
    }
    const fR vp0 = (&V0->x)[index], vp1 = (&V1->x)[index], vp2 = (&V2->x)[index];
    const fR up0 = (&U0->x)[index], up1 = (&U1->x)[index], up2 = (&U2->x)[index];
    // the intervals: a pivot vertex (the one alone on its side), b and c its edges scaled, x0 x1 the distance
    // differences; 0 = coplanar (test ah,0x40: equal or nan)
    auto intervals = [](fR p0, fR p1, fR p2, fR d0, fR d1, fR d2, fR d0d1, fR d0d2, fR* A,
                        fR* B, fR* C, fR* x0, fR* x1) {
        auto set = [&](fR a, fR q, fR r, fR d, fR e0, fR e1) {
            *A = a;
            *B = ((X(q) - X(a)) * X(d)).f();
            *C = ((X(r) - X(a)) * X(d)).f();
            *x0 = d - e0;
            *x1 = d - e1;
        };
        if (d0d1 > 0.0f) set(p2, p0, p1, d2, d0, d1);
        else if (d0d2 > 0.0f) set(p1, p0, p2, d1, d0, d2);
        else if (X(d1) * X(d2) > X(0.0) || !(d0 == 0.0f || d0 != d0)) set(p0, p1, p2, d0, d1, d2);
        else if (!(d1 == 0.0f || d1 != d1)) set(p1, p0, p2, d1, d0, d2);
        else if (!(d2 == 0.0f || d2 != d2)) set(p2, p0, p1, d2, d0, d1);
        else return false;
        return true;
    };
    fR a, b, cv, x0, x1, d, e, f, y0, y1;
    if (!intervals(vp0, vp1, vp2, dv0, dv1, dv2, dv0dv1, dv0dv2, &a, &b, &cv, &x0, &x1))
        return fn_1002c8f0(&N1, V0, V1, V2, U0, U1, U2);
    if (!intervals(up0, up1, up2, du0, du1, du2, du0du1, du0du2, &d, &e, &f, &y0, &y1))
        return fn_1002c8f0(&N1, V0, V1, V2, U0, U1, U2);
    const fR xx = x0 * x1;
    const fR yy = y0 * y1;
    const fR xxyy = xx * yy;
    fR tmp = a * xxyy;
    fR is10 = ((X(b) * X(x1)) * X(yy) + X(tmp)).f();
    fR is11 = ((X(cv) * X(x0)) * X(yy) + X(tmp)).f();
    tmp = d * xxyy;
    fR is20 = ((X(e) * X(xx)) * X(y1) + X(tmp)).f();
    fR is21 = ((X(f) * X(xx)) * X(y0) + X(tmp)).f();
    if (is10 > is11) std::swap(is10, is11);
    if (is20 > is21) std::swap(is20, is21);
    if (!(is11 >= is20)) return false;  // test ah,1: below or nan
    if (!(is21 >= is10)) return false;
    return true;
}

// 0x10030690 box - box (separating axes) of a box of tree 0 (ea, ca) and one of tree 1 (eb, cb) brought into
// frame 0 by R1to0 / T1to0, counting a BV-BV test; the 9 cross axes only with the full box-box test or on the
// first test. every radius is stored to a float; each test fails on fabs > radius (test ah,0x41: a nan passes)
bool fn_10030690(AABBTreeCollider* c, const Point* ea, const Point* ca, const Point* eb, const Point* cb) {
    c->nbBVBVTests++;
    const fR* R = c->R1to0.m;  // +0x7c
    const fR* A = c->AR.m;     // +0x34
    const fR* T = &c->T1to0.x;  // +0xac
    fR t[3];
    for (int i = 0; i < 3; i++) {
        t[i] = ((((X(R[i]) * X(cb->x) + X(R[3 + i]) * X(cb->y)) + X(R[6 + i]) * X(cb->z)) + X(T[i])) - X((&ca->x)[i]))
                   .f();
        // the radius: eb.x * A, plus ea's component, then the other two products, stored
        const fR r = (((X(eb->x) * X(A[i]) + X((&ea->x)[i])) + X(eb->y) * X(A[3 + i])) + X(eb->z) * X(A[6 + i])).f();
        if (fn_100239f0(t[i]) > X(r)) return false;  // test ah,0x41: a nan passes
    }
    for (int i = 0; i < 3; i++) {
        const X p = (X(t[0]) * X(R[i * 3]) + X(t[1]) * X(R[i * 3 + 1])) + X(t[2]) * X(R[i * 3 + 2]);
        const fR r = (((X(ea->x) * X(A[i * 3]) + X(ea->y) * X(A[i * 3 + 1])) + X(ea->z) * X(A[i * 3 + 2])) +
                         X((&eb->x)[i]))
                            .f();
        if (fn_100239f0(p.f()) > X(r)) return false;
    }
    if (c->fullBoxBoxTest == 0 && c->nbBVBVTests != 1) return true;
    // (a, ra, b, rb): fabs(t[a]*R[ra] - t[b]*R[rb]); radius (ea[0] ea[1] eb[0] eb[1] against A)
    struct Ax {
        int a, ra, b, rb;
        int e0, a0, e1, a1, f0, b0, f1, b1;
    };
    const Ax ax[9] = {
        {2, 1, 1, 2, 1, 2, 2, 1, 1, 6, 2, 3},  {2, 4, 1, 5, 1, 5, 2, 4, 0, 6, 2, 0},
        {2, 7, 1, 8, 1, 8, 2, 7, 0, 3, 1, 0},  {0, 2, 2, 0, 0, 2, 2, 0, 1, 7, 2, 4},
        {0, 5, 2, 3, 0, 5, 2, 3, 0, 7, 2, 1},  {0, 8, 2, 6, 0, 8, 2, 6, 0, 4, 1, 1},
        {1, 0, 0, 1, 0, 1, 1, 0, 1, 8, 2, 5},  {1, 3, 0, 4, 0, 4, 1, 3, 0, 8, 2, 2},
        {1, 6, 0, 7, 0, 7, 1, 6, 0, 5, 1, 2},
    };
    const fR* EA = &ea->x;
    const fR* EB = &eb->x;
    for (int k = 0; k < 9; k++) {
        const Ax& x = ax[k];
        const fR f = (X(t[x.a]) * X(R[x.ra]) - X(t[x.b]) * X(R[x.rb])).f();
        const fR r = (((X(EA[x.e0]) * X(A[x.a0]) + X(EA[x.e1]) * X(A[x.a1])) + X(EB[x.f0]) * X(A[x.b0])) +
                         X(EB[x.f1]) * X(A[x.b1]))
                            .f();
        if (X(r) < fn_100239f0(f)) return false;
    }
    return true;
}

// 0x10031850 the leaf triangle (+0xe8, in this tree's frame) against a box, counting a BV-primitive test: the
// box axes, the plane (0x100296d0), and the nine edge axes only with the full primitive-box test (+0x111)
bool fn_10031850(AABBTreeCollider* c, const Point* center, const Point* ext) {
    c->nbBVPrimTests++;
    Point v[3];
    for (int k = 0; k < 3; k++) {
        const fR a = (&c->leafVerts[0].x)[k] - (&center->x)[k];
        const fR b = (&c->leafVerts[1].x)[k] - (&center->x)[k];
        const fR d = (&c->leafVerts[2].x)[k] - (&center->x)[k];
        (&v[0].x)[k] = a;
        (&v[1].x)[k] = b;
        (&v[2].x)[k] = d;
        fR mn = a, mx = a;
        if (!(b >= mn)) mn = b;  // test ah,1: a nan takes it
        if (b > mx) mx = b;      // test ah,0x41
        if (!(d >= mn)) mn = d;
        if (d > mx) mx = d;
        const fR e = (&ext->x)[k];
        if (mn > e || -e > mx) return false;
    }
    Point e0, e1, e2, n, nn;
    fn_100258e0(&v[1], &e0, &v[0]);
    fn_100258e0(&v[2], &e1, &v[1]);
    fn_10029660(&e0, &n, &e1);
    const fR dd = fn_10023520(fn_10028370(&n, &nn), &v[0]).f();
    if (!fn_100296d0(&n, dd, ext)) return false;
    if (c->fullPrimBoxTest == 0) return true;
    auto axis = [](fR pa, fR pb, fR rad) {
        fR mn = pa, mx = pb;
        if (pb < pa) {
            mn = pb;
            mx = pa;
        }
        return !(rad < mn || mx < -rad);
    };
    auto cr = [](fR a, fR u, fR b, fR w) { return (X(a) * X(u) - X(b) * X(w)).f(); };
    auto rad = [](fR f0, fR x0, fR f1, fR x1) { return (X(f0) * X(x0) + X(f1) * X(x1)).f(); };
    const Point* v0 = &v[0];
    const Point* v1 = &v[1];
    const Point* v2 = &v[2];
    const fR fey0 = fn_100239f0(e0.y).f(), fez0 = fn_100239f0(e0.z).f();
    if (!axis(cr(e0.z, v0->y, e0.y, v0->z), cr(e0.z, v2->y, e0.y, v2->z), rad(fez0, ext->y, fey0, ext->z))) return false;
    const fR fex0 = fn_100239f0(e0.x).f();
    if (!axis(cr(e0.x, v0->z, e0.z, v0->x), cr(e0.x, v2->z, e0.z, v2->x), rad(fez0, ext->x, fex0, ext->z))) return false;
    if (!axis(cr(e0.y, v1->x, e0.x, v1->y), cr(e0.y, v2->x, e0.x, v2->y), rad(fey0, ext->x, fex0, ext->y))) return false;
    const fR fey1 = fn_100239f0(e1.y).f(), fez1 = fn_100239f0(e1.z).f();
    if (!axis(cr(e1.z, v0->y, e1.y, v0->z), cr(e1.z, v2->y, e1.y, v2->z), rad(fez1, ext->y, fey1, ext->z))) return false;
    const fR fex1 = fn_100239f0(e1.x).f();
    if (!axis(cr(e1.x, v0->z, e1.z, v0->x), cr(e1.x, v2->z, e1.z, v2->x), rad(fez1, ext->x, fex1, ext->z))) return false;
    if (!axis(cr(e1.y, v0->x, e1.x, v0->y), cr(e1.y, v1->x, e1.x, v1->y), rad(fey1, ext->x, fex1, ext->y))) return false;
    fn_100258e0(v0, &e2, v2);
    const fR fey2 = fn_100239f0(e2.y).f(), fez2 = fn_100239f0(e2.z).f();
    if (!axis(cr(e2.z, v0->y, e2.y, v0->z), cr(e2.z, v1->y, e2.y, v1->z), rad(fez2, ext->y, fey2, ext->z))) return false;
    const fR fex2 = fn_100239f0(e2.x).f();
    if (!axis(cr(e2.x, v0->z, e2.z, v0->x), cr(e2.x, v1->z, e2.z, v1->x), rad(fez2, ext->x, fex2, ext->z))) return false;
    if (!axis(cr(e2.y, v1->x, e2.x, v1->y), cr(e2.y, v2->x, e2.x, v2->y), rad(fey2, ext->x, fex2, ext->y))) return false;
    return true;
}

// 0x1002eb79 primitive - primitive: tree 1's triangle into frame 0, the pair added on a hit. [S5]
void fn_1002eb79(AABBTreeCollider* c, uint32_t i0, uint32_t i1) {
    VertexPointers a, b;
    fn_100214b0(c->imesh0, &a, i0);
    fn_100214b0(c->imesh1, &b, i1);
    Point u[3];
    for (int k = 0; k < 3; k++) fn_10028ba0(&u[k], b.v[k], &c->R1to0, &c->T1to0);
    if (fn_10030dd0(c, a.v[0], a.v[1], a.v[2], &u[0], &u[1], &u[2])) {
        fn_1002c080(fn_1002c080(&c->pairs, i0), i1);
        c->flags |= 4;
    }
}
// 0x10032480 the leaf (from tree 0, in frame 1) against tree 1's triangle i: pair (leaf, i). [S5]
void fn_10032480(AABBTreeCollider* c, uint32_t i) {
    VertexPointers b;
    fn_100214b0(c->imesh1, &b, i);
    if (fn_10030dd0(c, &c->leafVerts[0], &c->leafVerts[1], &c->leafVerts[2], b.v[0], b.v[1], b.v[2])) {
        fn_1002c080(fn_1002c080(&c->pairs, c->leafIndex), i);
        c->flags |= 4;
    }
}
// 0x10032510 the leaf (from tree 1, in frame 0) against tree 0's triangle i: pair (i, leaf). [S5]
void fn_10032510(AABBTreeCollider* c, uint32_t i) {
    VertexPointers a;
    fn_100214b0(c->imesh0, &a, i);
    if (fn_10030dd0(c, &c->leafVerts[0], &c->leafVerts[1], &c->leafVerts[2], a.v[0], a.v[1], a.v[2])) {
        const uint32_t leaf = c->leafIndex;
        fn_1002c080(fn_1002c080(&c->pairs, i), leaf);
        c->flags |= 4;
    }
}

namespace {
template <class N>
void dq(const AABBTreeCollider* c, const N* n, int tree, Point* center, Point* ext) {
    const Point& cc = tree == 0 ? c->centerCoeff0 : c->centerCoeff1;
    const Point& ec = tree == 0 ? c->extentsCoeff0 : c->extentsCoeff1;
    fn_100368f0(center, (fR)n->center[0] * cc.x, (fR)n->center[1] * cc.y, (fR)n->center[2] * cc.z);
    fn_100368f0(ext, (fR)n->extents[0] * ec.x, (fR)n->extents[1] * ec.y, (fR)n->extents[2] * ec.z);
}
// a leaf of one tree into leafVerts in the other's frame
void loadLeaf(AABBTreeCollider* c, int tree, uint32_t i) {
    c->leafIndex = i;
    VertexPointers p;
    fn_100214b0(tree == 0 ? c->imesh0 : c->imesh1, &p, i);
    for (int k = 0; k < 3; k++) {
        if (tree == 0) fn_10028ba0(&c->leafVerts[k], p.v[k], &c->R0to1, &c->T0to1);
        else fn_10028ba0(&c->leafVerts[k], p.v[k], &c->R1to0, &c->T1to0);
    }
}
}  // namespace

// 0x1002ec8c the leaf (tree 0's, in frame 1) down tree 1 (no-leaf). [S5]
void fn_1002ec8c(AABBTreeCollider* c, const AABBNoLeafNode* n) {
    if (!fn_10031850(c, &n->center, &n->extents)) return;
    if (fn_10023a70(n) == 0) fn_1002ec8c(c, (const AABBNoLeafNode*)fn_10023870(n));
    else fn_10032480(c, fn_10023ab0(n));
    if (fn_100238b0(c)) return;
    if (fn_10023a90(n) == 0) fn_1002ec8c(c, (const AABBNoLeafNode*)n->negData);
    else fn_10032480(c, fn_10023ad0(n));
}
// 0x1002ed20 the leaf (tree 1's, in frame 0) down tree 0 (no-leaf). [S5]
void fn_1002ed20(AABBTreeCollider* c, const AABBNoLeafNode* n) {
    if (!fn_10031850(c, &n->center, &n->extents)) return;
    if (fn_10023a70(n) == 0) fn_1002ed20(c, (const AABBNoLeafNode*)fn_10023870(n));
    else fn_10032510(c, fn_10023ab0(n));
    if (fn_100238b0(c)) return;
    if (fn_10023a90(n) == 0) fn_1002ed20(c, (const AABBNoLeafNode*)n->negData);
    else fn_10032510(c, fn_10023ad0(n));
}
// 0x1002f8d6 the same down a quantized no-leaf tree 1. [S5]
void fn_1002f8d6(AABBTreeCollider* c, const AABBQuantizedNoLeafNode* n) {
    Point center, ext;
    dq(c, n, 1, &center, &ext);
    if (fn_10031850(c, &center, &ext)) {
        if (fn_10023af0(n) == 0) fn_1002f8d6(c, (const AABBQuantizedNoLeafNode*)fn_10023a10(n));
        else fn_10032480(c, fn_10023a50(n));
        if (!fn_100238b0(c)) {
            if (fn_10023b10(n) == 0) fn_1002f8d6(c, (const AABBQuantizedNoLeafNode*)fn_10023b30q(n));
            else fn_10032480(c, fn_10023b50(n));
        }
    }
    fn_10023630();
    fn_10023630();
}
// 0x1002fa53 the same down a quantized no-leaf tree 0. [S5]
void fn_1002fa53(AABBTreeCollider* c, const AABBQuantizedNoLeafNode* n) {
    Point center, ext;
    dq(c, n, 0, &center, &ext);
    if (fn_10031850(c, &center, &ext)) {
        if (fn_10023af0(n) == 0) fn_1002fa53(c, (const AABBQuantizedNoLeafNode*)fn_10023a10(n));
        else fn_10032510(c, fn_10023a50(n));
        if (!fn_100238b0(c)) {
            if (fn_10023b10(n) == 0) fn_1002fa53(c, (const AABBQuantizedNoLeafNode*)fn_10023b30q(n));
            else fn_10032510(c, fn_10023b50(n));
        }
    }
    fn_10023630();
    fn_10023630();
}

// 0x1002e9f3 collision tree x collision tree: both leaves give a primitive pair; else the non-leaf sides split
// (second children first). [S5] ref 0x1002e52e
void fn_1002e9f3(AABBTreeCollider* c, const AABBCollisionNode* a, const AABBCollisionNode* b) {
    if (!fn_10030690(c, &a->extents, &a->center, &b->extents, &b->center)) return;
    auto first = [](const AABBCollisionNode* n) { return (const AABBCollisionNode*)n->data; };
    auto second = [](const AABBCollisionNode* n) { return (const AABBCollisionNode*)fn_10023890(n); };
    if ((a->data & 1) == 0) {
        if ((b->data & 1) == 0) {
            fn_1002e9f3(c, second(a), second(b));
            if (fn_100238b0(c)) return;
            fn_1002e9f3(c, second(a), first(b));
            if (fn_100238b0(c)) return;
            fn_1002e9f3(c, first(a), second(b));
            if (fn_100238b0(c)) return;
            fn_1002e9f3(c, first(a), first(b));
        } else {
            fn_1002e9f3(c, second(a), b);
            if (!fn_100238b0(c)) fn_1002e9f3(c, first(a), b);
        }
    } else if ((b->data & 1) == 0) {
        fn_1002e9f3(c, a, second(b));
        if (!fn_100238b0(c)) fn_1002e9f3(c, a, first(b));
    } else {
        fn_1002eb79(c, (uint32_t)(a->data >> 1), (uint32_t)(b->data >> 1));
    }
}

// the no-leaf x no-leaf shape (0x1002edb4, and quantized 0x1002fbd0): per child of node a, against both
// children of node b; a leaf of b goes into leafVerts (frame 0) and a walks it, a leaf of a goes into
// leafVerts (frame 1) and b's side is walked
namespace {
template <class N, class Ops>
void noLeafPair(AABBTreeCollider* c, const N* a, const N* b, Ops ops) {
    Point ea, ca, eb, cb;
    ops.box(c, a, 0, &ca, &ea);
    ops.box(c, b, 1, &cb, &eb);
    if (!fn_10030690(c, &ea, &ca, &eb, &cb)) {
        ops.end();
        return;
    }
    const bool bPosLeaf = ops.posLeaf(b), bNegLeaf = ops.negLeaf(b);
    for (int side = 0; side < 2; side++) {
        const bool aLeaf = side == 0 ? ops.posLeaf(a) : ops.negLeaf(a);
        if (!aLeaf) {
            const N* ac = side == 0 ? ops.pos(a) : ops.neg(a);
            if (!bPosLeaf) {
                ops.self(c, ac, ops.pos(b));
            } else {
                loadLeaf(c, 1, ops.posPrim(b));
                ops.walk0(c, ac);
            }
            if (fn_100238b0(c)) {
                ops.end();
                return;
            }
            if (!bNegLeaf) {
                ops.self(c, ac, ops.neg(b));
            } else {
                loadLeaf(c, 1, ops.negPrim(b));
                ops.walk0(c, ac);
            }
        } else {
            loadLeaf(c, 0, side == 0 ? ops.posPrim(a) : ops.negPrim(a));
            if (!bPosLeaf) ops.walk1(c, ops.pos(b));
            else fn_10032480(c, ops.posPrim(b));
            if (fn_100238b0(c)) {
                ops.end();
                return;
            }
            if (!bNegLeaf) ops.walk1(c, ops.neg(b));
            else fn_10032480(c, ops.negPrim(b));
        }
        if (side == 0 && fn_100238b0(c)) break;
    }
    ops.end();
}
}  // namespace

// 0x1002edb4 no-leaf x no-leaf. [S5] ref 0x1002e5b7
void fn_1002edb4(AABBTreeCollider* c, const AABBNoLeafNode* a, const AABBNoLeafNode* b) {
    struct Ops {
        void box(AABBTreeCollider*, const AABBNoLeafNode* n, int, Point* center, Point* ext) const {
            *center = n->center;
            *ext = n->extents;
        }
        bool posLeaf(const AABBNoLeafNode* n) const { return fn_10023a70(n) != 0; }
        bool negLeaf(const AABBNoLeafNode* n) const { return fn_10023a90(n) != 0; }
        const AABBNoLeafNode* pos(const AABBNoLeafNode* n) const { return (const AABBNoLeafNode*)fn_10023870(n); }
        const AABBNoLeafNode* neg(const AABBNoLeafNode* n) const { return (const AABBNoLeafNode*)n->negData; }
        uint32_t posPrim(const AABBNoLeafNode* n) const { return fn_10023ab0(n); }
        uint32_t negPrim(const AABBNoLeafNode* n) const { return fn_10023ad0(n); }
        void self(AABBTreeCollider* c, const AABBNoLeafNode* x, const AABBNoLeafNode* y) const { fn_1002edb4(c, x, y); }
        void walk0(AABBTreeCollider* c, const AABBNoLeafNode* n) const { fn_1002ed20(c, n); }
        void walk1(AABBTreeCollider* c, const AABBNoLeafNode* n) const { fn_1002ec8c(c, n); }
        void end() const {}
    };
    noLeafPair(c, a, b, Ops{});
}
// 0x1002fbd0 quantized no-leaf x quantized no-leaf. [S5] ref 0x1002e8ec
void fn_1002fbd0(AABBTreeCollider* c, const AABBQuantizedNoLeafNode* a, const AABBQuantizedNoLeafNode* b) {
    using N = AABBQuantizedNoLeafNode;
    struct Ops {
        void box(AABBTreeCollider* c, const N* n, int tree, Point* center, Point* ext) const {
            dq(c, n, tree, center, ext);
        }
        bool posLeaf(const N* n) const { return fn_10023af0(n) != 0; }
        bool negLeaf(const N* n) const { return fn_10023b10(n) != 0; }
        const N* pos(const N* n) const { return (const N*)fn_10023a10(n); }
        const N* neg(const N* n) const { return (const N*)fn_10023b30q(n); }
        uint32_t posPrim(const N* n) const { return fn_10023a50(n); }
        uint32_t negPrim(const N* n) const { return fn_10023b50(n); }
        void self(AABBTreeCollider* c, const N* x, const N* y) const { fn_1002fbd0(c, x, y); }
        void walk0(AABBTreeCollider* c, const N* n) const { fn_1002fa53(c, n); }
        void walk1(AABBTreeCollider* c, const N* n) const { fn_1002f8d6(c, n); }
        void end() const {
            fn_10023630();
            fn_10023630();
            fn_10023630();
            fn_10023630();
        }
    };
    noLeafPair(c, a, b, Ops{});
}

// 0x1002f3ab quantized x quantized: both leaves give a pair; else the side with the larger largest extent
// splits (b unless a is larger or b is a leaf), second child first. [S5] ref 0x1002e640
void fn_1002f3ab(AABBTreeCollider* c, const AABBQuantizedNode* a, const AABBQuantizedNode* b, const Point* ea,
                 const Point* ca, const Point* eb, const Point* cb) {
    if (!fn_10030690(c, ea, ca, eb, cb)) return;
    if (fn_10023af0(a) != 0 && fn_10023af0(b) != 0) {
        fn_1002eb79(c, fn_10023a50(a), fn_10023a50(b));
        return;
    }
    bool splitA = fn_10023af0(b) != 0;
    if (!splitA && fn_10023af0(a) == 0) splitA = fn_100325a0(b) < fn_100325a0(a);
    Point cc, ec;
    if (!splitA) {
        const AABBQuantizedNode* s = (const AABBQuantizedNode*)fn_10023a30(b);
        dq(c, s, 1, &cc, &ec);
        fn_1002f3ab(c, a, s, ea, ca, &ec, &cc);
        if (!fn_100238b0(c)) {
            s = (const AABBQuantizedNode*)fn_10023a10(b);
            dq(c, s, 1, &cc, &ec);
            fn_1002f3ab(c, a, s, ea, ca, &ec, &cc);
        }
    } else {
        const AABBQuantizedNode* s = (const AABBQuantizedNode*)fn_10023a30(a);
        dq(c, s, 0, &cc, &ec);
        fn_1002f3ab(c, s, b, &ec, &cc, eb, cb);
        if (!fn_100238b0(c)) {
            s = (const AABBQuantizedNode*)fn_10023a10(a);
            dq(c, s, 0, &cc, &ec);
            fn_1002f3ab(c, s, b, &ec, &cc, eb, cb);
        }
    }
    for (int i = 0; i < 8; i++) fn_10023630();
}

// 0x1002e1d0 InitQuery(world0, world1): the two inverses (identity without a matrix), 0 -> 1 and 1 -> 0, the
// rotation / translation parts, |R1to0| + 1e-6. [S5]
void fn_1002e1d0(AABBTreeCollider* c, const Matrix4x4* w0, const Matrix4x4* w1) {
    fn_10023250(c);
    c->nbBVBVTests = 0;
    c->nbPrimPrimTests = 0;
    c->nbBVPrimTests = 0;
    fn_100233e0(&c->pairs);
    Matrix4x4 inv0, inv1, t0, t1, m01, m10;
    if (w0 == nullptr) fn_10030610(&inv0);
    else fn_10033720(&inv0, w0);
    if (w1 == nullptr) fn_10030610(&inv1);
    else fn_10033720(&inv1, w1);
    fn_10028650(&m01, w0 == nullptr ? &inv1 : fn_100286e0(w0, &t0, &inv1));
    fn_10028650(&m10, w1 == nullptr ? &inv0 : fn_100286e0(w1, &t1, &inv0));
    Matrix3x3 r;
    c->R0to1 = *fn_10023680(&m01, &r);
    fn_10028680(&m01, &c->T0to1);
    c->R1to0 = *fn_10023680(&m10, &r);
    fn_10028680(&m10, &c->T1to0);
    if (fn_100214a0() == 0) {
        for (uint32_t i = 0; i < 3; i++) {
            if (fn_100214a0() == 0) {
                for (uint32_t j = 0; j < 3; j++)
                    c->AR.m[i * 3 + j] = (fn_100239f0(c->R1to0.m[i * 3 + j]) + X(1.0e-6f)).f();
            }
        }
    }
}
// 0x1002e4d8 CheckTemporalCoherence(cache). [S5]
bool fn_1002e4d8(AABBTreeCollider* c, const BVTCache* cache) {
    if (cache == nullptr) return false;
    if (fn_100232c0(c) != 0 && fn_100232a0(c) != 0) {
        fn_1002eb79(c, cache->id0, cache->id1);
        if (fn_10023760(c) != 0) return true;
    }
    return false;
}
namespace {
template <class Run>
int variant(AABBTreeCollider* c, const Matrix4x4* w0, const Matrix4x4* w1, BVTCache* cache, Run run) {
    fn_1002e1d0(c, w0, w1);
    if (fn_1002e4d8(c, cache)) return 1;
    run();
    if (cache != nullptr && fn_10023760(c) != 0) {
        cache->id0 = fn_10023400(&c->pairs, 0);
        cache->id1 = fn_10023400(&c->pairs, 1);
    }
    return 1;
}
}  // namespace
// 0x1002e52e collision trees. [S5]
int fn_1002e52e(AABBTreeCollider* c, const OptTree* t0, const OptTree* t1, const Matrix4x4* w0, const Matrix4x4* w1,
                BVTCache* cache) {
    return variant(c, w0, w1, cache, [&] {
        fn_1002e9f3(c, (const AABBCollisionNode*)fn_100232e0(t0), (const AABBCollisionNode*)fn_100232e0(t1));
    });
}
// 0x1002e5b7 no-leaf trees. [S5]
int fn_1002e5b7(AABBTreeCollider* c, const OptTree* t0, const OptTree* t1, const Matrix4x4* w0, const Matrix4x4* w1,
                BVTCache* cache) {
    return variant(c, w0, w1, cache, [&] {
        fn_1002edb4(c, (const AABBNoLeafNode*)fn_100232e0(t0), (const AABBNoLeafNode*)fn_100232e0(t1));
    });
}
// 0x1002e640 quantized trees: the coefficients copied, the roots dequantized. [S5]
int fn_1002e640(AABBTreeCollider* c, const OptTree* t0, const OptTree* t1, const Matrix4x4* w0, const Matrix4x4* w1,
                BVTCache* cache) {
    c->centerCoeff0 = ((const QuantizedTree*)t0)->centerCoeff;
    c->extentsCoeff0 = ((const QuantizedTree*)t0)->extentsCoeff;
    c->centerCoeff1 = ((const QuantizedTree*)t1)->centerCoeff;
    c->extentsCoeff1 = ((const QuantizedTree*)t1)->extentsCoeff;
    return variant(c, w0, w1, cache, [&] {
        const AABBQuantizedNode* a = (const AABBQuantizedNode*)fn_100232e0(t0);
        const AABBQuantizedNode* b = (const AABBQuantizedNode*)fn_100232e0(t1);
        Point ea, ca, eb, cb;
        dq(c, a, 0, &ca, &ea);
        dq(c, b, 1, &cb, &eb);
        fn_1002f3ab(c, a, b, &ea, &ca, &eb, &cb);
    });
}
// 0x1002e8ec quantized no-leaf trees. [S5]
int fn_1002e8ec(AABBTreeCollider* c, const OptTree* t0, const OptTree* t1, const Matrix4x4* w0, const Matrix4x4* w1,
                BVTCache* cache) {
    c->centerCoeff0 = ((const QuantizedTree*)t0)->centerCoeff;
    c->extentsCoeff0 = ((const QuantizedTree*)t0)->extentsCoeff;
    c->centerCoeff1 = ((const QuantizedTree*)t1)->centerCoeff;
    c->extentsCoeff1 = ((const QuantizedTree*)t1)->extentsCoeff;
    return variant(c, w0, w1, cache, [&] {
        fn_1002fbd0(c, (const AABBQuantizedNoLeafNode*)fn_100232e0(t0),
                    (const AABBQuantizedNoLeafNode*)fn_100232e0(t1));
    });
}
// 0x1002e00c Collide(cache, world0, world1): both models of the same kind, then the matching variant. [S1]
bool fn_1002e00c(AABBTreeCollider* c, BVTCache* cache, const Matrix4x4* w0, const Matrix4x4* w1) {
    const Model* m0 = cache->model0;
    const Model* m1 = cache->model1;
    if (m0 == nullptr || m1 == nullptr) return false;
    if (fn_10023300(m0) != fn_10023300(m1)) return false;
    if (fn_10023320(m0) != fn_10023320(m1)) return false;
    if (!fn_100305d0(c, fn_100233a0(m0), fn_100233a0(m1))) return false;
    if (!fn_10023300(m0)) {
        if (fn_10023320(m0) == 0) return fn_1002e5b7(c, fn_10023b30(m0), fn_10023b30(m1), w0, w1, cache) != 0;
        return fn_1002e8ec(c, fn_10023b30(m0), fn_10023b30(m1), w0, w1, cache) != 0;
    }
    if (fn_10023320(m0) == 0) return fn_1002e52e(c, fn_10023b30(m0), fn_10023b30(m1), w0, w1, cache) != 0;
    return fn_1002e640(c, fn_10023b30(m0), fn_10023b30(m1), w0, w1, cache) != 0;
}

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::opcode
