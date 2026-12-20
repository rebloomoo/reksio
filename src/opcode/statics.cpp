// the opcode statics of riwc's sekai.dll: the six collider/container objects the initterm table 0x1003f00c..
// 0x1003f020 builds, the random id 0x1003bfdb (0x1003f024), and the ray / tree-tree / planes collider ctors and
// dtors those statics run. the atexit partners set a bit of 0x10041134 and run the dtor once
#include "sekai/num.h"
#include "opcode/collider.h"

#include <vector>

namespace bloomoo::riwc::opcode {
BLOOMOO_NUM_BEGIN

PlanesCollider g_10040db8;
SphereCollider g_100410f0;
OBBCollider g_10040ea0;
RayCollider g_10040e10;
AABBTreeCollider g_10040fd8;
Container g_10040e00;
uint32_t g_10041134 = 0;
uint32_t g_10041df8 = 0;

namespace {
// atexit 0x1003c5bc: the registered functions, run last first
std::vector<void (*)()>& exitList() {
    static std::vector<void (*)()> l;
    return l;
}
void atexitAdd(void (*f)()) { exitList().push_back(f); }
}  // namespace

// ---- planes collider ctor / dtor (the static 0x10040db8) ----
// 0x10021cf0 ctor
PlanesCollider* fn_10021cf0(PlanesCollider* c) {
    fn_10039180(c);
    c->nbPlanes = 0;
    c->planes = nullptr;
    c->vt = &vt_1003d6d0;
    return c;
}
// 0x10021d23 dtor: the planes array through the 0x10 byte vector deleting dtor 0x10038fc0
void fn_10021d23(PlanesCollider* c) {
    c->vt = &vt_1003d6d0;
    if (c->planes != nullptr) {
        if (c->planes != nullptr) fn_10038fc0(c->planes, 3);
        c->planes = nullptr;
    }
    fn_100391d3(c);
}

// ---- ray collider ctor / dtor (the static 0x10040e10) ----
// 0x1002a080 ctor: max distance FLT_MAX, closest hit off, culling on
RayCollider* fn_1002a080(RayCollider* c) {
    fn_1003a5d0(c);
    c->stabbedFaces = nullptr;
    c->nbRayBVTests = 0;
    c->nbRayPrimTests = 0;
    c->nbIntersections = 0;
    c->maxDist = 3.40282347e+38f;  // 0x7f7fffff
    c->closestHit = 0;
    c->culling = 1;
    c->vt = &vt_1003d72c;
    return c;
}
// 0x1002a140 dtor
void fn_1002a140(RayCollider* c) {
    c->vt = &vt_1003d72c;
    for (int i = 0; i < 8; i++) fn_10023630();
    fn_1003a605(c);
}

// ---- tree-tree collider ctor / dtor (the static 0x10040fd8) ----
// 0x1002de2f ctor: the pairs container, full box-box and full primitive-box tests on
AABBTreeCollider* fn_1002de2f(AABBTreeCollider* c) {
    fn_1003a5d0(c);
    fn_10032610(&c->pairs);
    c->imesh0 = nullptr;
    c->imesh1 = nullptr;
    c->nbBVBVTests = 0;
    c->nbPrimPrimTests = 0;
    c->nbBVPrimTests = 0;
    c->fullBoxBoxTest = 1;
    c->fullPrimBoxTest = 1;
    c->vt = &vt_1003d740;
    return c;
}
// 0x1002df2c dtor
void fn_1002df2c(AABBTreeCollider* c) {
    c->vt = &vt_1003d740;
    for (int i = 0; i < 3; i++) fn_10023630();  // the leaf vertices (0x1001a730)
    for (int i = 0; i < 9; i++) fn_10023630();
    fn_10032732(&c->pairs);
    fn_1003a605(c);
}

// ---- the initterm entries and their atexit partners ----
// 0x1001a960 / 0x1001a980 planes collider
void fn_1001a960() {
    fn_10021cf0(&g_10040db8);
    atexitAdd(fn_1001a980);
}
void fn_1001a980() {
    if ((g_10041134 & 1) == 0) {
        g_10041134 |= 1;
        fn_10021d23(&g_10040db8);
    }
}
// 0x1001a9a0 / 0x1001a9c0 sphere collider
void fn_1001a9a0() {
    fn_10024336(&g_100410f0);
    atexitAdd(fn_1001a9c0);
}
void fn_1001a9c0() {
    if ((g_10041134 & 2) == 0) {
        g_10041134 |= 2;
        fn_10024375(&g_100410f0);
    }
}
// 0x1001a9e0 / 0x1001aa00 OBB collider
void fn_1001a9e0() {
    fn_10026130(&g_10040ea0);
    atexitAdd(fn_1001aa00);
}
void fn_1001aa00() {
    if ((g_10041134 & 4) == 0) {
        g_10041134 |= 4;
        fn_100261d7(&g_10040ea0);
    }
}
// 0x1001aa20 / 0x1001aa40 ray collider
void fn_1001aa20() {
    fn_1002a080(&g_10040e10);
    atexitAdd(fn_1001aa40);
}
void fn_1001aa40() {
    if ((g_10041134 & 8) == 0) {
        g_10041134 |= 8;
        fn_1002a140(&g_10040e10);
    }
}
// 0x1001aa60 / 0x1001aa80 tree-tree collider
void fn_1001aa60() {
    fn_1002de2f(&g_10040fd8);
    atexitAdd(fn_1001aa80);
}
void fn_1001aa80() {
    if ((g_10041134 & 0x10) == 0) {
        g_10041134 |= 0x10;
        fn_1002df2c(&g_10040fd8);
    }
}
// 0x1001aaa0 / 0x1001aac0 the container the ray collider's stabbed faces point at
void fn_1001aaa0() {
    fn_10032610(&g_10040e00);
    atexitAdd(fn_1001aac0);
}
void fn_1001aac0() {
    if ((g_10041134 & 0x20) == 0) {
        g_10041134 |= 0x20;
        fn_10032732(&g_10040e00);
    }
}
// 0x1003c040 the id's ctor (Ghidra's library name for it is a false match): the dword set
uint32_t* fn_1003c040(uint32_t* id, uint32_t v) {
    *id = v;
    return id;
}
// 0x1003bfea the random seed 0x10041df8 = 42
void fn_1003bfea() { fn_1003c040(&g_10041df8, 0x2a); }
// 0x1003c00d its atexit partner (an empty dtor)
void fn_1003c00d() { fn_10023630(); }
// 0x1003bffb registers it
void fn_1003bffb() { atexitAdd(fn_1003c00d); }
// 0x1003bfdb the initterm entry
void fn_1003bfdb() {
    fn_1003bfea();
    fn_1003bffb();
}

void staticInit() {
    fn_1001a960();
    fn_1001a9a0();
    fn_1001a9e0();
    fn_1001aa20();
    fn_1001aa60();
    fn_1001aaa0();
    fn_1003bfdb();
}
void staticExit() {
    auto& l = exitList();
    while (!l.empty()) {
        void (*f)() = l.back();
        l.pop_back();
        f();
    }
}

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::opcode
