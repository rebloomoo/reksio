// Sekai.dll's entities: the base C_vt1003d2a0 and its slots, the body C_vt1003d37c, the car C_vt1003d0bc and the
// trimesh C_vt1003d450. a slot no riwc code calls is marked unreachable with the xrefs of
// ([S-entvt]: the slot is only called by an export no reached World code calls)
#include "sekai/num.h"
#include "sekai/fpu.h"
#include "sekai/host.h"
#include "sekai/internal.h"
#include "sekai/variant.h"

#include <cstring>

#ifdef __clang__
#pragma clang fp contract(off)
#endif

namespace bloomoo::riwc::sekai {
BLOOMOO_NUM_BEGIN

using namespace fpu;

static Ode& O() { return *ode(); }

// +inf, the double at 0x1003f3d8
static dR inf() {
    const uint64_t u = 0x7ff0000000000000ull;
    dR d;
    std::memcpy(&d, &u, 8);
    return d;
}

// 0x10007f90 C_vt1003d2a0 ctor (only from the derived ctors; never a complete object). ric's 0x10007bf0 is the
// same without the gravEx vector (variant noGravEx)
void fn_10007f90(Entity* e) {
    e->id = 0;
    e->dynamic = 0;
    e->type = 0;
    e->signal = 0;
    e->active = 1;
    e->limitOn = 0;
    e->collReport = 1;
    e->gravCenter = 0;
    e->body = nullptr;
    e->geom = nullptr;
    e->joint = nullptr;
    e->mu = inf();
    e->bounce = 0;
    e->bounceVel = 0;
    e->cfm = 0;
    e->maxVel = 10.0;
    e->friction = 20.0;
    e->mass = 0;
    for (int i = 0; i < 3; i++) e->pos[i] = e->prev[i] = e->limMax[i] = e->limMin[i] = 0;
    e->speed = 0;
    e->dt = 0;
    e->breakForce = 0;
    e->path = {kVtVecVec3, 0, 0, nullptr};
    e->route = {kVtVecVec3, 0, 0, nullptr};
    if (!(variant() && variant()->noGravEx)) e->gravEx = {kVtVecU32, 0, 0, nullptr};
    e->G = 6.67e-11;  // 0x3dd25598616dd9f1
    e->routeIdx = 0;
    e->vtbl = kVtEntity;
}

// 0x100086b0 vt +0x00 JointSteer: hinge2 on the object's joint. unreachable in riwc: called only from
// ISekai::JointSteer 0x1000ba60, which only the unreachable World 0x100037c0 calls
void Entity::v00(fR a) {
    if (!joint) return;
    const dR v = sub(a, O().fn_10016e90(joint));
    O().fn_10016dc0(joint, 2, v);
    O().fn_10016dc0(joint, 3, 0.2);
    O().fn_10016dc0(joint, 0, -0.5235987901687622);
    O().fn_10016dc0(joint, 1, 0.5235987901687622);
}

// the path's front entry dropped: each 12-byte entry moved down one (the copy skips itself), count - 1
static void popFront(IVector<Vec3>* v) {
    for (int32_t i = 0; i < v->count - 1; i++) {
        fR* d = v->data[i].v;
        const fR* s = v->data[i + 1].v;
        if (s != d) {
            d[0] = s[0];
            d[1] = s[1];
            d[2] = s[2];
        }
    }
}

// 0x10008980 vt +0x04 MoveToPath(radius, speed). unreachable in riwc: only ISekai::MoveToPath 0x1000bd90 calls
// the slot (from the unreachable World 0x10003610)
dR Entity::v04(fR radius, fR speedArg) {
    if (path.count == 0) return 0.0f;
    const dR d = v08(path.data[0].v, radius, speedArg);
    if (c0(d, radius)) {
        popFront(&path);
        path.count--;
        if (path.count == 0) {
            signal = 1;
            return d;
        }
        return v04(radius, speedArg);
    }
    return d;
}

// the distance of MoveTo and its kinematic form: d = target - pos as floats, the sum with dz unrounded times its
// float copy, (dz*dz + dx*dx) + dy*dy
static dR moveDist(const fR* t, const fR* pos, fR* d) {
    d[0] = (fR)sub(t[0], pos[0]);
    d[1] = (fR)sub(t[1], pos[1]);
    const dR dz = sub(t[2], pos[2]);
    d[2] = (fR)dz;
    return fpu::sqrt(add(add(mul(dz, d[2]), mul(d[0], d[0])), mul(d[1], d[1])));
}

// 0x100088e0 vt +0x08 MoveTo(target, radius, speed): no body gives 0.0; past the radius (the unrounded sqrt
// compared) the velocity points at the target. returns the float distance. unreachable in riwc: only
// ISekai::MoveTo 0x1000bcf0 (from the unreachable World 0x10003570) and 0x10008980 call it
dR Entity::v08(const fR* target, fR radius, fR speedArg) {
    if (!body) return 0.0f;
    fR d[3];
    const dR r = moveDist(target, pos, d);
    const fR dist = (fR)r;
    if (!c0c3(r, radius)) {
        fn_100010d0(d, d, speedArg);
        v54(d);
    }
    return dist;
}

// 0x10008880 vt +0x0c AddToPath. unreachable in riwc: only ISekai::AddToPath 0x1000be00 calls it (from the
// unreachable World 0x10003640)
void Entity::v0c(const fR* p) {
    if (path.cap == path.count || path.cap == path.count + 1) fn_10002960(&path, path.cap == 0 ? 10 : path.cap * 2);
    const int32_t i = path.count++;
    fn_10001000(path.data[i].v, p);
}

// 0x100080b0 vt +0x10 of the base and the trimesh: `ret 4`, nothing
void Entity::v10(uint32_t) {}

// 0x100080c0 vt +0x14 of the base and the trimesh: `ret`, nothing
void Entity::v14() {}

// 0x10008350 vt +0x18 of C_vt1003d2a0. unreachable in riwc: the base is never a complete object (its ctor
// 0x10007f90 runs only inside 0x10008ab0 and 0x100095b0)
Entity* Entity::v18(uint8_t flags) {
    fn_10008370();
    if (flags & 1) delete this;
    return this;
}

// 0x10002ab0 vt +0x1c SetPosition: the body, else the geom, gets (x, z, y); then pos = p
void Entity::v1c(const fR* p) {
    if (!body) {
        if (geom) O().fn_1000c8e0(geom, p[0], p[2], p[1]);
    } else {
        O().fn_1000cd80(body, p[0], p[2], p[1]);
    }
    if (p != pos) {
        pos[0] = p[0];
        pos[1] = p[1];
        pos[2] = p[2];
    }
}

fR* Entity::v20() { return pos; }                         // 0x10002b30
void Entity::v24(uint8_t a, uint8_t b) {                     // 0x10002b40
    active = a;
    collReport = b;
}
uint8_t Entity::v28() { return active; }                     // 0x10002b60
uint8_t Entity::v2c() { return collReport; }                 // 0x10002b70

// 0x10002b80 vt +0x30. unreachable in riwc: no reached code calls slot +0x30 ([S-entvt])
void Entity::v30() {
    if (body) O().fn_1000d420(body);
}
// 0x10002b90 vt +0x34. unreachable in riwc: no reached code calls slot +0x34 ([S-entvt])
void Entity::v34() {
    if (body) O().fn_1000d3f0(body);
}

void Entity::v38(uint32_t i) { id = i; }                     // 0x10002ba0
uint32_t Entity::v3c() { return id; }                        // 0x10002bb0
uint32_t* Entity::v40() { return &id; }                      // 0x10002bc0
void Entity::v44(int32_t d) { dynamic = d; }                 // 0x10002bd0
int32_t Entity::v48() { return dynamic; }                    // 0x10002be0
void Entity::v4c(int32_t t) { type = t; }                    // 0x10002bf0
int32_t Entity::v50() { return type; }                       // 0x10002c00

// 0x100080d0 vt +0x54 SetVelocity: |v| (a float) clamped to [0, maxVel], v scaled to it into a local, the body's
// linear velocity (x, z, y), its angular velocity zero
void Entity::v54(const fR* v) {
    if (!body) return;
    const dR x = v[0], y = v[1], z = v[2];
    const fR len = (fR)fpu::sqrt(add(add(mul(x, x), mul(y, y)), mul(z, z)));
    const fR s = (fR)fn_100011c0(len, 0.0f, (fR)maxVel);
    fR t[3];
    fn_100010d0(t, v, s);
    O().fn_1000cf80(body, t[0], t[2], t[1]);
    O().fn_1000cfe0(body, 0, 0, 0);
}

// 0x10002c10 vt +0x58: the body's linear velocity as (v0, v2, v1) floats, zero without a body
void Entity::v58(fR* out) {
    if (!body) {
        out[0] = out[1] = out[2] = 0;
        return;
    }
    const dR* v = O().fn_1000d0a0(body);
    out[0] = (fR)v[0];
    out[1] = (fR)v[2];
    out[2] = (fR)v[1];
}

// 0x10002c50 vt +0x5c GetDirection: vt +0x58 normalised, a zero one kept
void Entity::v5c(fR* out) {
    fR v[3];
    v58(v);
    fR x = v[0], y = v[1], z = v[2];
    if (!(c3(v[0], 0.0) && c3(v[1], 0.0) && c3(v[2], 0.0))) {
        const dR r = fpu::sqrt(add(add(mul(v[2], v[2]), mul(v[0], v[0])), mul(v[1], v[1])));
        x = (fR)div(v[0], r);
        y = (fR)div(v[1], r);
        z = (fR)div(v[2], r);
    }
    out[0] = x;
    out[2] = z;
    out[1] = y;
}

// 0x10002d00 vt +0x60 GetSpeed: |vt +0x58|, (v2*v2 + v1*v1) + v0*v0, on st0
dR Entity::v60() {
    fR v[3];
    v58(v);
    return fpu::sqrt(add(add(mul(v[2], v[2]), mul(v[1], v[1])), mul(v[0], v[0])));
}

// 0x10002d30 vt +0x64 the damping: speed = |v| kept to +0x118, v rescaled to clamp(speed - friction * dt, 0,
// maxVel), friction the unrounded double, dt the float
void Entity::v64() {
    if (!body) return;
    fR v[3];
    v58(v);
    const dR s = fpu::sqrt(add(add(mul(v[0], v[0]), mul(v[2], v[2])), mul(v[1], v[1])));
    speed = (fR)s;
    const fR hi = (fR)maxVel;
    const fR x = (fR)sub(s, mul(friction, dt));
    const fR c = (fR)fn_100011c0(x, 0.0f, hi);
    fn_100010d0(v, v, c);
    O().fn_1000cf80(body, v[0], v[2], v[1]);
}

// 0x10008180 vt +0x68 of the base, the body and the trimesh: prev = pos, pos = the body's (p0, p2, p1), the
// damping, then the own limit: a component past max takes max, below min (or unordered) takes min, and a
// changed one teleports (vt +0x1c, the velocity untouched)
void Entity::v68() {
    if (!body) return;
    if (+pos != +prev) {
        prev[0] = pos[0];
        prev[1] = pos[1];
        prev[2] = pos[2];
    }
    const dR* p = O().fn_1000d040(body);
    pos[0] = (fR)p[0];
    pos[1] = (fR)p[2];
    pos[2] = (fR)p[1];
    v64();
    if (!limitOn) return;
    fR c[3] = {pos[0], pos[1], pos[2]};
    for (int i = 0; i < 3; i++) {
        if (!c0c3(pos[i], limMax[i])) c[i] = limMax[i];
        else if (c0(pos[i], limMin[i])) c[i] = limMin[i];
    }
    if (c3(pos[0], c[0]) && c3(pos[1], c[1]) && c3(pos[2], c[2])) return;
    v1c(c);
}

void Entity::v6c(int32_t s) { signal = s; }                  // 0x10002de0
int32_t Entity::v70() {                                      // 0x10002df0: read and clear
    const int32_t s = signal;
    signal = 0;
    return s;
}
dR Entity::v74() { return fn_10001090(prev, pos); }      // 0x10002e00 GetMoveDistance

// 0x10002e20 vt +0x78 GetMoveVector: pos - prev
void Entity::v78(fR* out) {
    const dR z = sub(pos[2], prev[2]);
    const dR y = sub(pos[1], prev[1]);
    out[0] = (fR)sub(pos[0], prev[0]);
    out[1] = (fR)y;
    out[2] = (fR)z;
}

// the degrees per radian the four fpatan slots multiply by: the float 0x42652ee0 = 57.2957763671875 (riwc
// [0x1003d18c], ric [0x1003d180], read_bytes), one ulp below 57.29578f (0x42652ee1). a heading of exactly 90 (a
// velocity with x +0) comes out 89.999995, which GETANGLE's _ftol makes 89 (riwc SAMOLOCIK's ANN_EO_KURAPTOR)
static constexpr fR kDegPerRad = 57.2957763671875f;

// 0x10002e50 vt +0x7c GetRotationX: fpatan(R[2], R[1]) * kDegPerRad. unreachable in riwc: only ISekai::GetRotationX
// 0x1000ae50 calls it (from the unreachable World 0x10003830). ric's 0x10002e50 (its vt +0x78) multiplies by
// 180.0f (variant rotationXScale); unreachable in ric: no ric code calls slot +0x78 (ric's Sekai exports no
// GetRotationX / GetRotationY)
dR Entity::v7c() {
    if (!body) return 0.0f;
    const dR* r = O().fn_1000d070(body);
    return fpatanMul(r[2], r[1], variant() ? variant()->rotationXScale : kDegPerRad);
}
// 0x10002e80 vt +0x80 GetRotationY: fpatan(R[10], R[8]). unreachable in riwc: only ISekai::GetRotationY 0x1000aeb0
// calls it (from the unreachable World 0x10003800)
dR Entity::v80() {
    if (!body) return 0.0f;
    const dR* r = O().fn_1000d070(body);
    return fpatanMul(r[10], r[8], kDegPerRad);
}
// 0x10002eb0 vt +0x84 GetRotationZ: fpatan(R[8], R[0])
dR Entity::v84() {
    if (!body) return 0.0f;
    const dR* r = O().fn_1000d070(body);
    return fpatanMul(r[8], r[0], kDegPerRad);
}

// 0x100082d0 vt +0x88 Rotate(deg): R about (0, 1, 0) by deg * 0.017453292f, force and torque zero
void Entity::v88(fR deg) {
    if (!body) return;
    dR r[12];
    O().fn_10018e90(r, 0.0, 1.0, 0.0, mul(deg, 0.017453292f));
    O().fn_1000ce00(body, r);
    O().fn_1000d330(body, 0, 0, 0);
    O().fn_1000d390(body, 0, 0, 0);
}

// 0x10002ee0 vt +0x8c GetAngle: the heading of the linear velocity, fpatan(v[2], v[0]) * kDegPerRad, + 360 below 0
dR Entity::v8c() {
    if (!body) return 0.0f;
    const dR* v = O().fn_1000d0a0(body);
    dR a = fpatanMul(v[2], v[0], kDegPerRad);
    if (c0(a, 0.0)) a = add(a, 360.0f);
    return a;
}

// 0x10002f20, 0x10002f50, 0x10002fa0: a negative (or unordered) value stores +inf, else the value as a double
void Entity::v90(fR v) { bounce = c0(v, 0.0) ? inf() : (dR)v; }
void Entity::v94(fR v) { bounceVel = c0(v, 0.0) ? inf() : (dR)v; }
dR Entity::v98() { return bounce; }                      // 0x10002f80
dR Entity::v9c() { return bounceVel; }                   // 0x10002f90
void Entity::va0(fR v) { mu = c0(v, 0.0) ? inf() : (dR)v; }
dR Entity::va4() { return mu; }                          // 0x10002fd0
void Entity::va8(S_body250* b) { body = b; }                 // 0x10002fe0
S_body250* Entity::vac() { return body; }                    // 0x10002ff0
void Entity::vb0(S_geom68* gm) { geom = gm; }                // 0x10003000
S_geom68* Entity::vb4() { return geom; }                     // 0x10003010

// 0x10003020 vt +0xb8 SetRadius by type: box (x, z, y), capped cylinder (x, y), sphere (x). unreachable in riwc:
// only 0x100060b0 calls the slot, from ISekai::SetBodyProperties/SetRadius (no reached World caller)
void Entity::vb8(fR x, fR y, fR z) {
    if (type == 0) {
        O().fn_1000e6e0(geom, x, z, y);
    } else if (type == 1) {
        O().fn_1000e920(geom, x, y);
    } else if (type == 2) {
        O().fn_1000e4a0(geom, x);
    }
}

void Entity::vbc(fR d) { dt = d; }                        // 0x100030a0

// 0x100030b0 vt +0xc0 of the base and the body: `fld 0.0; ret 8`. unreachable in riwc: only ISekai::FollowRoute
// 0x1000c080 calls the slot (from the unreachable World 0x10003720)
dR Entity::vc0(fR, fR) { return 0.0f; }

// 0x100030c0 vt +0xc4 AddGravityEx(id, add): append to the exclusions (grow 10, then twice), or drop the first match
void Entity::vc4(uint32_t other, uint8_t addIt) {
    if (addIt) {
        const int32_t c = gravEx.cap;
        if (c == gravEx.count || c == gravEx.count + 1) {
            if (c == 0) {
                gravEx.data = new uint32_t[10];
                gravEx.cap = 10;
            } else if (c <= c * 2) {
                uint32_t* a = new uint32_t[(size_t)c * 2];
                for (int32_t i = 0; i < gravEx.count; i++) a[i] = gravEx.data[i];
                delete[] gravEx.data;
                gravEx.data = a;
                gravEx.cap = c * 2;
            }
        }
        gravEx.data[gravEx.count++] = other;
        return;
    }
    int32_t i = 0;
    if (gravEx.count <= 0) return;
    while (other != gravEx.data[i]) {
        if (++i >= gravEx.count) return;
    }
    if (i <= gravEx.count) {
        for (int32_t k = i; k < gravEx.count - 1; k++) gravEx.data[k] = gravEx.data[k + 1];
        gravEx.count--;
    }
}

// 0x100031e0 vt +0xc8: id in the exclusions
uint8_t Entity::vc8(uint32_t other) {
    for (int32_t i = 0; i < gravEx.count; i++)
        if (gravEx.data[i] == other) return 1;
    return 0;
}

// 0x10008740 vt +0xcc JointSpeed. unreachable in riwc: only ISekai::JointSpeed 0x1000bac0 calls it (from the
// unreachable World 0x100037e0)
void Entity::vcc(fR v) {
    if (!joint) return;
    O().fn_10016dc0(joint, 0x102, v);
    O().fn_10016dc0(joint, 0x103, 25.0);
}

// 0x10008370 the base's dtor body: body, geom and joint destroyed, the three vectors freed. ric's 0x10007fb0 frees
// only route and path (no gravEx, variant noGravEx)
void Entity::fn_10008370() {
    vtbl = kVtEntity;
    if (body) O().fn_1000cc30(body);
    if (geom) O().fn_1000c720(geom);
    if (joint) O().fn_1000d7a0(joint);
    if (!(variant() && variant()->noGravEx)) {
        gravEx.vtbl = kVtVecU32;
        delete[] gravEx.data;
        gravEx.data = nullptr;
    }
    route.vtbl = kVtVecVec3;
    delete[] route.data;
    route.data = nullptr;
    path.vtbl = kVtVecVec3;
    delete[] path.data;
    path.data = nullptr;
}

// 0x10008440 SetMass(double): mass = (float)m; with a body and a geom, the mass of the geom's kind
void Entity::fn_10008440(dR m) {
    mass = (fR)m;
    if (!body || !geom) return;
    S_mass ms{};
    O().fn_10018760(&ms);
    if (type == 0) {
        dR l[4] = {0, 0, 0, 0};
        O().fn_1000e790(geom, l);
        O().fn_10018d50(&ms, m, l[0], l[1], l[2]);
    } else if (type == 1) {
        dR r = 0, len = 0;
        O().fn_1000e9b0(geom, &r, &len);
        O().fn_10018cc0(&ms, m, 0, r, len);
    } else if (type == 2) {
        const dR r = O().fn_1000e510(geom);
        O().fn_10018b10(&ms, m, r);
    } else {
        return;
    }
    O().fn_1000d0d0(body, &ms);
}

// 0x10008550 (this = the gravity centre): pull `other` towards this. d2 = |pos_other - pos|^2 (fabs), F = mass_o *
// mass * G / d2 with no zero test, stored as a double; dir = pos - pos_other scaled to (float)F, added as force (x, z, y)
void Entity::fn_10008550(Entity* other) {
    if (!other->vac()) return;
    const dR d2 = fpu::abs(fn_10001050(other->v20(), pos));
    const dR F = div(mul(mul(other->mass, mass), G), d2);
    const fR* po = other->v20();
    fR dir[3];
    const dR dz = sub(pos[2], po[2]);
    const dR dy = sub(pos[1], po[1]);
    dir[0] = (fR)sub(pos[0], po[0]);
    dir[1] = (fR)dy;
    dir[2] = (fR)dz;
    fn_100010d0(dir, dir, (fR)F);
    if (other->body) O().fn_1000d160(other->body, dir[0], dir[2], dir[1]);
}

void Entity::fn_10008610(uint8_t b) { gravCenter = b; }      // 0x10008610
void Entity::fn_10008620(dR v) { G = v; }                // 0x10008620

// 0x10008640 SetJoint(j, breakForce): the old joint detached and destroyed; the feedback block attached only when
// breakForce > 0
void Entity::fn_10008640(S_joint38* j, fR bf) {
    if (joint) {
        O().fn_1000da90(joint, nullptr);
        O().fn_1000d7a0(joint);
    }
    joint = j;
    breakForce = bf;
    if (!c0c3(bf, 0.0)) {
        O().fn_1000da90(j, &fb);
        return;
    }
    O().fn_1000da90(j, nullptr);
}

// 0x10008780 Break. unreachable in riwc: only ISekai::Break 0x1000bc30 calls it (from the unreachable World 0x10003530)
void Entity::fn_10008780() {
    if (!joint) return;
    O().fn_1000da90(joint, nullptr);
    O().fn_1000d7a0(joint);
    joint = nullptr;
}

// 0x100087b0: |(a, b, c)|, (a*a + b*b) + c*c unrounded, strictly above the break force destroys the joint
uint8_t Entity::fn_100087b0(fR a, fR b, fR c) {
    if (!joint) return 0;
    const dR s = fpu::sqrt(add(add(mul(a, a), mul(b, b)), mul(c, c)));
    if (c0c3(s, breakForce)) return 0;
    O().fn_1000da90(joint, nullptr);
    O().fn_1000d7a0(joint);
    joint = nullptr;
    return 1;
}

// 0x10008810 ZeroAll: velocities, force and torque zero. unreachable in riwc: only ISekai::ZeroAll 0x1000bc90 calls
// it (from the unreachable World 0x10003550)
void Entity::fn_10008810() {
    if (!body) return;
    O().fn_1000cf80(body, 0, 0, 0);
    O().fn_1000cfe0(body, 0, 0, 0);
    O().fn_1000d330(body, 0, 0, 0);
    O().fn_1000d390(body, 0, 0, 0);
}

// 0x10008b70 Follow(target, radius, blend, speed), `ret 0x10`: past the radius (the float distance compared) the
// velocity turns from the current direction towards the target by |blend|. unreachable in riwc: only
// ISekai::Follow 0x1000b110 calls it (from the unreachable World 0x100026b0)
dR Entity::fn_10008b70(const fR* target, fR radius, fR blend, fR speedArg) {
    fR d[3];
    d[0] = (fR)sub(target[0], pos[0]);
    d[1] = (fR)sub(target[1], pos[1]);
    const dR dz = sub(target[2], pos[2]);
    d[2] = (fR)dz;
    const dR r = fpu::sqrt(add(add(mul(dz, d[2]), mul(d[1], d[1])), mul(d[0], d[0])));
    const fR dist = (fR)r;
    if (c0c3(dist, radius)) return dist;
    if (!(c3(d[0], 0.0) && c3(d[1], 0.0) && c3(d[2], 0.0))) {
        fR t[3];
        fn_100012d0(t, (fR)div(d[0], r), (fR)div(d[1], r), (fR)div(d[2], r));
        fn_10001000(d, t);
    }
    fR v[3];
    v5c(v);
    const dR wx = sub(d[0], v[0]);
    const fR wy = (fR)sub(d[1], v[1]);
    const fR wz = (fR)sub(d[2], v[2]);
    const fR b = (fR)fpu::abs(blend);
    const dR sx = mul(wx, b);
    const fR sy = (fR)mul(wy, b);
    const fR sz = (fR)mul(wz, b);
    fR w[3];
    w[0] = (fR)add(sx, v[0]);
    w[1] = (fR)add(sy, v[1]);
    w[2] = (fR)add(sz, v[2]);
    if (!(c3(w[0], 0.0) && c3(w[1], 0.0) && c3(w[2], 0.0))) {
        const fR len = (fR)fpu::sqrt(add(add(mul(w[2], w[2]), mul(w[1], w[1])), mul(w[0], w[0])));
        fR t[3];
        fn_10001020(w, t, len);
        fn_10001000(w, t);
    }
    fn_100010d0(w, w, speedArg);
    v54(w);
    return dist;
}

// 0x10008d50 FollowPath(radius, blend, speed), `ret 0xc`: steer at the first path point while past the radius (the
// unrounded root compared), drop it once the float distance is inside, signal 1 when the path runs out
dR Entity::fn_10008d50(fR radius, fR blend, fR speedArg) {
    if (path.count == 0) return 0.0f;
    fR dist;
    for (;;) {
        const fR* p = path.data[0].v;
        fR d[3];
        fn_100012d0(d, (fR)sub(p[0], pos[0]), (fR)sub(p[1], pos[1]), (fR)sub(p[2], pos[2]));
        const dR s = add(add(mul(d[2], d[2]), mul(d[1], d[1])), mul(d[0], d[0]));
        const dR r = fpu::sqrt(s);
        dist = (fR)r;
        if (!c0c3(r, radius)) {
            if (c3(d[0], 0.0) && c3(d[1], 0.0) && c3(d[2], 0.0)) {
                fn_10001000(d, d);
            } else {
                fR t[3];
                fn_10001020(d, t, (fR)fpu::sqrt(s));
                fn_10001000(d, t);
            }
            fR g3[3];
            v5c(g3);
            fR t1[3], t2[3], w[3];
            fn_100019a0(d, t1, g3);
            fn_10008f40(t2, (fR)fpu::abs(blend), t1);
            fn_10008f10(g3, w, t2);
            fn_100019d0(w, w);
            fn_100010d0(w, w, speedArg);
            v54(w);
        }
        if (!c0(dist, radius)) return dist;
        popFront(&path);
        path.count--;
        if (path.count == 0) break;
    }
    signal = 1;
    return dist;
}

// 0x10008f70 GotoPath(radius), `ret 4`: drop the first path point inside the radius; a resting object gets a push of
// clamp(2 * sqrt((friction + 1) * dist), friction, maxVel) towards it, its force zeroed first. unreachable in riwc:
// only ISekai::GotoPath 0x1000b5a0 calls it (from the unreachable World 0x10002e40)
dR Entity::fn_10008f70(fR radius) {
    if (path.count == 0) return 0.0f;
    const fR* p = path.data[0].v;
    const dR dz = sub(p[2], pos[2]);
    const dR dy = sub(p[1], pos[1]);
    const dR dx = sub(p[0], pos[0]);
    fR d[3] = {(fR)dx, (fR)dy, (fR)dz};
    const dR r = fpu::sqrt(add(add(mul(d[0], d[0]), mul(dy, dy)), mul(dz, dz)));
    const fR dist = (fR)r;
    if (c0(r, radius)) {
        popFront(&path);
        path.count--;
        if (path.count != 0) return fn_10008f70(radius);
        signal = 1;
        return dist;
    }
    if (!c0c3(v60(), 0.0)) return dist;
    const dR f = friction;
    const fR lo = (fR)f;
    const fR hi = (fR)maxVel;
    const dR q = fpu::sqrt(mul(add(f, 1.0f), dist));
    const fR x = (fR)add(q, q);
    const fR s = (fR)fn_100011c0(x, lo, hi);
    fn_100010d0(d, d, s);
    if (body) O().fn_1000d330(body, g().zero[0], g().zero[2], g().zero[1]);
    v54(d);
    return dist;
}

// 0x10008ab0 C_vt1003d37c ctor
Body* fn_10008ab0(Body* e) {
    fn_10007f90(e);
    e->f158 = {kVtVecU32, 0, 0, nullptr};
    e->vtbl = kVtBody;
    return e;
}

// 0x10003210 vt +0x10 of the body and the car: append the other's id to the collisions (grow 10, then twice)
void Body::v10(uint32_t other) {
    const int32_t c = f158.cap;
    if (c == f158.count || c == f158.count + 1) {
        if (c == 0) {
            f158.data = new uint32_t[10];
            f158.cap = 10;
        } else if (c <= c * 2) {
            uint32_t* a = new uint32_t[(size_t)c * 2];
            for (int32_t i = 0; i < f158.count; i++) a[i] = f158.data[i];
            delete[] f158.data;
            f158.data = a;
            f158.cap = c * 2;
        }
    }
    f158.data[f158.count++] = other;
}

// 0x100032d0 vt +0x14: the collisions cleared
void Body::v14() { f158.count = 0; }

// 0x10008b00 C_vt1003d37c dtor body
void Body::fn_10008b00() {
    vtbl = kVtBody;
    f158.vtbl = kVtVecU32;
    delete[] f158.data;
    f158.data = nullptr;
    fn_10008370();
}

// 0x10008ae0 vt +0x18 of C_vt1003d37c
Entity* Body::v18(uint8_t flags) {
    fn_10008b00();
    if (flags & 1) delete this;
    return this;
}

// 0x10002a60 C_vt1003d0bc ctor. unreachable in riwc ([S-car]): its only caller is the factory 0x100074e0's type 4
// branch, and no live script or .sek passes type 4
Car* fn_10002a60(Car* e) {
    fn_10008ab0(e);
    e->vtbl = kVtCar;
    for (int i = 0; i < 3; i++) e->len[i] = 0;
    e->wheelR = 0;
    for (int i = 0; i < 4; i++) {
        e->wheelBody[i] = nullptr;
        e->wheelGeom[i] = nullptr;
        e->wheelJoint[i] = nullptr;
    }
    return e;
}

// 0x100032e0 vt +0x88 of the car: steer the two front hinge2 joints. unreachable in riwc ([S-car], [S-entvt])
void Car::v88(fR a) {
    for (int i = 0; i < 2; i++) {
        S_joint38* j = wheelJoint[i];
        const dR v = sub(a, O().fn_10016e90(j));
        O().fn_10016dc0(j, 2, v);
        O().fn_10016dc0(j, 3, 0.2);
        O().fn_10016dc0(j, 0, -0.5235987901687622);
        O().fn_10016dc0(j, 1, 0.5235987901687622);
    }
    steer = a;
}

// 0x10003380 vt +0x54 of the car: wheel speed v[0] on all four joints. unreachable in riwc ([S-car])
void Car::v54(const fR* v) {
    const fR s = v[0];
    for (int i = 0; i < 4; i++) {
        O().fn_10016dc0(wheelJoint[i], 0x102, s);
        O().fn_10016dc0(wheelJoint[i], 0x103, 25.0);
    }
    wheelSpeed = s;
}

// 0x10003400 vt +0x68 of the car: prev = pos, pos = (p0, p2, p1); no damping, no limit. unreachable in riwc ([S-car])
void Car::v68() {
    if (!body) return;
    if (+pos != +prev) {
        prev[0] = pos[0];
        prev[1] = pos[1];
        prev[2] = pos[2];
    }
    const dR* p = O().fn_1000d040(body);
    pos[0] = (fR)p[0];
    pos[1] = (fR)p[2];
    pos[2] = (fR)p[1];
}

// 0x10003470 C_vt1003d0bc dtor body. unreachable in riwc ([S-car]; only 0x10003450 calls it)
void Car::fn_10003470() {
    vtbl = kVtCar;
    fn_10008b00();
}

// 0x10003450 vt +0x18 of the car. unreachable in riwc ([S-car])
Entity* Car::v18(uint8_t flags) {
    fn_10003470();
    if (flags & 1) delete this;
    return this;
}

// 0x10003480 the car's bodies: the chassis (box mass and geom), four wheels (sphere mass m*0.2, turned a quarter
// about x), four hinge2 joints. unreachable in riwc ([S-car]: called only from the factory's type 4 branch)
void Car::fn_10003480(S_world40* w, S_space80* s, fR lx, fR ly, fR lz, fR r, fR m, fR px, fR py,
                      fR pz) {
    S_mass ms{};
    O().fn_10018760(&ms);
    body = O().fn_1000cab0(w);
    O().fn_1000cd80(body, px, py, pz);
    O().fn_1000cd40(body, &id);
    O().fn_10018d50(&ms, m, lx, ly, lz);
    O().fn_1000d0d0(body, &ms);
    geom = O().fn_1000e620(s, lx, ly, lz);
    O().fn_1000c750(geom, body);
    for (int i = 0; i < 4; i++) {
        wheelBody[i] = O().fn_1000cab0(w);
        dR q[4];
        O().fn_10019120(q, 1.0, 0.0, 0.0, 1.5707963705062866);
        O().fn_1000ced0(wheelBody[i], q);
        O().fn_10018b10(&ms, mul(m, 0.2f), r);
        O().fn_1000d0d0(wheelBody[i], &ms);
        wheelGeom[i] = O().fn_1000e430(s, r);
        O().fn_1000c750(wheelGeom[i], wheelBody[i]);
    }
    const dR zLow = sub(pz, mul(lz, 0.5f));
    const dR yLow = sub(py, mul(ly, 0.5f));
    const dR xHigh = add(mul(lx, 0.5f), px);
    O().fn_1000cd80(wheelBody[0], xHigh, yLow, zLow);
    const dR yHigh = add(mul(ly, 0.5f), py);
    O().fn_1000cd80(wheelBody[1], xHigh, yHigh, zLow);
    const dR xLow = sub(px, mul(lx, 0.5f));
    O().fn_1000cd80(wheelBody[2], xLow, yLow, zLow);
    O().fn_1000cd80(wheelBody[3], xLow, yHigh, zLow);
    for (int i = 0; i < 4; i++) {
        S_joint38* j = O().fn_1000d690(w, nullptr);
        wheelJoint[i] = j;
        O().fn_1000d970(j, body, wheelBody[i]);
        const dR* p = O().fn_1000d040(wheelBody[i]);
        O().fn_100165b0(j, p[0], p[1], p[2]);
        O().fn_10016910(j, 0.0, 0.0, 1.0);
        O().fn_10016b60(j, 0.0, 1.0, 0.0);
        O().fn_10016dc0(j, 9, 0.8);
        O().fn_10016dc0(j, 10, 1e-5);
        O().fn_10016dc0(j, 0, 0.0);
        O().fn_10016dc0(j, 1, 0.0);
        O().fn_10016dc0(j, 0x102, 0.0);
        O().fn_10016dc0(j, 0x103, 0.1);
        O().fn_10016dc0(j, 2, 0.0);
        O().fn_10016dc0(j, 3, 0.2);
    }
    len[1] = ly;
    len[0] = lx;
    len[2] = lz;
    cfm = 0.0;
    wheelR = r;
    mu = 10.5;
}

// 0x100095b0 C_vt1003d450 ctor: no collision report
Trimesh* fn_100095b0(Trimesh* e) {
    fn_10007f90(e);
    e->f158 = {0, 0, 0, nullptr};
    e->verts = nullptr;
    e->idx = nullptr;
    e->vcount = 0;
    e->tcount = 0;
    e->collReport = 0;
    e->vtbl = kVtTrimesh;
    return e;
}

fR Trimesh::centroid(int i) const {
    const uint32_t w = i == 0 ? f158.vtbl : i == 1 ? (uint32_t)f158.cap : (uint32_t)f158.count;
    fR f;
    std::memcpy(&f, &w, 4);
    return f;
}
S_trimeshdata* Trimesh::data() const { return reinterpret_cast<S_trimeshdata*>(f158.data); }

static void setCentroid(IVecU32& b, const fR* c) {
    std::memcpy(&b.vtbl, &c[0], 4);
    std::memcpy(&b.cap, &c[1], 4);
    std::memcpy(&b.count, &c[2], 4);
}

// 0x100098d0 vt +0x08 of the trimesh, kinematic MoveTo: no body test; past the radius it moves by speed * dt.
// unreachable in riwc ([S-entvt]: slot +0x08 is called only from unreachable code)
dR Trimesh::v08(const fR* target, fR radius, fR speedArg) {
    fR d[3];
    const dR r = moveDist(target, pos, d);
    const fR dist = (fR)r;
    if (!c0c3(r, radius)) {
        fn_100010d0(d, d, (fR)mul(speedArg, dt));
        const fR* p = v20();
        fR n[3];
        n[0] = (fR)add(p[0], d[0]);
        n[1] = (fR)add(p[1], d[1]);
        n[2] = (fR)add(p[2], d[2]);
        v1c(n);
    }
    return dist;
}

// 0x10009620 C_vt1003d450 dtor body
void Trimesh::fn_10009620() {
    vtbl = kVtTrimesh;
    if (data()) O().fn_1001a8d0(data());
    delete[] idx;
    idx = nullptr;
    delete[] verts;
    verts = nullptr;
    fn_10008370();
}

// 0x10009600 vt +0x18 of the trimesh
Entity* Trimesh::v18(uint8_t flags) {
    fn_10009620();
    if (flags & 1) delete this;
    return this;
}

// 0x10009860 vt +0x1c of the trimesh: the geom to p - centroid as (x, z, y), then pos = p
void Trimesh::v1c(const fR* p) {
    const dR y = sub(p[1], centroid(1));
    const dR z = sub(p[2], centroid(2));
    const dR x = sub(p[0], centroid(0));
    O().fn_1000c8e0(geom, x, z, y);
    if (p != pos) {
        pos[0] = p[0];
        pos[1] = p[1];
        pos[2] = p[2];
    }
}

// 0x10009990 vt +0xc0 of the trimesh, FollowRoute(radius, speed): within the radius (or unordered) the route index
// steps on, modulo the route count (a count of 0 faults), and signals 1. unreachable in riwc: only
// ISekai::FollowRoute 0x1000c080 calls it (from the unreachable World 0x10003720)
dR Trimesh::vc0(fR radius, fR speedArg) {
    if (!route.data) crash("0x10009990 (the route's entry read through a null array)");
    const dR d = v08(route.data[routeIdx].v, radius, speedArg);
    if (c0c3(d, radius)) {
        const int32_t i = routeIdx + 1;
        routeIdx = i;
        if (route.count == 0 || (i == INT32_MIN && route.count == -1)) crash("0x10009990 (idiv by the route count)");
        signal = 1;
        routeIdx = i % route.count;
    }
    return d;
}

// 0x100096b0 the trimesh from [u32 n][n * 3 floats]: vertex i = source vertex n - 1 - i as doubles (x, z, y),
// triangles (3i, 3i+1, 3i+2), pos = the centroid (sums of floats, times r = 1.0f / n left unrounded)
int32_t Trimesh::fn_100096b0(const uint32_t* buf) {
    if (!buf) return kEInvalidArg;
    const uint32_t n = buf[0];
    vcount = n;
    tcount = n / 3;
    idx = new int32_t[(size_t)tcount * 3];
    verts = new dR[(size_t)vcount * 3];
    if (+pos != +g().zero) {
        pos[0] = g().zero[0];
        pos[1] = g().zero[1];
        pos[2] = g().zero[2];
    }
    auto at = [&](uint32_t k) {
        fR f;
        std::memcpy(&f, &buf[k], 4);
        return f;
    };
    for (uint32_t i = 0; i < vcount; i++) {
        const uint32_t s = vcount - i - 1;
        verts[i * 3 + 0] = at(s * 3 + 1);
        verts[i * 3 + 1] = at(s * 3 + 3);
        verts[i * 3 + 2] = at(s * 3 + 2);
        pos[0] = (fR)add(at(s * 3 + 1), pos[0]);
        pos[1] = (fR)add(at(s * 3 + 2), pos[1]);
        pos[2] = (fR)add(at(s * 3 + 3), pos[2]);
    }
    const dR r = div(1.0f, (dR)vcount);
    pos[0] = (fR)mul(r, pos[0]);
    pos[1] = (fR)mul(r, pos[1]);
    pos[2] = (fR)mul(r, pos[2]);
    for (uint32_t t = 0; t < tcount; t++) {
        idx[t * 3 + 0] = (int32_t)(t * 3);
        idx[t * 3 + 1] = (int32_t)(t * 3 + 1);
        idx[t * 3 + 2] = (int32_t)(t * 3 + 2);
    }
    // pos is never the centroid's own storage, so the copy always runs
    setCentroid(f158, pos);
    return 0;
}

// 0x10008a30 IVector<Vec3>::dtor. reached, EH only: reached only through the unwind funclet 0x1003ca4e of an entity ctor's eh map
void fn_10008a30(IVector<Vec3>* v) {
    v->vtbl = kVtVecVec3;
    delete[] v->data;
    v->data = nullptr;
}
// 0x10008a50 IVector<Vec3> scalar deleting dtor (vtbl 0x1003d374 slot 0)
void fn_10008a50(IVector<Vec3>* v, uint8_t flags) {
    fn_10008a30(v);
    if (flags & 1) delete v;
}
// 0x10008a80 IVector<u32> scalar deleting dtor (vtbl 0x1003d370 slot 0)
void fn_10008a80(IVector<uint32_t>* v, uint8_t flags) {
    v->vtbl = kVtVecU32;
    delete[] v->data;
    v->data = nullptr;
    if (flags & 1) delete v;
}

BLOOMOO_NUM_END
}
