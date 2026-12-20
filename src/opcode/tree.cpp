// mesh interface, model, builder, source tree and the optimized trees of riwc's sekai.dll (opcode part).
// reach in riwc: doc part 4 / the Sekai reach table. the trimesh build 0x1001a770 builds with limit 1, rules 4,
// no-leaf 1, quantized 0, keep-original 0 ([S-tree]); what only the other tree classes, the other builders or
// the other rules reach is marked unreachable in riwc with its reference
#include "sekai/num.h"
#include "opcode/tree.h"

#include <cstdio>
#include <cstdlib>

#include "opcode/ice.h"
#include "opcode/point.h"

namespace bloomoo::riwc::opcode {
BLOOMOO_NUM_BEGIN

void purecall() {
    std::fprintf(stderr, "sekai: pure virtual function call (_purecall 0x1003c716)\n");
    std::abort();
}

// ============================ mesh interface ============================

// 0x10021330 ctor: strides 12/12
MeshInterface* fn_10021330(MeshInterface* m) {
    m->nbTris = 0;
    m->nbVerts = 0;
    m->tris = nullptr;
    m->verts = nullptr;
    m->triStride = 0xc;
    m->vertStride = 0xc;
    return m;
}
// 0x10021379 dtor: empty
void fn_10021379() {}
// 0x10021384 IsValid
bool fn_10021384(const MeshInterface* m) {
    if (m->nbTris == 0 || m->nbVerts == 0) return false;
    if (m->tris == nullptr || m->verts == nullptr) return false;
    return true;
}
// 0x100213bc CheckTopology: triangles with two equal vertex pointers
int fn_100213bc(const MeshInterface* m) {
    int n = 0;
    if (fn_100214a0() == 0) {
        for (uint32_t i = 0; i < m->nbTris; i++) {
            VertexPointers vp;
            fn_100214b0(m, &vp, i);
            if (vp.v[0] == vp.v[1] || vp.v[1] == vp.v[2] || vp.v[2] == vp.v[0]) n++;
        }
    }
    return n;
}
// 0x10021432 SetPointers(tris, verts): false when either is null
bool fn_10021432(MeshInterface* m, const void* tris, const void* verts) {
    if (tris == nullptr || verts == nullptr) return false;
    m->tris = (const uint8_t*)tris;
    m->verts = (const uint8_t*)verts;
    return true;
}
// 0x10021463 SetStrides: each at least 12
bool fn_10021463(MeshInterface* m, uint32_t triStride, uint32_t vertStride) {
    if (triStride < 0xc) return false;
    if (vertStride < 0xc) return false;
    m->triStride = triStride;
    m->vertStride = vertStride;
    return true;
}
// 0x100214b0 GetTriangle: the indices are ints, multiplied by the vertex stride
void fn_100214b0(const MeshInterface* m, VertexPointers* vp, uint32_t index) {
    const int32_t* t = (const int32_t*)(m->tris + index * m->triStride);
    vp->v[0] = (const Point*)(m->verts + (intptr_t)t[0] * (intptr_t)m->vertStride);
    vp->v[1] = (const Point*)(m->verts + (intptr_t)t[1] * (intptr_t)m->vertStride);
    vp->v[2] = (const Point*)(m->verts + (intptr_t)t[2] * (intptr_t)m->vertStride);
}

// ============================ builder ============================

// 0x10021830 the (limit, rules) pair: 1, 0x7fffffff
uint32_t* fn_10021830(uint32_t* p) {
    p[0] = 1;
    p[1] = 0x7fffffff;
    return p;
}
// 0x100217e0 base ctor (vtable 0x1003d6a4)
AABBTreeBuilder* fn_100217e0(AABBTreeBuilder* b) {
    fn_10021830(&b->limit);
    b->nbPrimitives = 0;
    b->nodeBase = nullptr;
    b->count = 0;
    b->nbInvalidSplits = 0;
    b->vt = &vt_1003d6a4;
    return b;
}
// 0x100217b0 triangle builder ctor (vtable 0x1003d690)
AABBTreeBuilder* fn_100217b0(AABBTreeBuilder* b) {
    fn_100217e0(b);
    b->source = nullptr;
    b->vt = &vt_1003d690;
    return b;
}
// 0x10021900 base dtor
void fn_10021900(AABBTreeBuilder* b) { b->vt = &vt_1003d6a4; }
// 0x10021920 triangle builder dtor
void fn_10021920(AABBTreeBuilder* b) {
    b->vt = &vt_1003d690;
    fn_10021900(b);
}
// 0x100218d0 base scalar deleting dtor. unreachable in riwc: slot 0 of vtable 0x1003d6a4, never called ([S-opcvt])
AABBTreeBuilder* fn_100218d0(AABBTreeBuilder* b, uint32_t flags) {
    fn_10021900(b);
    if (flags & 1) opDelete(b);
    return b;
}
// 0x10021940 scalar deleting dtor. unreachable in riwc: slot 0 of vtable 0x1003d690; the builder is a stack
// object of Build 0x10021586, destroyed by the direct call 0x10021920 ([S-opcvt])
AABBTreeBuilder* fn_10021940(AABBTreeBuilder* b, uint32_t flags) {
    fn_10021920(b);
    if (flags & 1) opDelete(b);
    return b;
}
// 0x10021880 a box's center component (thiscall on the box, ret 4): left on st0
X fn_10021880(const Point* p, uint32_t axis) { return X((&p->x)[axis]); }
// 0x10021860 base GetSplittingValue(prims, nb, box, axis): the box center
X fn_10021860(AABBTreeBuilder*, const uint32_t*, uint32_t, const AABBTreeNode* box, uint32_t axis) {
    return fn_10021880(&box->center, axis);
}
// 0x100218a0 ValidateSubdivision: limit < nb
bool fn_100218a0(AABBTreeBuilder* b, const uint32_t*, uint32_t nb, const AABBTreeNode*) { return b->limit < nb; }

// 0x1003655c ComputeGlobalBox over triangles: min/max of the three vertices of each, then SetMinMax
bool fn_1003655c(AABBTreeBuilder* b, const uint32_t* prims, uint32_t nb, AABBTreeNode* box) {
    if (prims == nullptr || nb == 0) return false;
    Point mn, mx;
    fn_100368f0(&mn, 3.40282347e+38f, 3.40282347e+38f, 3.40282347e+38f);     // 0x7f7fffff
    fn_100368f0(&mx, -3.40282347e+38f, -3.40282347e+38f, -3.40282347e+38f);  // 0xff7fffff
    while (nb != 0) {
        const uint32_t i = *prims++;
        VertexPointers vp;
        fn_100214b0(b->imesh(), &vp, i);
        fn_10036320(fn_10036320(fn_10036320(&mn, vp.v[0]), vp.v[1]), vp.v[2]);
        fn_100363d0(fn_100363d0(fn_100363d0(&mx, vp.v[0]), vp.v[1]), vp.v[2]);
        nb--;
    }
    fn_10038e50(box, &mn, &mx);
    return true;
}
// 0x1003664d GetSplittingValue(index, axis): (v0 + v1, stored) + v2, times 1/3 (0x1003d760), left on st0
X fn_1003664d(AABBTreeBuilder* b, uint32_t index, uint32_t axis) {
    VertexPointers vp;
    fn_100214b0(b->imesh(), &vp, index);
    const fR s = (&vp.v[0]->x)[axis] + (&vp.v[1]->x)[axis];
    return (X(s) + X((&vp.v[2]->x)[axis])) * X(0.333333343f);
}
// 0x100366a9 GetSplittingValue(prims, nb, box, axis): with rules bit 0x20 the mean of the vertices, else the
// base's box center. riwc builds with rules 4, so the mean is unreachable in riwc ([S-tree])
X fn_100366a9(AABBTreeBuilder* b, const uint32_t* prims, uint32_t nb, const AABBTreeNode* box, uint32_t axis) {
    if ((b->rules & 0x20) == 0) return fn_10021860(b, prims, nb, box, axis);
    fR s = 0.0f;
    if (fn_100214a0() == 0) {
        for (uint32_t i = 0; i < nb; i++) {
            VertexPointers vp;
            fn_100214b0(b->imesh(), &vp, prims[i]);
            s = s + (&vp.v[0]->x)[axis];
            s = s + (&vp.v[1]->x)[axis];
            s = s + (&vp.v[2]->x)[axis];
        }
    }
    return X(s) / fild(nb * 3);  // fild qword of the unsigned, fdivr
}
// 0x100362a0 GetCount
uint32_t fn_100362a0(const AABBTreeBuilder* b) { return b->count; }
// 0x10036280 IncreaseCount
void fn_10036280(AABBTreeBuilder* b, uint32_t n) { b->count += n; }
// 0x100362c0 IncreaseNbInvalidSplits
void fn_100362c0(AABBTreeBuilder* b) { b->nbInvalidSplits++; }
// 0x100362e0 SetCount
void fn_100362e0(AABBTreeBuilder* b, uint32_t n) { b->count = n; }
// 0x10036300 SetNbInvalidSplits
void fn_10036300(AABBTreeBuilder* b, uint32_t n) { b->nbInvalidSplits = n; }

// the AABB-set builder: an array of boxes (center, extents) at +0x1c.
// 0x100364b0 ComputeGlobalBox: the first box, grown by the others (0x1003aec0). unreachable in riwc: no reference
bool fn_100364b0(AABBTreeBuilder* b, const uint32_t* prims, uint32_t nb, AABBTreeNode* box) {
    if (prims == nullptr || nb == 0) return false;
    const AABBTreeNode* boxes = (const AABBTreeNode*)b->source;  // 0x18 apart: center, extents
    auto at = [&](uint32_t i) { return (const AABBTreeNode*)((const uint8_t*)boxes + i * 0x18); };
    std::memcpy(box, at(prims[0]), 0x18);
    if (fn_100214a0() == 0) {
        for (uint32_t i = 1; i < nb; i++) fn_1003aec0(box, at(prims[i]));
    }
    return true;
}
// 0x10036538 GetSplittingValue(index, axis): the box's center component. unreachable in riwc: no reference
X fn_10036538(AABBTreeBuilder* b, uint32_t index, uint32_t axis) {
    return fn_10021880((const Point*)((const uint8_t*)b->source + index * 0x18), axis);
}
// the vertex-set builder: an array of points at +0x1c.
// 0x10036781 ComputeGlobalBox: an empty box (0x100368c0) extended by each vertex (0x10036920). unreachable
// in riwc: no reference
bool fn_10036781(AABBTreeBuilder* b, const uint32_t* prims, uint32_t nb, AABBTreeNode* box) {
    if (prims == nullptr || nb == 0) return false;
    fn_100368c0(box);
    if (fn_100214a0() == 0) {
        for (uint32_t i = 0; i < nb; i++) fn_10036920(box, (const Point*)b->source + prims[i]);
    }
    return true;
}
// 0x100367f3 GetSplittingValue(index, axis): the vertex component. unreachable in riwc: no reference
X fn_100367f3(AABBTreeBuilder* b, uint32_t index, uint32_t axis) {
    return X((&((const Point*)b->source)[index].x)[axis]);
}
// 0x10036819 GetSplittingValue(prims, nb, box, axis): the vertex mean with rules bit 0x20. unreachable in
// riwc: no reference
X fn_10036819(AABBTreeBuilder* b, const uint32_t* prims, uint32_t nb, const AABBTreeNode* box, uint32_t axis) {
    if ((b->rules & 0x20) == 0) return fn_10021860(b, prims, nb, box, axis);
    fR s = 0.0f;
    if (fn_100214a0() == 0) {
        for (uint32_t i = 0; i < nb; i++) s = s + (&((const Point*)b->source)[prims[i]].x)[axis];
    }
    return X(s) / fild(nb);
}
// 0x100368c0 an empty box: center 0, extents -FLT_MAX. unreachable in riwc: called by 0x10036781 only
void fn_100368c0(AABBTreeNode* box) {
    fn_10025930(&box->center);
    fn_100368f0(&box->extents, -3.40282347e+38f, -3.40282347e+38f, -3.40282347e+38f);
}
// 0x10036920 extend a box by a point. unreachable in riwc: called by 0x10036781 only
void fn_10036920(AABBTreeNode* box, const Point* p) {
    Point mx, mn;
    fn_1002beb0(&box->center, &mx, &box->extents);
    fn_100258e0(&box->center, &mn, &box->extents);
    if (mx.x < p->x) mx.x = p->x;
    if (p->x < mn.x) mn.x = p->x;
    if (mx.y < p->y) mx.y = p->y;
    if (p->y < mn.y) mn.y = p->y;
    if (mx.z < p->z) mx.z = p->z;
    if (p->z < mn.z) mn.z = p->z;
    fn_10038e50(box, &mn, &mx);
}
// 0x10036480 the source node size. unreachable in riwc: called by 0x100360a3 only
uint32_t fn_10036480() { return 0x24; }

const VtBuilder vt_1003d6a4 = {
    fn_100218d0,
    [](AABBTreeBuilder*, const uint32_t*, uint32_t, AABBTreeNode*) -> bool { purecall(); },
    fn_10021860,
    [](AABBTreeBuilder*, uint32_t, uint32_t) -> X { purecall(); },
    fn_100218a0,
};
const VtBuilder vt_1003d690 = {fn_10021940, fn_1003655c, fn_100366a9, fn_1003664d, fn_100218a0};

// ============================ source tree ============================

// 0x10036110 the two Points of a node (empty ctors)
AABBTreeNode* fn_10036110(AABBTreeNode* n) { return n; }
// 0x100351b0 node ctor
AABBTreeNode* fn_100351b0(AABBTreeNode* n) {
    fn_10036110(n);
    n->pos = 0;
    n->primitives = nullptr;
    n->nbPrimitives = 0;
    return n;
}
// 0x10026040 GetPos: +0x18 without bit 0
AABBTreeNode* fn_10026040(const AABBTreeNode* n) { return (AABBTreeNode*)(n->pos & ~(uintptr_t)1); }
// 0x10026060 GetNeg: the node after the positive one
AABBTreeNode* fn_10026060(const AABBTreeNode* n) {
    AABBTreeNode* p = fn_10026040(n);
    return p == nullptr ? nullptr : p + 1;
}
// 0x100260a0 IsLeaf
bool fn_100260a0(const AABBTreeNode* n) { return fn_10026040(n) == nullptr; }
// 0x100260c0 GetPrimitives
const uint32_t* fn_100260c0(const AABBTreeNode* n) { return n->primitives; }
// 0x100260e0 GetNbPrimitives
uint32_t fn_100260e0(const AABBTreeNode* n) { return n->nbPrimitives; }
// 0x10025fe0 GetCenter
void fn_10025fe0(const AABBTreeNode* n, Point* out) { *out = n->center; }
// 0x10026010 GetExtents
void fn_10026010(const AABBTreeNode* n, Point* out) { *out = n->extents; }
// 0x100351e4 node dtor: a pair of its own (no pool bit) is deleted with the vector deleting dtor
void fn_100351e4(AABBTreeNode* n) {
    AABBTreeNode* pos = fn_10026040(n);
    fn_10026060(n);
    if ((n->pos & 1) == 0 && pos != nullptr && pos != nullptr) fn_10036160(pos, 3);
    n->primitives = nullptr;
    n->nbPrimitives = 0;
    fn_10023630();  // the Points
    fn_10023630();
}
// 0x10036160 node vector/scalar deleting dtor
AABBTreeNode* fn_10036160(AABBTreeNode* n, uint32_t flags) {
    if ((flags & 2) == 0) {
        fn_100351e4(n);
        if (flags & 1) opDelete(n);
        return n;
    }
    if (flags & 1) {
        vecDelete(n, fn_100351e4);
    } else {
        for (uint32_t i = vecCount(n); i-- > 0;) fn_100351e4(&n[i]);
    }
    return n;
}

// 0x10035265 Split(axis, builder): the splitting value from slot +8 (stored), then every primitive whose
// value from slot +0xc (stored) is greater moves to the front. returns how many moved
uint32_t fn_10035265(AABBTreeNode* n, uint32_t axis, AABBTreeBuilder* b) {
    const fR split = b->vt->splittingValueSet(b, n->primitives, n->nbPrimitives, n, axis).f();
    uint32_t k = 0;
    if (fn_100214a0() == 0) {
        for (uint32_t i = 0; i < n->nbPrimitives; i++) {
            const fR v = b->vt->splittingValue(b, n->primitives[i], axis).f();
            if (v > split) {  // fcomp, test ah,0x41: equal or nan stays
                const uint32_t t = n->primitives[i];
                n->primitives[i] = n->primitives[k];
                n->primitives[k] = t;
                k++;
            }
        }
    }
    return k;
}

// 0x1003534a Subdivide(builder)
bool fn_1003534a(AABBTreeNode* n, AABBTreeBuilder* b) {
    if (b == nullptr) return false;
    if (n->nbPrimitives == 1) return true;
    if (!b->vt->validateSubdivision(b, n->primitives, n->nbPrimitives, n)) return true;
    bool valid = true;
    uint32_t nbPos = 0;
    const uint32_t rules = b->rules;
    if (rules & 1) {
        // largest axis. unreachable in riwc: rules is 4
        Point e;
        fn_10026010(n, &e);
        const uint32_t axis = fn_100361d0(&e);
        nbPos = fn_10035265(n, axis, b);
        if (nbPos == 0 || nbPos == n->nbPrimitives) valid = false;
        fn_10023630();
    } else if (rules & 2) {
        // split along the axis of largest variance. unreachable in riwc: rules is 4
        Point mean, var;
        fn_100368f0(&mean, 0, 0, 0);
        if (fn_100214a0() == 0) {
            for (uint32_t i = 0; i < n->nbPrimitives; i++) {
                const uint32_t p = n->primitives[i];
                mean.x = (b->vt->splittingValue(b, p, 0) + X(mean.x)).f();
                mean.y = (b->vt->splittingValue(b, p, 1) + X(mean.y)).f();
                mean.z = (b->vt->splittingValue(b, p, 2) + X(mean.z)).f();
            }
        }
        fn_10036230(&mean, (fR)n->nbPrimitives);  // fild qword, fstp dword
        fn_100368f0(&var, 0, 0, 0);
        if (fn_100214a0() == 0) {
            for (uint32_t i = 0; i < n->nbPrimitives; i++) {
                const uint32_t p = n->primitives[i];
                const fR cx = b->vt->splittingValue(b, p, 0).f();
                const fR cy = b->vt->splittingValue(b, p, 1).f();
                const fR cz = b->vt->splittingValue(b, p, 2).f();
                var.x = ((X(cx) - X(mean.x)) * (X(cx) - X(mean.x)) + X(var.x)).f();
                var.y = ((X(cy) - X(mean.y)) * (X(cy) - X(mean.y)) + X(var.y)).f();
                var.z = ((X(cz) - X(mean.z)) * (X(cz) - X(mean.z)) + X(var.z)).f();
            }
        }
        fn_10036230(&var, (fR)(uint32_t)(n->nbPrimitives - 1));
        const uint32_t axis = fn_100361d0(&var);
        nbPos = fn_10035265(n, axis, b);
        if (nbPos == 0 || nbPos == n->nbPrimitives) valid = false;
        fn_10023630();
        fn_10023630();
    } else if (rules & 8) {
        // the most balanced of the three axes. unreachable in riwc: rules is 4
        fR r[3];
        for (uint32_t k = 0; k < 3; k++) {
            nbPos = fn_10035265(n, k, b);
            r[k] = (fild(nbPos) / fildi((int32_t)n->nbPrimitives)).f();  // fild qword, fidiv dword
        }
        for (uint32_t k = 0; k < 3; k++) {
            const X d = X(r[k]) - X(0.5f);
            r[k] = d.f();  // fst
            r[k] = (d * X(r[k])).f();
        }
        uint32_t axis = r[1] < r[0] ? 1u : 0u;
        if (r[2] < r[axis]) axis = 2;
        nbPos = fn_10035265(n, axis, b);
        if (nbPos == 0 || nbPos == n->nbPrimitives) valid = false;
    } else if (rules & 4) {
        // the best axis: the extents' axes from the largest down, the first one that splits
        Point e;
        fn_10026010(n, &e);
        uint32_t order[3] = {0, 1, 2};
        const fR* ext = &e.x;
        if (fn_100214a0() == 0) {
            for (uint32_t i = 0; i < 3; i++) {
                if (fn_100214a0() == 0) {
                    for (uint32_t j = 0; j < 2; j++) {
                        // fcomp, test ah,1: swapped on less or nan
                        if (!(ext[order[j]] >= ext[order[j + 1]])) {
                            const uint32_t t = order[j];
                            order[j] = order[j + 1];
                            order[j + 1] = t;
                        }
                    }
                }
            }
        }
        uint32_t j = 0;
        valid = false;
        while (!valid && j != 3) {
            nbPos = fn_10035265(n, order[j], b);
            if (nbPos == 0 || nbPos == n->nbPrimitives) {
                j++;
            } else {
                valid = true;
            }
        }
        fn_10023630();
    } else if (rules & 0x10) {
        // half the primitives. unreachable in riwc: rules is 4
        nbPos = n->nbPrimitives >> 1;
    } else {
        return false;
    }
    if (!valid) {
        if (b->limit != 1) return true;
        fn_100362c0(b);
        nbPos = n->nbPrimitives >> 1;
    }
    if (b->nodeBase == nullptr) {
        // unreachable in riwc: the limit is 1, so the builder has a pool
        AABBTreeNode* pair = vecNew<AABBTreeNode>(2, fn_100351b0);
        if (pair == nullptr) return false;
        n->pos = (uintptr_t)pair;
    } else {
        n->pos = (uintptr_t)(b->nodeBase + (fn_100362a0(b) - 1)) | 1;
    }
    fn_10036280(b, 2);
    AABBTreeNode* pos = fn_10026040(n);
    AABBTreeNode* neg = fn_10026060(n);
    pos->primitives = n->primitives;
    pos->nbPrimitives = nbPos;
    neg->primitives = n->primitives + nbPos;
    neg->nbPrimitives = n->nbPrimitives - nbPos;
    return true;
}

// 0x10035b04 _BuildHierarchy: the box (slot +4), split, then the children
void fn_10035b04(AABBTreeNode* n, AABBTreeBuilder* b) {
    b->vt->computeGlobalBox(b, n->primitives, n->nbPrimitives, n);
    fn_1003534a(n, b);
    AABBTreeNode* pos = fn_10026040(n);
    AABBTreeNode* neg = fn_10026060(n);
    if (pos != nullptr) fn_10035b04(pos, b);
    if (neg != nullptr) fn_10035b04(neg, b);
}
// 0x10035b76 _Refit: only the boxes. unreachable in riwc: called by 0x10035f15 only, which has no reference
void fn_10035b76(AABBTreeNode* n, AABBTreeBuilder* b) {
    b->vt->computeGlobalBox(b, n->primitives, n->nbPrimitives, n);
    AABBTreeNode* pos = fn_10026040(n);
    AABBTreeNode* neg = fn_10026060(n);
    if (pos != nullptr) fn_10035b76(pos, b);
    if (neg != nullptr) fn_10035b76(neg, b);
}
// 0x10035bdc AABBTree ctor
AABBTree* fn_10035bdc(AABBTree* t) {
    fn_100351b0(t);
    t->indices = nullptr;
    t->pool = nullptr;
    t->totalNbNodes = 0;
    return t;
}
// 0x10035c2b Release: the pool, then the indices
void fn_10035c2b(AABBTree* t) {
    if (t->pool != nullptr) {
        if (t->pool != nullptr) fn_10036160(t->pool, 3);
        t->pool = nullptr;
    }
    if (t->indices != nullptr) {
        opDelete(t->indices);
        t->indices = nullptr;
    }
}
// 0x10035c10 AABBTree dtor
void fn_10035c10(AABBTree* t) {
    fn_10035c2b(t);
    fn_100351e4(t);
}
// 0x10035c9e Build(builder)
bool fn_10035c9e(AABBTree* t, AABBTreeBuilder* b) {
    if (b == nullptr || b->nbPrimitives == 0) return false;
    fn_10035c2b(t);
    fn_100362e0(b, 1);
    fn_10036300(b, 0);
    t->indices = (uint32_t*)opNew(b->nbPrimitives << 2);
    if (t->indices == nullptr) return false;
    if (fn_100214a0() == 0) {
        for (uint32_t i = 0; i < b->nbPrimitives; i++) t->indices[i] = i;
    }
    t->primitives = t->indices;
    t->nbPrimitives = b->nbPrimitives;
    if (b->limit == 1) {
        const uint32_t n = b->nbPrimitives * 2 - 1;
        t->pool = vecNew<AABBTreeNode>(n, fn_100351b0);
        b->nodeBase = t->pool;
    }
    fn_10035b04(t, b);
    t->totalNbNodes = fn_100362a0(b);
    return true;
}
// 0x10035df6 ComputeDepth. unreachable in riwc: no reference
uint32_t fn_10035df6(AABBTree* t) { return fn_10035e0d(t, nullptr, nullptr); }
// 0x10035e0d Walk(callback, user): returns the max depth. unreachable in riwc: called by 0x10035df6 only
uint32_t fn_10035e0d(AABBTree* t, bool (*cb)(const AABBTreeNode*, uint32_t, void*), void* user) {
    uint32_t r[2] = {0, 0};
    fn_10035e49(t, &r[0], &r[1], cb, user);
    return r[0];
}
// 0x10035e49 the walk's recursion. unreachable in riwc: called by 0x10035e0d only
void fn_10035e49(const AABBTreeNode* n, uint32_t* maxDepth, uint32_t* depth,
                 bool (*cb)(const AABBTreeNode*, uint32_t, void*), void* user) {
    if (n == nullptr) return;
    *depth = *depth + 1;
    if (*maxDepth < *depth) *maxDepth = *depth;
    if (cb != nullptr && !cb(n, *depth, user)) return;
    if (fn_10026040(n) != nullptr) {
        fn_10035e49(fn_10026040(n), maxDepth, depth, cb, user);
        *depth = *depth - 1;
    }
    if (fn_10026060(n) != nullptr) {
        fn_10035e49(fn_10026060(n), maxDepth, depth, cb, user);
        *depth = *depth - 1;
    }
}
// 0x10035f15 Refit(builder). unreachable in riwc: no reference
bool fn_10035f15(AABBTree* t, AABBTreeBuilder* b) {
    if (b != nullptr) fn_10035b76(t, b);
    return b != nullptr;
}
// 0x10035f3a Refit2(builder): bottom up over the pool. unreachable in riwc: no reference
bool fn_10035f3a(AABBTree* t, AABBTreeBuilder* b) {
    if (b == nullptr) return false;
    Point mn, mx, mn2, mx2;
    uint32_t i = t->totalNbNodes;
    while (i-- != 0) {
        AABBTreeNode* cur = t->pool + i;
        if (fn_100260a0(cur)) {
            b->vt->computeGlobalBox(b, fn_100260c0(cur), fn_100260e0(cur), cur);
        } else {
            fn_10038dd0(fn_10026040(cur), &mn);
            fn_10038e10(fn_10026040(cur), &mx);
            fn_10038dd0(fn_10026060(cur), &mn2);
            fn_10038e10(fn_10026060(cur), &mx2);
            fn_10036320(&mn, &mn2);
            fn_100363d0(&mx, &mx2);
            fn_10038e50(cur, &mn, &mx);
        }
    }
    return true;
}
// 0x100360a3 GetUsedBytes. unreachable in riwc: no reference
uint32_t fn_100360a3(const AABBTree* t) {
    uint32_t n = fn_10036480();
    n = t->totalNbNodes * n;
    if (t->indices != nullptr) n = n + t->nbPrimitives * 4;
    return n;
}
// 0x100360df IsComplete. unreachable in riwc: no reference
bool fn_100360df(const AABBTree* t) { return fn_10036490(t) == fn_100260e0(t) * 2 - 1; }
// 0x10036490 GetNbNodes
uint32_t fn_10036490(const AABBTree* t) { return t->totalNbNodes; }
// 0x10038dd0 GetMin: center - extents. unreachable in riwc: no reached caller (refit and box helpers)
void fn_10038dd0(const AABBTreeNode* n, Point* mn) {
    Point t;
    *mn = *fn_100258e0(&n->center, &t, &n->extents);
    fn_10023630();
}
// 0x10038e10 GetMax: center + extents. unreachable in riwc: no reached caller
void fn_10038e10(const AABBTreeNode* n, Point* mx) {
    Point t;
    *mx = *fn_1002beb0(&n->center, &t, &n->extents);
    fn_10023630();
}
// 0x10038e50 SetMinMax: center = (max + min) * 0.5, extents = (max - min) * 0.5, each a stored float
void fn_10038e50(AABBTreeNode* box, const Point* mn, const Point* mx) {
    Point a, c;
    box->center = *fn_1002bf00(fn_1002beb0(mx, &a, mn), &c, 0.5f);
    fn_10023630();
    fn_10023630();
    Point b, d;
    box->extents = *fn_1002bf00(fn_100258e0(mx, &b, mn), &d, 0.5f);
    fn_10023630();
    fn_10023630();
}
// 0x10038ef0 the box of a triangle: min and max of its three vertices. unreachable in riwc: called by the
// unreachable refit 0x1003704e only
void fn_10038ef0(Point* mn, Point* mx, const VertexPointers* vp) {
    *mn = *vp->v[0];
    *mx = *vp->v[0];
    fn_10036320(mn, vp->v[1]);
    fn_100363d0(mx, vp->v[1]);
    fn_10036320(mn, vp->v[2]);
    fn_100363d0(mx, vp->v[2]);
}

// ============================ optimized trees ============================

// 0x10038b60 base ctor (vtable 0x1003d77c)
OptTree* fn_10038b60(OptTree* t) {
    t->nbNodes = 0;
    t->vt = &vt_1003d77c;
    return t;
}
// 0x10038bc0 base dtor
void fn_10038bc0(OptTree* t) { t->vt = &vt_1003d77c; }
// 0x10038b90 base scalar deleting dtor. unreachable in riwc: slot 0 of the abstract vtable 0x1003d77c
OptTree* fn_10038b90(OptTree* t, uint32_t flags) {
    fn_10038bc0(t);
    if (flags & 1) opDelete(t);
    return t;
}
const VtTree vt_1003d77c = {
    fn_10038b90,
    [](OptTree*, AABBTree*) -> bool { purecall(); },
    [](OptTree*, const MeshInterface*) -> bool { purecall(); },
    [](OptTree*, WalkCb, void*) -> bool { purecall(); },
    [](OptTree*) -> uint32_t { purecall(); },
};

// ---- the collision tree (vtable 0x1003d768). unreachable in riwc: CreateTree makes it only for (0, 0) ----

// 0x10036a10 ctor. unreachable in riwc ([S-tree]): its only call site in 0x10021af8 is the (0, 0) branch
OptTree* fn_10036a10(OptTree* t) {
    fn_10038b60(t);
    t->nodes = nullptr;
    t->vt = &vt_1003d768;
    return t;
}
// 0x10036a39 dtor. unreachable in riwc: called by 0x10038c00 only
void fn_10036a39(OptTree* t) {
    t->vt = &vt_1003d768;
    if (t->nodes != nullptr) {
        if (t->nodes != nullptr) fn_10038c30((AABBCollisionNode*)t->nodes, 3);
        t->nodes = nullptr;
    }
    fn_10038bc0(t);
}
// 0x10038cc0 node ctor. unreachable in riwc
AABBCollisionNode* fn_10038cc0(AABBCollisionNode* n) {
    n->data = 0;
    return n;
}
// 0x10038c30 node vector/scalar deleting dtor. unreachable in riwc
AABBCollisionNode* fn_10038c30(AABBCollisionNode* a, uint32_t flags) {
    if ((flags & 2) == 0) {
        fn_10038ca0();
        if (flags & 1) opDelete(a);
        return a;
    }
    if (flags & 1) {
        vecDelete(a, [](AABBCollisionNode*) { fn_10038ca0(); });
    } else {
        for (uint32_t i = vecCount(a); i-- > 0;) fn_10038ca0();
    }
    return a;
}
// 0x10036a95 Build(source tree): a node per source node. unreachable in riwc: slot 1 of vtable 0x1003d768
bool fn_10036a95(OptTree* t, AABBTree* src) {
    if (src == nullptr) return false;
    const uint32_t nbLeaves = fn_100260e0(src);
    const uint32_t nbNodes = fn_10036490(src);
    if (nbNodes != nbLeaves * 2 - 1) return false;
    if (t->nbNodes != nbNodes) {
        t->nbNodes = nbNodes;
        if (t->nodes != nullptr) {
            if (t->nodes != nullptr) fn_10038c30((AABBCollisionNode*)t->nodes, 3);
            t->nodes = nullptr;
        }
        t->nodes = vecNew<AABBCollisionNode>(t->nbNodes, fn_10038cc0);
        if (t->nodes == nullptr) return false;
    }
    uint32_t cur = 1;
    fn_10036bbd((AABBCollisionNode*)t->nodes, 0, &cur, src);
    return true;
}
// 0x10036bbd the collision tree's build recursion: both children get consecutive slots. unreachable in riwc
void fn_10036bbd(AABBCollisionNode* nodes, uint32_t box, uint32_t* current, const AABBTreeNode* cur) {
    fn_10025fe0(cur, &nodes[box].center);
    fn_10026010(cur, &nodes[box].extents);
    if (fn_100260a0(cur)) {
        nodes[box].data = ((uintptr_t)*fn_100260c0(cur) << 1) | 1;
    } else {
        const uint32_t p = (*current)++;
        const uint32_t n = (*current)++;
        nodes[box].data = (uintptr_t)&nodes[p];
        fn_10036bbd(nodes, p, current, fn_10026040(cur));
        fn_10036bbd(nodes, n, current, fn_10026060(cur));
    }
}
// 0x10036caf Refit: returns 0. unreachable in riwc: slot 2 of vtable 0x1003d768
bool fn_10036caf(OptTree*, const MeshInterface*) { return false; }
// 0x10036cbe Walk. unreachable in riwc: slot 3 of vtable 0x1003d768
bool fn_10036cbe(OptTree* t, WalkCb cb, void* user) {
    if (cb != nullptr) fn_10036cee((const AABBCollisionNode*)t->nodes, cb, user);
    return cb != nullptr;
}
// 0x10036cee the walk's recursion: a node, then its pair when it is not a leaf. unreachable in riwc
void fn_10036cee(const AABBCollisionNode* n, WalkCb cb, void* user) {
    if (n != nullptr && cb(n, user) && (n->data & 1) == 0) {
        fn_10036cee((const AABBCollisionNode*)n->data, cb, user);
        fn_10036cee((const AABBCollisionNode*)fn_10023890(n), cb, user);
    }
}
// 0x10038be0 GetUsedBytes. unreachable in riwc: slot 4 of vtable 0x1003d768
uint32_t fn_10038be0(OptTree* t) { return t->nbNodes * 0x1c; }
// 0x10038c00 scalar deleting dtor. unreachable in riwc: slot 0 of vtable 0x1003d768
OptTree* fn_10038c00(OptTree* t, uint32_t flags) {
    fn_10036a39(t);
    if (flags & 1) opDelete(t);
    return t;
}
const VtTree vt_1003d768 = {fn_10038c00, fn_10036a95, fn_10036caf, fn_10036cbe, fn_10038be0};

// ---- the no-leaf tree (vtable 0x1003d790): the one riwc builds ----

// 0x10036d50 ctor
OptTree* fn_10036d50(OptTree* t) {
    fn_10038b60(t);
    t->nodes = nullptr;
    t->vt = &vt_1003d790;
    return t;
}
// 0x10038ca0 the no-leaf node dtor (its two Points)
void fn_10038ca0() { fn_10036140(); }
// 0x10038da0 no-leaf node ctor
AABBNoLeafNode* fn_10038da0(AABBNoLeafNode* n) {
    n->posData = 0;
    n->negData = 0;
    return n;
}
// 0x10038d30 no-leaf node vector/scalar deleting dtor
AABBNoLeafNode* fn_10038d30(AABBNoLeafNode* a, uint32_t flags) {
    if ((flags & 2) == 0) {
        fn_10038ca0();
        if (flags & 1) opDelete(a);
        return a;
    }
    if (flags & 1) {
        vecDelete(a, [](AABBNoLeafNode*) { fn_10038ca0(); });
    } else {
        for (uint32_t i = vecCount(a); i-- > 0;) fn_10038ca0();
    }
    return a;
}
// 0x10036d79 dtor
void fn_10036d79(OptTree* t) {
    t->vt = &vt_1003d790;
    if (t->nodes != nullptr) {
        if (t->nodes != nullptr) fn_10038d30((AABBNoLeafNode*)t->nodes, 3);
        t->nodes = nullptr;
    }
    fn_10038bc0(t);
}
// 0x10036dd5 Build(source tree): n - 1 nodes for n leaves; the array is kept when the count matches
bool fn_10036dd5(OptTree* t, AABBTree* src) {
    if (src == nullptr) return false;
    const uint32_t nbLeaves = fn_100260e0(src);
    const uint32_t nbNodes = fn_10036490(src);
    if (nbNodes != nbLeaves * 2 - 1) return false;
    if (t->nbNodes != nbLeaves - 1) {
        t->nbNodes = nbLeaves - 1;
        if (t->nodes != nullptr) {
            if (t->nodes != nullptr) fn_10038d30((AABBNoLeafNode*)t->nodes, 3);
            t->nodes = nullptr;
        }
        t->nodes = vecNew<AABBNoLeafNode>(t->nbNodes, fn_10038da0);
        if (t->nodes == nullptr) return false;
    }
    uint32_t cur = 1;
    fn_10036f03((AABBNoLeafNode*)t->nodes, 0, &cur, src);
    return true;
}
// 0x10036f03 the no-leaf build recursion: a leaf child is stored as (primitive << 1) | 1, an inner one gets
// the next slot and is filled at once (depth first)
void fn_10036f03(AABBNoLeafNode* nodes, uint32_t box, uint32_t* current, const AABBTreeNode* cur) {
    const AABBTreeNode* pos = fn_10026040(cur);
    const AABBTreeNode* neg = fn_10026060(cur);
    fn_10025fe0(cur, &nodes[box].center);
    fn_10026010(cur, &nodes[box].extents);
    if (fn_100260a0(pos)) {
        nodes[box].posData = ((uintptr_t)*fn_100260c0(pos) << 1) | 1;
    } else {
        const uint32_t p = (*current)++;
        nodes[box].posData = (uintptr_t)&nodes[p];
        fn_10036f03(nodes, p, current, pos);
    }
    if (fn_100260a0(neg)) {
        nodes[box].negData = ((uintptr_t)*fn_100260c0(neg) << 1) | 1;
    } else {
        const uint32_t n = (*current)++;
        nodes[box].negData = (uintptr_t)&nodes[n];
        fn_10036f03(nodes, n, current, neg);
    }
}
// 0x1003704e Refit(mesh): bottom up, a leaf child's box from its triangle. unreachable in riwc: slot 2 of
// vtable 0x1003d790, called only by the Model slot 0x10021c9b, never called ([S-opcvt])
bool fn_1003704e(OptTree* t, const MeshInterface* m) {
    if (m == nullptr) return false;
    Point mn, mx, mn2, mx2;
    VertexPointers vp;
    AABBNoLeafNode* nodes = (AABBNoLeafNode*)t->nodes;
    uint32_t i = t->nbNodes;
    while (i-- != 0) {
        AABBNoLeafNode* cur = &nodes[i];
        if (fn_10023a70(cur) == 0) {
            const AABBNoLeafNode* c = (const AABBNoLeafNode*)fn_10023870(cur);
            fn_10038dd0((const AABBTreeNode*)c, &mn);
            fn_10038e10((const AABBTreeNode*)c, &mx);
        } else {
            fn_100214b0(m, &vp, fn_10023ab0(cur));
            fn_10038ef0(&mn, &mx, &vp);
        }
        if (fn_10023a90(cur) == 0) {
            const AABBNoLeafNode* c = (const AABBNoLeafNode*)cur->negData;
            fn_10038dd0((const AABBTreeNode*)c, &mn2);
            fn_10038e10((const AABBTreeNode*)c, &mx2);
        } else {
            fn_100214b0(m, &vp, fn_10023ad0(cur));
            fn_10038ef0(&mn2, &mx2, &vp);
        }
        fn_10036320(&mn, &mn2);
        fn_100363d0(&mx, &mx2);
        fn_10038e50((AABBTreeNode*)cur, &mn, &mx);
    }
    return true;
}
// 0x100371c0 Walk. unreachable in riwc: slot 3 of vtable 0x1003d790 ([S-opcvt])
bool fn_100371c0(OptTree* t, WalkCb cb, void* user) {
    if (cb != nullptr) fn_100371f0((const AABBNoLeafNode*)t->nodes, cb, user);
    return cb != nullptr;
}
// 0x100371f0 the walk's recursion. unreachable in riwc: called by 0x100371c0 only
void fn_100371f0(const AABBNoLeafNode* n, WalkCb cb, void* user) {
    if (n != nullptr && cb(n, user)) {
        if (fn_10023a70(n) == 0) fn_100371f0((const AABBNoLeafNode*)fn_10023870(n), cb, user);
        if (fn_10023a90(n) == 0) fn_100371f0((const AABBNoLeafNode*)n->negData, cb, user);
    }
}
// 0x10038ce0 GetUsedBytes. unreachable in riwc: slot 4 of vtable 0x1003d790 ([S-opcvt])
uint32_t fn_10038ce0(OptTree* t) { return t->nbNodes << 5; }
// 0x10038d00 scalar deleting dtor
OptTree* fn_10038d00(OptTree* t, uint32_t flags) {
    fn_10036d79(t);
    if (flags & 1) opDelete(t);
    return t;
}
const VtTree vt_1003d790 = {fn_10038d00, fn_10036dd5, fn_1003704e, fn_100371c0, fn_10038ce0};

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::opcode
