#pragma once
// the 69 imports World.dll takes from Sekai.dll, nothing more. Sekai.dll exports a plain class (ISekai, a 4-byte object whose
// only field points at Sekai's own world); World calls its members through the import table. here it is an abstract
// interface so World's port can run over any Sekai, the real one later and a fake in the tests.
// every method keeps the mangled signature's types: J = long (the hresult, < 0 is a failure), K = unsigned long (an object
// id), M = float, N = double, H = int, _N = bool, PAM = float*, PAK = unsigned long*, PA_N = bool*.
// the iat address of each import is next to it.
#include <cstdint>

namespace bloomoo::riwc::sekai {
struct IVecU32;  // sekai/sekai.h
}

namespace bloomoo::riwc::world {

using HRESULT = int32_t;
using ulong = uint32_t;

// IVector<unsigned long>, Sekai's own vector as GetAllCollisions hands it out: the object's +0x158 block itself
// (Sekai 0x1000b360), not a copy. World reads only the count (+0x8) and the element array (+0xc) and never frees it.
// MOVEOBJECTS reads the count once but the array pointer again for each element (World 0x10001910 / 0x10001914, riwc
// and ric alike), so a signal handler that steps the world again in between sees the object's new collisions
using IVectorUL = sekai::IVecU32;

struct ISekai {
    // ??1ISekai@@QAE@XZ 0x10012754, called (with operator delete) by CMC_World's dtor 0x10001210
    virtual ~ISekai() = default;

    // ?Create@ISekai@@QAEJPBD@Z 0x1001275c
    virtual HRESULT Create(const char* file) = 0;
    // ?Load@ISekai@@QAEJPBD@Z 0x100126a8
    virtual HRESULT Load(const char* file) = 0;
    // ?Start@ISekai@@QAEJXZ 0x1001265c
    virtual HRESULT Start() = 0;
    // ?Stop@ISekai@@QAEJXZ 0x10012660
    virtual HRESULT Stop() = 0;
    // ?MoveObjects@ISekai@@QAEJPAM@Z 0x10012654
    virtual HRESULT MoveObjects(float* dt) = 0;
    // ?UseFF@ISekai@@QAEJ_N@Z 0x100126bc
    virtual HRESULT UseFF(bool on) = 0;
    // ?SetGravity@ISekai@@QAEJMMM@Z 0x10012658
    virtual HRESULT SetGravity(float x, float y, float z) = 0;

    // ?AddObject@ISekai@@QAEJKH@Z 0x1001273c
    virtual HRESULT AddObject(ulong id, int flags) = 0;
    // ?AddBody@ISekai@@QAEJKMMMMMMHHMMM@Z 0x100126e0
    virtual HRESULT AddBody(ulong id, float a, float b, float c, float d, float e, float f, int g, int h, float i, float j,
                            float k) = 0;
    // ?RemoveObject@ISekai@@QAEJK@Z 0x100126ac
    virtual HRESULT RemoveObject(ulong id) = 0;

