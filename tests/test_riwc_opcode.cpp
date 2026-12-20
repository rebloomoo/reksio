// riwc's sekai.dll opcode part (src/opcode): a tree build over a small mesh and the sphere and OBB queries
// the trimesh colliders make against it, with the values worked out by hand from the decompiled paths. the mesh
// is a strip of 4 triangles in y = 0, x 0..4, z 0..2, with coordinates that keep every float operation exact
#include <doctest.h>

#include <cstring>

#include "opcode/collider.h"
#include "opcode/point.h"

using namespace bloomoo::riwc::opcode;

namespace {
uint32_t bits(float f) {
    uint32_t u;
    std::memcpy(&u, &f, 4);
    return u;
}
// the vertices as 0x1001a770 leaves them (floats, 12 apart) and the triangles (ints, 12 apart)
const float kVerts[] = {0, 0, 0, 2, 0, 0, 0, 0, 2, 2, 0, 2, 4, 0, 0, 4, 0, 2};
const int32_t kTris[] = {0, 1, 2, 1, 3, 2, 1, 4, 3, 4, 5, 3};

// what 0x1001a8a0 + 0x1001a770 do: model, mesh interface, pointers, strides, create params (1, 4, 1, 0, 0, 0),
// Build through the model's slot +4
struct Mesh {
    Model model;
    MeshInterface mi;
    Mesh() {
        fn_10021530(&model);
        fn_10021330(&mi);
        mi.nbTris = 4;
        mi.nbVerts = 6;
        REQUIRE(fn_10021432(&mi, kTris, kVerts));
        REQUIRE(fn_10021463(&mi, 0xc, 0xc));
        CreateParams p;
        fn_100219c0(&p);
        p.limit = 1;
        p.rules = 4;
        p.noLeaf = 1;
        p.quantized = 0;
        p.keepOriginal = 0;
        p.canRemap = 0;
        p.imesh = &mi;
        REQUIRE(model.vt->build(&model, &p));
    }
    ~Mesh() { fn_1002154f(&model); }
};
void checkPoint(const Point& p, float x, float y, float z) {
    CHECK(bits(p.x) == bits(x));
    CHECK(bits(p.y) == bits(y));
    CHECK(bits(p.z) == bits(z));
}
}  // namespace

TEST_CASE("riwc opcode: create params, mesh interface, ftol") {
    CreateParams p;
    fn_100219c0(&p);
    CHECK(p.imesh == nullptr);
    CHECK(p.limit == 1);
    CHECK(p.rules == 0x22);
    CHECK(p.noLeaf == 1);
    CHECK(p.quantized == 1);
    CHECK(p.keepOriginal == 0);
    MeshInterface m;
    fn_10021330(&m);
    CHECK(m.triStride == 0xc);
    CHECK_FALSE(fn_10021463(&m, 0xb, 0xc));
    CHECK_FALSE(fn_10021432(&m, nullptr, kVerts));
    CHECK_FALSE(fn_10021384(&m));
    CHECK(ftol(X(-2.75)) == 0xfffffffeu);
    CHECK(ftol(X(3.999)) == 3u);
    CHECK(ftol(X(NAN)) == 0u);
}

