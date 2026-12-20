#pragma once
// Sekai.dll's wrapper layer (riwc), ported from the rea ghidra decompile and listings of RiWC-Patched/Sekai.dll.
// structs keep the dll's fields in its order with the offset in a comment; pointers are the host's width, so
// only the order is the dll's. functions are named by their address (fn_<addr>) where the binary shows no
// name. "unreachable in riwc" marks what no riwc script reaches, with the xrefs.
// the ode and opcode code behind the wrapper sits behind ode.h
#include "sekai/num.h"
#include "sekai/ode.h"

#include <cstdint>
#include <cstdio>
#include <string>

namespace bloomoo::riwc::sekai {
BLOOMOO_NUM_BEGIN

// the dll's vtable addresses, kept in the vtbl slot of the structs that have one
enum Vtbl : uint32_t {
    kVtMeshSet = 0x1003d0a4,
    kVtVecMesh = 0x1003d0a8,
    kVtVecNode = 0x1003d0ac,
    kVtVecPtr = 0x1003d0b0,
    kVtVecFloat = 0x1003d0b8,
    kVtCar = 0x1003d0bc,
    kVtWorld = 0x1003d1a4,
    kVtVecEdge = 0x1003d1a8,
    kVtVecNode16 = 0x1003d1ac,
    kVtVecProperty = 0x1003d1b0,
    kVtVecCmd = 0x1003d210,
    kVtCString = 0x1003d220,
    kVtProperty = 0x1003d224,
    kVtArg = 0x1003d274,
    kVtTimer = 0x1003d278,
    kVtCmd = 0x1003d288,
    kVtVecArg = 0x1003d28c,
    kVtVecObject = 0x1003d290,
    kVtFactory = 0x1003d294,
    kVtEntity = 0x1003d2a0,
    kVtVecU32 = 0x1003d370,
    kVtVecVec3 = 0x1003d374,
    kVtBody = 0x1003d37c,
    kVtTrimesh = 0x1003d450,
    kVtHelper = 0x1003d520,
};

constexpr int32_t kEFail = (int32_t)0x80004005;
constexpr int32_t kEInvalidArg = (int32_t)0x80070057;

// IVector<T>: +0 vtbl, +4 cap, +8 count, +0xc data. each instantiation's functions are their own in the dll
template <class T>
struct IVector {
    uint32_t vtbl = 0;
    int32_t cap = 0;
    int32_t count = 0;
    T* data = nullptr;
};

struct Vec3 {
    fR v[3];
};

struct Node;
struct Mesh;
class Entity;

// Node, 0x44 (ctor 0x100028c0)
struct Node {
    fR pos[3] = {0, 0, 0};  // +0x00 host coordinates, no swizzle
    uint32_t tag = 0;          // +0x0c (v4 files; SetActivePath)
    uint8_t enabled = 0;       // +0x10
    uint8_t open = 0;          // +0x11
    uint8_t closed = 0;        // +0x12
    fR g = 0, h = 0, f = 0; // +0x14, +0x18, +0x1c
    IVector<Node*> nb;         // +0x20 neighbours
    IVector<fR> cost;       // +0x30 edge costs
    Node* parent = nullptr;    // +0x40
};

// Mesh, 0x24 (built by 0x10001c40)
struct Mesh {
    uint32_t id = 0;           // +0x00
    IVector<Node> nodes;       // +0x04, an array made with new[] (the count sits before it)
    IVector<Node*> open;       // +0x14 the open list
};

// C_vt1003d0a4, the world's waypoint meshes (world +0x18)
struct MeshSet {
    uint32_t vtbl = 0;         // +0x00
    IVector<Mesh*> meshes;     // +0x04
    uint8_t loaded = 0;        // +0x14
};

// the loader's records
struct Node16 {
    fR pos[3];
    uint32_t tag;
};
struct Edge {
    uint32_t from, to, flags;
};

// CString {vtbl, char*, len} over malloc/free
struct CString {
    uint32_t vtbl = 0;
    char* p = nullptr;
    uint32_t len = 0;
};

// Property, 0x10
struct Property {
    uint32_t vtbl = 0;         // +0x00
    char* name = nullptr;      // +0x04
    int32_t type = 0;          // +0x08 0 int, 1 float, 2 string
    void* value = nullptr;     // +0x0c 4 bytes for 0 and 1, the string for 2
};

// the property block 0x10005610 fills (a caller's stack struct)
struct PropBlock {
    uint32_t id = 0;           // +0x00
    uint32_t type = 0;         // +0x04
    fR pos[3] = {0, 0, 0};  // +0x08
    fR rot[3] = {0, 0, 0};  // +0x14
    fR size[3] = {0, 0, 0}; // +0x20
    IVector<Property> props;   // +0x2c, an array made with new[]
};

// Arg, 0xc
struct Arg {
    uint32_t vtbl = 0;         // +0x00
    union {
        int32_t i;
        fR f;
        char* s;
    } v{};                     // +0x04
    int32_t type = 0;          // +0x08 0 int, 1 float, 2 string
};

// Cmd, 0x24
struct Cmd {
    uint32_t vtbl = 0;         // +0x00
    CString name;              // +0x04
    IVector<Arg> args;         // +0x10
    uint32_t f20 = 0;          // +0x20 copied by 0x1000a260, never set
};

BLOOMOO_NUM_END
// the +0x158 block. C_vt1003d37c keeps its collision ids here (IVector<u32>); C_vt1003d450 keeps the centroid in
// the first three words and its trimesh data in the last, and the exports that read it as a vector read those.
// no number in it: one type for both builds (sekai/num.h), the one World's view is (world/isekai.h)
struct IVecU32 {
    uint32_t vtbl = 0;         // +0x158
    int32_t cap = 0;           // +0x15c
    int32_t count = 0;         // +0x160
    uint32_t* data = nullptr;  // +0x164
};
BLOOMOO_NUM_BEGIN

// C_vt1003d2a0, the entity base (ctor 0x10007f90). the virtuals are the 0x34 slots of the vtables, by offset
class Entity {
public:
    virtual ~Entity() = default;

