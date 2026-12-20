// the collider vtables not defined beside their class, with their slots, and the hybrid colliders' ctors and
// dtors. every slot here is unreachable in riwc: no virtual call in reached code has a collider receiver
// ([S-opcvt]); the hybrid colliders have no reference to their ctors ([S1] in the reach table)
#include "sekai/num.h"
#include "opcode/collider.h"

namespace bloomoo::riwc::opcode {
BLOOMOO_NUM_BEGIN

// ---- planes (0x1003d6d0) ----
// 0x10023270 scalar deleting dtor. unreachable in riwc: slot 0 of vtable 0x1003d6d0
static Collider* fn_10023270(Collider* c, uint32_t flags) {
    fn_10021d23((PlanesCollider*)c);
    if (flags & 1) opDelete(c);
    return c;
}
// 0x10021d7f ValidateSettings. unreachable in riwc: slot 1 of vtables 0x1003d6d0 and 0x1003d6dc
const char* fn_10021d7f(Collider* c) {
    if (fn_100232c0(c) != 0 && fn_100232a0(c) == 0) return "Temporal coherence only works with First contact mode!";
    return fn_1003920f(c);
}
const VtCollider vt_1003d6d0 = {fn_10023270, fn_10021d7f, fn_10023220};

// ---- hybrid planes (0x1003d6dc) ----
// 0x10022dd7 ctor. unreachable in riwc: no reference
HybridPlanesCollider* fn_10022dd7(HybridPlanesCollider* c) {
    fn_10021cf0(c);
    fn_10032610(&c->touchedBoxes);
    c->vt = &vt_1003d6dc;
    return c;
}
// 0x10022e01 dtor (Ghidra's library name for it is a false match). unreachable in riwc: called by 0x10023b70 only
void fn_10022e01(HybridPlanesCollider* c) {
    c->vt = &vt_1003d6dc;
    fn_10032732(&c->touchedBoxes);
    fn_10021d23(c);
}
// 0x10023b70 scalar deleting dtor. unreachable in riwc: slot 0 of vtable 0x1003d6dc
static Collider* fn_10023b70(Collider* c, uint32_t flags) {
    fn_10022e01((HybridPlanesCollider*)c);
    if (flags & 1) opDelete(c);
    return c;
}
const VtCollider vt_1003d6dc = {fn_10023b70, fn_10021d7f, fn_10023220};

// ---- hybrid sphere (0x1003d6fc) ----
// 0x10025496 ctor. unreachable in riwc: no reference
HybridSphereCollider* fn_10025496(HybridSphereCollider* c) {
    fn_10024336(c);
    fn_10032610(&c->touchedBoxes);
    c->vt = &vt_1003d6fc;
    return c;
}
// 0x100254c0 dtor (false library name in Ghidra). unreachable in riwc: called by 0x10026100 only
void fn_100254c0(HybridSphereCollider* c) {
    c->vt = &vt_1003d6fc;
    fn_10032732(&c->touchedBoxes);
    fn_10024375(c);
}
// 0x10026100 scalar deleting dtor. unreachable in riwc: slot 0 of vtable 0x1003d6fc
static Collider* fn_10026100(Collider* c, uint32_t flags) {
    fn_100254c0((HybridSphereCollider*)c);
    if (flags & 1) opDelete(c);
    return c;
}
const VtCollider vt_1003d6fc = {fn_10026100, fn_1003920f, fn_10023220};

// ---- hybrid OBB (0x1003d71c) ----
const char* fn_10026272(Collider* c);
// 0x10027dd2 ctor. unreachable in riwc: no reference
HybridOBBCollider* fn_10027dd2(HybridOBBCollider* c) {
    fn_10026130(c);
    fn_10032610(&c->touchedBoxes);
    c->vt = &vt_1003d71c;
    return c;
}
// 0x10027dff dtor. unreachable in riwc: called by 0x1002a050 only
void fn_10027dff(HybridOBBCollider* c) {
    c->vt = &vt_1003d71c;
    fn_10032732(&c->touchedBoxes);
    fn_100261d7(c);
}
// 0x1002a050 scalar deleting dtor. unreachable in riwc: slot 0 of vtable 0x1003d71c
static Collider* fn_1002a050(Collider* c, uint32_t flags) {
    fn_10027dff((HybridOBBCollider*)c);
    if (flags & 1) opDelete(c);
    return c;
}
const VtCollider vt_1003d71c = {fn_1002a050, fn_10026272, fn_10023220};

// ---- ray (0x1003d72c) ----
// 0x1002be60 scalar deleting dtor. unreachable in riwc: slot 0 of vtable 0x1003d72c
static Collider* fn_1002be60(Collider* c, uint32_t flags) {
    fn_1002a140((RayCollider*)c);
    if (flags & 1) opDelete(c);
    return c;
}
// 0x1002a1b4 ValidateSettings. unreachable in riwc: slot 1 of vtable 0x1003d72c. the max distance test is
// fcomp against 0.0 with a nan failing
const char* fn_1002a1b4(Collider* cc) {
    RayCollider* c = (RayCollider*)cc;
    if (!(0.0f <= c->maxDist)) return "Higher distance bound must be positive!";
    if (fn_100232c0(c) != 0 && fn_100232a0(c) == 0) return "Temporal coherence only works with First contact mode!";
    if (c->closestHit != 0 && fn_100232a0(c) != 0) return "Closest hit doesn't work with First contact mode!";
    if (fn_100232c0(c) != 0 && c->closestHit != 0) return "Temporal coherence can't guarantee to report closest hit!";
    if (fn_10023340(c) != 0) return "SkipPrimitiveTests not possible for RayCollider ! (not implemented)";
    return nullptr;
}
const VtCollider vt_1003d72c = {fn_1002be60, fn_1002a1b4, fn_10023250};

// ---- tree-tree (0x1003d740) ----
// 0x100305a0 scalar deleting dtor. unreachable in riwc: slot 0 of vtable 0x1003d740
static Collider* fn_100305a0(Collider* c, uint32_t flags) {
    fn_1002df2c((AABBTreeCollider*)c);
    if (flags & 1) opDelete(c);
    return c;
}
// 0x1002dfe0 ValidateSettings. unreachable in riwc: slot 1 of vtable 0x1003d740
const char* fn_1002dfe0(Collider* c) {
    if (fn_100232c0(c) != 0 && fn_100232a0(c) == 0) return "Temporal coherence only works with First contact mode!";
    return nullptr;
}
const VtCollider vt_1003d740 = {fn_100305a0, fn_1002dfe0, fn_10023250};

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::opcode