TEST_CASE("riwc opcode: the no-leaf tree of the strip") {
    Mesh m;
    // a 4 triangle model: CreateTree (1, 0), the no-leaf tree, the source tree released
    CHECK(m.model.flags == 2);
    CHECK(m.model.source == nullptr);
    REQUIRE(m.model.tree != nullptr);
    CHECK(m.model.tree->vt == &vt_1003d790);
    CHECK(m.model.tree->nbNodes == 3);
    const AABBNoLeafNode* n = (const AABBNoLeafNode*)m.model.tree->nodes;
    // root: min (0,0,0) max (4,0,2); split on x (the largest extent) at 2: the centroids (a+b, stored, + c)
    // * 1/3 of triangles 2 and 3 are above, so the primitives become [2, 3, 0, 1]
    checkPoint(n[0].center, 2, 0, 1);
    checkPoint(n[0].extents, 2, 0, 1);
    CHECK(n[0].posData == (uintptr_t)&n[1]);
    CHECK(n[0].negData == (uintptr_t)&n[2]);
    // [2, 3]: split at 3, triangle 3 (10/3) above, triangle 2 (8/3) not
    checkPoint(n[1].center, 3, 0, 1);
    checkPoint(n[1].extents, 1, 0, 1);
    CHECK(n[1].posData == ((3u << 1) | 1));
    CHECK(n[1].negData == ((2u << 1) | 1));
    // [0, 1]: split at 1, triangle 1 (4/3) above
    checkPoint(n[2].center, 1, 0, 1);
    checkPoint(n[2].extents, 1, 0, 1);
    CHECK(n[2].posData == ((1u << 1) | 1));
    CHECK(n[2].negData == ((0u << 1) | 1));
    // the centroid value 0x1003664d for triangle 0 on x: (0 + 2) + 0 = 2, * 0.333333343f
    AABBTreeBuilder b;
    fn_100217b0(&b);
    b.source = &m.mi;
    CHECK(bits(fn_1003664d(&b, 0, 0).f()) == 0x3f2aaaabu);
    fn_10021920(&b);
}

TEST_CASE("riwc opcode: one triangle sets the single-triangle flag and builds no tree") {
    Model model;
    fn_10021530(&model);
    MeshInterface mi;
    fn_10021330(&mi);
    mi.nbTris = 1;
    mi.nbVerts = 6;
    fn_10021432(&mi, kTris, kVerts);
    CreateParams p;
    fn_100219c0(&p);
    p.rules = 4;
    p.quantized = 0;
    p.imesh = &mi;
    CHECK(model.vt->build(&model, &p));
    CHECK(model.flags == 4);
    CHECK(model.tree == nullptr);
    fn_1002154f(&model);
}

TEST_CASE("riwc opcode: the statics and the flags 0x1001aae0 sets") {
    staticInit();
    CHECK(g_100410f0.vt == &vt_1003d6f0);
    CHECK(g_10040ea0.vt == &vt_1003d70c);
    CHECK(g_10040ea0.fullBoxBoxTest == 1);
    CHECK(g_10040e10.vt == &vt_1003d72c);
    CHECK(bits(g_10040e10.maxDist) == 0x7f7fffffu);
    CHECK(g_10040fd8.vt == &vt_1003d740);
    CHECK(g_10040e00.growth == 2.0f);
    CHECK(g_10041df8 == 42);
    staticExit();
    CHECK(g_10041134 == 0x3f);
    g_10041134 = 0;
}

TEST_CASE("riwc opcode: sphere query with temporal coherence (0x12, as 0x1001aae0 sets it)") {
    Mesh m;
    SphereCollider c;
    fn_10024336(&c);
    c.flags |= 0x12;
    SphereCache cache;
    fn_10032610(&cache.touched);
    cache.model = nullptr;
    cache.fatCoeff = 4.0f;
    Matrix4x4 world = {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}};
    const Sphere s = {{3, 0.25f, 0.5f}, 0.5f};
    // first query: the cache's model differs, so the sphere's r^2 0.25 grows by the coefficient to 1 and goes
    // into the cache. the walker 0x10024ead: the root and node 1 overlap, both of node 1's triangles are
    // touched (3 then 2) without primitive tests, node 2 is out at z (1 + 0.0625 > 1)
    CHECK(fn_1002439c(&c, &cache, &s, &m.model, nullptr, &world) == 1);
    REQUIRE(cache.touched.curNb == 2);
    CHECK(cache.touched.entries[0] == 3);
    CHECK(cache.touched.entries[1] == 2);
    CHECK(c.flags == 0x16);
    CHECK(c.nbVolumeBVTests == 3);
    CHECK(c.nbVolumePrimTests == 0);
    CHECK(bits(c.radius2) == bits(1.0f));
    CHECK(bits(cache.fatRadius2) == bits(1.0f));
    checkPoint(cache.center, 3, 0.25f, 0.5f);
    CHECK(cache.model == &m.model);
    // second query, the same sphere: sqrt(1) - 0.5 = 0.5, the center moved 0 < 0.25, so the cached list stands
    // and the walk is skipped (contact found and temporal hit)
    c.flags = 0x12;
    CHECK(fn_1002439c(&c, &cache, &s, &m.model, nullptr, &world) == 1);
    CHECK(c.flags == 0x1e);
    CHECK(c.nbVolumeBVTests == 0);
    CHECK(cache.touched.curNb == 2);
    // the container grew 0 -> 2 entries (the first Add), and holds them
    CHECK(cache.touched.maxNb == 2);
    fn_10032732(&cache.touched);
    fn_10024375(&c);
}

