// the sphere collider's walkers other than 0x10024ead, and the shared dumps. unreachable in riwc ([S-opcvar]):
// the model is no-leaf and not quantized and 0x1001aae0 sets skip primitive tests on the sphere static, so
// 0x1002439c only ever calls 0x10024ead; each walker below is called only from its own branch of 0x1002439c
// and from itself (and from the hybrid collide 0x100254e7, which has no reference)
#include "sekai/num.h"
#include "opcode/walk.h"

namespace bloomoo::riwc::opcode {
BLOOMOO_NUM_BEGIN

namespace {
struct SphereOps {
    using C = SphereCollider;
    static bool overlap(C* c, const Point* p, const Point* e) { return fn_10025b10(c, p, e); }
    static bool contains(C* c, const Point* p, const Point* e) { return fn_10025d00(c, p, e); }
    static bool prim(C* c, uint32_t i) {
        VertexPointers vp;
        fn_100214b0(c->imesh, &vp, i);
        return fn_10023be0(c, vp.v[0], vp.v[1], vp.v[2]);
    }
};
}  // namespace

// 0x1003931e dump of a collision tree node. unreachable in riwc: called by the collision-tree walkers only
void fn_1003931e(VolumeCollider* c, const AABBCollisionNode* n) { walk::dumpCollision(c, n); }
// 0x1003937d dump of a quantized node. unreachable in riwc: called by the quantized walkers only
void fn_1003937d(VolumeCollider* c, const AABBQuantizedNode* n) { walk::dumpQuantized(c, n); }
// 0x1003929d dump of a quantized no-leaf node. unreachable in riwc: called by the quantized no-leaf walkers only
void fn_1003929d(VolumeCollider* c, const AABBQuantizedNoLeafNode* n) { walk::dumpQuantizedNoLeaf(c, n); }

// 0x10024838 collision tree, primitive tests
void fn_10024838(SphereCollider* c, const AABBCollisionNode* n) { walk::collision<SphereOps, true, fn_10024838>(c, n); }
// 0x1002492b collision tree, no primitive tests
void fn_1002492b(SphereCollider* c, const AABBCollisionNode* n) { walk::collision<SphereOps, false, fn_1002492b>(c, n); }
// 0x100249e8 quantized tree, primitive tests
void fn_100249e8(SphereCollider* c, const AABBQuantizedNode* n) { walk::quantized<SphereOps, true, fn_100249e8>(c, n); }
// 0x10024bb8 quantized tree, no primitive tests
void fn_10024bb8(SphereCollider* c, const AABBQuantizedNode* n) { walk::quantized<SphereOps, false, fn_10024bb8>(c, n); }
// 0x10024d59 no-leaf tree, primitive tests
void fn_10024d59(SphereCollider* c, const AABBNoLeafNode* n) { walk::noLeaf<SphereOps, true, fn_10024d59>(c, n); }
// 0x10024f9e quantized no-leaf tree, primitive tests
void fn_10024f9e(SphereCollider* c, const AABBQuantizedNoLeafNode* n) {
    walk::quantizedNoLeaf<SphereOps, true, fn_10024f9e>(c, n);
}
// 0x100251d1 quantized no-leaf tree, no primitive tests
void fn_100251d1(SphereCollider* c, const AABBQuantizedNoLeafNode* n) {
    walk::quantizedNoLeaf<SphereOps, false, fn_100251d1>(c, n);
}

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::opcode
