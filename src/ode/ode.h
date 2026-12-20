#pragma once
// the ode part of riwc's Sekai.dll (statically linked ode, double precision), ported from the rea
// ghidra decompile and listings of RiWC-Patched/Sekai.dll. names are the binary's addresses; the
// structs keep the binary's field order, and the offset comments are the binary's (32 bit) ones.
// every assert of the dll calls fn_1001ac70, a single ret: the checks are kept, they do nothing.
#include "sekai/num.h"
#include <cstddef>
#include <cstdint>

namespace bloomoo::riwc::ode {
BLOOMOO_NUM_BEGIN

// 0x1001ac70: the assert/debug/message target, a single `ret`
inline void fn_1001ac70() {}

struct S_world40;
struct S_body250;
struct S_joint38;
struct S_geom68;
struct S_space80;
struct S_jgroup14;

// S_mass (0x88): mass +0, c[4] +8, I[12] +0x28
struct S_mass88 {
    dR mass;   // +0
    dR c[4];   // +8
    dR I[12];  // +0x28
};

// a node of a body's joint list (0xc): +0 joint, +4 the other body, +8 next
struct S_jnode0c {
    S_joint38* joint;
    S_body250* body;
    S_jnode0c* next;
};

// the header of bodies and joints: +0 world, +4 next, +8 tome, +0xc userdata, +0x10 tag
struct S_objhdr14 {
    S_world40* world;
    S_objhdr14* next;
    S_objhdr14** tome;
    void* userdata;
    int tag;
};

// body flags (+0x18): 1 finite rotation, 2 finite rotation axis, 4 disabled, 8 no gravity
enum : uint32_t { kBodyFiniteRot = 1, kBodyFiniteRotAxis = 2, kBodyDisabled = 4, kBodyNoGravity = 8 };

// the body, 0x250 bytes in the dll
struct S_body250 : S_objhdr14 {
    S_jnode0c* firstjoint;  // +0x14
    uint32_t flags;         // +0x18
    S_geom68* geom;         // +0x1c
    S_mass88 mass;          // +0x20
    dR invI[12];        // +0xa8
    dR invMass;         // +0x108
    dR pos[4];          // +0x110
    dR q[4];            // +0x130
    dR R[12];           // +0x150
    dR lvel[4];         // +0x1b0
    dR avel[4];         // +0x1d0
    dR facc[4];         // +0x1f0
    dR tacc[4];         // +0x210
    dR finiteRotAxis[4];  // +0x230
};

// the world, 0x40 bytes
struct S_world40 {
    S_body250* firstbody;   // +0
    S_joint38* firstjoint;  // +4
    int nb;                 // +8
    int nj;                 // +0xc
    dR gravity[4];      // +0x10
    dR erp;             // +0x30
    dR cfm;             // +0x38
};

// joint feedback: f1 +0, t1 +0x20, f2 +0x40, t2 +0x60
struct S_feedback80 {
    dR f1[4], t1[4], f2[4], t2[4];
};

// getInfo1's answer
struct S_info1 {
    int m, nub;
};

// getInfo2's block: fps +0, erp +8, J1l +0x10, J1a +0x14, J2l +0x18, J2a +0x1c, rowskip +0x20,
// c +0x24, cfm +0x28, lo +0x2c, hi +0x30, findex +0x34
struct S_info2 {
    dR fps, erp;
    dR *J1l, *J1a, *J2l, *J2a;
    int rowskip;
    dR *c, *cfm, *lo, *hi;
    int* findex;
};

// a joint type's record (0x1003f6c0 + 0x18*k): {size, init, getInfo1, getInfo2, typenum, 0}.
// size here is the port struct's size; binSize is the dll's
struct S_jointvt {
    int size;
    void (*init)(S_joint38*);
    void (*getInfo1)(S_joint38*, S_info1*);
    void (*getInfo2)(S_joint38*, S_info2*);
    int typenum;
    int binSize;
};

// joint flags (+0x18): 1 in a group, 2 reverse
enum : uint32_t { kJointInGroup = 1, kJointReverse = 2, kJointAMotorEuler = 4 };

// the joint base, 0x38 bytes
struct S_joint38 : S_objhdr14 {
    const S_jointvt* vtable;  // +0x14
    uint32_t flags;           // +0x18
    S_jnode0c node[2];        // +0x1c, +0x28
    S_feedback80* feedback;   // +0x34
};

// the limit/motor block, 0x58 bytes
struct S_limot58 {
    dR vel;          // +0
    dR fmax;         // +8
    dR lostop;       // +0x10
    dR histop;       // +0x18
    dR fudgeFactor;  // +0x20
    dR normalCfm;    // +0x28
    dR stopErp;      // +0x30
    dR stopCfm;      // +0x38
    dR bounce;       // +0x40
    int limit;           // +0x48
    dR limitErr;     // +0x50
};

// ball (0x78)
struct S_ball78 : S_joint38 {
    dR anchor1[4];  // +0x38
    dR anchor2[4];  // +0x58
};

// hinge (0x130)
struct S_hinge130 : S_joint38 {
    dR anchor1[4];  // +0x38
    dR anchor2[4];  // +0x58
    dR axis1[4];    // +0x78
    dR axis2[4];    // +0x98
    dR qrel[4];     // +0xb8
    S_limot58 limot;    // +0xd8
};

// slider (0xf0)
struct S_slider0f0 : S_joint38 {
    dR axis1[4];   // +0x38
    dR qrel[4];    // +0x58
    dR offset[4];  // +0x78
    S_limot58 limot;   // +0x98
};

// the contact's surface (0x58)
struct S_surf58 {
    int mode;           // +0
    dR mu;          // +8
    dR mu2;         // +0x10
    dR bounce;      // +0x18
    dR bounceVel;   // +0x20
    dR softErp;     // +0x28
    dR softCfm;     // +0x30
    dR motion1;     // +0x38
    dR motion2;     // +0x40
    dR slip1;       // +0x48
    dR slip2;       // +0x50
};

// a contact point (0x50): pos +0, normal +0x20, depth +0x40, g1 +0x48, g2 +0x4c
struct S_cgeom50 {
    dR pos[4];
    dR normal[4];
    dR depth;
    S_geom68* g1;
    S_geom68* g2;
};

// the contact (0xc8): surface +0, geom +0x58, fdir1 +0xa8
struct S_contactC8 {
    S_surf58 surface;
    S_cgeom50 geom;
    dR fdir1[4];
};

// contact joint (0x108)
struct S_jcontact108 : S_joint38 {
    int theM;               // +0x38
    S_contactC8 contact;    // +0x40
};

// hinge2 (0x1c8)
struct S_hinge2_1c8 : S_joint38 {
    dR anchor1[4];  // +0x38
    dR anchor2[4];  // +0x58
    dR axis1[4];    // +0x78
    dR axis2[4];    // +0x98
    dR c0;          // +0xb8
    dR s0;          // +0xc0
    dR v1[4];       // +0xc8
    dR v2[4];       // +0xe8
    S_limot58 limot1;   // +0x108
    S_limot58 limot2;   // +0x160
    dR suspErp;     // +0x1b8
    dR suspCfm;     // +0x1c0
};

// universal (0x1a8)
struct S_universal1a8 : S_joint38 {
    dR anchor1[4];  // +0x38
    dR anchor2[4];  // +0x58
    dR axis1[4];    // +0x78
    dR axis2[4];    // +0x98
    dR qrel1[4];    // +0xb8
    dR qrel2[4];    // +0xd8
    S_limot58 limot1;   // +0xf8
    S_limot58 limot2;   // +0x150
};

// amotor (0x210)
struct S_amotor210 : S_joint38 {
    int num;              // +0x38
    int mode;             // +0x3c
    int rel[3];           // +0x40
    dR axis[3][4];    // +0x50
    S_limot58 limot[3];   // +0xb0
    dR angle[3];      // +0x1b8
    dR reference1[4]; // +0x1d0
    dR reference2[4]; // +0x1f0
};

// fixed (0x58)
struct S_fixed58 : S_joint38 {
    dR offset[4];  // +0x38
};

// the joint group's bump allocator: {first arena, last arena, current arena, current offset}
struct S_obstack10 {
    uint8_t* first;
    uint8_t* last;
    uint8_t* currentArena;
    int currentOfs;
};

// the joint group (0x14): +0 num, +4 the obstack
struct S_jgroup14 {
    int num;
    S_obstack10 stack;
};

// ------------------------------------------------------------------------------------------------
// collision

// geom flags (+0xc): 1 dirty, 2 aabb bad, 4 placeable, 8 enabled; the ray's 0x10000/0x20000
enum : uint32_t { kGeomDirty = 1, kGeomAabbBad = 2, kGeomPlaceable = 4, kGeomEnabled = 8 };

using NearCallback = void (*)(void* data, S_geom68* o1, S_geom68* o2);
using Collider = int (*)(S_geom68* o1, S_geom68* o2, int flags, S_cgeom50* contact, int skip);

// the geom and space vtable: dtor, computeAABB, aabbTest, then the space's getGeom, add, remove,
// dirty, cleanGeoms, collide, collide2
struct S_geomvt {
    S_geom68* (*dtor)(S_geom68*, uint8_t);         // +0
    void (*computeAABB)(S_geom68*);                // +4
    int (*aabbTest)(S_geom68*, S_geom68*, dR*);  // +8
    S_geom68* (*getGeom)(S_geom68*, int);          // +0xc
    void (*add)(S_geom68*, S_geom68*);             // +0x10
    void (*remove)(S_geom68*, S_geom68*);          // +0x14
    void (*dirty)(S_geom68*, S_geom68*);           // +0x18
    void (*cleanGeoms)(S_geom68*);                 // +0x1c
    void (*collide)(S_geom68*, void*, NearCallback);  // +0x20
    void (*collide2)(S_geom68*, void*, S_geom68*, NearCallback);  // +0x24
};

// the geom base, 0x68 bytes
struct S_geom68 {
    const S_geomvt* vtable;  // +0
    int pad4;                // +4
    int type;                // +8
    uint32_t gflags;         // +0xc
    void* data;              // +0x10
    S_body250* body;         // +0x14
    S_geom68* bodyNext;      // +0x18
    dR* pos;             // +0x1c
    dR* R;               // +0x20
    S_geom68* next;          // +0x24
    S_geom68** tome;         // +0x28
    S_space80* parentSpace;  // +0x2c
    dR aabb[6];          // +0x30
    uint32_t categoryBits;   // +0x60
    uint32_t collideBits;    // +0x64
};

struct S_sphere70 : S_geom68 {
    dR radius;  // +0x68
};
struct S_box88 : S_geom68 {
    dR side[4];  // +0x68
};
struct S_ccyl78 : S_geom68 {
    dR radius;  // +0x68
    dR lz;      // +0x70
};
struct S_plane88 : S_geom68 {
    dR p[4];  // +0x68
};
// the ray: the dll has no vtable and no create function for it, only its colliders and accessors
struct S_ray70 : S_geom68 {
    dR length;  // +0x68
};
// the geom transform: the same, colliders only
struct S_gtrans : S_geom68 {
    S_geom68* obj;      // +0x68
    int cleanup;        // +0x6c
    int infomode;       // +0x70
    dR finalPos[4];
    dR finalR[12];
};

// a grow-on-demand array of the trimesh colliders, 0xc: {size, capacity, data}
struct S_tarray0c {
    int size;
    int capacity;
    void* data;
};

// the trimesh data (0x30): an OPCODE Model (+0), its MeshInterface (+0x14), the float vertex copy
// (+0x2c); the two OPCODE objects live behind the seam (opcode_seam.h)
struct S_tridata30 {
    void* model;
    void* meshInterface;
    fR* vertices;
};

// the trimesh (0x90): +0x68 callback, +0x6c array callback, +0x70 ray callback, +0x74 data,
// +0x78 and +0x84 the two caches
struct S_trimesh90 : S_geom68 {
    void* callback;       // +0x68
    void* arrayCallback;  // +0x6c
    void* rayCallback;    // +0x70
    S_tridata30* triData; // +0x74
    S_tarray0c cacheA;    // +0x78 (elements 0x2c)
    S_tarray0c cacheB;    // +0x84 (elements 0x58)
};

// a space (0x80): +0x68 count, +0x6c first, +0x70 cleanup, +0x74 current index, +0x78 current geom,
// +0x7c lock count
struct S_space80 : S_geom68 {
    int count;
    S_geom68* first;
    int cleanup;
    int currentIndex;
    S_geom68* currentGeom;
    int lockCount;
};

// the hash space (0x88): +0x80 global min level, +0x84 global max level
struct S_hashspace88 : S_space80 {
    int globalMinlevel;
    int globalMaxlevel;
};

// ------------------------------------------------------------------------------------------------
// allocation (fn_1001b980 malloc, fn_1001b9b0 realloc, fn_1001b9f0 free, each with a hook)
using AllocHook = void* (*)(size_t);
using ReallocHook = void* (*)(void*, size_t, size_t);
using FreeHook = void (*)(void*, size_t);
extern AllocHook g_allocHook;      // DAT_10041144
extern ReallocHook g_reallocHook;  // DAT_10041148
extern FreeHook g_freeHook;        // DAT_1004114c
void* fn_1001b980(size_t size);
void* fn_1001b9b0(void* p, size_t oldsize, size_t newsize);
void fn_1001b9f0(void* p, size_t size);

// matrix.cpp
void fn_1001ac80(dR* a, int n);                    // set zero
void fn_1001acc0(dR* a, int n, dR value);      // set value
int fn_1001ad10(dR* A, int n);                     // cholesky factor
void fn_1001ae60(dR* L, dR* b, int n);         // cholesky solve
int fn_1001afe0(const dR* A, dR* Ainv, int n);  // invert pd matrix
int fn_1001b170(const dR* A, int n);               // is positive definite
void fn_1001b1f0(const dR* L, const dR* d, dR* b, int n, int nskip);  // solve LDLT
void fn_1001b2a0(dR* L, dR* d, const dR* a, int n, int nskip);        // LDLT add tl
void fn_1001b580(dR** A, const int* p, dR* L, dR* d, int n1, int n2, int r, int nskip);  // LDLT remove
void fn_1001b830(dR* A, int n, int nskip, int r);                             // remove row col

// odemath.cpp
void fn_1000e000(dR* v);                       // normalize3
void fn_1000e210(dR* q);                       // normalize4
void fn_1000e2d0(const dR* n, dR* p, dR* q);  // plane space

// rotation.cpp
void fn_10018e10(dR* R);  // set identity
void fn_10018e90(dR* R, dR ax, dR ay, dR az, dR angle);
void fn_10018f90(dR* R, dR ax, dR ay, dR az, dR bx, dR by, dR bz);
void fn_10019120(dR* q, dR ax, dR ay, dR az, dR angle);
void fn_100191d0(dR* qa, const dR* qb, const dR* qc);
void fn_10019290(dR* qa, const dR* qb, const dR* qc);
void fn_10019350(dR* qa, const dR* qb, const dR* qc);
void fn_10019410(dR* qa, const dR* qb, const dR* qc);
void fn_100194d0(const dR* q, dR* R);
void fn_100195c0(const dR* R, dR* q);
void fn_10019760(const dR* w, const dR* q, dR* dq);

// mass.cpp
int fn_100188c0(const S_mass88* m);
void fn_10018760(S_mass88* m);
void fn_100187b0(S_mass88* m, dR themass, dR cgx, dR cgy, dR cgz, dR I11, dR I22,
                 dR I33, dR I12, dR I13, dR I23);
void fn_10018b10(S_mass88* m, dR density, dR radius);
void fn_10018ba0(S_mass88* m, dR density, int direction, dR a, dR b);
void fn_10018cc0(S_mass88* m, dR total_mass, int direction, dR a, dR b);
void fn_10018d50(S_mass88* m, dR density, dR lx, dR ly, dR lz);

// ode.cpp: bodies
S_body250* fn_1000cab0(S_world40* w);
void fn_1000cc30(S_body250* b);
void fn_1000cce0(S_joint38* j);
void fn_1000cd40(S_body250* b, void* data);
void fn_1000cd80(S_body250* b, dR x, dR y, dR z);
void fn_1000ce00(S_body250* b, const dR* R);
void fn_1000ced0(S_body250* b, const dR* q);
void fn_1000cf80(S_body250* b, dR x, dR y, dR z);
void fn_1000cfe0(S_body250* b, dR x, dR y, dR z);
dR* fn_1000d040(S_body250* b);
dR* fn_1000d070(S_body250* b);
dR* fn_1000d0a0(S_body250* b);
void fn_1000d0d0(S_body250* b, const S_mass88* mass);
void fn_1000d160(S_body250* b, dR fx, dR fy, dR fz);
void fn_1000d1c0(S_body250* b, dR fx, dR fy, dR fz);
void fn_1000d220(S_body250* b, dR fx, dR fy, dR fz, dR px, dR py, dR pz);
void fn_1000d330(S_body250* b, dR x, dR y, dR z);
void fn_1000d390(S_body250* b, dR x, dR y, dR z);
void fn_1000d3f0(S_body250* b);
void fn_1000d420(S_body250* b);
// ode.cpp: joints
S_joint38* fn_1000d450(S_world40* w, S_jgroup14* group);
S_joint38* fn_1000d560(S_world40* w, S_jgroup14* group, const S_contactC8* c);
S_joint38* fn_1000d690(S_world40* w, S_jgroup14* group);
void fn_1000d7a0(S_joint38* j);
S_jgroup14* fn_1000d810();
void fn_1000d840(S_jgroup14* g);
void fn_1000d890(S_jgroup14* g);
void fn_1000d970(S_joint38* j, S_body250* b1, S_body250* b2);
void fn_1000da90(S_joint38* j, S_feedback80* f);
S_feedback80* fn_1000dad0(S_joint38* j);
int fn_1000db00(S_body250* b1, S_body250* b2);
// ode.cpp: the world
S_world40* fn_1000db50();
void fn_1000dba0(S_world40* w);
void fn_1000dc40(S_world40* w, dR x, dR y, dR z);
void fn_1000dc90(S_world40* w, dR erp);
void fn_1000dce0(S_world40* w, dR cfm);
void fn_1000dd30(S_world40* w, dR stepsize);

// the obstack (0x1001e530..0x1001e690)
void fn_1001e530(S_obstack10* o);
void fn_1001e540(S_obstack10* o);
void* fn_1001e560(S_obstack10* o, int numBytes);
void fn_1001e630(S_obstack10* o);
void* fn_1001e660(S_obstack10* o);
void* fn_1001e690(S_obstack10* o, int numBytes);

// joint.cpp
extern const S_jointvt g_jointBall;       // 0x1003f6c0
extern const S_jointvt g_jointHinge;      // 0x1003f6d8
extern const S_jointvt g_jointSlider;     // 0x1003f6f0
extern const S_jointvt g_jointContact;    // 0x1003f708
extern const S_jointvt g_jointHinge2;     // 0x1003f720
extern const S_jointvt g_jointUniversal;  // 0x1003f738
extern const S_jointvt g_jointAMotor;     // 0x1003f750
extern const S_jointvt g_jointFixed;      // 0x1003f768
extern const S_jointvt g_jointNull;       // 0x1003f780
void fn_10012fa0(S_limot58* limot, int num, dR value);
dR fn_10013920(const dR* a, const dR* b);
void fn_10014290(dR* res, const dR* R, const dR* v);
void fn_100142f0(S_joint38* j, dR x, dR y, dR z);
void fn_100143d0(S_joint38* j, dR x, dR y, dR z);
void fn_10014630(S_joint38* j, int parameter, dR value);
dR fn_10014770(S_joint38* j);
void fn_100165b0(S_joint38* j, dR x, dR y, dR z);
void fn_10016910(S_joint38* j, dR x, dR y, dR z);
void fn_10016b60(S_joint38* j, dR x, dR y, dR z);
void fn_10016dc0(S_joint38* j, int parameter, dR value);
dR fn_10016e90(S_joint38* j);

// step.cpp, lcp.cpp
void fn_1001e6f0(S_world40* w, S_body250** body, int nb, S_joint38** joint, int nj, dR stepsize);
void fn_10020400(S_world40* w, S_body250** body, int nb, S_joint38** joint, int nj, dR stepsize);
void fn_10034790(int n, dR* A, dR* x, dR* b, dR* w, int nub, dR* lo, dR* hi,
                 int* findex);

// collision_kernel.cpp
extern int g_collidersInitialized;  // DAT_10040da8
struct S_colliderEntry {
    Collider fn;
    int reverse;
};
extern S_colliderEntry g_colliders[15][15];  // 0x100406a0
int fn_1000c0f0(S_geom68* o1, S_geom68* o2, int flags, S_cgeom50* contact, int skip);
S_geom68* fn_1000c240(S_geom68* self, S_space80* space, int placeable);
void fn_1000c2f0();
int fn_1000c510(S_geom68* o1, S_geom68* o2, int flags, S_cgeom50* contact, int skip);
void fn_1000c560(void* data, S_geom68* o1, S_geom68* o2);
void fn_1000c5a0(int i, int j, Collider fn);
S_geom68* fn_1000c600(S_geom68* self, uint8_t flags);
void fn_1000c690(S_geom68* self);
S_geom68* fn_1000c710(S_geom68* g);
void fn_1000c720(S_geom68* g);
void fn_1000c750(S_geom68* g, S_body250* body);
S_body250* fn_1000c8b0(S_geom68* g);
void fn_1000c8e0(S_geom68* g, dR x, dR y, dR z);
dR* fn_1000c9c0(S_geom68* g);
dR* fn_1000ca10(S_geom68* g);
int fn_1000ca60(S_geom68* g);
void fn_1000caa0();

// collision_std.cpp
S_geom68* fn_1000e430(S_space80* space, dR radius);
void fn_1000e4a0(S_geom68* g, dR radius);
dR fn_1000e510(S_geom68* g);
S_geom68* fn_1000e620(S_space80* space, dR lx, dR ly, dR lz);
void fn_1000e6e0(S_geom68* g, dR lx, dR ly, dR lz);
void fn_1000e790(S_geom68* g, dR* result);
S_geom68* fn_1000e890(S_space80* space, dR radius, dR length);
void fn_1000e920(S_geom68* g, dR radius, dR length);
void fn_1000e9b0(S_geom68* g, dR* radius, dR* length);
S_geom68* fn_1000ea00(S_space80* space, dR a, dR b, dR c, dR d);
dR fn_1000eb00(S_geom68* g);
void fn_1000eb30(S_geom68* g, dR* start, dR* dir);
void fn_1000ebc0(S_geom68* g, int* firstContact, int* backfaceCull);
int fn_10020430(const dR* p1, dR r1, const dR* p2, dR r2, S_cgeom50* c);
void fn_10020640(const dR* a1, const dR* a2, const dR* b1, const dR* b2, dR* cp1,
                 dR* cp2);
void fn_10020e60(const dR* p1, const dR* p2, const dR* c, const dR* R, const dR* side,
                 dR* lret, dR* bret);
int fn_1000ee20(const dR* p1, const dR* R1, const dR* side1, const dR* p2,
                const dR* R2, const dR* side2, dR* normal, dR* depth, int* return_code,
                int maxc, S_cgeom50* contact, int skip);
// the colliders no riwc script reaches (colliders_unreach.cpp)
int fn_10011200(S_geom68* o1, S_geom68* o2, int flags, S_cgeom50* contact, int skip);  // box-plane
int fn_10011950(S_geom68* o1, S_geom68* o2, int flags, S_cgeom50* contact, int skip);  // ccylinder-sphere
int fn_10011a80(S_geom68* o1, S_geom68* o2, int flags, S_cgeom50* contact, int skip);  // ccylinder-box
int fn_10011bb0(S_geom68* o1, S_geom68* o2, int flags, S_cgeom50* contact, int skip);  // ccylinder-ccylinder
int fn_10012110(S_geom68* o1, S_geom68* o2, int flags, S_cgeom50* contact, int skip);  // ccylinder-plane
int fn_10012390(S_geom68* o1, S_geom68* o2, int flags, S_cgeom50* contact, int skip);  // ray-sphere
int fn_100125f0(S_geom68* o1, S_geom68* o2, int flags, S_cgeom50* contact, int skip);  // ray-box
int fn_100129c0(S_geom68* o1, S_geom68* o2, int flags, S_cgeom50* contact, int skip);  // ray-ccylinder
int fn_10012e30(S_geom68* o1, S_geom68* o2, int flags, S_cgeom50* contact, int skip);  // ray-plane
int fn_1001ba20(S_geom68* o1, S_geom68* o2, int flags, S_cgeom50* contact, int skip);  // transform
int fn_1001bcb0(S_geom68* o1, S_geom68* o2, int flags, S_cgeom50* contact, int skip);  // trimesh-ray

// collision_space.cpp
void fn_10019810(S_geom68* g);
S_space80* fn_1001a3e0(S_space80* space);
void fn_1001a450(S_space80* space);
void fn_1001a4b0(S_space80* space, S_geom68* g);
void fn_1001a530(S_space80* space, S_geom68* g);
void fn_1001a5b0(S_space80* space, void* data, NearCallback cb);
void fn_1001a620(S_geom68* o1, S_geom68* o2, void* data, NearCallback cb);

// collision_trimesh.cpp
void fn_1001a770(S_tridata30* d, const dR* vertices, int vertexStride, int vertexCount, const int* indices,
                 int indexCount, int triStride, bool single);
S_geom68* fn_1001aae0(S_geom68* self, S_space80* space, S_tridata30* data);
void fn_10032cb0(S_tarray0c* a, int elemSize);
void fn_10032ce0(S_tarray0c* a, int newsize, int elemSize);
S_tridata30* fn_1001a8a0();
void fn_1001a8d0(S_tridata30* d);
void fn_1001a910(S_tridata30* d, const dR* vertices, int vertexCount, const int* indices, int indexCount);
S_geom68* fn_1001ac30(S_space80* space, S_tridata30* data, void* callback, void* arrayCallback,
                      void* rayCallback);

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::ode
