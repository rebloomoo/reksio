// World.dll's ISekai imports on the Sekai port: each import is the export of the same mangled name, called with the
// same arguments (the iat call is a plain __thiscall into Sekai.dll). see sekai_link.h
#include "world/sekai_link.h"

#include "sekai/dll.h"
#include "sekai/sekai.h"
#include "sekai/variant.h"
#include "world/cworld.h"
#include "objects/behaviour.h"
#include "sekai/num.h"

#ifndef BLOOMOO_X87NAN
namespace bloomoo::riwc::sekai::x87nan {
void dllLoad();
}
#endif

namespace bloomoo::riwc::world {
BLOOMOO_NUM_BEGIN

namespace {

#ifdef BLOOMOO_X87NAN
// a float World hands for Sekai to write: Sekai's own number type over it, copied in and back out after the call
struct OutF {
    float* p;
    fR v;
    explicit OutF(float* q) : p(q), v(q ? fR(*q) : fR(0.0f)) {}
    ~OutF() {
        if (p) *p = v.v;
    }
    operator fR*() { return p ? &v : nullptr; }
};
#define OUTF(p) OutF(p)
#else
#define OUTF(p) (p)
#endif

// IVector<unsigned long> as both dlls see the one object: Sekai hands out its own vector (count +0x8, data +0xc) and
// World reads exactly those two fields, from that object (isekai.h's IVectorUL is Sekai's IVecU32)
class LinkedSekai final : public ISekai {
public:
    ~LinkedSekai() override = default;

    HRESULT Create(const char* file) override { return s_.Create(file); }
    HRESULT Load(const char* file) override { return s_.Load(file); }
    HRESULT Start() override { return s_.Start(); }
    HRESULT Stop() override { return s_.Stop(); }
    HRESULT MoveObjects(float* dt) override { return s_.MoveObjects(OUTF(dt)); }
    HRESULT UseFF(bool on) override { return s_.UseFF(on); }
    HRESULT SetGravity(float x, float y, float z) override { return s_.SetGravity(x, y, z); }

    HRESULT AddObject(ulong id, int flags) override { return s_.AddObject(id, flags); }
    HRESULT AddBody(ulong id, float a, float b, float c, float d, float e, float f, int g, int h, float i, float j,
                    float k) override {
        return s_.AddBody(id, a, b, c, d, e, f, g, h, i, j, k);
    }
    HRESULT RemoveObject(ulong id) override { return s_.RemoveObject(id); }

    HRESULT SetPosition(ulong id, float x, float y, float z) override { return s_.SetPosition(id, x, y, z); }
    HRESULT GetPosition(ulong id, float* x, float* y, float* z) override { return s_.GetPosition(id, OUTF(x), OUTF(y), OUTF(z)); }
    HRESULT SetRadius(ulong id, float a, float b, float c) override { return s_.SetRadius(id, a, b, c); }
    HRESULT SetMass(ulong id, float m) override { return s_.SetMass(id, m); }
    HRESULT SetRigid(ulong id, float r) override { return s_.SetRigid(id, r); }
    HRESULT SetMaxSpeed(ulong id, float v) override { return s_.SetMaxSpeed(id, v); }
    HRESULT SetForce(ulong id, float x, float y, float z) override { return s_.SetForce(id, x, y, z); }
    HRESULT GetAngle(ulong id, float* a) override { return s_.GetAngle(id, OUTF(a)); }
    HRESULT SetAngle(ulong id, float a) override { return s_.SetAngle(id, a); }
    HRESULT Rotate(ulong id, int axis, float a) override { return s_.Rotate(id, axis, a); }
    HRESULT SetSpeed(ulong id, float v) override { return s_.SetSpeed(id, v); }
    HRESULT GetSpeed(ulong id, float* v) override { return s_.GetSpeed(id, OUTF(v)); }
    HRESULT GetCollision(ulong id, bool* hit) override { return s_.GetCollision(id, hit); }
    HRESULT GetCollision(ulong id, ulong other, bool* hit) override { return s_.GetCollision(id, other, hit); }
    HRESULT GetAllCollisions(ulong id, IVectorUL** out) override {
        // Sekai's 0x1000b360 writes *out only on success: the object's own vector
        return s_.GetAllCollisions(id, out);
    }
    HRESULT SetDispersion(ulong id, float d) override { return s_.SetDispersion(id, d); }
    HRESULT EnableMesh(ulong id, bool on) override { return s_.EnableMesh(id, on); }
    HRESULT CollideMesh(ulong id, bool on) override { return s_.CollideMesh(id, on); }
    HRESULT IsMeshEnabled(ulong id, bool* on) override { return s_.IsMeshEnabled(id, on); }
    HRESULT IsMeshColliding(ulong id, bool* on) override { return s_.IsMeshColliding(id, on); }
    HRESULT SetVelocity(ulong id, float x, float y, float z, bool flag) override {
        return s_.SetVelocity(id, x, y, z, flag);
    }
    HRESULT Follow(ulong id, float x, float y, float a, float b, float c, float d, float* out) override {
        return s_.Follow(id, x, y, a, b, c, d, OUTF(out));
    }
    HRESULT SetLimit(ulong id, float x1, float y1, float z1, float x2, float y2, float z2) override {
        return s_.SetLimit(id, x1, y1, z1, x2, y2, z2);
    }
    HRESULT SetCollisionType(ulong id, ulong type) override { return s_.SetCollisionType(id, type); }
    HRESULT AddMeshWayPoint(ulong id, float x, float y, float z) override { return s_.AddMeshWayPoint(id, x, y, z); }
    HRESULT AddMeshWayPoint(ulong id) override { return s_.AddMeshWayPoint(id); }

