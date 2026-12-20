// the hybrid colliders of riwc's sekai.dll (opcode part): sphere 0x100254e7, OBB 0x10027e29, planes 0x10022e28,
// and the sphere's walk over a source tree 0x100247f7 / 0x100253a3. unreachable in riwc: none of them has a
// reference ([S1] in the reach table); their ctors 0x10025496 / 0x10027dd2 / 0x10022dd7 have none either
#include "sekai/num.h"
#include "opcode/collider.h"
#include "opcode/ice2.h"
#include "opcode/point.h"

namespace bloomoo::riwc::opcode {
BLOOMOO_NUM_BEGIN

// a hybrid model: a Model whose tree has groups of triangles as leaves. only these fields are read
struct HybridModel : Model {
    uint32_t nbLeaves;              // +0x14
    const uint32_t* triangles;      // +0x18 per leaf: (count - 1) in the low 4 bits, the first index >> 4
    uint32_t nbPrimitives;          // +0x1c
    const uint32_t* indices;        // +0x20 the remap, or null
};

void fn_10022283(PlanesCollider*, const AABBCollisionNode*, uint32_t);
void fn_1002236f(PlanesCollider*, const AABBCollisionNode*, uint32_t);
void fn_100225fb(PlanesCollider*, const AABBQuantizedNode*, uint32_t);
void fn_100228e6(PlanesCollider*, const AABBNoLeafNode*, uint32_t);
void fn_10022c04(PlanesCollider*, const AABBQuantizedNoLeafNode*, uint32_t);
bool fn_10023780(PlanesCollider* c, uint32_t mask);
uint32_t fn_10021fb9(PlanesCollider* c, Container* cache, const Plane* planes, uint32_t nb, const Matrix4x4* worldM);
void fn_10027806(OBBCollider*, const AABBNoLeafNode*);
void fn_10027c00(OBBCollider*, const AABBQuantizedNoLeafNode*);
void fn_10027140(OBBCollider*, const AABBCollisionNode*);
void fn_10027438(OBBCollider*, const AABBQuantizedNode*);

namespace {
// the shared shape: skip primitive tests set, the walk into the collider's own box list, then on contact each
// touched leaf's triangles tested into the cache; a single triangle model tests every triangle
template <class C, class Walk, class Prim>
int hybridCollide(C* c, Container* cache, const HybridModel* m, Container* boxes, Walk walk, Prim prim) {
    if (c->model == nullptr || fn_10023740(c->model) == 0) {
        fn_100233e0(boxes);
        c->touched = boxes;
        walk(c, m);
        int r = 0;
        if (fn_10023760(c) != 0) {
            fn_10023250(c);
            fn_100233e0(cache);
            c->touched = cache;
            uint32_t n = fn_100233a0c(boxes);
            const uint32_t* e = boxes->entries;
            const uint32_t* tris = m->triangles;
            const uint32_t* idx = m->indices;
            while (r = (int)n - 1, n != 0) {
                const uint32_t* leaf = &tris[*e++];
                n = (uint32_t)r;
                int cnt = fn_10023ba0(leaf);
                if (idx == nullptr) {
                    uint32_t t = fn_10023bc0(leaf);
                    while (cnt-- != 0) {
                        const uint32_t ti = t++;
                        if (prim(c, ti)) {
                            c->flags |= 4;
                            fn_1002c080(c->touched, ti);
                        }
                    }
                } else {
                    const uint32_t* p = &idx[fn_10023bc0(leaf)];
                    while (cnt != 0) {
                        const uint32_t ti = *p++;
                        cnt--;
                        if (prim(c, ti)) {
                            c->flags |= 4;
                            fn_1002c080(c->touched, ti);
                        }
                    }
                }
            }
        }
        (void)r;
        return 1;
    }
    const uint32_t nb = fn_100217a0(c->imesh);
    if (fn_100214a0() == 0) {
        for (uint32_t i = 0; i < nb; i++) {
            if (prim(c, i)) {
                c->flags |= 4;
                fn_1002c080(c->touched, i);
            }
        }
    }
    return 1;
}
template <class C>
void setCoeffs(C* c, OptTree* tree) {
    c->localScale = ((QuantizedTree*)tree)->centerCoeff;
    c->extentsCoeff = ((QuantizedTree*)tree)->extentsCoeff;
}
}  // namespace

// 0x100254e7 hybrid sphere Collide(cache, sphere, model, worldS, worldM). [S1]
int fn_100254e7(HybridSphereCollider* c, SphereCache* cache, const Sphere* s, const HybridModel* m,
                const Matrix4x4* worldS, const Matrix4x4* worldM) {
    c->flags |= 0x10;
    if (!fn_10023360(c, m)) return 0;
    if (fn_10024574(c, cache, s, worldS, worldM) != 0) return 1;
    auto walk = [](HybridSphereCollider* c, const HybridModel* m) {
        OptTree* tree = fn_10023b30(m);
        if (!fn_10023300(m)) {
            if (fn_10023320(m) == 0) {
                fn_10024ead(c, (const AABBNoLeafNode*)fn_100232e0(tree));
            } else {
                setCoeffs(c, tree);
                fn_100251d1(c, (const AABBQuantizedNoLeafNode*)fn_100232e0(tree));
            }
        } else if (fn_10023320(m) == 0) {
            fn_1002492b(c, (const AABBCollisionNode*)fn_100232e0(tree));
        } else {
            setCoeffs(c, tree);
            fn_10024bb8(c, (const AABBQuantizedNode*)fn_100232e0(tree));
        }
    };
    auto prim = [](HybridSphereCollider* c, uint32_t i) {
        VertexPointers vp;
        fn_100214b0(c->imesh, &vp, i);
        return fn_10023be0(c, vp.v[0], vp.v[1], vp.v[2]);
    };
    return hybridCollide(c, &cache->touched, m, &c->touchedBoxes, walk, prim);
}
// 0x10027e29 hybrid OBB Collide(cache, box, model, worldB, worldM). [S1]
int fn_10027e29(HybridOBBCollider* c, OBBCache* cache, const OBB* box, const HybridModel* m,
                const Matrix4x4* worldB, const Matrix4x4* worldM) {
    c->flags |= 0x10;
    if (!fn_10023360(c, m)) return 0;
    if (fn_1002647c(c, cache, box, worldB, worldM) != 0) return 1;
    auto walk = [](HybridOBBCollider* c, const HybridModel* m) {
        OptTree* tree = fn_10023b30(m);
        if (!fn_10023300(m)) {
            if (fn_10023320(m) == 0) {
                fn_10027806(c, (const AABBNoLeafNode*)fn_100232e0(tree));
            } else {
                setCoeffs(c, tree);
                fn_10027c00(c, (const AABBQuantizedNoLeafNode*)fn_100232e0(tree));
            }
        } else if (fn_10023320(m) == 0) {
            fn_10027140(c, (const AABBCollisionNode*)fn_100232e0(tree));
        } else {
            setCoeffs(c, tree);
            fn_10027438(c, (const AABBQuantizedNode*)fn_100232e0(tree));
        }
    };
    auto prim = [](HybridOBBCollider* c, uint32_t i) {
        VertexPointers vp;
        fn_100214b0(c->imesh, &vp, i);
        fn_10028ba0(&c->leafVerts[0], vp.v[0], &c->RModelToBox, &c->TModelToBox);
        fn_10028ba0(&c->leafVerts[1], vp.v[1], &c->RModelToBox, &c->TModelToBox);
        fn_10028ba0(&c->leafVerts[2], vp.v[2], &c->RModelToBox, &c->TModelToBox);
        return fn_10028c40(c);
    };
    return hybridCollide(c, &cache->touched, m, &c->touchedBoxes, walk, prim);
}
// 0x10022e28 hybrid planes Collide(cache, planes, nb, model, worldM). [S1]
int fn_10022e28(HybridPlanesCollider* c, Container* cache, const Plane* planes, uint32_t nb, const HybridModel* m,
                const Matrix4x4* worldM) {
    c->flags |= 0x10;
    if (!fn_10023360(c, m)) return 0;
    if (fn_10021fb9(c, cache, planes, nb, worldM) != 0) return 1;
    const uint32_t mask = (1u << (nb & 0x1f)) - 1;
    auto walk = [mask](HybridPlanesCollider* c, const HybridModel* m) {
        OptTree* tree = fn_10023b30(m);
        if (!fn_10023300(m)) {
            if (fn_10023320(m) == 0) {
                fn_100228e6(c, (const AABBNoLeafNode*)fn_100232e0(tree), mask);
            } else {
                setCoeffs(c, tree);
                fn_10022c04(c, (const AABBQuantizedNoLeafNode*)fn_100232e0(tree), mask);
            }
        } else if (fn_10023320(m) == 0) {
            fn_1002236f(c, (const AABBCollisionNode*)fn_100232e0(tree), mask);
        } else {
            setCoeffs(c, tree);
            fn_100225fb(c, (const AABBQuantizedNode*)fn_100232e0(tree), mask);
        }
    };
    auto prim = [mask](HybridPlanesCollider* c, uint32_t i) {
        fn_100214b0(c->imesh, &c->vp, i);
        return fn_10023780(c, mask);
    };
    return hybridCollide(c, cache, m, &c->touchedBoxes, walk, prim);
}

// 0x100253a3 the sphere against a source tree: a touched leaf or a contained node adds its whole primitive list.
// [S5] ref 0x100247f7
void fn_100253a3(SphereCollider* c, const AABBTreeNode* n) {
    Point center, extents;
    fn_10025fe0(n, &center);
    fn_10026010(n, &extents);
    if (!fn_10025b10(c, &center, &extents)) return;
    if (fn_100260a0(n) || fn_10025d00(c, &center, &extents)) {
        c->flags |= 4;
        fn_10025f80(c->touched, fn_100260c0(n), fn_100260e0(n));
    } else {
        fn_100253a3(c, fn_10026040(n));
        fn_100253a3(c, fn_10026060(n));
    }
}
// 0x100247f7 Collide(cache, sphere, source tree). [S1]
bool fn_100247f7(SphereCollider* c, SphereCache* cache, const Sphere* s, const AABBTree* tree) {
    if (tree == nullptr) return false;
    if (fn_10024574(c, cache, s, nullptr, nullptr) != 0) return true;
    fn_100253a3(c, tree);
    return true;
}

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::opcode
