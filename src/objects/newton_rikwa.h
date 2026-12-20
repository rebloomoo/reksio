#pragma once
// the part of Newton.dll that RiKWA's RTYPE reaches, addresses in newton_rikwa.cpp
#include "engine/state/io.h"

#include <cstdint>
#include <cstdio>
#include <functional>
#include <map>
#include <vector>

namespace bloomoo::objects::newton {

struct Body;
struct Joint;
struct GridCell;

// a joint's end on a body's ring, Newton 0x10007f70
struct Node {
    Node* twin = nullptr;  // +0
    Node* next = nullptr;  // +4
    Node* prev = nullptr;  // +8
    Body* other = nullptr; // +0xc, the owner of this end
    Joint* joint = nullptr;
};

// one contact point, the 0xbc pool's items; offsets are from its start, the float view from +0x20
struct Point {
    Point* next = nullptr;  // +0xc
    Point* prev = nullptr;  // +0x10
    float pos[4] = {};      // +0x20
    float normal[4] = {};   // +0x30
    float pen = 0, unused = 0;  // +0x40, +0x44
    float extra[4] = {};    // +0x48
    float t0[4] = {};       // +0x60
    float t1[4] = {};       // +0x70
    float softness = 0.1f;  // +0x80
    float elasticity = 0.4f;
    float staticFriction[2] = {0.9f, 0.9f};  // +0x88
    float kineticFriction[2] = {0.5f, 0.5f}; // +0x90
    float force[3] = {};    // +0x98
    uint32_t flags = 7;     // +0xac
};

struct Joint {
    int type = 0;        // +0x20: 3 a contact, 10 a user joint
    Body* b0 = nullptr;  // +4
    Body* b1 = nullptr;  // +8
    Node* node = nullptr;
    uint32_t stamp = 0;  // +0x14
    int rows = 0;        // +0x1e
    bool collidable = false;  // +0x2a, 1 for contacts, 0x10023880 clears it on the user joint
    uint32_t tick = 0;   // +0x48, contacts
    // the contact's points: +0x30 count, +0x34 tail, +0x38 head; +0x44 the ones in use
    int count = 0, used = 0;
    Point* tail = nullptr;
    Point* head = nullptr;
    // the user joint
    float stiffness = 0;     // +0xb0
    float forces[6] = {};    // +0xd8
    float local0[16] = {};   // Inertia's Joint2D +0x38, from 0x10010cf0
};

// the pair's values, Newton's 0xc0 items seen from +0x20
struct Material {
    float softness = 0, elasticity = 0;
    float staticFriction = 0, kineticFriction = 0;
    uint32_t flags = 6;  // +0x8c: 1 collidable, 2 and 4 the two friction rows
    int callback = 0;    // 0 none, 1 the default one, 2 TRIGGER's
    float dt = 0;        // +0xa4, what 0x1000c710 copies from the world's +0xf938
};

// what 0x1002a3d0 keeps in the sphere's shape, +0x80..+0x8c
struct SphereShape {
    float step = 0, inv = 0, cs = 0, sn = 0;
    int refs = 0;
};

enum class Shape { Box, Sphere, Tree };

struct Body {
    // float offsets of Newton's body over 4
    float m[16];      // +0
    float q[4];       // +0x40
    float v[4];       // +0x50
    float w[4];       // +0x60
    float f[4];       // +0x70
    float t[4];       // +0x80
    float mass[4];    // +0x90
    float inv[4];     // +0xa0, inv[3] +0xac the inverse mass
    float min[4];     // +0xb0
    float max[4];     // +0xc0
    float angDamp[4]; // +0xd0
    float cm[16];     // +0xe0, the collision's matrix
    float freeze[4];  // +0x120
    float linDamp = 0;  // +0x130
    uint32_t stamp = 0;  // +0x134
    int index = 0;       // +0x138
    int group = 0;       // +0x13c
    uint32_t flags = 0;  // +0x140: 1 awake, 2 may freeze, 8 collides with its joints' other side
    int slot = 0;        // the pool's order: the page is slot / 0x100, the item slot % 0x100
    uint32_t addr = 0;   // the address the trees key on, simulated, see bodyAddress
    bool inActive = false;  // +0x150
    Node* ring = nullptr;   // +0x158
    GridCell* cell = nullptr;  // +0x15c
    Shape shape = Shape::Sphere;
    float size[3] = {};  // a sphere's radius [0], a box's half sizes, the tree's box min
    float treeMax[3] = {};  // the tree's box max
    void* user = nullptr;
    float userForce[2] = {};  // Inertia's CBody +0x44, +0x48
    int rid = -1;             // its place in the order of creation, for the recording
};

// the tree's node, 0x20 bytes: min, max, then each child a node's index or a leaf (0x18, 0x1c)
struct TreeNode {
    float min[3], max[3];
    int leaf[2];   // offset in the index list as the dll packs it, or -1
    int child[2];  // the node, or -1
};

// a list's chunk, 0xa4 bytes from the pool: 32 bodies at +0x24, the count at +0x20
struct GridChunk {
    GridChunk* next = nullptr;  // +0xc
    GridChunk* prev = nullptr;  // +0x10
    int n = 0;                  // +0x20
    Body* b[32];                // +0x24, what a chunk held before stays until written over
};

// one of a cell's three lists, 0x14 bytes
struct GridList {
    int count = 0;              // +0
    GridChunk* tail = nullptr;  // +4
    GridChunk* head = nullptr;  // +8
    int axis = 0;               // +0x10
};

// the cell, 0x6c bytes
struct GridCell {
    int count = 0;              // +0x20
    int dirty = 0;              // +0x24
    GridList lists[3];          // +0x28, +0x3c, +0x50
    GridList* cur = nullptr;    // +0x64, the list of the axis the last sweep took
};

// 0x1001d080, what NewtonCreate and NewtonUpdate check against 0x39540166
uint32_t licenceHash(const char* s);
uint32_t licenceHashOfText();

// the address of a body, what 0x10005530, 0x10007710 and 0x100058e0 compare, unsigned. bodies live in pages of 0x100
// items of 0x170 at +0x30 (0x10006d20): the first page comes from the world's constructor (0x10008f70 over 0x10008bd0) and the next ones
// from 0x10007d60, when 0x10007e80 has an empty free list and the newest page is full, each through the pool 0x10024090
// (0x100243f0's 0x17030 and 4: one item a chunk, 0x10020e30's malloc of 0x17050). a page is not given back while its
// world lives and a body keeps its address when reused, so inside a page slot order is address order whatever was freed.
// the order of two pages is the relative address of two mallocs, which the listing cannot fix: across worlds the traces
// show 242 successive pages higher and 125 lower. so a second page stops with a message (World::newBody) instead of
// guessing. no trace has a second page in one world, the highest item seen is 11, about 12 bodies live; the scripts have
// no hard cap under 257, but that would take around 100 enemy shots a second
inline constexpr int kBodiesPerPage = 0x100;
inline constexpr uint32_t bodyAddress(int slot) {
    return 0x30u + (uint32_t)slot * 0x170u;
}

class World {
public:
    World();
    ~World();
    World(const World&) = delete;
    World& operator=(const World&) = delete;

