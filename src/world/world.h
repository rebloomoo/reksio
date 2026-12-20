#pragma once
// CMC_World, the WORLD script object of RiWC's World.dll (0x110 bytes, vtable 0x10012780). addresses are World.dll's.
// layout and behaviour: decompiled with rea (ghidra) for every function.
// the game makes it through objects/world_riwc_ric.cpp (DLLS=WORLD and CWorld::resolve); nothing in rikn or rikwa reaches it.
#include <cstdint>
#include <string>
#include <vector>

#include "world/host.h"
#include "world/isekai.h"

namespace bloomoo::riwc::world {

// _ftol (MSVCRT.dll import 0x10012630, xp's msvcrt), every float to int World does
int worldFtol(double v);

// the camera sub-object at +0x5c (vtable 0x10013818, one slot: the deleting dtor 0x1000f890). offsets in the comments are
// the camera's own, the world's are 0x5c more
struct Camera {
    float unused1c[4] = {};  // +0x1c..+0x28, zeroed by the ctor, never read
    float minX = 0;          // +0x64
    float maxX = 0;          // +0x68
    float minY = 0;          // +0x6c
    float maxY = 0;          // +0x70
    float widthX = 0;        // +0x74, |maxX - minX|, never read
    float widthY = 0;        // +0x78, |maxY - minY|, never read
    float refX = 0;          // +0x7c, ref object screen x after clamping
    float refY = 0;          // +0x80
    float anchorX = 0;       // +0x84
    float anchorY = 0;       // +0x88
    float offX = 0;          // +0x8c, screen x = offX + sekai x
    float offY = 0;          // +0x90, screen y = offY - sekai y
    float unused94 = 0;      // +0x94, zeroed, never read
    float unused98 = 0;      // +0x98
    float bkgX = 0;          // +0x9c, GETBKGPOSX
    float bkgY = 0;          // +0xa0, GETBKGPOSY
    float unsetA4 = 0;       // +0xa4, never written by World nor read
    float unsetA8 = 0;       // +0xa8
    uint32_t flags = 0;      // +0xac, bit0 scroll x, bit1 scroll y
    uint32_t refId = 0;      // +0xb0, the world's +0x10c, SETREFOBJECT

    Camera();                                  // 0x1000f800
    ~Camera();                                 // 0x1000f8b0
    static void deletingDtor(Camera* self, uint8_t flags);  // 0x1000f890
    void update(float x, float y, float dt);   // 0x1000f8c0
    void setFlags(uint32_t f);                 // 0x1000fa50
    void setBkgSize(float minX, float maxX, float minY, float maxY);  // 0x1000fa60
};

// a LINK record (new 0x18, 0x100029d0)
struct LinkRecord {
    GraphicsObject* gfx = nullptr;  // +0x0
    ulong id = 0;                   // +0x4
    uint32_t flags = 0;             // +0x8, bit0 move the gfx, bit1 signals
    SignalTarget* obj = nullptr;    // +0xc
    float lastSpeed = 0;            // +0x10
    uint8_t paused = 0;             // +0x14
};

class CMC_World {
public:
    // 0x10001000, from a script definition: CWorld::resolve's TYPE=WORLD
    CMC_World(Host& host, Container* container, Element* element);
    // 0x10001190, from an archive (CWorld::serialize id 0x2713): no ISekai, a message box
    struct FromArchive {};
    CMC_World(Host& host, Container* container, FromArchive);
    // 0x10001210
    ~CMC_World();
    // 0x10001170, vtable slot 0
    static CMC_World* deletingDtor(CMC_World* self, uint8_t flags);

    // the vtable overrides: +0x5c getBehavioursList 0x100012f0, +0x60 getRunner 0x100038d0, +0x2c doneFirst 0x10002730
    static std::vector<std::string> getBehavioursList();
    class WorldRunner* getRunner();
    bool doneFirst() const;

