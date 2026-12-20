// Sekai.dll's 81 ISekai exports (63 addresses: several names share one stub). "unreachable in riwc" marks an export
// World.dll does not import ([S-noimp]) or imports but calls only from unreachable World code ([S-unexp])
#include "sekai/num.h"
#include "sekai/fpu.h"
#include "sekai/host.h"
#include "sekai/internal.h"
#include "sekai/variant.h"

namespace bloomoo::riwc::sekai {
BLOOMOO_NUM_BEGIN

using namespace fpu;

static Ode& O() { return *ode(); }

// 0x1000a9b0 ISekai::ISekai: a new world (0x44)
ISekai::ISekai() { world = fn_10003880(new World); }

// 0x1000aa20 ISekai::~ISekai: the world's slot 0 with 1
ISekai::~ISekai() {
    if (world) {
        fn_10003940(world, 1);
        world = nullptr;
    }
}

// 0x100012f0 ISekai::operator=: the pointer copied. unreachable in riwc ([S-noimp])
ISekai& ISekai::operator=(const ISekai& o) {
    world = o.world;
    return *this;
}

// 0x1000aa40 Create
int32_t ISekai::Create(const char* path) { return fn_100039e0(world, path); }

// 0x1000aa50 AddBody
int32_t ISekai::AddBody(uint32_t id, fR mass, fR mu, fR friction, fR bounce, fR bounceVel, fR maxVel,
                        int dynamic, int type, fR sx, fR sy, fR sz) {
    const fR size[3] = {sx, sy, sz};
    return fn_10005d80(id, mass, mu, friction, bounce, bounceVel, maxVel, dynamic, type, size);
}

// 0x1000aab0 Release. unreachable in riwc ([S-noimp])
int32_t ISekai::Release() { return fn_10005d40(world); }

// 0x1000aac0 AddForceAt: force (x, z, y) at the point (x, z, y)
int32_t ISekai::AddForceAt(uint32_t id, fR fx, fR fy, fR fz, fR px, fR py, fR pz) {
    Entity* e = lookup(id);
    if (!e) return kEFail;
    if (e->body) O().fn_1000d220(e->body, fx, fz, fy, px, pz, py);
    return 0;
}

// 0x1000ab60 GetCollision(id, other, &b): other among the collisions, searched from the end. unreachable in riwc
// ([S-unexp]: World 0x10002480)
int32_t ISekai::GetCollision(uint32_t id, uint32_t other, bool* out) {
    Entity* e = lookup(id);
    if (!e) return kEFail;
    if (e->f158.count > 0) {
        for (int32_t i = e->f158.count - 1; i >= 0; i--) {
            if (e->f158.data[i] == other) {
                *out = true;
                return 0;
            }
        }
    }
    *out = false;
    return 0;
}

// 0x1000ac00 GetCollision(id, &b): count > 0 (on a trimesh the count is the centroid's z bits)
int32_t ISekai::GetCollision(uint32_t id, bool* out) {
    Entity* e = lookup(id);
    if (!e) return kEFail;
    *out = 0 < e->f158.count;
    return 0;
}

// 0x1000ac70 Start
int32_t ISekai::Start() {
    world->stopped = 0;
    fn_100069b0(world->timer);
    return 0;
}

// 0x1000ac90 Stop: the empty ode stub, stopped, the timer stopped
int32_t ISekai::Stop() {
    O().fn_1001ac70();
    world->stopped = 1;
    fn_10006a60(world->timer);
    return 0;
}

// 0x1000acb0 Step: returns 0, nothing else. unreachable in riwc ([S-noimp])
int32_t ISekai::Step(fR) { return 0; }

// 0x1000acc0 MoveObjects(&dt), `ret 4`: raw = the timer's seconds as a float; nothing for raw "== 0 or unordered";
// the average of the earlier frames replaces raw when 2 * avg < raw and avg > 0.001; the tick, then *out = that dt
int32_t ISekai::MoveObjects(fR* out) {
    World* w = world;
    const dR st = fn_10006b00(w->timer);
    const fR raw = (fR)st;
    // `fst` keeps st0 unrounded for the compare
    if (c3(st, 0.0)) return 0;
    const uint32_t n = ++w->frames;
    w->lastDt = raw;
    const dR avg = div(w->dtSum, (dR)n);
    w->dtSum = (fR)add(raw, w->dtSum);
    fR dt = raw;
    if (c0(add(avg, avg), raw) && !c0c3(avg, 0.001f)) dt = (fR)avg;
    // ric's MoveObjects 0x1000a810 is this body calling its own tick 0x10006da0 (sekai/variant.h)
    if (variant() && variant()->tick)
        variant()->tick(dt);
    else
        fn_10006ef0(dt);
    *out = dt;
    return 0;
}

// 0x1000ad50 SetPosition: vt +0x1c
int32_t ISekai::SetPosition(uint32_t id, fR x, fR y, fR z) {
    const fR p[3] = {x, y, z};
    Entity* e = lookup(id);
    if (!e) return kEFail;
    e->v1c(p);
    return 0;
}

// 0x1000ade0 GetAngle: vt +0x8c
int32_t ISekai::GetAngle(uint32_t id, fR* out) {
    Entity* e = lookup(id);
    if (!e) return kEFail;
    *out = (fR)e->v8c();
    return 0;
}

// 0x1000ae50 GetRotationX. unreachable in riwc ([S-unexp]: World 0x10003830)
int32_t ISekai::GetRotationX(uint32_t id, fR* out) {
    Entity* e = lookup(id);
    if (!e) return kEFail;
    *out = (fR)e->v7c();
    return 0;
}

// 0x1000aeb0 GetRotationY. unreachable in riwc ([S-unexp]: World 0x10003800)
int32_t ISekai::GetRotationY(uint32_t id, fR* out) {
    Entity* e = lookup(id);
    if (!e) return kEFail;
    *out = (fR)e->v80();
    return 0;
}

// 0x1000af20 GetRotationZ
int32_t ISekai::GetRotationZ(uint32_t id, fR* out) {
    Entity* e = lookup(id);
    if (!e) return kEFail;
    *out = (fR)e->v84();
    return 0;
}

// 0x1000af90 GetActive. unreachable in riwc ([S-noimp])
int32_t ISekai::GetActive(uint32_t id, bool* out) {
    Entity* e = lookup(id);
    if (!e) return kEFail;
    *out = e->v28() != 0;
    return 0;
}

// 0x1000aff0 GetPosition: vt +0x20
int32_t ISekai::GetPosition(uint32_t id, fR* x, fR* y, fR* z) {
    Entity* e = lookup(id);
    if (!e) return kEFail;
    const fR* p = e->v20();
    const fR py = p[1], pz = p[2];
    *x = p[0];
    *y = py;
    *z = pz;
    return 0;
}

// 0x1000b080 SetVelocity: the bool is not used; vt +0x54
int32_t ISekai::SetVelocity(uint32_t id, fR x, fR y, fR z, bool) {
    const fR v[3] = {x, y, z};
    Entity* e = lookup(id);
    if (!e) return kEFail;
    e->v54(v);
    return 0;
}

// 0x1000b110 Follow: 0x10008b70 called directly, the float distance to *out. unreachable in riwc ([S-unexp]:
// World 0x100026b0)
int32_t ISekai::Follow(uint32_t id, fR x, fR y, fR z, fR radius, fR blend, fR speed, fR* out) {
    const fR t[3] = {x, y, z};
    Entity* e = lookup(id);
    if (!e) return kEFail;
    *out = (fR)e->fn_10008b70(t, radius, blend, speed);
    return 0;
}

// 0x1000b1b0 FollowPath(radius, blend, speed): 0x10008d50 called directly
int32_t ISekai::FollowPath(uint32_t id, fR radius, fR blend, fR speed, fR* out) {
    Entity* e = lookup(id);
    if (!e) return kEFail;
    *out = (fR)e->fn_10008d50(radius, blend, speed);
    return 0;
}

// 0x1000b220 FindPath: A* from the object's position to (x, y, z) on the mesh into its path (no cost); an empty
// found path signals 1 (vt +0x6c), a failure 2; 0 either way
int32_t ISekai::FindPath(uint32_t id, uint32_t meshId, fR x, fR y, fR z, bool appendGoal) {
    World* w = world;
    const fR to[3] = {x, y, z};
    Entity* e = lookup(id);
    if (!e) return kEFail;
    const fR* from = e->v20();
    if (fn_10001400(&w->meshes, meshId, from, to, &e->path, nullptr, appendGoal ? 1 : 0)) {
        if (e->path.count == 0) e->v6c(1);
        return 0;
    }
    e->v6c(2);
    return 0;
}

// 0x1000b300 GetSpeed: vt +0x60
int32_t ISekai::GetSpeed(uint32_t id, fR* out) {
    Entity* e = lookup(id);
    if (!e) return kEFail;
    *out = (fR)e->v60();
    return 0;
}

// 0x1000b360 GetAllCollisions: the object's +0x158 block (only a vector on the body classes)
int32_t ISekai::GetAllCollisions(uint32_t id, IVecU32** out) {
    Entity* e = lookup(id);
    if (!e) return kEFail;
    *out = &e->f158;
    return 0;
}

// 0x1000b3c0 Load: always loads
int32_t ISekai::Load(const char* path) { return fn_100043a0(world, path); }

// 0x1000b3d0 RemoveObject
int32_t ISekai::RemoveObject(uint32_t id) { return fn_10007970(id); }

// 0x1000b3f0 IsAtGoal: vt +0x70 (read and clear)
int32_t ISekai::IsAtGoal(uint32_t id, uint32_t* out) {
    Entity* e = lookup(id);
    if (!e) return kEFail;
    *out = (uint32_t)e->v70();
    return 0;
}

// 0x1000b450 SetActive: vt +0x24(a, b)
int32_t ISekai::SetActive(uint32_t id, bool a, bool b) {
    Entity* e = lookup(id);
    if (!e) return kEFail;
    e->v24(a, b);
    return 0;
}

// 0x1000b4c0 SetActivePath(meshId, tag, b): every node of the mesh with the tag gets enabled = b (from the last node
// down); the mesh is looked up from the last one
int32_t ISekai::SetActivePath(uint32_t meshId, uint32_t tag, bool b) {
    MeshSet& m = world->meshes;
    int32_t i = m.meshes.count - 1;
    if (i < 0) return kEFail;
    while (m.meshes.data[i]->id != meshId) {
        if (--i < 0) return kEFail;
    }
    Mesh* mesh = m.meshes.data[i];
    if (!mesh) return kEFail;
    for (int32_t k = mesh->nodes.count - 1; k >= 0; k--)
        if (mesh->nodes.data[k].tag == tag) mesh->nodes.data[k].enabled = b;
    return 0;
}

// 0x1000b540 GetMoveDistance: vt +0x74
int32_t ISekai::GetMoveDistance(uint32_t id, fR* out) {
    Entity* e = lookup(id);
    if (!e) return kEFail;
    *out = (fR)e->v74();
    return 0;
}

// 0x1000b5a0 GotoPath. unreachable in riwc ([S-unexp]: World 0x10002e40)
int32_t ISekai::GotoPath(uint32_t id, fR radius, fR* out) {
    Entity* e = lookup(id);
    if (!e) return kEFail;
    *out = (fR)e->fn_10008f70(radius);
    return 0;
}

// 0x1000b610 SetGravity
int32_t ISekai::SetGravity(fR x, fR y, fR z) {
    const fR g3[3] = {x, y, z};
    return fn_10005eb0(g3);
}

// 0x1000b640 SetMaxSpeed. unreachable in riwc ([S-unexp]: World 0x10001570, 0x10001eb0, 0x10002880)
int32_t ISekai::SetMaxSpeed(uint32_t id, fR v) { return fn_10006000(id, nullptr, nullptr, nullptr, nullptr, &v); }

// 0x1000b660 SetBodyDynamics
int32_t ISekai::SetBodyDynamics(uint32_t id, fR mu, fR friction, fR bounce, fR bounceVel, fR maxVel) {
    return fn_10006000(id, &mu, &friction, &bounce, &bounceVel, &maxVel);
}

// 0x1000b690 SetLimit(id, min xyz, max xyz)
int32_t ISekai::SetLimit(uint32_t id, fR minx, fR miny, fR minz, fR maxx, fR maxy, fR maxz) {
    const fR mn[3] = {minx, miny, minz};
    const fR mx[3] = {maxx, maxy, maxz};
    return fn_10005ef0(id, mn, mx);
}

// 0x1000b6e0 SetLimits. unreachable in riwc ([S-noimp])
int32_t ISekai::SetLimits(fR minx, fR miny, fR minz, fR maxx, fR maxy, fR maxz) {
    const fR mn[3] = {minx, miny, minz};
    const fR mx[3] = {maxx, maxy, maxz};
    return fn_10005ed0(mn, mx);
}

// 0x1000b730 SetBodyProperties. unreachable in riwc ([S-unexp]: World 0x100030d0)
int32_t ISekai::SetBodyProperties(uint32_t id, fR mass, fR rx, fR ry, fR rz) {
    return fn_100060b0(id, &mass, &rx, &ry, &rz);
}

// 0x1000b760 AddObject: the int is not used; a dynamic unit sphere. unreachable in riwc ([S-unexp]: World 0x10001570)
int32_t ISekai::AddObject(uint32_t id, int) {
    const fR size[3] = {1.0f, 1.0f, 1.0f};
    return fn_10005d80(id, 1.0f, -1.0f, 0.0f, 0.1f, 0.1f, 0.0f, 1, 2, size);
}

// 0x1000b7b0: E_FAIL. AddMeshWayPoint(id), MoveObject and UseFF. unreachable in riwc ([S-unexp]: World 0x100029b0)
static int32_t fn_1000b7b0() { return kEFail; }
int32_t ISekai::AddMeshWayPoint(uint32_t) { return fn_1000b7b0(); }
int32_t ISekai::MoveObject(uint32_t) { return fn_1000b7b0(); }
int32_t ISekai::UseFF(bool) { return fn_1000b7b0(); }

// 0x1000b7c0 AddForce, also exported as SetForce: adds (x, z, y)
int32_t ISekai::AddForce(uint32_t id, fR x, fR y, fR z) {
    Entity* e = lookup(id);
    if (!e) return kEFail;
    if (e->body) O().fn_1000d160(e->body, x, z, y);
    return 0;
}
int32_t ISekai::SetForce(uint32_t id, fR x, fR y, fR z) { return AddForce(id, x, y, z); }

// 0x1000b850: E_FAIL, the 13 stubs (CollideMesh, EnableMesh, GetMass, GetMaxVelocity, GetRigid, IsMeshColliding,
// IsMeshEnabled, SetAlwaysActive, SetAngle, SetCollisionType, SetDispersion, SetRigid, SetSpeed). unreachable in riwc
// ([S-unexp]: World 0x10002560)
static int32_t fn_1000b850() { return kEFail; }
int32_t ISekai::CollideMesh(uint32_t, bool) { return fn_1000b850(); }
int32_t ISekai::EnableMesh(uint32_t, bool) { return fn_1000b850(); }
int32_t ISekai::GetMass(uint32_t, fR*) { return fn_1000b850(); }
int32_t ISekai::GetMaxVelocity(uint32_t, fR*) { return fn_1000b850(); }
int32_t ISekai::GetRigid(uint32_t, fR*) { return fn_1000b850(); }
int32_t ISekai::IsMeshColliding(uint32_t, bool*) { return fn_1000b850(); }
int32_t ISekai::IsMeshEnabled(uint32_t, bool*) { return fn_1000b850(); }
int32_t ISekai::SetAlwaysActive(uint32_t, bool) { return fn_1000b850(); }
int32_t ISekai::SetAngle(uint32_t, fR) { return fn_1000b850(); }
int32_t ISekai::SetCollisionType(uint32_t, uint32_t) { return fn_1000b850(); }
int32_t ISekai::SetDispersion(uint32_t, fR) { return fn_1000b850(); }
int32_t ISekai::SetRigid(uint32_t, fR) { return fn_1000b850(); }
int32_t ISekai::SetSpeed(uint32_t, fR) { return fn_1000b850(); }

// 0x1000b860: E_FAIL, AddMeshWayPoint(id, x, y, z) and GetRadius. unreachable in riwc ([S-unexp]: World 0x10002970)
static int32_t fn_1000b860() { return kEFail; }
int32_t ISekai::AddMeshWayPoint(uint32_t, fR, fR, fR) { return fn_1000b860(); }
int32_t ISekai::GetRadius(uint32_t, fR*, fR*, fR*) { return fn_1000b860(); }

// 0x1000b870 SetMass. unreachable in riwc ([S-unexp]: World 0x10001570, 0x10001eb0, 0x10002cb0)
int32_t ISekai::SetMass(uint32_t id, fR m) { return fn_100060b0(id, &m, nullptr, nullptr, nullptr); }

// 0x1000b890 SetRadius. unreachable in riwc ([S-unexp]: World 0x10001570, 0x10001eb0)
int32_t ISekai::SetRadius(uint32_t id, fR x, fR y, fR z) { return fn_100060b0(id, nullptr, &x, &y, &z); }

// 0x1000b8b0 Rotate: the int is not used; vt +0x88(deg); every path ends in `mov eax, 0x80004005`. unreachable in riwc
// ([S-unexp]: World 0x10002380)
int32_t ISekai::Rotate(uint32_t id, int, fR deg) {
    Entity* e = lookup(id);
    if (e) e->v88(deg);
    return kEFail;
}

// 0x1000b910 SetCFM. unreachable in riwc ([S-noimp])
int32_t ISekai::SetCFM(uint32_t id, fR cfm) { return fn_10006150(id, cfm); }

// 0x1000b930 SetGravityCenter
int32_t ISekai::SetGravityCenter(uint32_t id, bool b) { return fn_100061b0(id, b); }

// 0x1000b950 SetG
int32_t ISekai::SetG(uint32_t id, dR gv) { return fn_10006210(id, gv); }

// 0x1000b970 Join(id1, id2, anchor xyz, breakForce, lo, hi, axis xyz)
int32_t ISekai::Join(uint32_t id1, uint32_t id2, fR ax, fR ay, fR az, fR breakForce, fR lo, fR hi,
                     fR axx, fR axy, fR axz) {
    const fR anchor[3] = {ax, ay, az};
    const fR axis[3] = {axx, axy, axz};
    return fn_10007de0(id1, id2, anchor, axis, breakForce, lo, hi);
}

// 0x1000b9e0 Join2. unreachable in riwc ([S-unexp]: World 0x10003770)
int32_t ISekai::Join2(uint32_t id1, uint32_t id2, fR ax, fR ay, fR az, fR a1x, fR a1y, fR a1z,
                      fR a2x, fR a2y, fR a2z) {
    const fR anchor[3] = {ax, ay, az};
    const fR axis1[3] = {a1x, a1y, a1z};
    const fR axis2[3] = {a2x, a2y, a2z};
    return fn_10007c00(id1, id2, anchor, axis1, axis2);
}

// 0x1000ba60 JointSteer: vt +0x00. unreachable in riwc ([S-unexp]: World 0x100037c0)
int32_t ISekai::JointSteer(uint32_t id, fR a) {
    Entity* e = lookup(id);
    if (!e) return kEFail;
    e->v00(a);
    return 0;
}

// 0x1000bac0 JointSpeed: vt +0xcc. unreachable in riwc ([S-unexp]: World 0x100037e0)
int32_t ISekai::JointSpeed(uint32_t id, fR v) {
    Entity* e = lookup(id);
    if (!e) return kEFail;
    e->vcc(v);
    return 0;
}

// 0x1000bb30 GetMoveVector: vt +0x78 into a local, then *x, *y, *z (Ghidra garbles it; the listing's fstp at
// 0x1000bba1/0x1000bbaa/0x1000bbb0)
int32_t ISekai::GetMoveVector(uint32_t id, fR* x, fR* y, fR* z) {
    Entity* e = lookup(id);
    if (!e) return kEFail;
    fR v[3];
    e->v78(v);
    *x = v[0];
    *y = v[1];
    *z = v[2];
    return 0;
}

// 0x1000bbc0 AddGravityEx: vt +0xc4
int32_t ISekai::AddGravityEx(uint32_t id, uint32_t other, bool b) {
    Entity* e = lookup(id);
    if (!e) return kEFail;
    e->vc4(other, b);
    return 0;
}

// 0x1000bc30 Break. unreachable in riwc ([S-unexp]: World 0x10003530)
int32_t ISekai::Break(uint32_t id) {
    Entity* e = lookup(id);
    if (!e) return kEFail;
    e->fn_10008780();
    return 0;
}

// 0x1000bc90 ZeroAll. unreachable in riwc ([S-unexp]: World 0x10003550)
int32_t ISekai::ZeroAll(uint32_t id) {
    Entity* e = lookup(id);
    if (!e) return kEFail;
    e->fn_10008810();
    return 0;
}

// 0x1000bcf0 MoveTo: vt +0x08(target, radius, speed) to *out (arg 7). unreachable in riwc ([S-unexp]: World 0x10003570)
int32_t ISekai::MoveTo(uint32_t id, fR x, fR y, fR z, fR radius, fR speed, fR* out) {
    Entity* e = lookup(id);
    if (!e) return kEFail;
    const fR t[3] = {x, y, z};
    *out = (fR)e->v08(t, radius, speed);
    return 0;
}

// 0x1000bd90 MoveToPath: vt +0x04(radius, speed) to *out. unreachable in riwc ([S-unexp]: World 0x10003610)
int32_t ISekai::MoveToPath(uint32_t id, fR radius, fR speed, fR* out) {
    Entity* e = lookup(id);
    if (!e) return kEFail;
    *out = (fR)e->v04(radius, speed);
    return 0;
}

// 0x1000be00 AddToPath: vt +0x0c. unreachable in riwc ([S-unexp]: World 0x10003640)
int32_t ISekai::AddToPath(uint32_t id, fR x, fR y, fR z) {
    Entity* e = lookup(id);
    if (!e) return kEFail;
    const fR p[3] = {x, y, z};
    e->v0c(p);
    return 0;
}

// 0x1000be90 AddWayPoint: appended to the route (grow 10, then twice). unreachable in riwc ([S-unexp]: World 0x100036c0)
int32_t ISekai::AddWayPoint(uint32_t id, fR x, fR y, fR z) {
    Entity* e = lookup(id);
    if (!e) return kEFail;
    IVector<Vec3>& r = e->route;
    if (r.cap == r.count || r.cap == r.count + 1) fn_10002960(&r, r.cap == 0 ? 10 : r.cap * 2);
    fR* p = r.data[r.count++].v;
    p[0] = x;
    p[1] = y;
    p[2] = z;
    return 0;
}

// 0x1000bf50 RemoveWayPoint(id, index): a signed index below the count is removed, else E_FAIL. unreachable in riwc
// ([S-unexp]: World 0x10003700)
int32_t ISekai::RemoveWayPoint(uint32_t id, uint32_t index) {
    Entity* e = lookup(id);
    if (!e) return kEFail;
    IVector<Vec3>& r = e->route;
    if (!((int32_t)index < r.count)) return kEFail;
    if ((int32_t)index <= r.count) {
        for (int32_t i = (int32_t)index; i < r.count - 1; i++) {
            fR* d = r.data[i].v;
            const fR* s = r.data[i + 1].v;
            if (s != d) {
                d[0] = s[0];
                d[1] = s[1];
                d[2] = s[2];
            }
        }
        r.count--;
    }
    return 0;
}

// 0x1000c020 RemoveRoute: count 0, the index kept. unreachable in riwc ([S-noimp])
int32_t ISekai::RemoveRoute(uint32_t id) {
    Entity* e = lookup(id);
    if (!e) return kEFail;
    e->route.count = 0;
    return 0;
}

// 0x1000c080 FollowRoute: vt +0xc0(radius, speed) to *out. unreachable in riwc ([S-unexp]: World 0x10003720)
int32_t ISekai::FollowRoute(uint32_t id, fR radius, fR speed, fR* out) {
    Entity* e = lookup(id);
    if (!e) return kEFail;
    *out = (fR)e->vc0(radius, speed);
    return 0;
}

BLOOMOO_NUM_END
}