    virtual void v00(fR a);                                  // 0x100086b0 JointSteer
    virtual dR v04(fR radius, fR speed);              // 0x10008980 MoveToPath
    virtual dR v08(const fR* target, fR radius, fR speed);  // 0x100088e0 MoveTo
    virtual void v0c(const fR* p);                           // 0x10008880 AddToPath
    virtual void v10(uint32_t other);                           // 0x100080b0
    virtual void v14();                                         // 0x100080c0
    virtual Entity* v18(uint8_t flags);                         // 0x10008350 scalar deleting dtor
    virtual void v1c(const fR* p);                           // 0x10002ab0 SetPosition
    virtual fR* v20();                                       // 0x10002b30
    virtual void v24(uint8_t a, uint8_t b);                     // 0x10002b40
    virtual uint8_t v28();                                      // 0x10002b60
    virtual uint8_t v2c();                                      // 0x10002b70
    virtual void v30();                                         // 0x10002b80
    virtual void v34();                                         // 0x10002b90
    virtual void v38(uint32_t id);                              // 0x10002ba0
    virtual uint32_t v3c();                                     // 0x10002bb0
    virtual uint32_t* v40();                                    // 0x10002bc0
    virtual void v44(int32_t dynamic);                          // 0x10002bd0
    virtual int32_t v48();                                      // 0x10002be0
    virtual void v4c(int32_t type);                             // 0x10002bf0
    virtual int32_t v50();                                      // 0x10002c00
    virtual void v54(const fR* v);                           // 0x100080d0 SetVelocity
    virtual void v58(fR* out);                               // 0x10002c10
    virtual void v5c(fR* out);                               // 0x10002c50 GetDirection
    virtual dR v60();                                       // 0x10002d00 GetSpeed
    virtual void v64();                                         // 0x10002d30 damping
    virtual void v68();                                         // 0x10008180
    virtual void v6c(int32_t s);                                // 0x10002de0
    virtual int32_t v70();                                      // 0x10002df0
    virtual dR v74();                                       // 0x10002e00 GetMoveDistance
    virtual void v78(fR* out);                               // 0x10002e20 GetMoveVector
    virtual dR v7c();                                       // 0x10002e50 GetRotationX
    virtual dR v80();                                       // 0x10002e80 GetRotationY
    virtual dR v84();                                       // 0x10002eb0 GetRotationZ
    virtual void v88(fR deg);                                // 0x100082d0 Rotate
    virtual dR v8c();                                       // 0x10002ee0 GetAngle
    virtual void v90(fR v);                                  // 0x10002f20
    virtual void v94(fR v);                                  // 0x10002f50
    virtual dR v98();                                       // 0x10002f80
    virtual dR v9c();                                       // 0x10002f90
    virtual void va0(fR v);                                  // 0x10002fa0
    virtual dR va4();                                       // 0x10002fd0
    virtual void va8(S_body250* b);                             // 0x10002fe0
    virtual S_body250* vac();                                   // 0x10002ff0
    virtual void vb0(S_geom68* g);                              // 0x10003000
    virtual S_geom68* vb4();                                    // 0x10003010
    virtual void vb8(fR x, fR y, fR z);                // 0x10003020 SetRadius
    virtual void vbc(fR dt);                                 // 0x100030a0
    virtual dR vc0(fR radius, fR speed);              // 0x100030b0 FollowRoute
    virtual void vc4(uint32_t id, uint8_t add);                 // 0x100030c0 AddGravityEx
    virtual uint8_t vc8(uint32_t id);                           // 0x100031e0
    virtual void vcc(fR v);                                  // 0x10008740 JointSpeed