    // the wrappers over ISekai and the link and camera glue (one per world.dll function, the address next to each)
    void addObject(ulong id, float x, float y, float z, float r1, float r2, float r3, float mass, float rigid,
                   float maxSpeed);
    void setObjectProperties(ulong id, uint32_t unused, float* x, float* y, float* z, float* r1, float* r2, float* r3,
                             float* mass, float* rigid, float* maxSpeed);
    float moveObjects();
    void setGravity(float x, float y, float z);
    void start();
    void stop();
    int getPositionX(ulong id);
    int getPositionY(ulong id);
    int getPositionZ(ulong id);
    void setForce(ulong id, float x, float y, float z);
    float getAngle(ulong id);
    void setPositionCoord(ulong id, int axis, float v);
    void setAngle(ulong id, float a);
    void rotate(ulong id, int axis, float a);
    void setSpeed(ulong id, float v);
    bool getCollision(ulong id);
    bool getCollision(ulong id, ulong other);
    void setDispersion(ulong id, float d);
    void enableMesh(ulong id, bool on);
    void collideMesh(ulong id, bool on);
    bool isMeshEnabled(ulong id);
    bool isMeshColliding(ulong id);
    void setVelocity(ulong id, float x, float y, float z, bool flag);
    float follow(ulong id, float x, float y, float a, float b, float c, float d);
    void setLimit(ulong id, float x1, float y1, float z1, float x2, float y2, float z2);
    float getSpeed(ulong id);
    void setCollisionType(ulong id, ulong type);
    void setMaxSpeed(ulong id, float v);
    void addMeshWayPoint(ulong id, float x, float y, float z);
    void addMeshWayPoint(ulong id);
    void link(ulong id, GraphicsObject* gfx, SignalTarget* obj, uint32_t flags);
    void unlink(int id);
    void pauseLink(int id, bool flagsMode);
    void resumeLink(int id, bool flagsMode);
    void setMass(ulong id, float m);
    void load(const std::string& file);
    void removeObject(ulong id);
    float followPath(ulong id, float a, float b, float c);
    float gotoPath(ulong id, float a);
    void findPath(ulong id, ulong target, float x, float y, float z, bool flag, bool rel);
    void useFF(bool on);
    void setAlwaysActive(ulong id, bool on);
    void setActive(ulong id, bool a, bool b);
    void setActivePath(ulong id, ulong path, bool on);
    void setPosition(ulong id, float x, float y, float z, bool rel);
    float getMoveDistance(ulong id);
    void setBodyProperties(ulong id, float a, float b, float c, float d);
    void setBodyDynamics(ulong id, float a, float b, float c, float d, float e);
    void addForce(ulong id, float x, float y, float z);
    void addForceAt(ulong id, float fx, float fy, float fz, float px, float py, float pz);
    void addBody(ulong id, float a, float b, float c, float d, float e, float f, int g, int h, float i, float j, float k);
    float getRotationZ(ulong id);
    void setGravityCenter(ulong id, bool on);
    void setG(ulong id, double g);
    void join(ulong a, ulong b, float x, float y, float e, float f, float lo, float hi, float i, float j, float k);
    // ric's link helper 0x100033e0 (world_ric.cpp): the 8-argument ISekai::Join
    void joinRic(ulong a, ulong b, float x, float y, float e, float f, float lo, float hi);
    void getMoveVector(ulong id, float* x, float* y, float* z);
    void breakJoint(ulong id);
    void zeroAll(ulong id);
    float moveTo(ulong id, float a, float b, float c, float d, float e);
    float moveToPath(ulong id, float a, float b);
    void addToPath(ulong id, float x, float y, float z);
    void setRefObject(uint32_t id);
    float getBkgPosX() const;
    float getBkgPosY() const;
    void setMoveFlags(uint32_t flags);
    void setBkgSize(float minX, float maxX, float minY, float maxY);
    void addWayPoint(ulong id, float x, float y, float z);
    void removeWayPoint(ulong id, ulong n);
    float followRoute(ulong id, float a, float b);
    void addGravityEx(ulong id, ulong other, bool on);
    void join2(ulong a, ulong b, float c, float d, float e, float f, float g, float h, float i, float j, float k);
    void jointSteer(ulong id, float v);
    void jointSpeed(ulong id, float v);
    float getRotationY(ulong id);
    float getRotationX(ulong id);
    static SignalTarget* recordTarget(const LinkRecord* rec);  // 0x100038c0

    Host& host() { return host_; }
    ISekai* sekai() const { return sekai_; }
    const Camera& camera() const { return cam_; }
    int linkCount() const { return linkCount_; }
    int linkCapacity() const { return linkCap_; }
    LinkRecord* linkAt(int i) const { return links_[i]; }

    // the link array object at +0x4c (vtable 0x10012810, one slot: the deleting dtor 0x10003880). its non-deleting dtor
    // 0x10003860 runs only from the eh unwind of the inline CMC_World copy (see world.cpp)
    struct LinkArray {
        static void dtor(int32_t cap, LinkRecord**& items);                          // 0x10003860
        static void deletingDtor(int32_t cap, LinkRecord**& items, bool del);        // 0x10003880
    };

private:
    Host& host_;
    ISekai* sekai_ = nullptr;      // +0x48
    int32_t linkCap_ = 0;          // +0x50
    int32_t linkCount_ = 0;        // +0x54
    LinkRecord** links_ = nullptr; // +0x58
    Camera cam_;                   // +0x5c
};

// the shared runner, DAT_1001e490: new 0x18, CMC_Runner base, vtable 0x10012814
class WorldRunner {
public:
    explicit WorldRunner(Host& host);
    ~WorldRunner();  // 0x100038e0 with 0x100045e0
    static WorldRunner* instance();
    static WorldRunner* getOrCreate(Host& host);  // 0x100014f0
    static void destroyInstance();                // the part of 0x10001210 that drops it

    void prepareMthHashSet();  // 0x100079b0
    // CHashtable::get on the method names: the first put of a name wins
    int methodId(const std::string& name) const;
    const std::vector<std::pair<std::string, int>>& methods() const { return methods_; }
    // 0x10007190: run(int id, obj, container, params)
    Result run(int id, CMC_World* obj, Container* container, Params& params);

    Host& host() { return host_; }

private:
    Host& host_;
    std::vector<std::pair<std::string, int>> methods_;  // the CHashtable at +0x10, put order
};

// a method handler of the dispatcher: (runner; obj, container, params)
using Handler = Result (*)(WorldRunner&, CMC_World*, Container*, Params&);
// riwc's jump table 0x10007850 (ids 1..0x55, null for the default)
Handler caseRiwc(int id);

// which World.dll build runs: riwc's (the shared code's own) or another game's whose runner differs (ric:
// runner_ric.cpp). every handler but the ones a build's own caseFor gives is riwc's. null
// keeps riwc's; the engine sets it per game before World.dll loads (objects/world_riwc_ric.cpp)
struct Variant {
    // prepareMthHashSet's puts in order (riwc 0x100079b0; ric 0x10007710)
    const std::pair<const char*, int>* methods;
    int methodCount;
    // the dispatcher's `cmp id-1, <last - 1>; ja default` (riwc 0x55; ric 0x49) and its jump table
    int lastCase;
    Handler (*caseFor)(int id);
};
const Variant*& variant();

// riwc's flip of a script x / y to Sekai's (world.cpp): x - 400.0f, 300.0f - y
float flipX(float x);
float flipY(float y);

}  // namespace bloomoo::riwc::world
