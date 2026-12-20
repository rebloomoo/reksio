// the OBB collider of riwc's sekai.dll (opcode part): its static 0x10040ea0 is driven by the trimesh-box
// collider 0x1001c270
#include "sekai/num.h"
#include "opcode/collider.h"
#include "opcode/walk.h"

namespace bloomoo::riwc::opcode {
BLOOMOO_NUM_BEGIN

// 0x10026130 ctor: the Points (empty), the 3 leaf vertices, full box-box test on
OBBCollider* fn_10026130(OBBCollider* c) {
    fn_10039180(c);
    c->fullBoxBoxTest = 1;
    c->vt = &vt_1003d70c;
    return c;
}
// 0x100261d7 dtor
void fn_100261d7(OBBCollider* c) {
    c->vt = &vt_1003d70c;
    for (int i = 0; i < 3; i++) fn_10023630();  // the leaf vertices (destructor iterator 0x1001a730)
    for (int i = 0; i < 8; i++) fn_10023630();
    fn_100391d3(c);
}
// 0x10028340 scalar deleting dtor. unreachable in riwc: slot 0 of vtable 0x1003d70c ([S-opcvt])
static Collider* fn_10028340(Collider* c, uint32_t flags) {
    fn_100261d7((OBBCollider*)c);
    if (flags & 1) opDelete(c);
    return c;
}
// 0x10026272 ValidateSettings: temporal coherence needs first contact. unreachable in riwc: slot 1 of
// vtables 0x1003d70c and 0x1003d71c ([S-opcvt])
const char* fn_10026272(Collider* c) {
    if (fn_100232c0(c) != 0 && fn_100232a0(c) == 0) return "Temporal coherence only works with First contact mode!";
    return fn_1003920f(c);
}
const VtCollider vt_1003d70c = {fn_10028340, fn_10026272, fn_10023220};

// 0x10029850 OBB - AABB overlap (separating axes), counting a BV test: the 3 box axes, the 3 OBB axes, and
// the 9 cross axes only with the full box-box test or on the first BV test of the query. each projected
// distance (fabs through 0x100239f0) against a radius stored as a float (test ah,0x41: a nan passes)
bool fn_10029850(OBBCollider* c, const Point* center, const Point* e) {
    c->nbVolumeBVTests++;
    const fR* R = c->RBoxToModel.m;
    const fR* A = c->AR.m;
    const fR Tx = c->TBoxToModel.x - center->x;
    fR t = e->x + c->BBx1;
    if (fn_100239f0(Tx) > X(t)) return false;
    const fR Ty = c->TBoxToModel.y - center->y;
    t = e->y + c->BBy1;
    if (fn_100239f0(Ty) > X(t)) return false;
    const fR Tz = c->TBoxToModel.z - center->z;
    t = e->z + c->BBz1;
    if (fn_100239f0(Tz) > X(t)) return false;
    const fR* be = &c->boxExtents.x;
    for (int i = 0; i < 3; i++) {
        t = ((X(Tx) * X(R[i * 3]) + X(Ty) * X(R[i * 3 + 1])) + X(Tz) * X(R[i * 3 + 2])).f();
        const fR t2 =
            (((X(e->x) * X(A[i * 3]) + X(e->y) * X(A[i * 3 + 1])) + X(e->z) * X(A[i * 3 + 2])) + X(be[i])).f();
        if (fn_100239f0(t) > X(t2)) return false;
    }
    if (c->fullBoxBoxTest == 0 && c->nbVolumeBVTests != 1) return true;
    // the 9 cross axes: t = a*R[..] - b*R[..], t2 = (e*A[..] + e*A[..]) + BB_k
    const fR* bb = &c->BB_1;
    struct Ax {
        fR a, b;
        int ra, rb;
        fR e0, e1;
        int a0, a1;
    };
    const Ax ax[9] = {
        {Tz, Ty, 1, 2, e->y, e->z, 2, 1}, {Tz, Ty, 4, 5, e->y, e->z, 5, 4}, {Tz, Ty, 7, 8, e->y, e->z, 8, 7},
        {Tx, Tz, 2, 0, e->x, e->z, 2, 0}, {Tx, Tz, 5, 3, e->x, e->z, 5, 3}, {Tx, Tz, 8, 6, e->x, e->z, 8, 6},
        {Ty, Tx, 0, 1, e->x, e->y, 1, 0}, {Ty, Tx, 3, 4, e->x, e->y, 4, 3}, {Ty, Tx, 6, 7, e->x, e->y, 7, 6},
    };
    for (int k = 0; k < 9; k++) {
        t = (X(ax[k].a) * X(R[ax[k].ra]) - X(ax[k].b) * X(R[ax[k].rb])).f();
        const fR t2 = ((X(ax[k].e0) * X(A[ax[k].a0]) + X(ax[k].e1) * X(A[ax[k].a1])) + X(bb[k])).f();
        if (fn_100239f0(t) > X(t2)) return false;
    }
    return true;
}
// 0x10029e10 OBB contains AABB: per box axis the projected center (stored) plus / minus the projected
// extents (three fabs, summed through stored floats) inside [B1, B0]
bool fn_10029e10(OBBCollider* c, const Point* p, const Point* e) {
    const fR* M = c->RModelToBox.m;
    const fR* B0 = &c->B0.x;
    const fR* B1 = &c->B1.x;
    for (int k = 0; k < 3; k++) {
        const fR t = ((X(p->x) * X(M[k]) + X(p->y) * X(M[3 + k])) + X(p->z) * X(M[6 + k])).f();
        const fR r0 = fn_100239f0(M[k] * e->x).f();
        const fR r1 = (fn_100239f0(M[3 + k] * e->y) + X(r0)).f();
        const fR r = (fn_100239f0(M[6 + k] * e->z) + X(r1)).f();
        if (X(t) + X(r) > X(B0[k])) return false;     // test ah,0x41
        if (!(X(t) - X(r) >= X(B1[k]))) return false;  // test ah,1
    }
    return true;
}

// 0x10028c40 OBB - triangle overlap on the leaf vertices (+0x10c), counting a primitive test: the box's
// three axes, the triangle's plane (0x100296d0), then the nine edge axes
bool fn_10028c40(OBBCollider* c) {
    c->nbVolumePrimTests++;
    const Point* ext = &c->boxExtents;
    const Point* v0 = &c->leafVerts[0];
    const Point* v1 = &c->leafVerts[1];
    const Point* v2 = &c->leafVerts[2];
    for (int k = 0; k < 3; k++) {
        fR mn = (&v0->x)[k], mx = mn;
        const fR a = (&v1->x)[k], b = (&v2->x)[k];
        if (!(a >= mn)) mn = a;  // test ah,1
        if (a > mx) mx = a;      // test ah,0x41
        if (!(b >= mn)) mn = b;
        if (b > mx) mx = b;
        const fR ek = (&ext->x)[k];
        if (mn > ek) return false;
        if (-ek > mx) return false;
    }
    Point e0, e1, e2, n, nn;
    fn_100258e0(v1, &e0, v0);
    fn_100258e0(v2, &e1, v1);
    fn_10029660(&e0, &n, &e1);
    const fR d = fn_10023520(fn_10028370(&n, &nn), v0).f();
    fn_10023630();
    if (!fn_100296d0(&n, d, ext)) {
        fn_10023630();
        fn_10023630();
        fn_10023630();
        return false;
    }
    // one axis test: p = a*u.? - b*u.?, q the same on another vertex, min/max of the two (a nan keeps p as
    // the min), rad = (f0*ext + f1*ext); out when min > rad or -rad > max
    auto axis = [](fR pa, fR pb, fR rad) {
        fR mn = pa, mx = pb;
        if (pa > pb) {
            mn = pb;
            mx = pa;
        }
        if (mn > rad) return false;
        if (-rad > mx) return false;
        return true;
    };
    auto cr = [](fR a, fR u, fR b, fR w) { return (X(a) * X(u) - X(b) * X(w)).f(); };
    auto rad = [](fR f0, fR x0, fR f1, fR x1) { return (X(f0) * X(x0) + X(f1) * X(x1)).f(); };
    // edge 0
    const fR fey0 = fn_100239f0(e0.y).f();
    const fR fez0 = fn_100239f0(e0.z).f();
    if (!axis(cr(e0.z, v0->y, e0.y, v0->z), cr(e0.z, v2->y, e0.y, v2->z), rad(fez0, ext->y, fey0, ext->z))) {
        fn_10023630();
        fn_10023630();
        fn_10023630();
        return false;
    }
    const fR fex0 = fn_100239f0(e0.x).f();
    if (!axis(cr(e0.x, v0->z, e0.z, v0->x), cr(e0.x, v2->z, e0.z, v2->x), rad(fez0, ext->x, fex0, ext->z))) {
        fn_10023630();
        fn_10023630();
        fn_10023630();
        return false;
    }
    if (!axis(cr(e0.y, v1->x, e0.x, v1->y), cr(e0.y, v2->x, e0.x, v2->y), rad(fey0, ext->x, fex0, ext->y))) {
        fn_10023630();
        fn_10023630();
        fn_10023630();
        return false;
    }
    // edge 1
    const fR fey1 = fn_100239f0(e1.y).f();
    const fR fez1 = fn_100239f0(e1.z).f();
    if (!axis(cr(e1.z, v0->y, e1.y, v0->z), cr(e1.z, v2->y, e1.y, v2->z), rad(fez1, ext->y, fey1, ext->z))) {
        fn_10023630();
        fn_10023630();
        fn_10023630();
        return false;
    }
    const fR fex1 = fn_100239f0(e1.x).f();
    if (!axis(cr(e1.x, v0->z, e1.z, v0->x), cr(e1.x, v2->z, e1.z, v2->x), rad(fez1, ext->x, fex1, ext->z))) {
        fn_10023630();
        fn_10023630();
        fn_10023630();
        return false;
    }
    if (!axis(cr(e1.y, v0->x, e1.x, v0->y), cr(e1.y, v1->x, e1.x, v1->y), rad(fey1, ext->x, fex1, ext->y))) {
        fn_10023630();
        fn_10023630();
        fn_10023630();
        return false;
    }
    // edge 2
    fn_100258e0(v0, &e2, v2);
    const fR fey2 = fn_100239f0(e2.y).f();
    const fR fez2 = fn_100239f0(e2.z).f();
    bool hit = axis(cr(e2.z, v0->y, e2.y, v0->z), cr(e2.z, v1->y, e2.y, v1->z), rad(fez2, ext->y, fey2, ext->z));
    if (hit) {
        const fR fex2 = fn_100239f0(e2.x).f();
        hit = axis(cr(e2.x, v0->z, e2.z, v0->x), cr(e2.x, v1->z, e2.z, v1->x), rad(fez2, ext->x, fex2, ext->z)) &&
              axis(cr(e2.y, v1->x, e2.x, v1->y), cr(e2.y, v2->x, e2.x, v2->y), rad(fey2, ext->x, fex2, ext->y));
    }
    fn_10023630();
    fn_10023630();
    fn_10023630();
    fn_10023630();
    return hit;
}

namespace {
// the leaf vertices into box space (0x10028ba0 with RModelToBox, TModelToBox), then the triangle test
bool obbPrim(OBBCollider* c, uint32_t i) {
    VertexPointers vp;
    fn_100214b0(c->imesh, &vp, i);
    fn_10028ba0(&c->leafVerts[0], vp.v[0], &c->RModelToBox, &c->TModelToBox);
    fn_10028ba0(&c->leafVerts[1], vp.v[1], &c->RModelToBox, &c->TModelToBox);
    fn_10028ba0(&c->leafVerts[2], vp.v[2], &c->RModelToBox, &c->TModelToBox);
    return fn_10028c40(c);
}
struct OBBOps {
    using C = OBBCollider;
    static bool overlap(C* c, const Point* p, const Point* e) { return fn_10029850(c, p, e); }
    static bool contains(C* c, const Point* p, const Point* e) { return fn_10029e10(c, p, e); }
    static bool prim(C* c, uint32_t i) { return obbPrim(c, i); }
};
}  // namespace

// 0x100275d9 the no-leaf walker with primitive tests: the one riwc runs ([S-opcvar])
void fn_100275d9(OBBCollider* c, const AABBNoLeafNode* n) { walk::noLeaf<OBBOps, true, fn_100275d9>(c, n); }
// the other OBB walkers. unreachable in riwc ([S-opcvar]): each is called from its own branch of 0x100262a4
// that cannot run, from itself and from the hybrid collide 0x10027e29 (no reference)
// 0x10026fe2 collision tree, primitive tests
void fn_10026fe2(OBBCollider* c, const AABBCollisionNode* n) { walk::collision<OBBOps, true, fn_10026fe2>(c, n); }
// 0x10027140 collision tree, no primitive tests
void fn_10027140(OBBCollider* c, const AABBCollisionNode* n) { walk::collision<OBBOps, false, fn_10027140>(c, n); }
// 0x100271fd quantized tree, primitive tests
void fn_100271fd(OBBCollider* c, const AABBQuantizedNode* n) { walk::quantized<OBBOps, true, fn_100271fd>(c, n); }
// 0x10027438 quantized tree, no primitive tests
void fn_10027438(OBBCollider* c, const AABBQuantizedNode* n) { walk::quantized<OBBOps, false, fn_10027438>(c, n); }
// 0x10027806 no-leaf tree, no primitive tests
void fn_10027806(OBBCollider* c, const AABBNoLeafNode* n) { walk::noLeaf<OBBOps, false, fn_10027806>(c, n); }
// 0x100278f7 quantized no-leaf tree, primitive tests
void fn_100278f7(OBBCollider* c, const AABBQuantizedNoLeafNode* n) {
    walk::quantizedNoLeaf<OBBOps, true, fn_100278f7>(c, n);
}
// 0x10027c00 quantized no-leaf tree, no primitive tests
void fn_10027c00(OBBCollider* c, const AABBQuantizedNoLeafNode* n) {
    walk::quantizedNoLeaf<OBBOps, false, fn_10027c00>(c, n);
}

// 0x1002647c InitQuery(cache, box, worldB, worldM): the box/model matrices both ways, the temporal coherence
// and single triangle shortcuts, then the precomputed separating-axis terms. returns 1 when the query is done
uint32_t fn_1002647c(OBBCollider* c, OBBCache* cache, const OBB* box, const Matrix4x4* worldB,
                     const Matrix4x4* worldM) {
    fn_10023220(c);
    c->boxExtents = box->extents;
    Matrix4x4 boxM;
    if (worldB == nullptr) {
        Matrix4x4 t;
        fn_1003a560(&box->rot, &t);
        boxM = t;
        fn_10023630();
        fn_100286b0(&boxM, &box->center);
    } else {
        // unreachable in riwc: 0x1001c270 passes no box matrix
        Matrix3x3 m3, m3c, r;
        Matrix4x4 t, t2;
        fn_10023680(worldB, &m3);
        fn_1003a560(fn_100284b0(&box->rot, &r, fn_10023600(&m3c, &m3)), &t);
        boxM = *fn_10028650(&t2, &t);
        for (int i = 0; i < 5; i++) fn_10023630();
        Point p;
        fn_100286b0(&boxM, fn_100283f0(&box->center, &p, worldB));
        fn_10023630();
    }
    Matrix4x4 inv;
    fn_10033720(&inv, &boxM);
    if (worldM == nullptr) {
        // unreachable in riwc: 0x1001c270 passes the trimesh's matrix
        Matrix3x3 m;
        c->RModelToBox = *fn_10023680(&inv, &m);
        fn_10023630();
        fn_10028680(&inv, &c->TModelToBox);
        c->RBoxToModel = *fn_10023680(&boxM, &m);
        fn_10023630();
        fn_10028680(&boxM, &c->TBoxToModel);
    } else {
        Matrix4x4 invM, a, b;
        Matrix3x3 m;
        fn_10033720(&invM, worldM);
        fn_100286e0(&boxM, &a, &invM);
        fn_100286e0(worldM, &b, &inv);
        c->RModelToBox = *fn_10023680(&b, &m);
        fn_10023630();
        fn_10028680(&b, &c->TModelToBox);
        c->RBoxToModel = *fn_10023680(&a, &m);
        fn_10023630();
        fn_10028680(&a, &c->TBoxToModel);
        fn_10023630();
        fn_10023630();
        fn_10023630();
    }
    c->touched = &cache->touched;
    if (c->model == nullptr || fn_10023740(c->model) == 0 || fn_10023340(c) != 0) {
        if (fn_100232c0(c) == 0) {
            // unreachable in riwc: 0x1001aae0 sets temporal coherence (2 on 0x10040ea4)
            fn_100233e0(c->touched);
        } else if (fn_100232a0(c) == 0) {
            // 0x1001aae0 sets temporal coherence (2) on 0x10040ea4 and not first contact: riwc runs this
            OBB tb;
            fn_10028b30(&tb, &c->TBoxToModel, &c->boxExtents, &c->RBoxToModel);
            if (fn_10025ae0(c, (SphereCache*)cache) && fn_1003a0ff(&tb, &cache->fatBox)) {
                if (fn_100233a0c(c->touched) != 0) c->flags |= 0xc;
                fn_10028b70();
                fn_10023630();
                fn_10023630();
                return 1;
            }
            fn_100233e0(c->touched);
            fn_100283b0(&tb.extents, cache->fatCoeff);
            fn_100283b0(&c->boxExtents, cache->fatCoeff);
            cache->fatBox = tb;
            fn_10028b70();
        } else {
            // unreachable in riwc: first contact is not set on 0x10040ea4
            if (fn_100233a0c(c->touched) != 0) {
                const uint32_t prev = fn_10023400(c->touched, 0);
                fn_100233e0(c->touched);
                if (obbPrim(c, prev)) {
                    c->flags |= 0xc;
                    fn_1002c080(c->touched, prev);
                }
                if (fn_10023760(c) != 0) {
                    fn_10023630();
                    fn_10023630();
                    return 1;
                }
            }
        }
        if (fn_100214a0() == 0) {
            for (uint32_t i = 0; i < 3; i++) {
                if (fn_100214a0() == 0) {
                    for (uint32_t j = 0; j < 3; j++)
                        c->AR.m[i * 3 + j] = (fn_100239f0(c->RBoxToModel.m[i * 3 + j]) + X(1.0e-6f)).f();
                }
            }
        }
        Point t1, t2, t3;
        c->B0 = *fn_100258e0(&c->boxExtents, &t1, &c->TModelToBox);
        fn_10023630();
        c->B1 = *fn_100258e0(fn_10028370(&c->boxExtents, &t2), &t3, &c->TModelToBox);
        fn_10023630();
        fn_10023630();
        const fR ex = c->boxExtents.x, ey = c->boxExtents.y, ez = c->boxExtents.z;
        const fR* A = c->AR.m;
        auto s3 = [&](int a, int b, int d) { return ((X(ex) * X(A[a]) + X(ey) * X(A[b])) + X(ez) * X(A[d])).f(); };
        auto s2 = [](fR p, fR a, fR q, fR b) { return (X(p) * X(a) + X(q) * X(b)).f(); };
        c->BBx1 = s3(0, 3, 6);
        c->BBy1 = s3(1, 4, 7);
        c->BBz1 = s3(2, 5, 8);
        c->BB_1 = s2(ey, A[6], ez, A[3]);
        c->BB_2 = s2(ex, A[6], ez, A[0]);
        c->BB_3 = s2(ex, A[3], ey, A[0]);
        c->BB_4 = s2(ey, A[7], ez, A[4]);
        c->BB_5 = s2(ex, A[7], ez, A[1]);
        c->BB_6 = s2(ex, A[4], ey, A[1]);
        c->BB_7 = s2(ey, A[8], ez, A[5]);
        c->BB_8 = s2(ex, A[8], ez, A[2]);
        c->BB_9 = s2(ex, A[5], ey, A[2]);
        fn_10023630();
        fn_10023630();
        return 0;
    }
    // a single triangle model (Build 0x10021586 sets flag 4 for a one-triangle mesh); skip primitive tests is
    // clear on 0x10040ea4
    fn_100233e0(c->touched);
    if (obbPrim(c, 0)) {
        c->flags |= 4;
        fn_1002c080(c->touched, 0);
    }
    fn_10023630();
    fn_10023630();
    return 1;
}

// 0x100262a4 Collide(cache, box, model, worldB, worldM): called by 0x1001c270 on the static 0x10040ea0
int fn_100262a4(OBBCollider* c, OBBCache* cache, const OBB* box, const Model* m, const Matrix4x4* worldB,
                const Matrix4x4* worldM) {
    if (!fn_10023360(c, m)) return 0;
    if (fn_1002647c(c, cache, box, worldB, worldM) != 0) return 1;
    OptTree* tree = fn_10023b30(m);
    if (!fn_10023300(m)) {
        if (fn_10023320(m) == 0) {
            if (fn_10023340(c) == 0) {
                fn_100275d9(c, (const AABBNoLeafNode*)fn_100232e0(tree));
            } else {
                fn_10027806(c, (const AABBNoLeafNode*)fn_100232e0(tree));
            }
        } else {
            c->localScale = ((QuantizedTree*)tree)->centerCoeff;
            c->extentsCoeff = ((QuantizedTree*)tree)->extentsCoeff;
            if (fn_10023340(c) == 0) {
                fn_100278f7(c, (const AABBQuantizedNoLeafNode*)fn_100232e0(tree));
            } else {
                fn_10027c00(c, (const AABBQuantizedNoLeafNode*)fn_100232e0(tree));
            }
        }
    } else if (fn_10023320(m) == 0) {
        if (fn_10023340(c) == 0) {
            fn_10026fe2(c, (const AABBCollisionNode*)fn_100232e0(tree));
        } else {
            fn_10027140(c, (const AABBCollisionNode*)fn_100232e0(tree));
        }
    } else {
        c->localScale = ((QuantizedTree*)tree)->centerCoeff;
        c->extentsCoeff = ((QuantizedTree*)tree)->extentsCoeff;
        if (fn_10023340(c) == 0) {
            fn_100271fd(c, (const AABBQuantizedNode*)fn_100232e0(tree));
        } else {
            fn_10027438(c, (const AABBQuantizedNode*)fn_100232e0(tree));
        }
    }
    return 1;
}

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::opcode