    // the non-virtual members of the hierarchy
    void fn_10008370();                                         // dtor body
    void fn_10008440(dR mass);                              // SetMass
    void fn_10008550(Entity* other);                            // gravity centre pull
    void fn_10008610(uint8_t b);
    void fn_10008620(dR g);
    void fn_10008640(S_joint38* j, fR breakForce);
    void fn_10008780();                                         // Break
    uint8_t fn_100087b0(fR a, fR b, fR c);             // the joint-break test
    void fn_10008810();                                         // ZeroAll
    dR fn_10008b70(const fR* target, fR radius, fR blend, fR speed);  // Follow
    dR fn_10008d50(fR radius, fR blend, fR speed); // FollowPath
    dR fn_10008f70(fR radius);                           // GotoPath

    uint32_t vtbl = kVtEntity;     // +0x00 the dll's, for the record
    uint32_t f04 = 0;              // +0x04 never set
    uint32_t id = 0;               // +0x08
    int32_t dynamic = 0;           // +0x0c
    int32_t type = 0;              // +0x10 0 box, 1 capped cylinder, 2 sphere, 3 trimesh, 4 car
    int32_t signal = 0;            // +0x14 IsAtGoal's: 1 reached, 2 FindPath failed
    uint8_t active = 0;            // +0x18
    uint8_t limitOn = 0;           // +0x19
    uint8_t collReport = 0;        // +0x1a
    uint8_t gravCenter = 0;        // +0x1b
    S_body250* body = nullptr;     // +0x1c
    S_geom68* geom = nullptr;      // +0x20
    S_joint38* joint = nullptr;    // +0x24
    dR mu = 0;                 // +0x28
    dR bounce = 0;             // +0x30
    dR bounceVel = 0;          // +0x38
    dR cfm = 0;                // +0x40
    dR maxVel = 0;             // +0x48
    dR friction = 0;           // +0x50
    fR mass = 0;                // +0x58
    uint32_t f5c = 0;              // +0x5c never set
    dR G = 0;                  // +0x60
    fR pos[3] = {0, 0, 0};      // +0x68
    fR prev[3] = {0, 0, 0};     // +0x74
    fR limMax[3] = {0, 0, 0};   // +0x80
    fR limMin[3] = {0, 0, 0};   // +0x8c
    S_feedback fb{};               // +0x98
    fR speed = 0;               // +0x118
    fR dt = 0;                  // +0x11c
    fR breakForce = 0;          // +0x120
    IVector<Vec3> path;            // +0x124
    IVector<Vec3> route;           // +0x134
    IVector<uint32_t> gravEx;      // +0x144
    int32_t routeIdx = 0;          // +0x154
    IVecU32 f158;                  // +0x158 (both complete classes have it)

protected:
    Entity() = default;
};
void fn_10007f90(Entity* e);  // the base ctor's stores

// C_vt1003d37c: box, capped cylinder, sphere (ctor 0x10008ab0, 0x168 bytes)
class Body : public Entity {
public:
    void v10(uint32_t other) override;  // 0x10003210
    void v14() override;                // 0x100032d0
    Entity* v18(uint8_t flags) override;  // 0x10008ae0
    void fn_10008b00();
};
Body* fn_10008ab0(Body* e);

// C_vt1003d0bc: the car (ctor 0x10002a60, 0x1b0 bytes); unreachable in riwc
class Car : public Body {
public:
    Entity* v18(uint8_t flags) override;  // 0x10003450
    void v54(const fR* v) override;    // 0x10003380
    void v68() override;                  // 0x10003400
    void v88(fR a) override;           // 0x100032e0
    void fn_10003470();
    void fn_10003480(S_world40* w, S_space80* s, fR lx, fR ly, fR lz, fR r, fR mass, fR px,
                     fR py, fR pz);

