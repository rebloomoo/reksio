#pragma once
// the seam between Sekai.dll's wrapper and the ode and opcode code linked into the same dll. the wrapper
// is ported here; the code behind this interface is src/ode (with OPCODE behind it), bound in dll.cpp. every method is
// one function of Sekai.dll, named by its address, with the argument order and widths its call sites push
// (rea listings): every float the wrapper hands over is widened to a double first, positions and vectors go
// over swizzled as (x, z, y) where the call site does so. the handles are opaque here;
#include "sekai/num.h"
#include <cstdint>

namespace bloomoo::riwc::sekai {
BLOOMOO_NUM_BEGIN

struct S_world40;
struct S_space80;
struct S_jgroup;
struct S_body250;
struct S_geom68;
struct S_joint38;
struct S_trimeshdata;

// a stack block the wrapper hands to 0x10018760 and the mass setters, then to 0x1000d0d0; its contents
// are ode's (17 doubles of frame in 0x10008440 and 0x10003480)
struct S_mass {
    dR raw[17];
};

// the feedback block a joint writes when one is attached (entity +0x98, 0x80 bytes): the wrapper reads the
// doubles 0..2 and 8..10 (0x10006ef0)
struct S_feedback {
    dR d[16];
};

// one contact as 0x10007100 lays them out on its stack, 200 bytes apart: the surface the wrapper fills at
// +0x00 (mode), +0x08 mu, +0x10 mu2, +0x18 bounce, +0x20 bounce velocity, +0x28 soft erp, +0x30 soft cfm,
// the rest of the surface (+0x38..+0x57) left as the stack had it, and the geom block 0x1000c0f0 fills from
// +0x58. ode reads it back through 0x1000d560. the geom block (0x50 in the dll) ends in its two geom pointers
// (+0x48, +0x4c), which the port keeps at the host's pointer width: on a 64 bit host the block is 0x58 and the
// contact 208 bytes, the stride 0x10007100 passes is this struct's size, and the bytes before the geom block keep
// the dll's offsets. aligned as ode's own contact struct is (doubles)
struct alignas(8) S_contactC8 {
    uint8_t raw[200 + 2 * (sizeof(void*) - 4)];
};

// the callback 0x1001a5b0 calls for each pair of geoms it finds close; 0x10007100 is the only one
using NearCallback = void (*)(void* data, S_geom68* o1, S_geom68* o2);

class Ode {
public:
    virtual ~Ode() = default;

    // collision_kernel.cpp: collide o1 with o2, at most `flags & 0xffff` contacts written `skip` bytes
    // apart from `contactGeom`; returns how many
    virtual int fn_1000c0f0(S_geom68* o1, S_geom68* o2, int flags, uint8_t* contactGeom, int skip) = 0;
    // colliders_initialized = 0 (from the factory's dtor 0x10006cc0)
    virtual void fn_1000caa0() = 0;
    virtual void fn_1000c720(S_geom68* g) = 0;                       // destroy geom
    virtual void fn_1000c750(S_geom68* g, S_body250* b) = 0;         // attach body
    virtual S_body250* fn_1000c8b0(S_geom68* g) = 0;                 // its body
    virtual void fn_1000c8e0(S_geom68* g, dR x, dR y, dR z) = 0;  // position

    virtual S_body250* fn_1000cab0(S_world40* w) = 0;                // body create
    virtual void fn_1000cc30(S_body250* b) = 0;                      // body destroy
    virtual void fn_1000cd40(S_body250* b, void* data) = 0;          // user data (+0xc)
    virtual void fn_1000cd80(S_body250* b, dR x, dR y, dR z) = 0;  // position (+0x110)
    virtual void fn_1000ce00(S_body250* b, const dR* r12) = 0;   // rotation matrix
    virtual void fn_1000ced0(S_body250* b, const dR* q4) = 0;    // quaternion (+0x130)
    virtual void fn_1000cf80(S_body250* b, dR x, dR y, dR z) = 0;  // linear velocity (+0x1b0)
    virtual void fn_1000cfe0(S_body250* b, dR x, dR y, dR z) = 0;  // angular velocity (+0x1d0)
    virtual const dR* fn_1000d040(S_body250* b) = 0;             // position
    virtual const dR* fn_1000d070(S_body250* b) = 0;             // rotation (+0x150)
    virtual const dR* fn_1000d0a0(S_body250* b) = 0;             // linear velocity
    virtual void fn_1000d0d0(S_body250* b, const S_mass* m) = 0;     // mass
    virtual void fn_1000d160(S_body250* b, dR x, dR y, dR z) = 0;  // force += (+0x1f0)
    // force += f, torque += (R p) x f
    virtual void fn_1000d220(S_body250* b, dR fx, dR fy, dR fz, dR px, dR py, dR pz) = 0;
    virtual void fn_1000d330(S_body250* b, dR x, dR y, dR z) = 0;  // force =
    virtual void fn_1000d390(S_body250* b, dR x, dR y, dR z) = 0;  // torque = (+0x210)
    virtual void fn_1000d3f0(S_body250* b) = 0;                      // flags &= ~4
    virtual void fn_1000d420(S_body250* b) = 0;                      // flags |= 4