    Body* createSphere(float rx);
    Body* createBox(float x, float y, float z);
    Body* createTree(const std::vector<float>& xy);  // the polyline's x, y
    void setMass(Body* b, float mass, float ix, float iy, float iz);  // NewtonBodySetMassMatrix
    void addJoint2D(Body* b);
    void setWorldSize(const float* mn, const float* mx);  // NewtonSetWorldSize
    void setRotation(Body* b, float c, float s);  // NewtonBodySetMatrix with Inertia 0x10007850's rows
    void setPosition(Body* b, float x, float y, float z);  // NewtonBodySetMatrix keeping the rotation
    void unfreeze(Body* b);                // 0x100083c0
    void setLinearDamping(Body* b, float d);  // 0x100048b0
    void destroy(Body* b);                 // 0x100058a0
    void update();                         // 0x10005970, a step of 1/60
    // what Inertia does to its bodies, here so that a recording can replay it without the engine
    void addForce(Body* b, float x, float y);    // FUN_10006e30
    void setVelocity(Body* b, float x, float y);  // FUN_10006ce0
    void setGroup(Body* b, int group);
    void forget(Body* b);                         // the CBody is gone, Newton's body lives to the step's end
    void setGravity(float x, float y);
    void setClearForces(bool on);                 // DAT_1002877c
    void setSolverModel(int model);               // NewtonSetSolverModel
    void setFrictionModel(int model);             // NewtonSetFrictionModel
    int solverModel() const { return solverModel_; }
    // +0xf998. what a script runs at is x87::inStep: a tick from inside a step clears this and leaves the 24 bits
    bool stepping() const { return stepping_; }
    // the active list in its order, for the tests
    std::vector<uint32_t> activeOrder() const {
        std::vector<uint32_t> out;
        for (const auto& e : active_) out.push_back(e.first);
        return out;
    }

