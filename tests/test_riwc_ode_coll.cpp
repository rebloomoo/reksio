// riwc Sekai.dll's ode (src/ode/colliders_unreach.cpp): the colliders no riwc script reaches.
// every expected value is worked out by hand along the dll's paths (rea listings), with inputs
// chosen so each intermediate is a binary fraction and the results are exact
#include <doctest.h>

#include "ode/ode.h"
#include "ode/opcode_seam.h"

#include <cstring>

using namespace bloomoo::riwc::ode;

namespace {
const int kSkip = (int)sizeof(S_cgeom50);

// a rotation whose third column (the ccylinder and ray axis) is +x
void axisX(double* R) {
    const double m[12] = {0, 0, 1, 0, 0, 1, 0, 0, -1, 0, 0, 0};
    std::memcpy(R, m, sizeof m);
}
// 180 degrees about x: the third column is -z
void axisMinusZ(double* R) {
    const double m[12] = {1, 0, 0, 0, 0, -1, 0, 0, 0, 0, -1, 0};
    std::memcpy(R, m, sizeof m);
}
void identity(double* R) {
    const double m[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    std::memcpy(R, m, sizeof m);
}

// the dll has no ray create function: a ray geom as its colliders read it
struct Ray {
    S_ray70 g{};
    double pos[4] = {0, 0, 0, 0};
    double R[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    Ray(double x, double y, double z, double length) {
        g.type = 5;
        g.gflags = kGeomPlaceable | kGeomEnabled;
        g.pos = pos;
        g.R = R;
        g.length = length;
        pos[0] = x;
        pos[1] = y;
        pos[2] = z;
    }
};

void clear(S_cgeom50* c, int n) { std::memset(c, 0, sizeof(S_cgeom50) * (size_t)n); }
}  // namespace

TEST_CASE("riwc ode coll: box-plane, three corners and the clamps (0x10011200)") {
    S_space80* space = fn_1001a3e0(nullptr);
    S_geom68* box = fn_1000e620(space, 2.0, 2.0, 2.0);
    S_geom68* plane = fn_1000ea00(space, 0.0, 0.0, 1.0, 0.0);
    fn_1000c8e0(box, 0.0, 0.0, 0.5);
    S_cgeom50 c[3];
    clear(c, 3);
    // A = (0, 0, 2), depth (2 * 0.5 + 0) - 0.5; the deepest corner (+x, +y, -z), then axis 2 and 1
    REQUIRE(fn_10011200(box, plane, 3, c, kSkip) == 3);
    CHECK(c[0].depth == 0.5);
    CHECK(c[0].pos[0] == 1.0);
    CHECK(c[0].pos[1] == 1.0);
    CHECK(c[0].pos[2] == -0.5);
    CHECK(c[0].normal[2] == 1.0);
    CHECK(c[1].pos[0] == 1.0);
    CHECK(c[1].pos[1] == -1.0);
    CHECK(c[1].pos[2] == -0.5);
    CHECK(c[1].depth == 0.5);
    CHECK(c[2].pos[0] == -1.0);
    CHECK(c[2].pos[1] == 1.0);
    CHECK(c[2].pos[2] == -0.5);
    CHECK(c[2].depth == 0.5);
    for (int i = 0; i < 3; i++) {
        CHECK(c[i].g1 == box);
        CHECK(c[i].g2 == plane);
    }
    // the low word of flags: 0 is one contact, 0x10002 two
    clear(c, 3);
    CHECK(fn_10011200(box, plane, 0, c, kSkip) == 1);
    CHECK(c[1].g1 == nullptr);
    CHECK(fn_10011200(box, plane, 0x10002, c, kSkip) == 2);
    CHECK(c[2].g1 == nullptr);
    // the reverse cell negates the normals and swaps g1/g2
    REQUIRE(fn_1000c0f0(plane, box, 1, c, kSkip) == 1);
    CHECK(c[0].normal[2] == -1.0);
    CHECK(c[0].g1 == plane);
    CHECK(c[0].g2 == box);
    // above the plane
    fn_1000c8e0(box, 0.0, 0.0, 1.5);
    CHECK(fn_10011200(box, plane, 3, c, kSkip) == 0);
    fn_1001a450(space);
}

TEST_CASE("riwc ode coll: capsule-sphere (0x10011950)") {
    S_space80* space = fn_1001a3e0(nullptr);
    S_geom68* cc = fn_1000e890(space, 1.0, 2.0);
    S_geom68* sphere = fn_1000e430(space, 1.0);
    S_cgeom50 c;
    clear(&c, 1);
    // beyond the end: alpha 2 clamped to lz/2 = 1, centres 1 apart
    fn_1000c8e0(sphere, 0.0, 0.0, 2.0);
    REQUIRE(fn_10011950(cc, sphere, 1, &c, kSkip) == 1);
    CHECK(c.normal[2] == -1.0);
    CHECK(c.pos[2] == 1.5);
    CHECK(c.depth == 1.0);
    CHECK(c.g1 == cc);
    CHECK(c.g2 == sphere);
    // beside the axis, just touching: depth 0, s = (0 - 2) * 0.5
    fn_1000c8e0(sphere, 2.0, 0.0, 0.5);
    REQUIRE(fn_10011950(cc, sphere, 1, &c, kSkip) == 1);
    CHECK(c.normal[0] == -1.0);
    CHECK(c.pos[0] == 1.0);
    CHECK(c.pos[2] == 0.5);
    CHECK(c.depth == 0.0);
    // the reverse cell
    REQUIRE(fn_1000c0f0(sphere, cc, 1, &c, kSkip) == 1);
    CHECK(c.normal[0] == 1.0);
    CHECK(c.g1 == sphere);
    // apart
    fn_1000c8e0(sphere, 0.0, 0.0, 3.5);
    CHECK(fn_10011950(cc, sphere, 1, &c, kSkip) == 0);
    fn_1001a450(space);
}

TEST_CASE("riwc ode coll: capsule-box and the segment-box points (0x10011a80, 0x10020e60)") {
    S_space80* space = fn_1001a3e0(nullptr);
    S_geom68* box = fn_1000e620(space, 2.0, 2.0, 2.0);
    S_geom68* cc = fn_1000e890(space, 0.5, 2.0);
    S_cgeom50 c;
    clear(&c, 1);
    // upright above the box: the walk ends at t = 1, the lower end (0, 0, 1.25) over the face point
    fn_1000c8e0(cc, 0.0, 0.0, 2.25);
    REQUIRE(fn_10011a80(cc, box, 1, &c, kSkip) == 1);
    CHECK(c.normal[2] == 1.0);
    CHECK(c.pos[2] == 0.875);
    CHECK(c.depth == 0.25);
    CHECK(c.g1 == cc);
    CHECK(c.g2 == box);
    // lying along x, 4 long: dd2dt starts at -4 and crosses zero at t = 0.25 (x = 1)
    fn_1000e920(cc, 0.5, 4.0);
    axisX(cc->R);
    fn_1000c8e0(cc, 0.0, 0.0, 1.25);
    REQUIRE(fn_10011a80(cc, box, 1, &c, kSkip) == 1);
    CHECK(c.pos[0] == 1.0);
    CHECK(c.pos[2] == 0.875);
    CHECK(c.normal[2] == 1.0);
    CHECK(c.depth == 0.25);
    // the helper alone
    const double p1[3] = {2.0, 0.0, 1.25}, p2[3] = {-2.0, 0.0, 1.25}, centre[3] = {0, 0, 0};
    double R[12];
    identity(R);
    const double side[3] = {2.0, 2.0, 2.0};
    double lp[3], bp[3];
    fn_10020e60(p1, p2, centre, R, side, lp, bp);
    CHECK(lp[0] == 1.0);
    CHECK(lp[2] == 1.25);
    CHECK(bp[0] == 1.0);
    CHECK(bp[1] == 0.0);
    CHECK(bp[2] == 1.0);
    // apart
    fn_1000c8e0(cc, 0.0, 0.0, 2.0);
    CHECK(fn_10011a80(cc, box, 1, &c, kSkip) == 0);
    fn_1001a450(space);
}

TEST_CASE("riwc ode coll: capsule-capsule, parallel and crossed (0x10011bb0, 0x10020640)") {
    S_space80* space = fn_1001a3e0(nullptr);
    S_geom68* a = fn_1000e890(space, 0.5, 2.0);
    S_geom68* b = fn_1000e890(space, 0.5, 2.0);
    S_cgeom50 c[2];
    clear(c, 2);
    // parallel: k = -0.5, overlap -0.5..1; one contact at the middle 0.25
    fn_1000c8e0(b, 0.5, 0.0, 0.5);
    REQUIRE(fn_10011bb0(a, b, 1, c, kSkip) == 1);
    CHECK(c[0].normal[0] == -1.0);
    CHECK(c[0].pos[0] == 0.25);
    CHECK(c[0].pos[2] == 0.25);
    CHECK(c[0].depth == 0.5);
    CHECK(c[0].g1 == a);
    CHECK(c[0].g2 == b);
    // two asked for: the ends of the overlap
    REQUIRE(fn_10011bb0(a, b, 2, c, kSkip) == 2);
    CHECK(c[0].pos[2] == -0.5);
    CHECK(c[1].pos[0] == 0.25);
    CHECK(c[1].pos[2] == 1.0);
    CHECK(c[1].depth == 0.5);
    CHECK(c[1].g1 == a);
    CHECK(c[1].g2 == b);
    // crossed: b along x over a's top; the end a1 against the inside of b (db1 <= 0 <= db2)
    axisX(b->R);
    fn_1000c8e0(b, 0.0, 0.0, 1.5);
    REQUIRE(fn_10011bb0(a, b, 1, c, kSkip) == 1);
    CHECK(c[0].normal[2] == -1.0);
    CHECK(c[0].pos[2] == 1.25);
    CHECK(c[0].depth == 0.5);
    // the helper's inner points (det = 16)
    const double a1[3] = {-1, 0, 0}, a2[3] = {1, 0, 0}, b1[3] = {0, -1, 1}, b2[3] = {0, 1, 1};
    double cp1[3], cp2[3];
    fn_10020640(a1, a2, b1, b2, cp1, cp2);
    CHECK(cp1[0] == 0.0);
    CHECK(cp1[2] == 0.0);
    CHECK(cp2[1] == 0.0);
    CHECK(cp2[2] == 1.0);
    // apart
    fn_1000c8e0(b, 0.0, 0.0, 3.0);
    CHECK(fn_10011bb0(a, b, 1, c, kSkip) == 0);
    fn_1001a450(space);
}

TEST_CASE("riwc ode coll: capsule-plane (0x10012110)") {
    S_space80* space = fn_1001a3e0(nullptr);
    S_geom68* cc = fn_1000e890(space, 0.5, 2.0);
    S_geom68* plane = fn_1000ea00(space, 0.0, 0.0, 1.0, 0.0);
    S_cgeom50 c[2];
    clear(c, 2);
    // upright: the lower cap, depth (0 - 0.25) + 0.5; the upper one is out
    fn_1000c8e0(cc, 0.0, 0.0, 1.25);
    REQUIRE(fn_10012110(cc, plane, 2, c, kSkip) == 1);
    CHECK(c[0].pos[2] == -0.25);
    CHECK(c[0].normal[2] == 1.0);
    CHECK(c[0].depth == 0.25);
    CHECK(c[0].g1 == cc);
    CHECK(c[0].g2 == plane);
    CHECK(c[1].g1 == nullptr);
    // lying: both caps
    axisX(cc->R);
    fn_1000c8e0(cc, 0.0, 0.0, 0.25);
    REQUIRE(fn_10012110(cc, plane, 2, c, kSkip) == 2);
    CHECK(c[0].pos[0] == 1.0);
    CHECK(c[0].pos[2] == -0.25);
    CHECK(c[1].pos[0] == -1.0);
    CHECK(c[1].depth == 0.25);
    CHECK(c[1].g2 == plane);
    // the reverse cell
    REQUIRE(fn_1000c0f0(plane, cc, 1, c, kSkip) == 1);
    CHECK(c[0].normal[2] == -1.0);
    // apart
    fn_1000c8e0(cc, 0.0, 0.0, 2.0);
    CHECK(fn_10012110(cc, plane, 2, c, kSkip) == 0);
    fn_1001a450(space);
}

TEST_CASE("riwc ode coll: ray-sphere (0x10012390, 0x10012420)") {
    S_space80* space = fn_1001a3e0(nullptr);
    S_geom68* sphere = fn_1000e430(space, 1.0);
    Ray ray(0.0, 0.0, -5.0, 10.0);
    S_cgeom50 c;
    clear(&c, 1);
    // B = -5, C = 24: the near hit at 4
    REQUIRE(fn_10012390(&ray.g, sphere, 1, &c, kSkip) == 1);
    CHECK(c.depth == 4.0);
    CHECK(c.pos[2] == -1.0);
    CHECK(c.normal[2] == -1.0);
    CHECK(c.g1 == &ray.g);
    CHECK(c.g2 == sphere);
    // from the inside: the far hit, the normal turned in
    ray.pos[2] = 0.0;
    REQUIRE(fn_10012390(&ray.g, sphere, 1, &c, kSkip) == 1);
    CHECK(c.depth == 1.0);
    CHECK(c.pos[2] == 1.0);
    CHECK(c.normal[2] == -1.0);
    // too short, and past the side
    ray.pos[2] = -5.0;
    ray.g.length = 3.0;
    CHECK(fn_10012390(&ray.g, sphere, 1, &c, kSkip) == 0);
    ray.g.length = 10.0;
    ray.pos[0] = 2.0;
    CHECK(fn_10012390(&ray.g, sphere, 1, &c, kSkip) == 0);
    fn_1001a450(space);
}

TEST_CASE("riwc ode coll: ray-box (0x100125f0)") {
    S_space80* space = fn_1001a3e0(nullptr);
    S_geom68* box = fn_1000e620(space, 2.0, 2.0, 2.0);
    Ray ray(0.0, 0.0, -5.0, 10.0);
    S_cgeom50 c;
    clear(&c, 1);
    // lo 4 on axis 2; the normal is the face's sign -1
    REQUIRE(fn_100125f0(&ray.g, box, 1, &c, kSkip) == 1);
    CHECK(c.depth == 4.0);
    CHECK(c.pos[2] == -1.0);
    CHECK(c.normal[0] == 0.0);
    CHECK(c.normal[2] == -1.0);
    CHECK(c.g1 == &ray.g);
    CHECK(c.g2 == box);
    // from the inside: lo < 0, hi 1 on the far face, the normal still -1
    ray.pos[2] = 0.0;
    REQUIRE(fn_100125f0(&ray.g, box, 1, &c, kSkip) == 1);
    CHECK(c.depth == 1.0);
    CHECK(c.pos[2] == 1.0);
    CHECK(c.normal[2] == -1.0);
    // pointing away
    ray.pos[2] = -5.0;
    axisMinusZ(ray.R);
    CHECK(fn_100125f0(&ray.g, box, 1, &c, kSkip) == 0);
    fn_1001a450(space);
}

TEST_CASE("riwc ode coll: ray-capsule (0x100129c0)") {
    S_space80* space = fn_1001a3e0(nullptr);
    S_geom68* cc = fn_1000e890(space, 1.0, 2.0);
    // across the side: A = 1, B = -10, C = 24, disc = 4, alpha = 4
    Ray ray(-5.0, 0.0, 0.0, 10.0);
    axisX(ray.R);
    S_cgeom50 c;
    clear(&c, 1);
    REQUIRE(fn_100129c0(&ray.g, cc, 1, &c, kSkip) == 1);
    CHECK(c.depth == 4.0);
    CHECK(c.pos[0] == -1.0);
    CHECK(c.normal[0] == -1.0);
    CHECK(c.g1 == &ray.g);
    CHECK(c.g2 == cc);
    // down the axis: the cap sphere at +1 through 0x10012420, hit at z = 2
    Ray down(0.0, 0.0, 5.0, 10.0);
    axisMinusZ(down.R);
    REQUIRE(fn_100129c0(&down.g, cc, 1, &c, kSkip) == 1);
    CHECK(c.depth == 3.0);
    CHECK(c.pos[2] == 2.0);
    CHECK(c.normal[2] == 1.0);
    fn_1001a450(space);
}

TEST_CASE("riwc ode coll: ray-plane (0x10012e30)") {
    S_space80* space = fn_1001a3e0(nullptr);
    S_geom68* plane = fn_1000ea00(space, 0.0, 0.0, 1.0, 0.0);
    Ray ray(0.0, 0.0, 5.0, 10.0);
    axisMinusZ(ray.R);
    S_cgeom50 c;
    clear(&c, 1);
    REQUIRE(fn_10012e30(&ray.g, plane, 1, &c, kSkip) == 1);
    CHECK(c.depth == 5.0);
    CHECK(c.pos[2] == 0.0);
    CHECK(c.normal[2] == 1.0);
    CHECK(c.g1 == &ray.g);
    CHECK(c.g2 == plane);
    // from below, going up: the normal is turned
    Ray up(0.0, 0.0, -5.0, 10.0);
    REQUIRE(fn_10012e30(&up.g, plane, 1, &c, kSkip) == 1);
    CHECK(c.normal[2] == -1.0);
    CHECK(c.depth == 5.0);
    // parallel, and too short (g1/g2 are written only on a hit)
    clear(&c, 1);
    Ray flat(0.0, 0.0, 5.0, 10.0);
    axisX(flat.R);
    CHECK(fn_10012e30(&flat.g, plane, 1, &c, kSkip) == 0);
    ray.g.length = 4.0;
    CHECK(fn_10012e30(&ray.g, plane, 1, &c, kSkip) == 0);
    CHECK(c.g1 == nullptr);
    fn_1001a450(space);
}

TEST_CASE("riwc ode coll: a transform collides its geom at the final pose (0x1001ba20)") {
    S_space80* space = fn_1001a3e0(nullptr);
    S_geom68* plane = fn_1000ea00(space, 0.0, 0.0, 1.0, 0.0);
    S_geom68* sphere = fn_1000e430(nullptr, 1.0);
    fn_1000c8e0(sphere, 0.0, 0.0, -0.5);
    double tpos[4] = {0.0, 0.0, 1.0, 0.0};
    double tR[12];
    identity(tR);
    S_gtrans tr{};
    tr.type = 6;
    tr.gflags = kGeomPlaceable | kGeomEnabled | kGeomAabbBad;
    tr.pos = tpos;
    tr.R = tR;
    tr.obj = sphere;
    tr.infomode = 1;
    double* ownPos = sphere->pos;
    S_cgeom50 c;
    clear(&c, 1);
    // the sphere at (0, 0, 0.5): depth 0.5, and g1 names the transform
    REQUIRE(fn_1001ba20(&tr, plane, 1, &c, kSkip) == 1);
    CHECK(tr.finalPos[2] == 0.5);
    CHECK(c.depth == 0.5);
    CHECK(c.pos[2] == -0.5);
    CHECK(c.g1 == &tr);
    CHECK(c.g2 == plane);
    CHECK(sphere->pos == ownPos);
    CHECK(sphere->pos[2] == -0.5);
    // no geom: eax 0
    tr.obj = nullptr;
    CHECK(fn_1001ba20(&tr, plane, 1, &c, kSkip) == 0);
    sphere->vtable->dtor(sphere, 1);
    fn_1001a450(space);
}

namespace {
// a stand-in for OPCODE's ray collider: one stabbed face, u = v = 0.25
struct FakeOpcode {
    static inline float ray[6];
    static inline float world[16];
    static inline float maxDist;
    static inline uint8_t closest, culling;
    static inline uint32_t count;
    static inline uint32_t entries[4];
    static inline uint32_t* entriesPtr = entries;
    static inline int32_t tris[3] = {0, 1, 2};
    static inline float verts[9] = {0, 0, 0, 1, 0, 0, 0, 1, 0};
    static int collide(void*, const float* r, const void*, const float* w, int32_t*) {
        std::memcpy(ray, r, sizeof ray);
        std::memcpy(world, w, sizeof world);
        const float d = 5.0f, u = 0.25f, v = 0.25f;
        entries[0] = 0;
        std::memcpy(&entries[1], &d, 4);
        std::memcpy(&entries[2], &u, 4);
        std::memcpy(&entries[3], &v, 4);
        count = 4;
        return 1;
    }
    static void fields(const void*, const uint8_t** t, const uint8_t** v, uint32_t* ts, uint32_t* vs) {
        *t = reinterpret_cast<const uint8_t*>(tris);
        *v = reinterpret_cast<const uint8_t*>(verts);
        *ts = 0xc;
        *vs = 0xc;
    }
};
}  // namespace

TEST_CASE("riwc ode coll: trimesh-ray turns the stabbed faces into contacts (0x1001bcb0)") {
    const S_opcodeSeam saved = g_opcode;
    int fakeCollider = 0;
    g_opcode.fn_1002a254 = FakeOpcode::collide;
    g_opcode.ray_10040e10 = &fakeCollider;
    g_opcode.ray_10040e94 = &FakeOpcode::maxDist;
    g_opcode.ray_10040e98 = &FakeOpcode::closest;
    g_opcode.ray_10040e99 = &FakeOpcode::culling;
    g_opcode.container_10040e04 = &FakeOpcode::count;
    g_opcode.container_10040e08 = &FakeOpcode::entriesPtr;
    g_opcode.meshFields = FakeOpcode::fields;
    int model = 0, meshi = 0;
    S_tridata30 data{&model, &meshi, nullptr};
    double mpos[4] = {0, 0, 0, 0};
    double mR[12];
    identity(mR);
    S_trimesh90 tm{};
    tm.type = 7;
    tm.gflags = kGeomPlaceable | kGeomEnabled;
    tm.pos = mpos;
    tm.R = mR;
    tm.triData = &data;
    Ray ray(0.25, 0.25, 5.0, 10.0);
    axisMinusZ(ray.R);
    ray.g.gflags |= 0x10000;  // first contact
    S_cgeom50 c;
    clear(&c, 1);
    REQUIRE(fn_1001bcb0(&tm, &ray.g, 1, &c, kSkip) == 1);
    CHECK(FakeOpcode::maxDist == 10.0f);
    CHECK(FakeOpcode::closest == 1);
    CHECK(FakeOpcode::culling == 0);
    CHECK(FakeOpcode::ray[2] == 5.0f);
    CHECK(FakeOpcode::ray[5] == -1.0f);
    CHECK(FakeOpcode::world[0] == 1.0f);
    CHECK(FakeOpcode::world[15] == 1.0f);
    // the hit (v * v2 + w * v0) + u * v1 with w = 0.5
    CHECK(c.pos[0] == 0.25);
    CHECK(c.pos[1] == 0.25);
    CHECK(c.pos[2] == 0.0);
    // (v2 - v0) x (v1 - v0) = (0, 0, -1); depth -((-5 - 0) / 1)
    CHECK(c.normal[2] == -1.0);
    CHECK(c.depth == 5.0);
    CHECK(c.g1 == &tm);
    CHECK(c.g2 == &ray.g);
    g_opcode = saved;
}