    virtual S_joint38* fn_1000d450(S_world40* w, S_jgroup* g) = 0;   // hinge
    virtual S_joint38* fn_1000d560(S_world40* w, S_jgroup* g, const S_contactC8* c) = 0;  // contact
    virtual S_joint38* fn_1000d690(S_world40* w, S_jgroup* g) = 0;   // hinge2
    virtual void fn_1000d7a0(S_joint38* j) = 0;                      // joint destroy
    virtual S_jgroup* fn_1000d810() = 0;                             // joint group create
    virtual void fn_1000d840(S_jgroup* g) = 0;                       // joint group destroy
    virtual void fn_1000d890(S_jgroup* g) = 0;                       // joint group empty
    virtual void fn_1000d970(S_joint38* j, S_body250* b1, S_body250* b2) = 0;  // attach
    virtual void fn_1000da90(S_joint38* j, S_feedback* f) = 0;       // feedback (+0x34)
    virtual S_feedback* fn_1000dad0(S_joint38* j) = 0;               // feedback (+0x34)
    virtual int fn_1000db00(S_body250* b1, S_body250* b2) = 0;       // connected by a joint
    virtual S_world40* fn_1000db50() = 0;                            // world create (erp 0.2, cfm 1e-10)
    virtual void fn_1000dba0(S_world40* w) = 0;                      // world destroy
    virtual void fn_1000dc40(S_world40* w, dR x, dR y, dR z) = 0;  // gravity
    virtual void fn_1000dc90(S_world40* w, dR erp) = 0;          // +0x30
    virtual void fn_1000dce0(S_world40* w, dR cfm) = 0;          // +0x38
    virtual void fn_1000dd30(S_world40* w, dR h) = 0;            // step

    virtual S_geom68* fn_1000e430(S_space80* s, dR r) = 0;       // sphere (class 0)
    virtual void fn_1000e4a0(S_geom68* g, dR r) = 0;
    virtual dR fn_1000e510(S_geom68* g) = 0;                     // sphere radius (st0)
    virtual S_geom68* fn_1000e620(S_space80* s, dR lx, dR ly, dR lz) = 0;  // box (class 1)
    virtual void fn_1000e6e0(S_geom68* g, dR lx, dR ly, dR lz) = 0;
    virtual void fn_1000e790(S_geom68* g, dR* out4) = 0;         // box lengths
    virtual S_geom68* fn_1000e890(S_space80* s, dR r, dR len) = 0;  // capped cylinder (class 2)
    virtual void fn_1000e920(S_geom68* g, dR r, dR len) = 0;
    virtual void fn_1000e9b0(S_geom68* g, dR* r, dR* len) = 0;
    virtual S_geom68* fn_1000ea00(S_space80* s, dR a, dR b, dR c, dR d) = 0;  // plane

    virtual void fn_100142f0(S_joint38* j, dR x, dR y, dR z) = 0;  // hinge anchor
    virtual void fn_100143d0(S_joint38* j, dR x, dR y, dR z) = 0;  // hinge axis
    virtual void fn_10014630(S_joint38* j, int param, dR v) = 0;            // hinge param
    virtual void fn_100165b0(S_joint38* j, dR x, dR y, dR z) = 0;  // hinge2 anchor
    virtual void fn_10016910(S_joint38* j, dR x, dR y, dR z) = 0;  // hinge2 axis 1 (+0x78)
    virtual void fn_10016b60(S_joint38* j, dR x, dR y, dR z) = 0;  // hinge2 axis 2 (+0x98)
    virtual void fn_10016dc0(S_joint38* j, int param, dR v) = 0;            // hinge2 param
    virtual dR fn_10016e90(S_joint38* j) = 0;                               // hinge2 angle 1 (st0)

    virtual void fn_10018760(S_mass* m) = 0;                                    // mass zero
    virtual void fn_10018b10(S_mass* m, dR mass, dR r) = 0;             // sphere, I = 0.4 m r^2
    virtual void fn_10018cc0(S_mass* m, dR mass, int dir, dR r, dR len) = 0;  // capped cylinder
    virtual void fn_10018d50(S_mass* m, dR mass, dR lx, dR ly, dR lz) = 0;  // box
    virtual void fn_10018e90(dR* r12, dR ax, dR ay, dR az, dR angle) = 0;  // R from axis
    virtual void fn_10019120(dR* q4, dR ax, dR ay, dR az, dR angle) = 0;   // q from axis

    virtual S_space80* fn_1001a3e0(S_space80* parent) = 0;           // hash space (class 9)
    virtual void fn_1001a450(S_space80* s) = 0;                      // space destroy
    virtual void fn_1001a5b0(S_space80* s, void* data, NearCallback cb) = 0;  // collide
    virtual S_trimeshdata* fn_1001a8a0() = 0;
    virtual void fn_1001a8d0(S_trimeshdata* d) = 0;
    // vertices 3 doubles apart (stride 0x18), indices 3 ints apart (stride 0xc)
    virtual void fn_1001a910(S_trimeshdata* d, const dR* verts, int vcount, const int32_t* idx, int icount) = 0;
    virtual S_geom68* fn_1001ac30(S_space80* s, S_trimeshdata* d, void* cb1, void* cb2, void* cb3) = 0;
    virtual void fn_1001ac70() = 0;                                  // empty debug stub
};

// the code behind the seam: dllLoad (dll.h) sets linkedOde(); a test may set a fake before the first ISekai
Ode*& ode();

BLOOMOO_NUM_END
}
