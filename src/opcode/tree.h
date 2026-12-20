#pragma once
// the mesh interface, the model, the tree builder, the source tree (0x30 nodes with primitive lists) and the
// four optimized tree classes CreateTree 0x10021af8 can make. riwc's trimesh build 0x1001a770 asks for
// (1, 0): the no-leaf tree 0x10036d50 (doc [S-tree], smallchk check 3); the other three are unreachable in riwc
#include "sekai/num.h"
#include "opcode/base.h"

namespace bloomoo::riwc::opcode {
BLOOMOO_NUM_BEGIN

// ---- mesh interface (0x18, ctor 0x10021330) ----
struct MeshInterface {
    uint32_t nbTris;        // +0x00
    uint32_t nbVerts;       // +0x04
    const uint8_t* tris;    // +0x08 three int indices per triangle, triStride apart
    const uint8_t* verts;   // +0x0c three floats per vertex, vertStride apart
    uint32_t triStride;     // +0x10
    uint32_t vertStride;    // +0x14
};
// what GetTriangle 0x100214b0 fills: the three vertex pointers
struct VertexPointers {
    const Point* v[3];
};

MeshInterface* fn_10021330(MeshInterface* m);  // ctor
void fn_10021379();                            // dtor (empty)
bool fn_10021384(const MeshInterface* m);      // IsValid
int fn_100213bc(const MeshInterface* m);       // CheckTopology: degenerate triangle count
bool fn_10021432(MeshInterface* m, const void* tris, const void* verts);  // SetPointers
bool fn_10021463(MeshInterface* m, uint32_t triStride, uint32_t vertStride);  // SetStrides
void fn_100214b0(const MeshInterface* m, VertexPointers* vp, uint32_t index);  // GetTriangle

// ---- tree nodes ----
// source tree node (0x24, ctor 0x100351b0, dtor 0x100351e4). +0x18 is the positive child, the negative one
// right after it; bit 0 set when the pair lives in the builder's pool
struct AABBTreeNode {
    Point center;              // +0x00
    Point extents;             // +0x0c
    uintptr_t pos;             // +0x18
    uint32_t* primitives;      // +0x1c
    uint32_t nbPrimitives;     // +0x20
};
// the source tree (0x30, ctor 0x10035bdc, dtor 0x10035c10)
struct AABBTree : AABBTreeNode {
    uint32_t* indices;         // +0x24
    AABBTreeNode* pool;        // +0x28 (the new[] of 2n-1 nodes)
    uint32_t totalNbNodes;     // +0x2c
};
// no-leaf node (0x20, ctor 0x10038da0): +0x18/+0x1c a child node pointer or (primitive << 1) | 1
struct AABBNoLeafNode {
    Point center;   // +0x00
    Point extents;  // +0x0c
    uintptr_t posData;  // +0x18
    uintptr_t negData;  // +0x1c
};
// collision node (0x1c, ctor 0x10038cc0): +0x18 a node pointer (its pair follows it) or (primitive << 1) | 1
struct AABBCollisionNode {
    Point center;
    Point extents;
    uintptr_t data;  // +0x18
};
// quantized collision node (0x10, ctor 0x10039060)
struct AABBQuantizedNode {
    int16_t center[3];      // +0x00
    uint16_t extents[3];    // +0x06
    uintptr_t data;         // +0x0c
};
// quantized no-leaf node (0x14, ctor 0x10039150)
struct AABBQuantizedNoLeafNode {
    int16_t center[3];
    uint16_t extents[3];
    uintptr_t posData;  // +0x0c
    uintptr_t negData;  // +0x10
};

// ---- the builder: vtable 0x1003d690 (triangles), base 0x1003d6a4 ----
struct AABBTreeBuilder;
struct VtBuilder {
    AABBTreeBuilder* (*sdd)(AABBTreeBuilder*, uint32_t);                                         // +0x00
    bool (*computeGlobalBox)(AABBTreeBuilder*, const uint32_t* prims, uint32_t nb, AABBTreeNode* box);  // +0x04
    X (*splittingValueSet)(AABBTreeBuilder*, const uint32_t* prims, uint32_t nb, const AABBTreeNode* box,
                           uint32_t axis);                                                       // +0x08
    X (*splittingValue)(AABBTreeBuilder*, uint32_t index, uint32_t axis);                       // +0x0c
    bool (*validateSubdivision)(AABBTreeBuilder*, const uint32_t* prims, uint32_t nb,
                                const AABBTreeNode* box);                                       // +0x10
};
struct AABBTreeBuilder {          // 0x1c; the triangle builder adds the mesh at +0x1c (0x20)
    const VtBuilder* vt;          // +0x00
    uint32_t limit;               // +0x04 (ctor 0x10021830: 1)
    uint32_t rules;               // +0x08 (0x7fffffff)
    uint32_t nbPrimitives;        // +0x0c
    AABBTreeNode* nodeBase;       // +0x10 the pool, when limit is 1
    uint32_t count;               // +0x14
    uint32_t nbInvalidSplits;     // +0x18
    // +0x1c the triangle builder's mesh interface; the unreachable AABB-set and vertex-set builders
    // (0x100364b0.., 0x10036781..) keep their arrays there
    const void* source;
    const MeshInterface* imesh() const { return (const MeshInterface*)source; }
};
extern const VtBuilder vt_1003d690;
extern const VtBuilder vt_1003d6a4;

// ---- the trees: vtables 0x1003d768 (collision), 0x1003d790 (no-leaf), 0x1003d7a4 (quantized),
// 0x1003d7b8 (quantized no-leaf), abstract base 0x1003d77c ----
struct OptTree;
using WalkCb = bool (*)(const void* node, void* user);
struct VtTree {
    OptTree* (*sdd)(OptTree*, uint32_t);                     // +0x00
    bool (*build)(OptTree*, AABBTree*);                      // +0x04
    bool (*refit)(OptTree*, const MeshInterface*);           // +0x08
    bool (*walk)(OptTree*, WalkCb, void*);                   // +0x0c
    uint32_t (*usedBytes)(OptTree*);                         // +0x10
};
struct OptTree {             // base 0x8 (ctor 0x10038b60)
    const VtTree* vt;        // +0x00
    uint32_t nbNodes;        // +0x04
    void* nodes;             // +0x08 (each class's node array)
};
struct QuantizedTree : OptTree {  // 0x24 (both quantized classes)
    Point centerCoeff;            // +0x0c
    Point extentsCoeff;           // +0x18
};
extern const VtTree vt_1003d768, vt_1003d77c, vt_1003d790, vt_1003d7a4, vt_1003d7b8;

// ---- model: vtable 0x1003d680, base 0x1003d6bc ----
struct Model;
struct CreateParams {         // 0x10 (ctor 0x100219c0)
    const MeshInterface* imesh;  // +0x00
    uint32_t limit;              // +0x04
    uint32_t rules;              // +0x08
    uint8_t noLeaf;              // +0x0c
    uint8_t quantized;           // +0x0d
    uint8_t keepOriginal;        // +0x0e
    uint8_t canRemap;            // +0x0f
};
struct VtModel {
    Model* (*sdd)(Model*, uint32_t);                 // +0x00
    bool (*build)(Model*, const CreateParams*);      // +0x04
    uint32_t (*usedBytes)(Model*);                   // +0x08
    bool (*refit)(Model*);                           // +0x0c
};
struct Model {                       // 0x14 (ctor 0x10021530, dtor 0x1002154f)
    const VtModel* vt;               // +0x00
    const MeshInterface* imesh;      // +0x04
    uint32_t flags;                  // +0x08 1 quantized, 2 no-leaf, 4 single triangle
    AABBTree* source;                // +0x0c
    OptTree* tree;                   // +0x10
};
extern const VtModel vt_1003d680, vt_1003d6bc;

[[noreturn]] void purecall();  // the _purecall thunk 0x1003c716

// builder
AABBTreeBuilder* fn_100217b0(AABBTreeBuilder* b);  // ctor (triangles)
AABBTreeBuilder* fn_100217e0(AABBTreeBuilder* b);  // base ctor
uint32_t* fn_10021830(uint32_t* p);                // the limit/rules pair ctor
X fn_10021860(AABBTreeBuilder* b, const uint32_t* prims, uint32_t nb, const AABBTreeNode* box, uint32_t axis);
X fn_10021880(const Point* p, uint32_t axis);
bool fn_100218a0(AABBTreeBuilder* b, const uint32_t* prims, uint32_t nb, const AABBTreeNode* box);
AABBTreeBuilder* fn_100218d0(AABBTreeBuilder* b, uint32_t flags);
void fn_10021900(AABBTreeBuilder* b);
void fn_10021920(AABBTreeBuilder* b);
AABBTreeBuilder* fn_10021940(AABBTreeBuilder* b, uint32_t flags);
bool fn_1003655c(AABBTreeBuilder* b, const uint32_t* prims, uint32_t nb, AABBTreeNode* box);
X fn_1003664d(AABBTreeBuilder* b, uint32_t index, uint32_t axis);
X fn_100366a9(AABBTreeBuilder* b, const uint32_t* prims, uint32_t nb, const AABBTreeNode* box, uint32_t axis);
uint32_t fn_100362a0(const AABBTreeBuilder* b);
void fn_10036280(AABBTreeBuilder* b, uint32_t n);
void fn_100362c0(AABBTreeBuilder* b);
void fn_100362e0(AABBTreeBuilder* b, uint32_t n);
void fn_10036300(AABBTreeBuilder* b, uint32_t n);
// the unreachable AABB-set and vertex-set builders (no vtable in the dll references them)
bool fn_100364b0(AABBTreeBuilder* b, const uint32_t* prims, uint32_t nb, AABBTreeNode* box);
X fn_10036538(AABBTreeBuilder* b, uint32_t index, uint32_t axis);
bool fn_10036781(AABBTreeBuilder* b, const uint32_t* prims, uint32_t nb, AABBTreeNode* box);
X fn_100367f3(AABBTreeBuilder* b, uint32_t index, uint32_t axis);
X fn_10036819(AABBTreeBuilder* b, const uint32_t* prims, uint32_t nb, const AABBTreeNode* box, uint32_t axis);
void fn_100368c0(AABBTreeNode* box);
void fn_10036920(AABBTreeNode* box, const Point* p);
uint32_t fn_10036480();

// nodes and source tree
AABBTreeNode* fn_100351b0(AABBTreeNode* n);
void fn_100351e4(AABBTreeNode* n);
uint32_t fn_10035265(AABBTreeNode* n, uint32_t axis, AABBTreeBuilder* b);
bool fn_1003534a(AABBTreeNode* n, AABBTreeBuilder* b);
void fn_10035b04(AABBTreeNode* n, AABBTreeBuilder* b);
void fn_10035b76(AABBTreeNode* n, AABBTreeBuilder* b);
AABBTree* fn_10035bdc(AABBTree* t);
void fn_10035c10(AABBTree* t);
void fn_10035c2b(AABBTree* t);
bool fn_10035c9e(AABBTree* t, AABBTreeBuilder* b);
uint32_t fn_10035df6(AABBTree* t);
uint32_t fn_10035e0d(AABBTree* t, bool (*cb)(const AABBTreeNode*, uint32_t, void*), void* user);
void fn_10035e49(const AABBTreeNode* n, uint32_t* maxDepth, uint32_t* depth,
                 bool (*cb)(const AABBTreeNode*, uint32_t, void*), void* user);
bool fn_10035f15(AABBTree* t, AABBTreeBuilder* b);
bool fn_10035f3a(AABBTree* t, AABBTreeBuilder* b);
uint32_t fn_100360a3(const AABBTree* t);
bool fn_100360df(const AABBTree* t);
AABBTreeNode* fn_10036110(AABBTreeNode* n);
AABBTreeNode* fn_10036160(AABBTreeNode* n, uint32_t flags);
uint32_t fn_10036490(const AABBTree* t);
void fn_10025fe0(const AABBTreeNode* n, Point* out);  // GetCenter
void fn_10026010(const AABBTreeNode* n, Point* out);  // GetExtents
AABBTreeNode* fn_10026040(const AABBTreeNode* n);     // GetPos
AABBTreeNode* fn_10026060(const AABBTreeNode* n);     // GetNeg
bool fn_100260a0(const AABBTreeNode* n);              // IsLeaf
const uint32_t* fn_100260c0(const AABBTreeNode* n);   // GetPrimitives
uint32_t fn_100260e0(const AABBTreeNode* n);          // GetNbPrimitives
void fn_10038dd0(const AABBTreeNode* n, Point* min);
void fn_10038e10(const AABBTreeNode* n, Point* max);
void fn_10038e50(AABBTreeNode* box, const Point* min, const Point* max);
void fn_10038ef0(Point* min, Point* max, const VertexPointers* vp);

// optimized trees
OptTree* fn_10038b60(OptTree* t);
void fn_10038bc0(OptTree* t);
OptTree* fn_10038b90(OptTree* t, uint32_t flags);
OptTree* fn_10036a10(OptTree* t);
void fn_10036a39(OptTree* t);
bool fn_10036a95(OptTree* t, AABBTree* src);
void fn_10036bbd(AABBCollisionNode* nodes, uint32_t box, uint32_t* current, const AABBTreeNode* cur);
bool fn_10036caf(OptTree* t, const MeshInterface* m);
bool fn_10036cbe(OptTree* t, WalkCb cb, void* user);
void fn_10036cee(const AABBCollisionNode* n, WalkCb cb, void* user);
uint32_t fn_10038be0(OptTree* t);
OptTree* fn_10038c00(OptTree* t, uint32_t flags);
AABBCollisionNode* fn_10038c30(AABBCollisionNode* a, uint32_t flags);
AABBCollisionNode* fn_10038cc0(AABBCollisionNode* n);
OptTree* fn_10036d50(OptTree* t);
void fn_10036d79(OptTree* t);
bool fn_10036dd5(OptTree* t, AABBTree* src);
void fn_10036f03(AABBNoLeafNode* nodes, uint32_t box, uint32_t* current, const AABBTreeNode* cur);
bool fn_1003704e(OptTree* t, const MeshInterface* m);
bool fn_100371c0(OptTree* t, WalkCb cb, void* user);
void fn_100371f0(const AABBNoLeafNode* n, WalkCb cb, void* user);
uint32_t fn_10038ce0(OptTree* t);
OptTree* fn_10038d00(OptTree* t, uint32_t flags);
AABBNoLeafNode* fn_10038d30(AABBNoLeafNode* a, uint32_t flags);
void fn_10038ca0();
AABBNoLeafNode* fn_10038da0(AABBNoLeafNode* n);
OptTree* fn_1003725e(OptTree* t);
void fn_1003729d(OptTree* t);
bool fn_1003730f(OptTree* t, AABBTree* src);
bool fn_10037e00(OptTree* t, const MeshInterface* m);
bool fn_10037e0f(OptTree* t, WalkCb cb, void* user);
void fn_10037e3f(const AABBQuantizedNode* n, WalkCb cb, void* user);
uint32_t fn_10038f70(OptTree* t);
OptTree* fn_10038f90(OptTree* t, uint32_t flags);
AABBQuantizedNode* fn_10038fc0(AABBQuantizedNode* a, uint32_t flags);
void fn_10039030();
uint32_t fn_10039050();
AABBQuantizedNode* fn_10039060(AABBQuantizedNode* n);
OptTree* fn_10037ea1(OptTree* t);
void fn_10037ee0(OptTree* t);
bool fn_10037f52(OptTree* t, AABBTree* src);
bool fn_10038ab1(OptTree* t, const MeshInterface* m);
bool fn_10038ac0(OptTree* t, WalkCb cb, void* user);
void fn_10038af0(const AABBQuantizedNoLeafNode* n, WalkCb cb, void* user);
uint32_t fn_10039080(OptTree* t);
OptTree* fn_100390a0(OptTree* t, uint32_t flags);
AABBQuantizedNoLeafNode* fn_100390d0(AABBQuantizedNoLeafNode* a, uint32_t flags);
uint32_t fn_10039140();
AABBQuantizedNoLeafNode* fn_10039150(AABBQuantizedNoLeafNode* n);
// the "fix quantization" switch at 0x10040350 (initialised data, 1)
inline uint8_t g_10040350 = 1;

// node accessors the colliders share (several are folded in the dll: one body serves several node types)
inline uintptr_t fn_10023870(const AABBNoLeafNode* n) { return n->posData; }        // +0x18
inline const void* fn_10023890(const AABBCollisionNode* n) { return (const uint8_t*)n->data + sizeof(AABBCollisionNode); }  // +0x18 data, + one node
inline uint32_t fn_10023a70(const AABBNoLeafNode* n) { return n->posData & 1; }
inline uint32_t fn_10023a90(const AABBNoLeafNode* n) { return n->negData & 1; }
inline uint32_t fn_10023ab0(const AABBNoLeafNode* n) { return (uint32_t)(n->posData >> 1); }
inline uint32_t fn_10023ad0(const AABBNoLeafNode* n) { return (uint32_t)(n->negData >> 1); }
inline uintptr_t fn_10023a10(const void* n) { return *(const uintptr_t*)((const uint8_t*)n + offsetof(AABBQuantizedNode, data)); }  // +0xc
inline const void* fn_10023a30(const AABBQuantizedNode* n) { return (const uint8_t*)n->data + sizeof(AABBQuantizedNode); }
inline uint32_t fn_10023a50(const void* n) { return (uint32_t)(fn_10023a10(n) >> 1); }
inline uint32_t fn_10023af0(const void* n) { return fn_10023a10(n) & 1; }
inline uint32_t fn_10023b10(const AABBQuantizedNoLeafNode* n) { return n->negData & 1; }       // +0x10
inline uintptr_t fn_10023b30q(const AABBQuantizedNoLeafNode* n) { return n->negData; }         // +0x10
inline uint32_t fn_10023b50(const AABBQuantizedNoLeafNode* n) { return (uint32_t)(n->negData >> 1); }
inline OptTree* fn_10023b30(const Model* m) { return m->tree; }                                // +0x10 (the same body)

// model
Model* fn_10021530(Model* m);  // ctor
void fn_1002154f(Model* m);    // dtor
void fn_10021573(Model* m);    // Release
bool fn_10021586(Model* m, const CreateParams* p);  // Build
uint32_t fn_10021740(Model* m);
Model* fn_10021770(Model* m, uint32_t flags);
uint32_t fn_100217a0(const MeshInterface* m);
void fn_10021970(Model* m, const MeshInterface* im);
AABBTree* fn_10021990(AABBTree* t, uint32_t flags);
CreateParams* fn_100219c0(CreateParams* p);
Model* fn_10021a12(Model* m);
void fn_10021a51(Model* m);
void fn_10021a6d(Model* m);
bool fn_10021af8(Model* m, uint8_t noLeaf, uint8_t quantized);  // CreateTree
bool fn_10021c9b(Model* m);
Model* fn_10021cc0(Model* m, uint32_t flags);
inline const MeshInterface* fn_100233a0(const Model* m) { return m->imesh; }   // +4
inline bool fn_10023300(const Model* m) { return (m->flags & 2) == 0; }       // HasLeafNodes
inline uint32_t fn_10023320(const Model* m) { return m->flags & 1; }          // IsQuantized
inline uint32_t fn_10023740(const Model* m) { return m->flags & 4; }          // single triangle
inline void* fn_100232e0(const OptTree* t) { return t->nodes; }               // +8

#if OPCODE_PTR32
static_assert(sizeof(MeshInterface) == 0x18);
static_assert(sizeof(AABBTreeNode) == 0x24 && sizeof(AABBTree) == 0x30);
static_assert(sizeof(AABBNoLeafNode) == 0x20 && sizeof(AABBCollisionNode) == 0x1c);
static_assert(sizeof(AABBQuantizedNode) == 0x10 && sizeof(AABBQuantizedNoLeafNode) == 0x14);
static_assert(sizeof(AABBTreeBuilder) == 0x20 && sizeof(Model) == 0x14 && sizeof(CreateParams) == 0x10);
static_assert(sizeof(QuantizedTree) == 0x24);
#endif

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::opcode
