#pragma once
// the tree walkers of the volume colliders. the dll has one copy per collider and per tree kind (the sphere's at
// 0x10024838.., the OBB's at 0x10026fe2.., the planes' at 0x10022283..); they differ only in the box test,
// the containment test and the primitive test, so each address below is one of these shapes with its tests.
// C provides: overlap(c, center, extents), contains(c, center, extents), prim(c, index) -> hit
#include "sekai/num.h"
#include "opcode/collider.h"
#include "opcode/point.h"

namespace bloomoo::riwc::opcode::walk {
BLOOMOO_NUM_BEGIN

// the dumps: every primitive under a node into the touched list
// 0x1003931e collision tree
inline void dumpCollision(VolumeCollider* c, const AABBCollisionNode* n) {
    if ((n->data & 1) == 0) {
        dumpCollision(c, (const AABBCollisionNode*)n->data);
        if (!fn_100238b0(c)) dumpCollision(c, (const AABBCollisionNode*)fn_10023890(n));
    } else {
        fn_1002c080(c->touched, (uint32_t)(n->data >> 1));
    }
}
// 0x1003937d quantized collision tree
inline void dumpQuantized(VolumeCollider* c, const AABBQuantizedNode* n) {
    if (fn_10023af0(n) == 0) {
        dumpQuantized(c, (const AABBQuantizedNode*)fn_10023a10(n));
        if (!fn_100238b0(c)) dumpQuantized(c, (const AABBQuantizedNode*)fn_10023a30(n));
    } else {
        fn_1002c080(c->touched, fn_10023a50(n));
    }
}
// 0x1003929d quantized no-leaf tree
inline void dumpQuantizedNoLeaf(VolumeCollider* c, const AABBQuantizedNoLeafNode* n) {
    if (fn_10023af0(n) == 0) {
        dumpQuantizedNoLeaf(c, (const AABBQuantizedNoLeafNode*)fn_10023a10(n));
    } else {
        fn_1002c080(c->touched, fn_10023a50(n));
    }
    if (!fn_100238b0(c)) {
        if (fn_10023b10(n) == 0) {
            dumpQuantizedNoLeaf(c, (const AABBQuantizedNoLeafNode*)fn_10023b30q(n));
        } else {
            fn_1002c080(c->touched, fn_10023b50(n));
        }
    }
}
// a quantized node's box: center = short * the collider's +0x14 coefficients, extents = unsigned short * +0x20,
// each a float argument (fild, fmul, fstp)
template <class N>
inline void dequant(const VolumeCollider* c, const N* n, Point* center, Point* extents) {
    fn_100368f0(center, (fR)n->center[0] * c->localScale.x, (fR)n->center[1] * c->localScale.y,
                (fR)n->center[2] * c->localScale.z);
    fn_100368f0(extents, (fR)n->extents[0] * c->extentsCoeff.x, (fR)n->extents[1] * c->extentsCoeff.y,
                (fR)n->extents[2] * c->extentsCoeff.z);
}
inline void leafHit(VolumeCollider* c, uint32_t prim) {
    c->flags |= 4;
    fn_1002c080(c->touched, prim);
}

// collision tree, with (Prims) or without primitive tests
template <class Ops, bool Prims, void (*Self)(typename Ops::C*, const AABBCollisionNode*)>
inline void collision(typename Ops::C* c, const AABBCollisionNode* n) {
    if (!Ops::overlap(c, &n->center, &n->extents)) return;
    if (Ops::contains(c, &n->center, &n->extents)) {
        c->flags |= 4;
        dumpCollision(c, n);
        return;
    }
    if ((n->data & 1) == 0) {
        Self(c, (const AABBCollisionNode*)n->data);
        if (!fn_100238b0(c)) Self(c, (const AABBCollisionNode*)fn_10023890(n));
    } else if (!Prims) {
        leafHit(c, (uint32_t)(n->data >> 1));
    } else if (Ops::prim(c, (uint32_t)(n->data >> 1))) {
        leafHit(c, (uint32_t)(n->data >> 1));
    }
}
// quantized collision tree
template <class Ops, bool Prims, void (*Self)(typename Ops::C*, const AABBQuantizedNode*)>
inline void quantized(typename Ops::C* c, const AABBQuantizedNode* n) {
    Point center, extents;
    dequant(c, n, &center, &extents);
    if (!Ops::overlap(c, &center, &extents)) {
        fn_10023630();
        fn_10023630();
        return;
    }
    if (Ops::contains(c, &center, &extents)) {
        c->flags |= 4;
        dumpQuantized(c, n);
    } else if (fn_10023af0(n) == 0) {
        Self(c, (const AABBQuantizedNode*)fn_10023a10(n));
        if (fn_100238b0(c)) {
            fn_10023630();
            fn_10023630();
            return;
        }
        Self(c, (const AABBQuantizedNode*)fn_10023a30(n));
    } else if (!Prims) {
        leafHit(c, fn_10023a50(n));
    } else if (Ops::prim(c, fn_10023a50(n))) {
        leafHit(c, fn_10023a50(n));
    }
    fn_10023630();
    fn_10023630();
}
// no-leaf tree
template <class Ops, bool Prims, void (*Self)(typename Ops::C*, const AABBNoLeafNode*)>
inline void noLeaf(typename Ops::C* c, const AABBNoLeafNode* n) {
    if (!Ops::overlap(c, &n->center, &n->extents)) return;
    if (Ops::contains(c, &n->center, &n->extents)) {
        c->flags |= 4;
        fn_1003921c(c, n);
        return;
    }
    if (fn_10023a70(n) == 0) {
        Self(c, (const AABBNoLeafNode*)fn_10023870(n));
    } else if (!Prims) {
        leafHit(c, fn_10023ab0(n));
    } else if (Ops::prim(c, fn_10023ab0(n))) {
        leafHit(c, fn_10023ab0(n));
    }
    if (fn_100238b0(c)) return;
    if (fn_10023a90(n) == 0) {
        Self(c, (const AABBNoLeafNode*)n->negData);
    } else if (!Prims) {
        leafHit(c, fn_10023ad0(n));
    } else if (Ops::prim(c, fn_10023ad0(n))) {
        leafHit(c, fn_10023ad0(n));
    }
}
// quantized no-leaf tree
template <class Ops, bool Prims, void (*Self)(typename Ops::C*, const AABBQuantizedNoLeafNode*)>
inline void quantizedNoLeaf(typename Ops::C* c, const AABBQuantizedNoLeafNode* n) {
    Point center, extents;
    dequant(c, n, &center, &extents);
    if (!Ops::overlap(c, &center, &extents)) {
        fn_10023630();
        fn_10023630();
        return;
    }
    if (Ops::contains(c, &center, &extents)) {
        c->flags |= 4;
        dumpQuantizedNoLeaf(c, n);
        fn_10023630();
        fn_10023630();
        return;
    }
    if (fn_10023af0(n) == 0) {
        Self(c, (const AABBQuantizedNoLeafNode*)fn_10023a10(n));
    } else if (!Prims) {
        leafHit(c, fn_10023a50(n));
    } else if (Ops::prim(c, fn_10023a50(n))) {
        leafHit(c, fn_10023a50(n));
    }
    if (!fn_100238b0(c)) {
        if (fn_10023b10(n) == 0) {
            Self(c, (const AABBQuantizedNoLeafNode*)fn_10023b30q(n));
        } else if (!Prims) {
            leafHit(c, fn_10023b50(n));
        } else if (Ops::prim(c, fn_10023b50(n))) {
            leafHit(c, fn_10023b50(n));
        }
    }
    fn_10023630();
    fn_10023630();
}

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::opcode::walk