    // ?SetPosition@ISekai@@QAEJKMMM@Z 0x10012740
    virtual HRESULT SetPosition(ulong id, float x, float y, float z) = 0;
    // ?GetPosition@ISekai@@QAEJKPAM00@Z 0x10012650
    virtual HRESULT GetPosition(ulong id, float* x, float* y, float* z) = 0;
    // ?SetRadius@ISekai@@QAEJKMMM@Z 0x10012744
    virtual HRESULT SetRadius(ulong id, float a, float b, float c) = 0;
    // ?SetMass@ISekai@@QAEJKM@Z 0x10012748
    virtual HRESULT SetMass(ulong id, float m) = 0;
    // ?SetRigid@ISekai@@QAEJKM@Z 0x1001274c
    virtual HRESULT SetRigid(ulong id, float r) = 0;
    // ?SetMaxSpeed@ISekai@@QAEJKM@Z 0x10012750
    virtual HRESULT SetMaxSpeed(ulong id, float v) = 0;
    // ?SetForce@ISekai@@QAEJKMMM@Z 0x10012664
    virtual HRESULT SetForce(ulong id, float x, float y, float z) = 0;
    // ?GetAngle@ISekai@@QAEJKPAM@Z 0x10012668
    virtual HRESULT GetAngle(ulong id, float* a) = 0;
    // ?SetAngle@ISekai@@QAEJKM@Z 0x1001266c
    virtual HRESULT SetAngle(ulong id, float a) = 0;
    // ?Rotate@ISekai@@QAEJKHM@Z 0x10012670
    virtual HRESULT Rotate(ulong id, int axis, float a) = 0;
    // ?SetSpeed@ISekai@@QAEJKM@Z 0x10012674
    virtual HRESULT SetSpeed(ulong id, float v) = 0;
    // ?GetSpeed@ISekai@@QAEJKPAM@Z 0x10012738
    virtual HRESULT GetSpeed(ulong id, float* v) = 0;
    // ?GetCollision@ISekai@@QAEJKPA_N@Z 0x10012730
    virtual HRESULT GetCollision(ulong id, bool* hit) = 0;
    // ?GetCollision@ISekai@@QAEJKKPA_N@Z 0x10012678
    virtual HRESULT GetCollision(ulong id, ulong other, bool* hit) = 0;
    // ?GetAllCollisions@ISekai@@QAEJKPAPAV?$IVector@K@@@Z 0x10012734
    virtual HRESULT GetAllCollisions(ulong id, IVectorUL** out) = 0;
    // ?SetDispersion@ISekai@@QAEJKM@Z 0x1001267c
    virtual HRESULT SetDispersion(ulong id, float d) = 0;
    // ?EnableMesh@ISekai@@QAEJK_N@Z 0x10012680
    virtual HRESULT EnableMesh(ulong id, bool on) = 0;
    // ?CollideMesh@ISekai@@QAEJK_N@Z 0x10012684
    virtual HRESULT CollideMesh(ulong id, bool on) = 0;
    // ?IsMeshEnabled@ISekai@@QAEJKPA_N@Z 0x10012688
    virtual HRESULT IsMeshEnabled(ulong id, bool* on) = 0;
    // ?IsMeshColliding@ISekai@@QAEJKPA_N@Z 0x1001268c
    virtual HRESULT IsMeshColliding(ulong id, bool* on) = 0;
    // ?SetVelocity@ISekai@@QAEJKMMM_N@Z 0x10012690
    virtual HRESULT SetVelocity(ulong id, float x, float y, float z, bool flag) = 0;
    // ?Follow@ISekai@@QAEJKMMMMMMPAM@Z 0x10012694
    virtual HRESULT Follow(ulong id, float x, float y, float a, float b, float c, float d, float* out) = 0;
    // ?SetLimit@ISekai@@QAEJKMMMMMM@Z 0x10012698
    virtual HRESULT SetLimit(ulong id, float x1, float y1, float z1, float x2, float y2, float z2) = 0;
    // ?SetCollisionType@ISekai@@QAEJKK@Z 0x1001269c
    virtual HRESULT SetCollisionType(ulong id, ulong type) = 0;
    // ?AddMeshWayPoint@ISekai@@QAEJKMMM@Z 0x100126a0
    virtual HRESULT AddMeshWayPoint(ulong id, float x, float y, float z) = 0;
    // ?AddMeshWayPoint@ISekai@@QAEJK@Z 0x100126a4
    virtual HRESULT AddMeshWayPoint(ulong id) = 0;

