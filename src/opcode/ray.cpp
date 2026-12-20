// the ray collider of riwc's sekai.dll (opcode part). unreachable in riwc: Collide 0x1002a254 is called only by
// the trimesh-ray collider 0x1001bcb0, which is unreachable ([S-coll]); 0x1002aa35 has no reference ([S1]).
// float comparisons of distances are on the raw bits (unsigned), as the dll does
#include "sekai/num.h"
#include "opcode/collider.h"
#include "opcode/ice2.h"
#include "opcode/point.h"

namespace bloomoo::riwc::opcode {
BLOOMOO_NUM_BEGIN

namespace {
inline uint32_t fbits(fR f) {
    uint32_t u;
    std::memcpy(&u, &f, 4);
    return u;
}
}  // namespace

// a stabbed face: faceID, distance, u, v (0x10 bytes) in a Container
struct CollisionFace {
    uint32_t faceID;
    fR distance, u, v;
};
// 0x1002be90 GetFaces: the entries. [S5]
CollisionFace* fn_1002be90(Container* c) { return (CollisionFace*)c->entries; }
// 0x1002bff0 GetNbFaces: entries / 4. [S5]
uint32_t fn_1002bff0(const Container* c) { return fn_100233a0c(c) >> 2; }
// 0x1002c010 Reset. [S5] ref 0x1002a478
void fn_1002c010(Container* c) { fn_100233e0(c); }
// 0x1002c030 AddFace: its four dwords. [S5]
void fn_1002c030(Container* c, const CollisionFace* f) {
    uint32_t w[4];
    std::memcpy(w, f, 16);
    fn_1002c080(fn_1002c080(fn_1002c080(fn_1002c080(c, w[0]), w[1]), w[2]), w[3]);
}
// 0x1002bf80 out = m * p (each row dotted with p). [S5] ref 0x1002a478
Point* fn_1002bf80(const Matrix3x3* m, Point* out, const Point* p) {
    const fR z = fn_10023520(fn_1003a460(m, 2), p).f();
    const fR y = fn_10023520(fn_1003a460(m, 1), p).f();
    return fn_100368f0(out, fn_10023520(fn_1003a460(m, 0), p).f(), y, z);
}

// 0x1002c0d0 ray - triangle (Moller-Trumbore), counting a primitive test: the face's distance, u, v into
// +0x50..+0x58. culling (+0x89) tests det >= 1e-6 and scales at the end; otherwise |det| < 1e-6 misses
bool fn_1002c0d0(RayCollider* c, const Point* v0, const Point* v1, const Point* v2) {
    c->nbRayPrimTests++;
    Point e1, e2, p, t, q;
    fn_100258e0(v1, &e1, v0);
    fn_100258e0(v2, &e2, v0);
    fn_10029660(&c->dir, &p, &e2);
    const fR det = fn_10023520(&e1, &p).f();
    if (c->culling == 0) {
        if (-1.0e-6f < det && det < 1.0e-6f) return false;
        const fR inv = 1.0f / det;
        fn_100258e0(&c->origin, &t, v0);
        c->u = (fn_10023520(&t, &p) * X(inv)).f();
        if ((fbits(c->u) & 0x80000000u) != 0 || 0x3f800000u < fbits(c->u)) return false;
        fn_10029660(&t, &q, &e1);
        c->v = (fn_10023520(&c->dir, &q) * X(inv)).f();
        if ((fbits(c->v) & 0x80000000u) != 0 || 1.0f < c->u + c->v) return false;
        c->distance = (fn_10023520(&e2, &q) * X(inv)).f();
        if ((fbits(c->distance) & 0x80000000u) != 0) return false;
    } else {
        if (det < 1.0e-6f) return false;
        fn_100258e0(&c->origin, &t, v0);
        c->u = fn_10023520(&t, &p).f();
        if ((fbits(c->u) & 0x80000000u) != 0 || fbits(det) < fbits(c->u)) return false;
        fn_10029660(&t, &q, &e1);
        c->v = fn_10023520(&c->dir, &q).f();
        if ((fbits(c->v) & 0x80000000u) != 0 || det < c->u + c->v) return false;
        c->distance = fn_10023520(&e2, &q).f();
        if ((fbits(c->distance) & 0x80000000u) != 0) return false;
        const fR inv = 1.0f / det;
        c->distance = inv * c->distance;
        c->u = inv * c->u;
        c->v = inv * c->v;
    }
    return true;
}
// 0x1002c560 segment - AABB (the segment's center +0x40, half dir +0x34, |half dir| +0x28), counting a BV test
bool fn_1002c560(RayCollider* c, const Point* center, const Point* e) {
    c->nbRayBVTests++;
    const fR dx = c->data2.x - center->x;
    if (!(fn_100239f0(dx) <= X(e->x) + X(c->fDir.x))) return false;
    const fR dy = c->data2.y - center->y;
    if (!(fn_100239f0(dy) <= X(e->y) + X(c->fDir.y))) return false;
    const fR dz = c->data2.z - center->z;
    if (!(fn_100239f0(dz) <= X(e->z) + X(c->fDir.z))) return false;
    fR f = (X(dz) * X(c->data.y) - X(dy) * X(c->data.z)).f();
    if (!(fn_100239f0(f) <= X(e->y) * X(c->fDir.z) + X(e->z) * X(c->fDir.y))) return false;
    f = (X(dx) * X(c->data.z) - X(dz) * X(c->data.x)).f();
    if (!(fn_100239f0(f) <= X(e->x) * X(c->fDir.z) + X(e->z) * X(c->fDir.x))) return false;
    f = (X(dy) * X(c->data.x) - X(dx) * X(c->data.y)).f();
    if (!(fn_100239f0(f) <= X(e->x) * X(c->fDir.y) + X(e->y) * X(c->fDir.x))) return false;
    return true;
}
// 0x1002c710 ray - AABB (origin +0x10, dir +0x1c, |dir| +0x28), counting a BV test: an axis out and moving away
// misses
bool fn_1002c710(RayCollider* c, const Point* center, const Point* e) {
    c->nbRayBVTests++;
    const fR dx = c->origin.x - center->x;
    if (fn_100239f0(dx) > X(e->x) && dx * c->dir.x >= 0.0f) return false;  // a nan passes
    const fR dy = c->origin.y - center->y;
    if (fn_100239f0(dy) > X(e->y) && dy * c->dir.y >= 0.0f) return false;  // a nan passes
    const fR dz = c->origin.z - center->z;
    if (fn_100239f0(dz) > X(e->z) && dz * c->dir.z >= 0.0f) return false;  // a nan passes
    fR f = (X(dz) * X(c->dir.y) - X(dy) * X(c->dir.z)).f();
    if (!(fn_100239f0(f) <= X(e->y) * X(c->fDir.z) + X(e->z) * X(c->fDir.y))) return false;
    f = (X(dx) * X(c->dir.z) - X(dz) * X(c->dir.x)).f();
    if (!(fn_100239f0(f) <= X(e->x) * X(c->fDir.z) + X(e->z) * X(c->fDir.x))) return false;
    f = (X(dy) * X(c->dir.x) - X(dx) * X(c->dir.y)).f();
    if (!(fn_100239f0(f) <= X(e->x) * X(c->fDir.y) + X(e->y) * X(c->fDir.x))) return false;
    return true;
}

namespace {
// a stab on primitive i: a hit nearer than the max distance (bits) counts, sets contact and the face id, and
// goes into the faces: appended, or with closest hit (+0x88) and a face already there, replacing it when nearer
bool stab(RayCollider* c, uint32_t i, uint32_t flags = 4) {
    VertexPointers vp;
    fn_100214b0(c->imesh, &vp, i);
    if (!fn_1002c0d0(c, vp.v[0], vp.v[1], vp.v[2]) || !(fbits(c->distance) < fbits(c->maxDist))) return false;
    c->nbIntersections++;
    c->flags |= flags;
    c->faceID = i;
    if (c->stabbedFaces == nullptr) return true;
    if (c->closestHit == 0 || fn_1002bff0(c->stabbedFaces) == 0) {
        fn_1002c030(c->stabbedFaces, (const CollisionFace*)&c->faceID);
    } else {
        CollisionFace* f = fn_1002be90(c->stabbedFaces);
        if (f != nullptr && c->distance < f->distance) *f = *(const CollisionFace*)&c->faceID;
    }
    return true;
}
template <class N>
void dequant(const RayCollider* c, const N* n, Point* center, Point* extents) {
    fn_100368f0(center, (fR)n->center[0] * c->center.x, (fR)n->center[1] * c->center.y,
                (fR)n->center[2] * c->center.z);
    fn_100368f0(extents, (fR)n->extents[0] * c->extentsCoeff.x, (fR)n->extents[1] * c->extentsCoeff.y,
                (fR)n->extents[2] * c->extentsCoeff.z);
}
template <bool (*Box)(RayCollider*, const Point*, const Point*), void (*Self)(RayCollider*, const AABBCollisionNode*)>
void collision(RayCollider* c, const AABBCollisionNode* n) {
    if (!Box(c, &n->center, &n->extents)) return;
    if ((n->data & 1) == 0) {
        Self(c, (const AABBCollisionNode*)n->data);
        if (!fn_100238b0(c)) Self(c, (const AABBCollisionNode*)fn_10023890(n));
    } else {
        stab(c, (uint32_t)(n->data >> 1));
    }
}
template <bool (*Box)(RayCollider*, const Point*, const Point*), void (*Self)(RayCollider*, const AABBQuantizedNode*)>
void quantized(RayCollider* c, const AABBQuantizedNode* n) {
    Point center, extents;
    dequant(c, n, &center, &extents);
    if (Box(c, &center, &extents)) {
        if (fn_10023af0(n) == 0) {
            Self(c, (const AABBQuantizedNode*)fn_10023a10(n));
            if (fn_100238b0(c)) {
                fn_10023630();
                fn_10023630();
                return;
            }
            Self(c, (const AABBQuantizedNode*)fn_10023a30(n));
        } else {
            stab(c, fn_10023a50(n));
        }
    }
    fn_10023630();
    fn_10023630();
}
template <bool (*Box)(RayCollider*, const Point*, const Point*), void (*Self)(RayCollider*, const AABBNoLeafNode*)>
void noLeaf(RayCollider* c, const AABBNoLeafNode* n) {
    if (!Box(c, &n->center, &n->extents)) return;
    if (fn_10023a70(n) == 0) {
        Self(c, (const AABBNoLeafNode*)fn_10023870(n));
    } else {
        stab(c, fn_10023ab0(n));
    }
    if (fn_100238b0(c)) return;
    if (fn_10023a90(n) == 0) {
        Self(c, (const AABBNoLeafNode*)n->negData);
    } else {
        stab(c, fn_10023ad0(n));
    }
}
template <bool (*Box)(RayCollider*, const Point*, const Point*),
          void (*Self)(RayCollider*, const AABBQuantizedNoLeafNode*)>
void quantizedNoLeaf(RayCollider* c, const AABBQuantizedNoLeafNode* n) {
    Point center, extents;
    dequant(c, n, &center, &extents);
    if (Box(c, &center, &extents)) {
        if (fn_10023af0(n) == 0) {
            Self(c, (const AABBQuantizedNoLeafNode*)fn_10023a10(n));
        } else {
            stab(c, fn_10023a50(n));
        }
        if (!fn_100238b0(c)) {
            if (fn_10023b10(n) == 0) {
                Self(c, (const AABBQuantizedNoLeafNode*)fn_10023b30q(n));
            } else {
                stab(c, fn_10023b50(n));
            }
        }
    }
    fn_10023630();
    fn_10023630();
}
}  // namespace

// the eight walkers: segment (a max distance) 0x1002aa97.., ray (FLT_MAX) 0x1002b4b2... [S5] ref 0x1002a254
void fn_1002aa97(RayCollider* c, const AABBCollisionNode* n) { collision<fn_1002c560, fn_1002aa97>(c, n); }
void fn_1002abfa(RayCollider* c, const AABBQuantizedNode* n) { quantized<fn_1002c560, fn_1002abfa>(c, n); }
void fn_1002ae31(RayCollider* c, const AABBNoLeafNode* n) { noLeaf<fn_1002c560, fn_1002ae31>(c, n); }
void fn_1002b09e(RayCollider* c, const AABBQuantizedNoLeafNode* n) { quantizedNoLeaf<fn_1002c560, fn_1002b09e>(c, n); }
void fn_1002b4b2(RayCollider* c, const AABBCollisionNode* n) { collision<fn_1002c710, fn_1002b4b2>(c, n); }
void fn_1002b600(RayCollider* c, const AABBQuantizedNode* n) { quantized<fn_1002c710, fn_1002b600>(c, n); }
void fn_1002b822(RayCollider* c, const AABBNoLeafNode* n) { noLeaf<fn_1002c710, fn_1002b822>(c, n); }
void fn_1002ba65(RayCollider* c, const AABBQuantizedNoLeafNode* n) { quantizedNoLeaf<fn_1002c710, fn_1002ba65>(c, n); }

// 0x1002b3e0 segment against a source tree: a touched leaf's primitive list into the box list. [S5] ref 0x1002aa35
void fn_1002b3e0(RayCollider* c, const AABBTreeNode* n, Container* boxes) {
    Point center, extents;
    fn_10025fe0(n, &center);
    fn_10026010(n, &extents);
    if (!fn_1002c560(c, &center, &extents)) return;
    if (fn_100260a0(n)) {
        fn_10025f80(boxes, fn_100260c0(n), fn_100260e0(n));
    } else {
        fn_1002b3e0(c, fn_10026040(n), boxes);
        fn_1002b3e0(c, fn_10026060(n), boxes);
    }
}
// 0x1002bd7d the same for a ray, setting contact. [S5] ref 0x1002aa35
void fn_1002bd7d(RayCollider* c, const AABBTreeNode* n, Container* boxes) {
    Point center, extents;
    fn_10025fe0(n, &center);
    fn_10026010(n, &extents);
    if (!fn_1002c710(c, &center, &extents)) return;
    if (fn_100260a0(n)) {
        c->flags |= 4;
        fn_10025f80(boxes, fn_100260c0(n), fn_100260e0(n));
    } else {
        fn_1002bd7d(c, fn_10026040(n), boxes);
        fn_1002bd7d(c, fn_10026060(n), boxes);
    }
}

// 0x1002a478 InitQuery(ray, world, &cache): the ray into model space, the single triangle and temporal
// shortcuts, then the segment / ray terms. [S5] refs 0x1002a254, 0x1002aa35
uint32_t fn_1002a478(RayCollider* c, const fR* ray, const Matrix4x4* world, const int32_t* cache) {
    fn_10023250(c);
    c->nbRayBVTests = 0;
    c->nbRayPrimTests = 0;
    c->nbIntersections = 0;
    if (c->stabbedFaces != nullptr) fn_1002c010(c->stabbedFaces);
    if (world == nullptr) {
        c->dir = {ray[3], ray[4], ray[5]};
        c->origin = {ray[0], ray[1], ray[2]};
    } else {
        Matrix3x3 a, b;
        Point t;
        fn_10023680(world, &a);
        fn_10023600(&b, &a);
        c->dir = *fn_1002bf80(&b, &t, (const Point*)&ray[3]);
        Matrix4x4 inv;
        fn_10033720(&inv, world);
        c->origin = *fn_100283f0((const Point*)ray, &t, &inv);
    }
    if (c->model != nullptr && fn_10023740(c->model) != 0 && fn_10023340(c) == 0) {
        stab(c, 0);
        return 1;
    }
    if (fn_100232c0(c) != 0 && fn_100232a0(c) != 0 && cache != nullptr && *cache != -1) {
        stab(c, (uint32_t)*cache, 0xc);
        if (fn_10023760(c) != 0) return 1;
    }
    if (fbits(c->maxDist) == 0x7f7fffffu) {
        c->fDir.x = fn_100239f0(c->dir.x).f();
        c->fDir.y = fn_100239f0(c->dir.y).f();
        c->fDir.z = fn_100239f0(c->dir.z).f();
    } else {
        Point a, b, d;
        c->data = *fn_1002bf00(fn_1002bf40(&a, 0.5f, &c->dir), &b, c->maxDist);
        c->data2 = *fn_1002beb0(&c->origin, &d, &c->data);
        c->fDir.x = fn_100239f0(c->data.x).f();
        c->fDir.y = fn_100239f0(c->data.y).f();
        c->fDir.z = fn_100239f0(c->data.z).f();
    }
    return 0;
}
// 0x1002a254 Collide(ray, model, world, &cache): the walker by tree kind and by segment / ray; the cache gets
// the first stabbed face's id (or -1). [S5<-S-coll] ref 0x1001bcb0 (unreachable)
int fn_1002a254(RayCollider* c, const fR* ray, const Model* m, const Matrix4x4* world, int32_t* cache) {
    if (!fn_10023360(c, m)) return 0;
    if (fn_1002a478(c, ray, world, cache) != 0) return 1;
    OptTree* tree = fn_10023b30(m);
    const bool rayMode = fbits(c->maxDist) == 0x7f7fffffu;
    auto coeffs = [&]() {
        c->center = ((QuantizedTree*)tree)->centerCoeff;
        c->extentsCoeff = ((QuantizedTree*)tree)->extentsCoeff;
    };
    if (!fn_10023300(m)) {
        if (fn_10023320(m) == 0) {
            if (rayMode) fn_1002b822(c, (const AABBNoLeafNode*)fn_100232e0(tree));
            else fn_1002ae31(c, (const AABBNoLeafNode*)fn_100232e0(tree));
        } else {
            coeffs();
            if (rayMode) fn_1002ba65(c, (const AABBQuantizedNoLeafNode*)fn_100232e0(tree));
            else fn_1002b09e(c, (const AABBQuantizedNoLeafNode*)fn_100232e0(tree));
        }
    } else if (fn_10023320(m) == 0) {
        if (rayMode) fn_1002b4b2(c, (const AABBCollisionNode*)fn_100232e0(tree));
        else fn_1002aa97(c, (const AABBCollisionNode*)fn_100232e0(tree));
    } else {
        coeffs();
        if (rayMode) fn_1002b600(c, (const AABBQuantizedNode*)fn_100232e0(tree));
        else fn_1002abfa(c, (const AABBQuantizedNode*)fn_100232e0(tree));
    }
    if (cache != nullptr && fn_10023760(c) != 0 && c->stabbedFaces != nullptr) {
        const CollisionFace* f = fn_1002be90(c->stabbedFaces);
        *cache = f == nullptr ? -1 : (int32_t)f->faceID;
    }
    return 1;
}
// 0x1002aa35 Collide(ray, source tree, box list). [S1]
bool fn_1002aa35(RayCollider* c, const fR* ray, const AABBTree* tree, Container* boxes) {
    if (tree == nullptr) return false;
    if (fn_1002a478(c, ray, nullptr, nullptr) != 0) return true;
    if (fbits(c->maxDist) == 0x7f7fffffu) {
        fn_1002bd7d(c, tree, boxes);
    } else {
        fn_1002b3e0(c, tree, boxes);
    }
    return true;
}

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::opcode