    fR steer = 0;                      // +0x168
    fR wheelSpeed = 0;                 // +0x16c
    fR len[3] = {0, 0, 0};             // +0x170 chassis lengths (ode x, y, z)
    fR wheelR = 0;                     // +0x17c
    S_geom68* wheelGeom[4] = {};          // +0x180
    S_body250* wheelBody[4] = {};         // +0x190
    S_joint38* wheelJoint[4] = {};        // +0x1a0
};
Car* fn_10002a60(Car* e);

// C_vt1003d450: the static trimesh (ctor 0x100095b0, 0x178 bytes). +0x158..+0x164 are f158's words
class Trimesh : public Entity {
public:
    dR v08(const fR* target, fR radius, fR speed) override;  // 0x100098d0
    Entity* v18(uint8_t flags) override;  // 0x10009600
    void v1c(const fR* p) override;    // 0x10009860
    dR vc0(fR radius, fR speed) override;  // 0x10009990
    void fn_10009620();
    int32_t fn_100096b0(const uint32_t* buf);

    fR centroid(int i) const;          // +0x158 + 4i
    S_trimeshdata* data() const;          // +0x164
    dR* verts = nullptr;              // +0x168 3 doubles per vertex
    int32_t* idx = nullptr;               // +0x16c
    uint32_t vcount = 0;                  // +0x170
    uint32_t tcount = 0;                  // +0x174
};
Trimesh* fn_100095b0(Trimesh* e);

// C_vt1003d278, the timer (ctor 0x10006920, 0x48 bytes)
struct Timer {
    uint32_t vtbl = 0;         // +0x00
    int64_t freq = 0;          // +0x08
    uint8_t stopped = 0;       // +0x10
    uint8_t qpf = 0;           // +0x11
    uint8_t f12 = 0;           // +0x12
    int64_t stopStamp = 0;     // +0x18
    int64_t last = 0;          // +0x20
    int64_t paused = 0;        // +0x28
    dR lastSec = 0;        // +0x30
    dR pausedSec = 0;      // +0x38
    dR stopSec = 0;        // +0x40
};
Timer* fn_10006920(Timer* t);
Timer* fn_10006990(Timer* t, uint8_t flags);
void fn_100069b0(Timer* t);
void fn_10006a60(Timer* t);
dR fn_10006b00(Timer* t);

// C_vt1003d1a4, the world behind ISekai (ctor 0x10003880, 0x44 bytes)
struct World {
    uint32_t vtbl = 0;         // +0x00
    uint8_t stopped = 0;       // +0x04
    uint32_t frames = 0;       // +0x08
    fR lastDt = 0;          // +0x0c
    fR dtSum = 0;           // +0x10
    uint8_t f14 = 0;           // +0x14
    MeshSet meshes;            // +0x18
    uint8_t loaded = 0;        // +0x30
    uint32_t f34[3] = {};      // +0x34 never set
    Timer* timer = nullptr;    // +0x40
    // not the dll's (save states, sekai_state.cpp): the file of the last Load that got past its magic, and that
    // Load's result. nothing of the wrapper reads them
    std::string sekPath;
    int32_t sekResult = 0;
};
World* fn_10003880(World* w);
World* fn_10003940(World* w, uint8_t flags);
void fn_10003960(World* w);
int32_t fn_100039e0(World* w, const char* path);
int32_t fn_100043a0(World* w, const char* path);
int32_t fn_10005be0(World* w, std::FILE* f);
int32_t fn_10005c90(World* w, std::FILE* f);
int32_t fn_10005d40(World* w);
// save states: Release 0x10005d40 deleted this world's timer and the pointer is still held
bool timerReleased(const World* w);

// C_vt1003d294, the factory singleton
struct Factory {
    uint32_t vtbl = 0;
};
Factory* fn_10006c80(Factory* f);
Factory* fn_10006cc0(Factory* f, uint8_t flags);
Entity* fn_100074e0(uint32_t id, fR mass, fR mu, fR friction, fR bounce, fR bounceVel,
                    fR maxVel, int32_t dynamic, int32_t type, const fR* size);

// the dll's globals
struct Globals {
    Factory* factory = nullptr;            // 0x10040600
    uint8_t simInit = 0;                   // 0x10040604
    S_geom68* planes[6] = {};              // 0x10040608
    uint8_t planesValid = 0;               // 0x10040620
    IVector<Entity*>* objects = nullptr;   // 0x10040624
    S_world40* world = nullptr;            // 0x10040628
    S_space80* space = nullptr;            // 0x1004062c
    S_jgroup* group = nullptr;             // 0x10040630
    fR zero[3] = {0, 0, 0};             // 0x10040638 zero in the file, never written
    uint32_t helper = 0;                   // 0x10040644
    uint32_t helperDone = 0;               // 0x10040648
    // not the dll's (save states): the world whose Load made the simulation that is there now
    World* sekOwner = nullptr;
};
Globals& g();
// the initterm table 0x1003f000..0x1003f024 as far as the wrapper's two statics go
void fn_10007f70();
void fn_100099f0();
void fn_10009a10();

// the simulation
int32_t fn_10005d80(uint32_t id, fR mass, fR mu, fR friction, fR bounce, fR bounceVel,
                    fR maxVel, int32_t dynamic, int32_t type, const fR* size);
int32_t fn_10005eb0(const fR* g3);
int32_t fn_10005ed0(const fR* mn, const fR* mx);
int32_t fn_10005ef0(uint32_t id, const fR* mn, const fR* mx);
int32_t fn_10006000(uint32_t id, const fR* mu, const fR* friction, const fR* bounce, const fR* bounceVel,
                    const fR* maxVel);
int32_t fn_100060b0(uint32_t id, const fR* mass, const fR* rx, const fR* ry, const fR* rz);
int32_t fn_10006150(uint32_t id, fR cfm);
int32_t fn_100061b0(uint32_t id, uint8_t b);
int32_t fn_10006210(uint32_t id, dR g);
int32_t fn_10006d70(const fR* gravity);
void fn_10006e70();
void fn_10006ef0(fR dt);
void fn_10007100(void* data, S_geom68* o1, S_geom68* o2);
void fn_10007940();
int32_t fn_10007970(uint32_t id);
void fn_10007a00(const fR* g3);
void fn_10007a40(const fR* mn, const fR* mx);
int32_t fn_10007c00(uint32_t id1, uint32_t id2, const fR* anchor, const fR* axis1, const fR* axis2);
int32_t fn_10007de0(uint32_t id1, uint32_t id2, const fR* anchor, const fR* axis, fR breakForce, fR lo,
                    fR hi);

// the vector math helpers
void fn_10001000(fR* dst, const fR* src);
void fn_10001020(const fR* v, fR* out, fR s);
dR fn_10001050(const fR* a, const fR* b);
dR fn_10001090(const fR* a, const fR* b);
void fn_100010d0(fR* out, const fR* v, fR s);
dR fn_100011c0(fR x, fR lo, fR hi);
void fn_100011f0(fR* plane, const fR* p, const fR* n);
void fn_100012d0(fR* v, fR x, fR y, fR z);
void fn_100019a0(const fR* v, fR* out, const fR* b);
void fn_100019d0(fR* out, const fR* v);
uint8_t fn_100054f0(const fR* a, const fR* b);
void fn_10008f10(const fR* v, fR* out, const fR* b);
void fn_10008f40(fR* out, fR s, const fR* v);

// the waypoint meshes and A*
MeshSet* fn_10001300(MeshSet* m);
MeshSet* fn_10001320(MeshSet* m, uint8_t flags);
void fn_10001340(MeshSet* m);
uint8_t fn_10001400(MeshSet* m, uint32_t meshId, const fR* from, const fR* to, IVector<Vec3>* path,
                    fR* cost, uint8_t appendGoal);
int32_t fn_10001a80(Node* const* a, Node* const* b);
void fn_10001ac0(MeshSet* m);
Node* fn_10001ad0(Mesh* mesh, const fR* p);
void fn_10001b60(MeshSet* m);
void fn_10001bb0(Mesh* mesh);
void fn_10001c40(MeshSet* m, uint32_t id, IVector<Node16>* nodes, IVector<Edge>* edges);

// ISekai: its only field is the world; every export is __thiscall and returns an hresult
class ISekai {
public:
    ISekai();                                                   // 0x1000a9b0
    ~ISekai();                                                  // 0x1000aa20
    ISekai& operator=(const ISekai& o);                         // 0x100012f0
    ISekai(const ISekai&) = delete;