    // ?FollowPath@ISekai@@QAEJKMMMPAM@Z 0x100126b0
    virtual HRESULT FollowPath(ulong id, float a, float b, float c, float* out) = 0;
    // ?GotoPath@ISekai@@QAEJKMPAM@Z 0x100126b4
    virtual HRESULT GotoPath(ulong id, float a, float* out) = 0;
    // ?FindPath@ISekai@@QAEJKKMMM_N@Z 0x100126b8
    virtual HRESULT FindPath(ulong id, ulong target, float x, float y, float z, bool flag) = 0;
    // ?SetAlwaysActive@ISekai@@QAEJK_N@Z 0x100126c0
    virtual HRESULT SetAlwaysActive(ulong id, bool on) = 0;
    // ?SetActive@ISekai@@QAEJK_N0@Z 0x100126c4
    virtual HRESULT SetActive(ulong id, bool a, bool b) = 0;
    // ?SetActivePath@ISekai@@QAEJKK_N@Z 0x100126c8
    virtual HRESULT SetActivePath(ulong id, ulong path, bool on) = 0;
    // ?GetMoveDistance@ISekai@@QAEJKPAM@Z 0x100126cc
    virtual HRESULT GetMoveDistance(ulong id, float* d) = 0;
    // ?GetMoveVector@ISekai@@QAEJKPAM00@Z 0x100126f4
    virtual HRESULT GetMoveVector(ulong id, float* x, float* y, float* z) = 0;
    // ?SetBodyProperties@ISekai@@QAEJKMMMM@Z 0x100126d0
    virtual HRESULT SetBodyProperties(ulong id, float a, float b, float c, float d) = 0;
    // ?SetBodyDynamics@ISekai@@QAEJKMMMMM@Z 0x100126d4
    virtual HRESULT SetBodyDynamics(ulong id, float a, float b, float c, float d, float e) = 0;
    // ?AddForce@ISekai@@QAEJKMMM@Z 0x100126d8
    virtual HRESULT AddForce(ulong id, float x, float y, float z) = 0;
    // ?AddForceAt@ISekai@@QAEJKMMMMMM@Z 0x100126dc
    virtual HRESULT AddForceAt(ulong id, float fx, float fy, float fz, float px, float py, float pz) = 0;
    // ?GetRotationX@ISekai@@QAEJKPAM@Z 0x1001272c
    virtual HRESULT GetRotationX(ulong id, float* r) = 0;
    // ?GetRotationY@ISekai@@QAEJKPAM@Z 0x10012728
    virtual HRESULT GetRotationY(ulong id, float* r) = 0;
    // ?GetRotationZ@ISekai@@QAEJKPAM@Z 0x100126e4
    virtual HRESULT GetRotationZ(ulong id, float* r) = 0;
    // ?SetGravityCenter@ISekai@@QAEJK_N@Z 0x100126e8
    virtual HRESULT SetGravityCenter(ulong id, bool on) = 0;
    // ?SetG@ISekai@@QAEJKN@Z 0x100126ec, the one double World passes
    virtual HRESULT SetG(ulong id, double g) = 0;
    // ?Join@ISekai@@QAEJKKMMMMMMMMM@Z 0x100126f0
    virtual HRESULT Join(ulong a, ulong b, float c, float d, float e, float f, float g, float h, float i, float j,
                         float k) = 0;
    // ?Join@ISekai@@QAEJKKMMMMMM@Z, the import of ric's World.dll (ric Sekai 0x1000b3f0: ids, anchor xyz, break
    // force, lo, hi); riwc's World does not import it and riwc's Sekai has no such export, so a Sekai without it
    // fails the call
    virtual HRESULT Join(ulong a, ulong b, float c, float d, float e, float f, float g, float h) {
        return (HRESULT)0x80004005;
    }
    // ?Join2@ISekai@@QAEJKKMMMMMMMMM@Z 0x1001271c
    virtual HRESULT Join2(ulong a, ulong b, float c, float d, float e, float f, float g, float h, float i, float j,
                          float k) = 0;
    // ?Break@ISekai@@QAEJK@Z 0x100126f8
    virtual HRESULT Break(ulong id) = 0;
    // ?ZeroAll@ISekai@@QAEJK@Z 0x100126fc
    virtual HRESULT ZeroAll(ulong id) = 0;
    // ?MoveTo@ISekai@@QAEJKMMMMMPAM@Z 0x10012700
    virtual HRESULT MoveTo(ulong id, float a, float b, float c, float d, float e, float* out) = 0;
    // ?MoveToPath@ISekai@@QAEJKMMPAM@Z 0x10012704
    virtual HRESULT MoveToPath(ulong id, float a, float b, float* out) = 0;
    // ?AddToPath@ISekai@@QAEJKMMM@Z 0x10012708
    virtual HRESULT AddToPath(ulong id, float x, float y, float z) = 0;
    // ?AddWayPoint@ISekai@@QAEJKMMM@Z 0x1001270c
    virtual HRESULT AddWayPoint(ulong id, float x, float y, float z) = 0;
    // ?RemoveWayPoint@ISekai@@QAEJKK@Z 0x10012710
    virtual HRESULT RemoveWayPoint(ulong id, ulong n) = 0;
    // ?FollowRoute@ISekai@@QAEJKMMPAM@Z 0x10012714
    virtual HRESULT FollowRoute(ulong id, float a, float b, float* out) = 0;
    // ?AddGravityEx@ISekai@@QAEJKK_N@Z 0x10012718
    virtual HRESULT AddGravityEx(ulong id, ulong other, bool on) = 0;
    // ?JointSteer@ISekai@@QAEJKM@Z 0x10012720
    virtual HRESULT JointSteer(ulong id, float v) = 0;
    // ?JointSpeed@ISekai@@QAEJKM@Z 0x10012724
    virtual HRESULT JointSpeed(ulong id, float v) = 0;
    // ?IsAtGoal@ISekai@@QAEJKPAK@Z 0x1001264c
    virtual HRESULT IsAtGoal(ulong id, ulong* state) = 0;
};

// ??0ISekai@@QAE@XZ 0x10012758 is the 69th import: World does operator new(4) and runs it (0x10001115). the port has no
// constructor import, the host's newSekai() stands for new + ISekai::ISekai (host.h)

}  // namespace bloomoo::riwc::world