TEST_CASE("riwc opcode: sphere-triangle region code") {
    SphereCollider c;
    fn_10024336(&c);
    // center above the middle of the triangle (0,0,0) (2,0,0) (0,0,2), 0.25 up: region 0, distance^2 0.0625
    const Point v0 = {0, 0, 0}, v1 = {2, 0, 0}, v2 = {0, 0, 2};
    c.center = {0.5f, 0.25f, 0.5f};
    c.radius2 = 0.0625f;
    CHECK_FALSE(fn_10023be0(&c, &v0, &v1, &v2));  // |0.0625| < 0.0625 fails
    c.radius2 = 0.0626f;
    CHECK(fn_10023be0(&c, &v0, &v1, &v2));
    // beyond the hypotenuse (x + z = 2): the closest point is (1, 0, 1), distance^2 0.5 + 0.0625
    c.center = {1.5f, 0.25f, 1.5f};
    c.radius2 = 0.5626f;
    CHECK(fn_10023be0(&c, &v0, &v1, &v2));
    c.radius2 = 0.5625f;
    CHECK_FALSE(fn_10023be0(&c, &v0, &v1, &v2));
    CHECK(c.nbVolumePrimTests == 4);
    fn_10024375(&c);
}

TEST_CASE("riwc opcode: OBB query (temporal coherence, primitive tests, as 0x1001aae0 sets it)") {
    Mesh m;
    OBBCollider c;
    fn_10026130(&c);
    c.flags |= 2;
    OBBCache cache;
    fn_10032610(&cache.touched);
    cache.model = nullptr;
    cache.fatCoeff = 1.0f;
    Matrix4x4 world = {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}};
    OBB box;
    box.center = {1.25f, 0, 0.75f};
    box.extents = {0.25f, 0.25f, 0.25f};
    box.rot = {{1, 0, 0, 0, 1, 0, 0, 0, 1}};
    CHECK(fn_100262a4(&c, &cache, &box, &m.model, nullptr, &world) == 1);
    // the matrices: model to box is the box's translation negated, box to model the translation
    checkPoint(c.TModelToBox, -1.25f, 0, -0.75f);
    checkPoint(c.TBoxToModel, 1.25f, 0, 0.75f);
    // |R| + 1e-6 (0x1003d718) stored: 1 + 1e-6 rounds to 0x3f800008, 0 + 1e-6 is the constant itself
    CHECK(bits(c.AR.m[0]) == 0x3f800008u);
    CHECK(bits(c.AR.m[1]) == 0x358637bdu);
    checkPoint(c.B0, 1.5f, 0.25f, 1.0f);
    checkPoint(c.B1, 1.0f, -0.25f, 0.5f);
    // the walk 0x100275d9: root overlaps, node 1 (x 2..4) is out on the first axis (|1.25 - 3| > 1 + BBx1),
    // node 2 overlaps and both its triangles cross the box: 1 (positive child) then 0
    REQUIRE(cache.touched.curNb == 2);
    CHECK(cache.touched.entries[0] == 1);
    CHECK(cache.touched.entries[1] == 0);
    CHECK(c.flags == 6);
    CHECK(c.nbVolumeBVTests == 3);
    CHECK(c.nbVolumePrimTests == 2);
    // the cache holds the box in model space
    checkPoint(cache.fatBox.center, 1.25f, 0, 0.75f);
    checkPoint(cache.fatBox.extents, 0.25f, 0.25f, 0.25f);
    // the same box again: inside the cached one, the list stands
    c.flags = 2;
    CHECK(fn_100262a4(&c, &cache, &box, &m.model, nullptr, &world) == 1);
    CHECK(c.flags == 0xe);
    CHECK(c.nbVolumeBVTests == 0);
    // a box away from the strip (y 1) touches nothing
    c.flags = 2;
    cache.model = nullptr;
    box.center = {1.25f, 1.0f, 0.75f};
    CHECK(fn_100262a4(&c, &cache, &box, &m.model, nullptr, &world) == 1);
    CHECK(cache.touched.curNb == 0);
    CHECK(c.flags == 2);
    fn_10032732(&cache.touched);
    fn_100261d7(&c);
}

