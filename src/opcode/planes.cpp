// the planes collider of riwc's sekai.dll (opcode part). unreachable in riwc: Collide 0x10021db1 has no
// reference ([S1]); everything here is reached only from it (or from the hybrid 0x10022e28, also [S1]). its
// static 0x10040db8 is built and destroyed (statics.cpp) but never queried
#include "sekai/num.h"
#include "opcode/collider.h"
#include "opcode/ice2.h"
#include "opcode/point.h"
#include "opcode/walk.h"

namespace bloomoo::riwc::opcode {
BLOOMOO_NUM_BEGIN

// 0x10023850 the signed distance of a point to a plane: (p . n) + d, left on st0. [S5] ref 0x10023780
X fn_10023850(const Plane* pl, const Point* p) { return fn_10023520(p, &pl->n) + X(pl->d); }

// 0x10023780 the triangle at +0x3c against the active planes (mask): out when all three vertices are in front
// of one plane, counting a primitive test. [S5] refs 0x10021fb9, the planes walkers
bool fn_10023780(PlanesCollider* c, uint32_t mask) {
    c->nbVolumePrimTests++;
    const Plane* p = c->planes;
    for (uint32_t bit = 1; !(mask < bit); bit <<= 1, p++) {
        if (mask & bit) {
            const fR d0 = fn_10023850(p, c->vp.v[0]).f();
            const fR d1 = fn_10023850(p, c->vp.v[1]).f();
            const fR d2 = fn_10023850(p, c->vp.v[2]).f();
            if (0.0f < d0 && 0.0f < d1 && 0.0f < d2) return false;
        }
    }
    return true;
}
// 0x100238d0 a box against the active planes, counting a BV test: out when it is wholly in front of one; the
// planes it straddles go into the out mask. NP the projected radius through stored partial sums, MP the
// center's distance. [S5] refs the planes walkers
bool fn_100238d0(PlanesCollider* c, const Point* center, const Point* e, uint32_t* outMask, uint32_t mask) {
    c->nbVolumeBVTests++;
    const Plane* p = c->planes;
    uint32_t out = 0;
    for (uint32_t bit = 1;; bit <<= 1, p++) {
        if (mask < bit) {
            *outMask = out;
            return true;
        }
        if (mask & bit) {
            const fR a = (fn_100239f0(p->n.x) * X(e->x)).f();
            const fR b = (fn_100239f0(p->n.y) * X(e->y) + X(a)).f();
            const fR np = (fn_100239f0(p->n.z) * X(e->z) + X(b)).f();
            const fR mp = ((((X(center->x) * X(p->n.x) + X(center->y) * X(p->n.y)) + X(center->z) * X(p->n.z))) +
                              X(p->d))
                                 .f();
            if (np < mp) return false;
            if (-np < mp) out |= bit;
        }
    }
}

namespace {
bool planesPrim(PlanesCollider* c, uint32_t i, uint32_t mask) {
    fn_100214b0(c->imesh, &c->vp, i);
    return fn_10023780(c, mask);
}
// the planes walkers carry the clip mask down: the box test gives the planes still straddled, 0 meaning the
// node is inside all of them (dumped); a primitive test uses the mask the node was entered with
template <bool Prims, void (*Self)(PlanesCollider*, const AABBCollisionNode*, uint32_t)>
void collision(PlanesCollider* c, const AABBCollisionNode* n, uint32_t mask) {
    uint32_t m;
    if (!fn_100238d0(c, &n->center, &n->extents, &m, mask)) return;
    if (m == 0) {
        c->flags |= 4;
        fn_1003931e(c, n);
    } else if ((n->data & 1) == 0) {
        Self(c, (const AABBCollisionNode*)n->data, m);
        if (!fn_100238b0(c)) Self(c, (const AABBCollisionNode*)fn_10023890(n), m);
    } else if (!Prims || planesPrim(c, (uint32_t)(n->data >> 1), mask)) {
        walk::leafHit(c, (uint32_t)(n->data >> 1));
    }
}
template <bool Prims, void (*Self)(PlanesCollider*, const AABBQuantizedNode*, uint32_t)>
void quantized(PlanesCollider* c, const AABBQuantizedNode* n, uint32_t mask) {
    Point center, extents;
    walk::dequant(c, n, &center, &extents);
    uint32_t m;
    if (fn_100238d0(c, &center, &extents, &m, mask)) {
        if (m == 0) {
            c->flags |= 4;
            fn_1003937d(c, n);
        } else if (fn_10023af0(n) == 0) {
            Self(c, (const AABBQuantizedNode*)fn_10023a10(n), m);
            if (fn_100238b0(c)) {
                fn_10023630();
                fn_10023630();
                return;
            }
            Self(c, (const AABBQuantizedNode*)fn_10023a30(n), m);
        } else if (!Prims || planesPrim(c, fn_10023a50(n), mask)) {
            walk::leafHit(c, fn_10023a50(n));
        }
    }
    fn_10023630();
    fn_10023630();
}
template <bool Prims, void (*Self)(PlanesCollider*, const AABBNoLeafNode*, uint32_t)>
void noLeaf(PlanesCollider* c, const AABBNoLeafNode* n, uint32_t mask) {
    uint32_t m;
    if (!fn_100238d0(c, &n->center, &n->extents, &m, mask)) return;
    if (m == 0) {
        c->flags |= 4;
        fn_1003921c(c, n);
        return;
    }
    if (fn_10023a70(n) == 0) {
        Self(c, (const AABBNoLeafNode*)fn_10023870(n), m);
    } else if (!Prims || planesPrim(c, fn_10023ab0(n), mask)) {
        walk::leafHit(c, fn_10023ab0(n));
    }
    if (fn_100238b0(c)) return;
    if (fn_10023a90(n) == 0) {
        Self(c, (const AABBNoLeafNode*)n->negData, m);
    } else if (!Prims || planesPrim(c, fn_10023ad0(n), mask)) {
        walk::leafHit(c, fn_10023ad0(n));
    }
}
template <bool Prims, void (*Self)(PlanesCollider*, const AABBQuantizedNoLeafNode*, uint32_t)>
void quantizedNoLeaf(PlanesCollider* c, const AABBQuantizedNoLeafNode* n, uint32_t mask) {
    Point center, extents;
    walk::dequant(c, n, &center, &extents);
    uint32_t m;
    if (fn_100238d0(c, &center, &extents, &m, mask)) {
        if (m == 0) {
            c->flags |= 4;
            fn_1003929d(c, n);
        } else {
            if (fn_10023af0(n) == 0) {
                Self(c, (const AABBQuantizedNoLeafNode*)fn_10023a10(n), m);
            } else if (!Prims || planesPrim(c, fn_10023a50(n), mask)) {
                walk::leafHit(c, fn_10023a50(n));
            }
            if (!fn_100238b0(c)) {
                if (fn_10023b10(n) == 0) {
                    Self(c, (const AABBQuantizedNoLeafNode*)fn_10023b30q(n), m);
                } else if (!Prims || planesPrim(c, fn_10023b50(n), mask)) {
                    walk::leafHit(c, fn_10023b50(n));
                }
            }
        }
    }
    fn_10023630();
    fn_10023630();
}
}  // namespace

// the eight walkers. [S5] each referenced only by 0x10021db1 (and 0x10022e28 for some)
void fn_10022283(PlanesCollider* c, const AABBCollisionNode* n, uint32_t m) { collision<true, fn_10022283>(c, n, m); }
void fn_1002236f(PlanesCollider* c, const AABBCollisionNode* n, uint32_t m) { collision<false, fn_1002236f>(c, n, m); }
void fn_1002242d(PlanesCollider* c, const AABBQuantizedNode* n, uint32_t m) { quantized<true, fn_1002242d>(c, n, m); }
void fn_100225fb(PlanesCollider* c, const AABBQuantizedNode* n, uint32_t m) { quantized<false, fn_100225fb>(c, n, m); }
void fn_1002279e(PlanesCollider* c, const AABBNoLeafNode* n, uint32_t m) { noLeaf<true, fn_1002279e>(c, n, m); }
void fn_100228e6(PlanesCollider* c, const AABBNoLeafNode* n, uint32_t m) { noLeaf<false, fn_100228e6>(c, n, m); }
void fn_100229d8(PlanesCollider* c, const AABBQuantizedNoLeafNode* n, uint32_t m) {
    quantizedNoLeaf<true, fn_100229d8>(c, n, m);
}
void fn_10022c04(PlanesCollider* c, const AABBQuantizedNoLeafNode* n, uint32_t m) {
    quantizedNoLeaf<false, fn_10022c04>(c, n, m);
}

// 0x10021fb9 InitQuery(cache, planes, nb, worldM): the planes copied (or transformed into model space), the
// temporal / single triangle shortcuts. [S5] refs 0x10021db1, 0x10022e28
uint32_t fn_10021fb9(PlanesCollider* c, Container* cache, const Plane* planes, uint32_t nb, const Matrix4x4* worldM) {
    fn_10023220(c);
    if (c->nbPlanes < nb) {
        if (c->planes != nullptr) {
            if (c->planes != nullptr) fn_10038fc0(c->planes, 3);
            c->planes = nullptr;
        }
        c->planes = vecNew<Plane>(nb, [](Plane* p) { fn_10023430(&p->n); });
    }
    c->nbPlanes = nb;
    if (worldM == nullptr) {
        fn_100233c0(c->planes, planes, nb << 4);
    } else {
        Matrix4x4 inv;
        fn_10033720(&inv, worldM);
        if (fn_100214a0() == 0) {
            for (uint32_t i = 0; i < nb; i++) fn_10023450(&c->planes[i], &planes[i], &inv);
        }
    }
    c->touched = cache;
    if (c->model == nullptr || fn_10023740(c->model) == 0 || fn_10023340(c) != 0) {
        if (fn_100232c0(c) == 0 || fn_100232a0(c) == 0) {
            fn_100233e0(c->touched);
        } else if (fn_100233a0c(c->touched) != 0) {
            const uint32_t prev = fn_10023400(c->touched, 0);
            fn_100233e0(c->touched);
            const uint32_t n = c->nbPlanes;
            fn_100214b0(c->imesh, &c->vp, prev);
            if (fn_10023780(c, (1u << (n & 0x1f)) - 1)) {
                c->flags |= 0xc;
                fn_1002c080(c->touched, prev);
            }
            if (fn_10023760(c) != 0) return 1;
        }
        return 0;
    }
    fn_100233e0(c->touched);
    const uint32_t n = c->nbPlanes;
    fn_100214b0(c->imesh, &c->vp, 0);
    if (fn_10023780(c, (1u << (n & 0x1f)) - 1)) {
        c->flags |= 4;
        fn_1002c080(c->touched, 0);
    }
    return 1;
}
// 0x10021db1 Collide(cache, planes, nb, model, worldM). [S1]
int fn_10021db1(PlanesCollider* c, Container* cache, const Plane* planes, uint32_t nb, const Model* m,
                const Matrix4x4* worldM) {
    if (!fn_10023360(c, m)) return 0;
    if (fn_10021fb9(c, cache, planes, nb, worldM) != 0) return 1;
    const uint32_t mask = (1u << (nb & 0x1f)) - 1;
    OptTree* tree = fn_10023b30(m);
    if (!fn_10023300(m)) {
        if (fn_10023320(m) == 0) {
            if (fn_10023340(c) == 0) {
                fn_1002279e(c, (const AABBNoLeafNode*)fn_100232e0(tree), mask);
            } else {
                fn_100228e6(c, (const AABBNoLeafNode*)fn_100232e0(tree), mask);
            }
        } else {
            c->localScale = ((QuantizedTree*)tree)->centerCoeff;
            c->extentsCoeff = ((QuantizedTree*)tree)->extentsCoeff;
            if (fn_10023340(c) == 0) {
                fn_100229d8(c, (const AABBQuantizedNoLeafNode*)fn_100232e0(tree), mask);
            } else {
                fn_10022c04(c, (const AABBQuantizedNoLeafNode*)fn_100232e0(tree), mask);
            }
        }
    } else if (fn_10023320(m) == 0) {
        if (fn_10023340(c) == 0) {
            fn_10022283(c, (const AABBCollisionNode*)fn_100232e0(tree), mask);
        } else {
            fn_1002236f(c, (const AABBCollisionNode*)fn_100232e0(tree), mask);
        }
    } else {
        c->localScale = ((QuantizedTree*)tree)->centerCoeff;
        c->extentsCoeff = ((QuantizedTree*)tree)->extentsCoeff;
        if (fn_10023340(c) == 0) {
            fn_1002242d(c, (const AABBQuantizedNode*)fn_100232e0(tree), mask);
        } else {
            fn_100225fb(c, (const AABBQuantizedNode*)fn_100232e0(tree), mask);
        }
    }
    return 1;
}

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::opcode
