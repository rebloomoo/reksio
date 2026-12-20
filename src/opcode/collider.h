#pragma once
// the opcode colliders of riwc's sekai.dll and their static instances. the trimesh colliders of the ode part
// call Collide on the statics: sphere 0x1002439c from 0x1001d850, OBB 0x100262a4 from 0x1001c270, ray
// 0x1002a254 from 0x1001bcb0 (unreachable in riwc). no collider slot is ever called through a vtable
// ([S-opcvt]); the vtables are kept with the binary's slots
#include "sekai/num.h"
#include "opcode/base.h"
#include "opcode/ice.h"
#include "opcode/tree.h"

namespace bloomoo::riwc::opcode {
BLOOMOO_NUM_BEGIN

struct Collider;
struct VtCollider {
    Collider* (*sdd)(Collider*, uint32_t);                  // +0x00
    const char* (*validateSettings)(Collider*);             // +0x04
    void (*initQuery)(Collider*);                           // +0x08
};
// flags (+4): 1 first contact, 2 temporal coherence, 4 contact found, 8 temporal hit, 0x10 skip primitive tests
struct Collider {                      // 0x10 (ctor 0x1003a5d0, vtable 0x1003d7e8)
    const VtCollider* vt;              // +0x00
    uint32_t flags;                    // +0x04
    const Model* model;                // +0x08
    const MeshInterface* imesh;        // +0x0c
};
struct VolumeCollider : Collider {     // 0x34 (ctor 0x10039180, vtable 0x1003d7d0)
    Container* touched;                // +0x10 the cache's container during a query
    Point localScale;                  // +0x14 (quantized trees: center coefficients)
    Point extentsCoeff;                // +0x20
    uint32_t nbVolumeBVTests;          // +0x2c
    uint32_t nbVolumePrimTests;        // +0x30
};
struct PlanesCollider : VolumeCollider {  // 0x48 (ctor 0x10021cf0, vtable 0x1003d6d0)
    uint32_t nbPlanes;                 // +0x34
    Plane* planes;                     // +0x38
    VertexPointers vp;                 // +0x3c the triangle under test (the ctor leaves it)
};
struct HybridPlanesCollider : PlanesCollider {  // 0x58 (ctor 0x10022dd7, vtable 0x1003d6dc)
    Container touchedBoxes;            // +0x48
};
struct SphereCollider : VolumeCollider {  // 0x44 (ctor 0x10024336, vtable 0x1003d6f0)
    Point center;                      // +0x34
    fR radius2;                     // +0x40
};
struct HybridSphereCollider : SphereCollider {  // 0x54 (ctor 0x10025496, vtable 0x1003d6fc)
    Container touchedBoxes;            // +0x44
};
struct OBBCollider : VolumeCollider {  // 0x134 (ctor 0x10026130, vtable 0x1003d70c)
    Matrix3x3 AR;                      // +0x34 |rot| + epsilon
    Matrix3x3 RModelToBox;             // +0x58
    Matrix3x3 RBoxToModel;             // +0x7c
    Point TModelToBox;                 // +0xa0
    Point TBoxToModel;                 // +0xac
    Point boxExtents;                  // +0xb8
    Point B0;                          // +0xc4
    Point B1;                          // +0xd0
    fR BBx1, BBy1, BBz1;            // +0xdc
    fR BB_1, BB_2, BB_3, BB_4, BB_5, BB_6, BB_7, BB_8, BB_9;  // +0xe8
    Point leafVerts[3];                // +0x10c
    uint8_t fullBoxBoxTest;            // +0x130
};
struct HybridOBBCollider : OBBCollider {  // 0x144 (ctor 0x10027dd2, vtable 0x1003d71c)
    Container touchedBoxes;            // +0x134
};
struct RayCollider : Collider {        // 0x8c (ctor 0x1002a080, vtable 0x1003d72c)
    Point origin;                      // +0x10
    Point dir;                         // +0x1c
    Point fDir;                        // +0x28
    Point data;                        // +0x34
    Point data2;                       // +0x40
    uint32_t faceID;                   // +0x4c the stabbed face under test: id, distance, u, v
    fR distance;                    // +0x50
    fR u;                           // +0x54
    fR v;                           // +0x58
    Container* stabbedFaces;           // +0x5c (0x1001aae0 points it at the static container 0x10040e00)
    uint32_t nbRayBVTests;             // +0x60
    uint32_t nbRayPrimTests;           // +0x64
    uint32_t nbIntersections;          // +0x68
    Point center;                      // +0x6c
    Point extentsCoeff;                // +0x78
    fR maxDist;                     // +0x84
    uint8_t closestHit;                // +0x88 (0x1002a1b4 reads it as closest hit)
    uint8_t culling;                   // +0x89
};
struct AABBTreeCollider : Collider {   // 0x114 (ctor 0x1002de2f, vtable 0x1003d740)
    Container pairs;                   // +0x10
    const MeshInterface* imesh0;       // +0x20
    const MeshInterface* imesh1;       // +0x24
    uint32_t nbBVBVTests;              // +0x28
    uint32_t nbPrimPrimTests;          // +0x2c
    uint32_t nbBVPrimTests;            // +0x30
    Matrix3x3 AR;                      // +0x34
    Matrix3x3 R0to1;                   // +0x58
    Matrix3x3 R1to0;                   // +0x7c
    Point T0to1;                       // +0xa0
    Point T1to0;                       // +0xac
    Point centerCoeff0;                // +0xb8
    Point extentsCoeff0;               // +0xc4
    Point centerCoeff1;                // +0xd0
    Point extentsCoeff1;               // +0xdc
    Point leafVerts[3];                // +0xe8
    uint32_t leafIndex;                // +0x10c
    uint8_t fullBoxBoxTest;            // +0x110
    uint8_t fullPrimBoxTest;           // +0x111
};
// the sphere / OBB caches the ode trimesh colliders keep per geom (0x2c / 0x58 entries in its array; the
// last dword is ode's geom pointer)
struct SphereCache {
    Container touched;                 // +0x00
    const Model* model;                // +0x10
    Point center;                      // +0x14
    fR fatRadius2;                  // +0x20
    fR fatCoeff;                    // +0x24
};
struct OBBCache {
    Container touched;                 // +0x00
    const Model* model;                // +0x10
    OBB fatBox;                        // +0x14
    fR fatCoeff;                    // +0x50
};
// the volumes the trimesh colliders pass
struct Sphere {                        // center, radius
    Point center;
    fR radius;
};

extern const VtCollider vt_1003d7e8, vt_1003d7d0, vt_1003d6d0, vt_1003d6dc, vt_1003d6f0, vt_1003d6fc,
    vt_1003d70c, vt_1003d71c, vt_1003d72c, vt_1003d740;

// the statics (initterm 0x1003f00c..0x1003f024) and the atexit guard 0x10041134
extern PlanesCollider g_10040db8;
extern SphereCollider g_100410f0;
extern OBBCollider g_10040ea0;
extern RayCollider g_10040e10;
extern AABBTreeCollider g_10040fd8;
extern Container g_10040e00;
extern uint32_t g_10041134;
extern uint32_t g_10041df8;  // the random seed 0x1003c040 sets to 42
// run the static inits in the initterm order, register their partners; run the partners as atexit would
void staticInit();
void staticExit();
void fn_1001a960();
void fn_1001a980();
void fn_1001a9a0();
void fn_1001a9c0();
void fn_1001a9e0();
void fn_1001aa00();
void fn_1001aa20();
void fn_1001aa40();
void fn_1001aa60();
void fn_1001aa80();
void fn_1001aaa0();
void fn_1001aac0();
void fn_1003bfdb();
void fn_1003bfea();
void fn_1003bffb();
void fn_1003c00d();
uint32_t* fn_1003c040(uint32_t* id, uint32_t v);

// collider base
Collider* fn_1003a5d0(Collider* c);
void fn_1003a605(Collider* c);
Collider* fn_1003a620(Collider* c, uint32_t flags);
void fn_10023250(Collider* c);
void fn_10023220(Collider* c);
inline uint32_t fn_100232a0(const Collider* c) { return c->flags & 1; }   // FirstContact
inline uint32_t fn_100232c0(const Collider* c) { return c->flags & 2; }   // TemporalCoherence
inline uint32_t fn_10023340(const Collider* c) { return c->flags & 0x10; }  // SkipPrimitiveTests
inline uint32_t fn_10023760(const Collider* c) { return c->flags & 4; }   // GetContactStatus
inline bool fn_100238b0(const Collider* c) { return (c->flags & 5) == 5; }  // ContactFound
bool fn_10023360(Collider* c, const Model* m);                             // Setup
VolumeCollider* fn_10039180(VolumeCollider* c);
void fn_100391d3(VolumeCollider* c);
const char* fn_1003920f(Collider* c);
void fn_1003921c(VolumeCollider* c, const AABBNoLeafNode* n);             // _Dump
bool fn_10025ae0(Collider* c, SphereCache* cache);                          // the cache's model check

// sphere
SphereCollider* fn_10024336(SphereCollider* c);
void fn_10024375(SphereCollider* c);
int fn_1002439c(SphereCollider* c, SphereCache* cache, const Sphere* s, const Model* m, const Matrix4x4* worldS,
                const Matrix4x4* worldM);
uint32_t fn_10024574(SphereCollider* c, SphereCache* cache, const Sphere* s, const Matrix4x4* worldS,
                     const Matrix4x4* worldM);
void fn_10024ead(SphereCollider* c, const AABBNoLeafNode* n);
bool fn_10025b10(SphereCollider* c, const Point* center, const Point* extents);
bool fn_10025d00(SphereCollider* c, const Point* center, const Point* extents);
bool fn_10023be0(SphereCollider* c, const Point* v0, const Point* v1, const Point* v2);
X fn_100258a0(const Point* p);
void fn_10024838(SphereCollider* c, const AABBCollisionNode* n);
void fn_1002492b(SphereCollider* c, const AABBCollisionNode* n);
void fn_100249e8(SphereCollider* c, const AABBQuantizedNode* n);
void fn_10024bb8(SphereCollider* c, const AABBQuantizedNode* n);
void fn_10024d59(SphereCollider* c, const AABBNoLeafNode* n);
void fn_10024f9e(SphereCollider* c, const AABBQuantizedNoLeafNode* n);
void fn_100251d1(SphereCollider* c, const AABBQuantizedNoLeafNode* n);
void fn_1003931e(VolumeCollider* c, const AABBCollisionNode* n);
void fn_1003937d(VolumeCollider* c, const AABBQuantizedNode* n);
void fn_1003929d(VolumeCollider* c, const AABBQuantizedNoLeafNode* n);

// obb
OBBCollider* fn_10026130(OBBCollider* c);
void fn_100261d7(OBBCollider* c);
int fn_100262a4(OBBCollider* c, OBBCache* cache, const OBB* box, const Model* m, const Matrix4x4* worldB,
                const Matrix4x4* worldM);
uint32_t fn_1002647c(OBBCollider* c, OBBCache* cache, const OBB* box, const Matrix4x4* worldB,
                     const Matrix4x4* worldM);
void fn_100275d9(OBBCollider* c, const AABBNoLeafNode* n);
bool fn_10028c40(OBBCollider* c);
bool fn_10029850(OBBCollider* c, const Point* center, const Point* extents);
bool fn_10029e10(OBBCollider* c, const Point* center, const Point* extents);

// ray / tree-tree statics
RayCollider* fn_1002a080(RayCollider* c);
void fn_1002a140(RayCollider* c);
AABBTreeCollider* fn_1002de2f(AABBTreeCollider* c);
void fn_1002df2c(AABBTreeCollider* c);
PlanesCollider* fn_10021cf0(PlanesCollider* c);
void fn_10021d23(PlanesCollider* c);

#if OPCODE_PTR32
static_assert(sizeof(VolumeCollider) == 0x34 && sizeof(PlanesCollider) == 0x48);
static_assert(sizeof(HybridPlanesCollider) == 0x58);
static_assert(sizeof(SphereCollider) == 0x44 && sizeof(HybridSphereCollider) == 0x54);
static_assert(sizeof(OBBCollider) == 0x134 && sizeof(HybridOBBCollider) == 0x144);
static_assert(sizeof(RayCollider) == 0x8c && sizeof(AABBTreeCollider) == 0x114);
static_assert(offsetof(OBBCollider, leafVerts) == 0x10c && offsetof(AABBTreeCollider, leafVerts) == 0xe8);
static_assert(sizeof(SphereCache) == 0x28 && sizeof(OBBCache) == 0x54);
#endif

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::opcode