    HRESULT FollowPath(ulong id, float a, float b, float c, float* out) override {
        return s_.FollowPath(id, a, b, c, OUTF(out));
    }
    HRESULT GotoPath(ulong id, float a, float* out) override { return s_.GotoPath(id, a, OUTF(out)); }
    HRESULT FindPath(ulong id, ulong target, float x, float y, float z, bool flag) override {
        return s_.FindPath(id, target, x, y, z, flag);
    }
    HRESULT SetAlwaysActive(ulong id, bool on) override { return s_.SetAlwaysActive(id, on); }
    HRESULT SetActive(ulong id, bool a, bool b) override { return s_.SetActive(id, a, b); }
    HRESULT SetActivePath(ulong id, ulong path, bool on) override { return s_.SetActivePath(id, path, on); }
    HRESULT GetMoveDistance(ulong id, float* d) override { return s_.GetMoveDistance(id, OUTF(d)); }
    HRESULT GetMoveVector(ulong id, float* x, float* y, float* z) override { return s_.GetMoveVector(id, OUTF(x), OUTF(y), OUTF(z)); }
    HRESULT SetBodyProperties(ulong id, float a, float b, float c, float d) override {
        return s_.SetBodyProperties(id, a, b, c, d);
    }
    HRESULT SetBodyDynamics(ulong id, float a, float b, float c, float d, float e) override {
        return s_.SetBodyDynamics(id, a, b, c, d, e);
    }
    HRESULT AddForce(ulong id, float x, float y, float z) override { return s_.AddForce(id, x, y, z); }
    HRESULT AddForceAt(ulong id, float fx, float fy, float fz, float px, float py, float pz) override {
        return s_.AddForceAt(id, fx, fy, fz, px, py, pz);
    }
    HRESULT GetRotationX(ulong id, float* r) override { return s_.GetRotationX(id, OUTF(r)); }
    HRESULT GetRotationY(ulong id, float* r) override { return s_.GetRotationY(id, OUTF(r)); }
    HRESULT GetRotationZ(ulong id, float* r) override { return s_.GetRotationZ(id, OUTF(r)); }
    HRESULT SetGravityCenter(ulong id, bool on) override { return s_.SetGravityCenter(id, on); }
    HRESULT SetG(ulong id, double g) override { return s_.SetG(id, g); }
    HRESULT Join(ulong a, ulong b, float c, float d, float e, float f, float g, float h, float i, float j,
                 float k) override {
        return s_.Join(a, b, c, d, e, f, g, h, i, j, k);
    }
    // ric's 8-argument import: the running Sekai build's export (sekai/variant.h), E_FAIL for one without it
    HRESULT Join(ulong a, ulong b, float c, float d, float e, float f, float g, float h) override {
        const sekai::Variant* v = sekai::variant();
        if (!v || !v->join8) return (HRESULT)0x80004005;
        return v->join8(s_, a, b, c, d, e, f, g, h);
    }
    HRESULT Join2(ulong a, ulong b, float c, float d, float e, float f, float g, float h, float i, float j,
                  float k) override {
        return s_.Join2(a, b, c, d, e, f, g, h, i, j, k);
    }
    HRESULT Break(ulong id) override { return s_.Break(id); }
    HRESULT ZeroAll(ulong id) override { return s_.ZeroAll(id); }
    HRESULT MoveTo(ulong id, float a, float b, float c, float d, float e, float* out) override {
        return s_.MoveTo(id, a, b, c, d, e, OUTF(out));
    }
    HRESULT MoveToPath(ulong id, float a, float b, float* out) override { return s_.MoveToPath(id, a, b, OUTF(out)); }
    HRESULT AddToPath(ulong id, float x, float y, float z) override { return s_.AddToPath(id, x, y, z); }
    HRESULT AddWayPoint(ulong id, float x, float y, float z) override { return s_.AddWayPoint(id, x, y, z); }
    HRESULT RemoveWayPoint(ulong id, ulong n) override { return s_.RemoveWayPoint(id, n); }
    HRESULT FollowRoute(ulong id, float a, float b, float* out) override { return s_.FollowRoute(id, a, b, OUTF(out)); }
    HRESULT AddGravityEx(ulong id, ulong other, bool on) override { return s_.AddGravityEx(id, other, on); }
    HRESULT JointSteer(ulong id, float v) override { return s_.JointSteer(id, v); }
    HRESULT JointSpeed(ulong id, float v) override { return s_.JointSpeed(id, v); }
    HRESULT IsAtGoal(ulong id, ulong* state) override { return s_.IsAtGoal(id, state); }

    const sekai::ISekai& inner() const { return s_; }

private:
    sekai::ISekai s_;  // ??0ISekai@@QAE@XZ / ??1ISekai@@QAE@XZ with this object
};

}  // namespace

#ifndef BLOOMOO_X87NAN
// the x87 nan build of the same (sekai/num.h)
namespace x87nan {
ISekai* newLinkedSekai();
}
#endif

ISekai* newLinkedSekai() {
#ifndef BLOOMOO_X87NAN
    // strict mode makes the world in the x87 nan build: the original's nans, bit for bit. the overlay and the save
    // states follow the world made last
    sekaiX87() = objects::strictMode();
    if (sekaiX87()) return x87nan::newLinkedSekai();
#endif
    return new LinkedSekai();
}

const sekai::ISekai* linkedSekaiOf(const ISekai* s) {
    auto* l = dynamic_cast<const LinkedSekai*>(s);
    return l ? &l->inner() : nullptr;
}

#ifndef BLOOMOO_X87NAN
int loadWorldDll() {
    // Sekai.dll's load, for both builds
    sekai::dllLoad();
    sekai::x87nan::dllLoad();
    return dllEntry(1);
}
#endif

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::world