    int32_t AddBody(uint32_t id, fR mass, fR mu, fR friction, fR bounce, fR bounceVel, fR maxVel,
                 int dynamic, int type, fR sx, fR sy, fR sz);
    int32_t AddForce(uint32_t id, fR x, fR y, fR z);
    int32_t AddForceAt(uint32_t id, fR fx, fR fy, fR fz, fR px, fR py, fR pz);
    int32_t AddGravityEx(uint32_t id, uint32_t other, bool b);
    int32_t AddMeshWayPoint(uint32_t id);
    int32_t AddMeshWayPoint(uint32_t id, fR x, fR y, fR z);
    int32_t AddObject(uint32_t id, int i);
    int32_t AddToPath(uint32_t id, fR x, fR y, fR z);
    int32_t AddWayPoint(uint32_t id, fR x, fR y, fR z);
    int32_t Break(uint32_t id);
    int32_t CollideMesh(uint32_t id, bool b);
    int32_t Create(const char* path);
    int32_t EnableMesh(uint32_t id, bool b);
    int32_t FindPath(uint32_t id, uint32_t meshId, fR x, fR y, fR z, bool appendGoal);
    int32_t Follow(uint32_t id, fR x, fR y, fR z, fR radius, fR blend, fR speed, fR* out);
    int32_t FollowPath(uint32_t id, fR radius, fR blend, fR speed, fR* out);
    int32_t FollowRoute(uint32_t id, fR radius, fR speed, fR* out);
    int32_t GetActive(uint32_t id, bool* out);
    int32_t GetAllCollisions(uint32_t id, IVecU32** out);
    int32_t GetAngle(uint32_t id, fR* out);
    int32_t GetCollision(uint32_t id, uint32_t other, bool* out);
    int32_t GetCollision(uint32_t id, bool* out);
    int32_t GetMass(uint32_t id, fR* out);
    int32_t GetMaxVelocity(uint32_t id, fR* out);
    int32_t GetMoveDistance(uint32_t id, fR* out);
    int32_t GetMoveVector(uint32_t id, fR* x, fR* y, fR* z);
    int32_t GetPosition(uint32_t id, fR* x, fR* y, fR* z);
    int32_t GetRadius(uint32_t id, fR* x, fR* y, fR* z);
    int32_t GetRigid(uint32_t id, fR* out);
    int32_t GetRotationX(uint32_t id, fR* out);
    int32_t GetRotationY(uint32_t id, fR* out);
    int32_t GetRotationZ(uint32_t id, fR* out);
    int32_t GetSpeed(uint32_t id, fR* out);
    int32_t GotoPath(uint32_t id, fR radius, fR* out);
    int32_t IsAtGoal(uint32_t id, uint32_t* out);
    int32_t IsMeshColliding(uint32_t id, bool* out);
    int32_t IsMeshEnabled(uint32_t id, bool* out);
    int32_t Join2(uint32_t id1, uint32_t id2, fR ax, fR ay, fR az, fR a1x, fR a1y, fR a1z,
               fR a2x, fR a2y, fR a2z);
    int32_t Join(uint32_t id1, uint32_t id2, fR ax, fR ay, fR az, fR breakForce, fR lo, fR hi,
              fR axx, fR axy, fR axz);
    // ric's 8-argument Join 0x1000b3f0 (sim_ric.cpp); riwc's Sekai has no such export
    int32_t Join(uint32_t id1, uint32_t id2, fR ax, fR ay, fR az, fR breakForce, fR lo, fR hi);
    int32_t JointSpeed(uint32_t id, fR v);
    int32_t JointSteer(uint32_t id, fR a);
    int32_t Load(const char* path);
    int32_t MoveObject(uint32_t id);
    int32_t MoveObjects(fR* dt);
    int32_t MoveTo(uint32_t id, fR x, fR y, fR z, fR radius, fR speed, fR* out);
    int32_t MoveToPath(uint32_t id, fR radius, fR speed, fR* out);
    int32_t Release();
    int32_t RemoveObject(uint32_t id);
    int32_t RemoveRoute(uint32_t id);
    int32_t RemoveWayPoint(uint32_t id, uint32_t index);
    int32_t Rotate(uint32_t id, int i, fR deg);
    int32_t SetActive(uint32_t id, bool a, bool b);
    int32_t SetActivePath(uint32_t meshId, uint32_t tag, bool b);
    int32_t SetAlwaysActive(uint32_t id, bool b);
    int32_t SetAngle(uint32_t id, fR a);
    int32_t SetBodyDynamics(uint32_t id, fR mu, fR friction, fR bounce, fR bounceVel, fR maxVel);
    int32_t SetBodyProperties(uint32_t id, fR mass, fR rx, fR ry, fR rz);
    int32_t SetCFM(uint32_t id, fR cfm);
    int32_t SetCollisionType(uint32_t id, uint32_t t);
    int32_t SetDispersion(uint32_t id, fR d);
    int32_t SetForce(uint32_t id, fR x, fR y, fR z);
    int32_t SetG(uint32_t id, dR g);
    int32_t SetGravity(fR x, fR y, fR z);
    int32_t SetGravityCenter(uint32_t id, bool b);
    int32_t SetLimit(uint32_t id, fR minx, fR miny, fR minz, fR maxx, fR maxy, fR maxz);
    int32_t SetLimits(fR minx, fR miny, fR minz, fR maxx, fR maxy, fR maxz);
    int32_t SetMass(uint32_t id, fR m);
    int32_t SetMaxSpeed(uint32_t id, fR v);
    int32_t SetPosition(uint32_t id, fR x, fR y, fR z);
    int32_t SetRadius(uint32_t id, fR x, fR y, fR z);
    int32_t SetRigid(uint32_t id, fR r);
    int32_t SetSpeed(uint32_t id, fR s);
    int32_t SetVelocity(uint32_t id, fR x, fR y, fR z, bool b);
    int32_t Start();
    int32_t Step(fR dt);
    int32_t Stop();
    int32_t UseFF(bool b);
    int32_t ZeroAll(uint32_t id);

    World* world = nullptr;    // +0x00
};

// the lookup every export inlines: the object list from the last element down, compared through vt +0x3c;
// the last one added wins when ids repeat. nullptr when nothing has the id
Entity* lookup(uint32_t id);

BLOOMOO_NUM_END
}