TEST_CASE("riwc opcode: container growth (Resize 0x100327c9)") {
    const int32_t n0 = g_10041154, b0 = g_10041158;
    Container c;
    fn_10032610(&c);
    CHECK(g_10041154 == n0 + 1);
    for (uint32_t i = 0; i < 5; i++) fn_1002c080(&c, i * 7);
    // 0 -> 2 -> ftol(2 * 2.0) = 4 -> 8
    CHECK(c.maxNb == 8);
    CHECK(c.curNb == 5);
    CHECK(c.entries[4] == 28);
    CHECK(g_10041158 == b0 + 0x10 + 8 * 4);
    fn_10032732(&c);
    CHECK(g_10041154 == n0);
    CHECK(g_10041158 == b0);
}

namespace bloomoo::riwc::opcode {
bool fn_10030dd0(AABBTreeCollider*, const Point*, const Point*, const Point*, const Point*, const Point*, const Point*);
}
TEST_CASE("riwc opcode: triangle-triangle 0x10030dd0 and its coplanar case 0x1002c8f0") {
    AABBTreeCollider c;
    fn_1002de2f(&c);
    const Point v0 = {0, 0, 0}, v1 = {2, 0, 0}, v2 = {0, 2, 0};
    // a triangle through the plane z = 0 inside v's triangle
    const Point u0 = {0.5f, 0.5f, -1}, u1 = {0.5f, 0.5f, 1}, u2 = {1.5f, 0.5f, 1};
    CHECK(fn_10030dd0(&c, &v0, &v1, &v2, &u0, &u1, &u2));
    // the same 5 to the side: the intervals on the line miss
    const Point w0 = {5.5f, 0.5f, -1}, w1 = {5.5f, 0.5f, 1}, w2 = {6.5f, 0.5f, 1};
    CHECK_FALSE(fn_10030dd0(&c, &v0, &v1, &v2, &w0, &w1, &w2));
    // wholly above the plane
    const Point a0 = {0.5f, 0.5f, 1}, a1 = {0.5f, 0.5f, 2}, a2 = {1.5f, 0.5f, 2};
    CHECK_FALSE(fn_10030dd0(&c, &v0, &v1, &v2, &a0, &a1, &a2));
    // coplanar, inside: the point-in-triangle test of 0x1002c8f0
    const Point p0 = {0.25f, 0.25f, 0}, p1 = {1, 0.25f, 0}, p2 = {0.25f, 1, 0};
    CHECK(fn_10030dd0(&c, &v0, &v1, &v2, &p0, &p1, &p2));
    // coplanar, apart
    const Point q0 = {5, 5, 0}, q1 = {6, 5, 0}, q2 = {5, 6, 0};
    CHECK_FALSE(fn_10030dd0(&c, &v0, &v1, &v2, &q0, &q1, &q2));
    CHECK(c.nbPrimPrimTests == 5);
    fn_1002df2c(&c);
}