    // FUN_10006720
    std::function<void(Body*)> onTransform;
    // FUN_10013ba0, FUN_10013a90
    std::function<void(Body*, Body*)> onTrigger;
    std::function<void(Body*, Body*)> onCollision;
    bool trace = false;
    // every call above written out in order, floats as bits, with how many callbacks a step had raised
    // when one came from a script inside it
    FILE* record = nullptr;
    // fnv of what the trace's phy lines hold, and how many of them
    uint64_t digest = 0xcbf29ce484222325ull;
    uint64_t digestCount = 0;
    int callbacks = 0;
    // the built wall as the dll holds it, for comparing with a dump: 10 vertices, 4 faces, 3 nodes
    const std::vector<float>& treeVertices() const { return treeVerts_; }
    const std::vector<int>& treeFaces() const { return treeFaces_; }
    const std::vector<TreeNode>& treeNodes() const { return treeNodes_; }
    std::vector<int> queryTree(const float* mn, const float* mx) const;
    // 0x1000c710's entry, every pair the broadphase hands over, in order
    std::function<void(Body*, Body*)> onPair;
    // where 0x1001f520 put a body: its level and the cell's place in that level, x + n * (z + n * y)
    int gridLevel(const Body* b) const;
    int gridIndex(const Body* b) const;

private:
    friend struct Solver;
    template <class T>
    friend struct engine::state::StateIo;
    Body* newBody(Shape s);
    void attach(Joint* j, Body* b0, Body* b1);
    void detach(Joint* j);
    void removeJoint(Joint* j);
    void updateAABB(Body* b);
    void activate(Body* b);
    void deactivate(Body* b);
    void destroyNow(Body* b);
    void broadphase();
    void sweep(GridCell& cell);
    void crossLevel(GridCell& fine, GridCell& coarse);
    void crossBody(Body* a, GridChunk* chunk, int start, int axis);
    GridChunk* chunkAlloc(GridList& list);
    void chunkRemove(GridList& list, Body* b);
    GridCell& gridCell(int level, int x, int y, int z);
    GridCell& gridCellClamped(int level, int x, int y, int z);
    void gridInsert(GridCell& cell, Body* b);
    void gridRemove(Body* b);
    void gridMove(Body* b);
    void pair(Body* a, Body* b);
    int contacts(Body* a, Body* b, float* buf);
    int boxSphereInside(Body* box, Body* sphere, float* buf);
    int boxTree(Body* tree, Body* box, float* buf);
    int boxBox(Body* A, Body* B, float* buf);
    void contactJoint(Body* a, Body* b, const Material& mat, int n, float* buf);
    void step();
    void island(Body* b);
    void integrate(Body* b, float dt);
    Material& material(int a, int b);

    std::map<uint32_t, Body*> active_;  // +0xf770, by the body's address
    std::vector<Body*> slots_;
    std::vector<int> free_;
    size_t freeHead_ = 0;
    // +0xf72c: the four levels, 1, 8, 64 and 512 cells
    std::vector<GridCell> cells_[4];
    float gridOrigin_[3] = {};  // level 0's cell's min, grid +0x30
    float gridScale_[4] = {};   // each level's +0xc
    // the 0xa4 pool, 0x100241a0 and 0x10024090: last freed, first given; memory stays readable
    std::vector<GridChunk*> chunkFree_;
    std::vector<GridChunk*> chunkAll_;
    std::map<uint32_t, Material> materials_;
    std::vector<Joint*> dead_;
    std::map<uint32_t, Body*> doomed_;  // +0xf970
    uint32_t tick_ = 2;            // +0xf8e0
    bool stepping_ = false;        // +0xf998
    int solverModel_ = 0;          // +0xf8e4
    int frictionModel_ = 0;        // +0xf8e8
    float dt_ = 0, invDt_ = 0;
    std::map<uint32_t, SphereShape> sphereShapes_;  // +0xf788, by the radius
    std::vector<float> treeVerts_;
    std::vector<int> treeFaces_;  // four indices a face
    std::vector<TreeNode> treeNodes_;
    Body zero_{};                 // the island's first, no mass
    float maxNormalSpeed_ = 0;
    float gravity_[2] = {0.0f, 0.0f};
    bool clearForces_ = false;
    int nextRid_ = 0;
};

// the box's half edge table, for the tests
struct BoxEdgeRow {
    int vert, twin, next;
};
BoxEdgeRow boxEdgeRow(int i);

// NewtonMaterialSetDefaultFriction, Elasticity and Softness on the pair 0x10009d60 found
void materialSetDefaultFriction(Material* m, float staticFriction, float kineticFriction);
void materialSetDefaultElasticity(Material* m, float v);
void materialSetDefaultSoftness(Material* m, float v);

// 0x1000d030 with the value it leaves in the register, for the tests and the callers that read it there
double invSqrtRegister(float v);

}
