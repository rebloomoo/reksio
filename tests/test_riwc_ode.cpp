// riwc Sekai.dll's ode (src/ode): single steps whose results follow exactly from the dll's code
// paths, with inputs chosen so every intermediate is a binary fraction
#include <doctest.h>

#include "objects/behaviour.h"
#include "ode/ode.h"
#include "ode/opcode_seam.h"

#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
#ifndef _WIN32
#include <sys/wait.h>
#include <unistd.h>
#endif

using namespace bloomoo::riwc::ode;

namespace {
// world with erp 0.5 and cfm 0 so the LCP's numbers stay exact
S_world40* exactWorld(double gx, double gy, double gz) {
    S_world40* w = fn_1000db50();
    fn_1000dc40(w, gx, gy, gz);
    fn_1000dc90(w, 0.5);
    fn_1000dce0(w, 0.0);
    return w;
}
}  // namespace

TEST_CASE("riwc ode: world and body defaults (0x1000db50, 0x1000cab0)") {
    S_world40* w = fn_1000db50();
    CHECK(w->erp == 0.2);
    CHECK(w->cfm == 1e-10);
    S_body250* b = fn_1000cab0(w);
    CHECK(w->nb == 1);
    CHECK(w->firstbody == b);
    CHECK(b->mass.mass == 1.0);
    CHECK(b->invMass == 1.0);
    CHECK(b->q[0] == 1.0);
    CHECK(b->R[0] == 1.0);
    CHECK(b->R[5] == 1.0);
    CHECK(b->R[10] == 1.0);
    S_body250* b2 = fn_1000cab0(w);
    // prepended
    CHECK(w->firstbody == b2);
    CHECK(b2->next == b);
    fn_1000cc30(b2);
    CHECK(w->nb == 1);
    CHECK(w->firstbody == b);
    fn_1000dba0(w);
}

TEST_CASE("riwc ode: a free fall step (0x1000dd30 -> 0x1001e6f0)") {
    S_world40* w = exactWorld(0.0, -8.0, 0.0);
    S_body250* b = fn_1000cab0(w);
    S_mass88 m;
    fn_10018b10(&m, 2.0, 1.0);  // mass 2, I = 2 * 1 * 1 * 0.4 on the diagonal
    fn_1000d0d0(b, &m);
    CHECK(b->invMass == 0.5);
    fn_1000cd80(b, 0.0, 3.0, 0.0);
    fn_1000dd30(w, 0.25);
    // facc = 2 * -8, cforce = -16 * 0.25, lvel = 0.5 * -4, pos = 0.25 * -2 + 3
    CHECK(b->lvel[1] == -2.0);
    CHECK(b->pos[1] == 2.5);
    CHECK(b->lvel[0] == 0.0);
    CHECK(b->facc[1] == 0.0);
    fn_1000dba0(w);
}

TEST_CASE("riwc ode: sphere falling onto a plane, one contact step") {
    S_world40* w = exactWorld(0.0, -8.0, 0.0);
    S_space80* space = fn_1001a3e0(nullptr);
    S_body250* b = fn_1000cab0(w);
    S_mass88 m;
    fn_10018b10(&m, 2.0, 1.0);
    fn_1000d0d0(b, &m);
    S_geom68* sphere = fn_1000e430(space, 1.0);
    fn_1000c750(sphere, b);
    fn_1000cd80(b, 0.0, 0.75, 0.0);
    S_geom68* plane = fn_1000ea00(space, 0.0, 1.0, 0.0, 0.0);
    CHECK(sphere->type == 0);
    CHECK(plane->type == 4);

    S_cgeom50 cg[4];
    std::memset(cg, 0, sizeof cg);
    const int n = fn_1000c0f0(sphere, plane, 4, cg, (int)sizeof(S_cgeom50));
    REQUIRE(n == 1);
    CHECK(cg[0].depth == 0.25);
    CHECK(cg[0].normal[1] == 1.0);
    CHECK(cg[0].pos[1] == -0.25);
    CHECK(cg[0].g1 == sphere);
    CHECK(cg[0].g2 == plane);
    // the reversed pair turns the normal round and swaps the geoms
    S_cgeom50 rc;
    std::memset(&rc, 0, sizeof rc);
    REQUIRE(fn_1000c0f0(plane, sphere, 1, &rc, (int)sizeof(S_cgeom50)) == 1);
    CHECK(rc.normal[1] == -1.0);
    CHECK(rc.g1 == plane);
    CHECK(rc.g2 == sphere);

    S_contactC8 c;
    std::memset(&c, 0, sizeof c);
    c.surface.mode = 0;
    c.surface.mu = 0.0;
    c.geom = cg[0];
    S_jgroup14* group = fn_1000d810();
    S_joint38* j = fn_1000d560(w, group, &c);
    fn_1000d970(j, b, nullptr);
    S_feedback80 fb;
    std::memset(&fb, 0, sizeof fb);
    fn_1000da90(j, &fb);
    fn_1000dd30(w, 0.25);
    // one row: A = 0.5, rhs = 4 * (0.5 * 4 * 0.25) - (-8) = 10, lambda = 20;
    // cforce = (20 - 16) * 0.25 = 1, lvel = 0.5, pos = 0.75 + 0.25 * 0.5
    CHECK(fb.f1[1] == 20.0);
    CHECK(b->lvel[1] == 0.5);
    CHECK(b->pos[1] == 0.875);
    fn_1000d840(group);
    CHECK(w->nj == 0);
    fn_1001a450(space);
    fn_1000dba0(w);
}

TEST_CASE("riwc ode: sphere-box contacts (0x10010bd0 and its reverse)") {
    S_space80* space = fn_1001a3e0(nullptr);
    S_geom68* box = fn_1000e620(space, 2.0, 2.0, 2.0);
    S_geom68* sphere = fn_1000e430(space, 1.0);
    // outside the box: the nearest point on its face
    fn_1000c8e0(sphere, 0.0, 1.5, 0.0);
    S_cgeom50 cg;
    std::memset(&cg, 0, sizeof cg);
    REQUIRE(fn_1000c0f0(sphere, box, 1, &cg, (int)sizeof(S_cgeom50)) == 1);
    CHECK(cg.depth == 0.5);
    CHECK(cg.normal[0] == 0.0);
    CHECK(cg.normal[1] == 1.0);
    CHECK(cg.pos[1] == 1.0);
    REQUIRE(fn_1000c0f0(box, sphere, 1, &cg, (int)sizeof(S_cgeom50)) == 1);
    CHECK(cg.normal[1] == -1.0);
    CHECK(cg.g1 == box);
    CHECK(cg.g2 == sphere);
    // the centre inside: the face of the largest coordinate, depth (1 - 0.25) + 1
    fn_1000c8e0(sphere, 0.25, 0.0, 0.0);
    REQUIRE(fn_1000c0f0(sphere, box, 1, &cg, (int)sizeof(S_cgeom50)) == 1);
    CHECK(cg.depth == 1.75);
    CHECK(cg.normal[0] == 1.0);
    CHECK(cg.pos[0] == 0.25);
    // apart
    fn_1000c8e0(sphere, 0.0, 2.5, 0.0);
    CHECK(fn_1000c0f0(sphere, box, 1, &cg, (int)sizeof(S_cgeom50)) == 0);
    fn_1001a450(space);
}

TEST_CASE("riwc ode: box-box face contacts (0x10011100, 0x1000ee20)") {
    S_space80* space = fn_1001a3e0(nullptr);
    S_geom68* big = fn_1000e620(space, 2.0, 2.0, 2.0);
    S_geom68* small = fn_1000e620(space, 1.0, 1.0, 1.0);
    fn_1000c8e0(small, 0.0, 1.25, 0.0);
    S_cgeom50 cg[4];
    std::memset(cg, 0, sizeof cg);
    // the reference face is the big box's top (code 2); the small box's bottom is clipped to it
    REQUIRE(fn_1000c0f0(big, small, 4, cg, (int)sizeof(S_cgeom50)) == 4);
    const double xs[4] = {-0.5, -0.5, 0.5, 0.5};
    const double zs[4] = {-0.5, 0.5, 0.5, -0.5};
    for (int i = 0; i < 4; i++) {
        CHECK(cg[i].pos[0] == xs[i]);
        CHECK(cg[i].pos[1] == 0.75);
        CHECK(cg[i].pos[2] == zs[i]);
        CHECK(cg[i].depth == 0.25);
        CHECK(cg[i].normal[1] == -1.0);
        CHECK(cg[i].g1 == big);
        CHECK(cg[i].g2 == small);
    }
    // one contact wanted: the deepest (all equal: the first) through the culling
    std::memset(cg, 0, sizeof cg);
    REQUIRE(fn_1000c0f0(big, small, 1, cg, (int)sizeof(S_cgeom50)) == 1);
    CHECK(cg[0].pos[0] == -0.5);
    CHECK(cg[0].pos[2] == -0.5);
    // boxes of equal size face to face: the corners on the rectangle's edges come back through
    // the clip's crossings
    fn_1000e6e0(small, 2.0, 2.0, 2.0);
    fn_1000c8e0(small, 0.0, 1.5, 0.0);
    REQUIRE(fn_1000c0f0(big, small, 4, cg, (int)sizeof(S_cgeom50)) == 4);
    CHECK(cg[0].depth == 0.5);
    CHECK(cg[0].pos[1] == 0.5);
    // apart
    fn_1000c8e0(small, 0.0, 3.0, 0.0);
    CHECK(fn_1000c0f0(big, small, 4, cg, (int)sizeof(S_cgeom50)) == 0);
    fn_1001a450(space);
}

TEST_CASE("riwc ode: the hash space finds the touching pair (0x10019e90)") {
    S_space80* space = fn_1001a3e0(nullptr);
    S_geom68* a = fn_1000e430(space, 1.0);
    S_geom68* b = fn_1000e430(space, 1.0);
    S_geom68* c = fn_1000e430(space, 1.0);
    fn_1000c8e0(a, 0.0, 0.0, 0.0);
    fn_1000c8e0(b, 1.5, 0.0, 0.0);
    fn_1000c8e0(c, 10.0, 0.0, 0.0);
    struct Pairs {
        int n = 0;
        S_geom68* g[8][2];
    } pairs;
    fn_1001a5b0(space, &pairs, [](void* d, S_geom68* o1, S_geom68* o2) {
        auto* p = static_cast<Pairs*>(d);
        p->g[p->n][0] = o1;
        p->g[p->n][1] = o2;
        p->n++;
    });
    REQUIRE(pairs.n == 1);
    const bool ab = (pairs.g[0][0] == a && pairs.g[0][1] == b) || (pairs.g[0][0] == b && pairs.g[0][1] == a);
    CHECK(ab);
    // the aabb the space computed for a sphere
    CHECK(b->aabb[0] == 0.5);
    CHECK(b->aabb[1] == 2.5);
    fn_1001a450(space);
}

TEST_CASE("riwc ode: a hinge holds its body against gravity (0x10013d50)") {
    S_world40* w = exactWorld(0.0, -1.0, 0.0);
    S_body250* b = fn_1000cab0(w);
    fn_1000cd80(b, 1.0, 0.0, 0.0);
    S_joint38* j = fn_1000d450(w, nullptr);
    fn_1000d970(j, b, nullptr);
    fn_100142f0(j, 1.0, 0.0, 0.0);
    fn_100143d0(j, 0.0, 0.0, 1.0);
    auto* h = static_cast<S_hinge130*>(j);
    CHECK(h->axis1[2] == 1.0);
    CHECK(h->anchor2[0] == 1.0);
    S_info1 info;
    j->vtable->getInfo1(j, &info);
    CHECK(info.m == 5);
    CHECK(info.nub == 5);
    S_feedback80 fb;
    std::memset(&fb, 0, sizeof fb);
    fn_1000da90(j, &fb);
    fn_1000dd30(w, 1.0);
    // five bound rows, A = I: lambda = (0, 1, 0, 0, 0) cancels gravity
    CHECK(fb.f1[0] == 0.0);
    CHECK(fb.f1[1] == 1.0);
    CHECK(fb.t1[2] == 0.0);
    CHECK(b->lvel[1] == 0.0);
    CHECK(b->pos[0] == 1.0);
    CHECK(b->pos[1] == 0.0);
    fn_1000d7a0(j);
    CHECK(w->nj == 0);
    fn_1000dba0(w);
}

TEST_CASE("riwc ode: the limit/motor setter keeps the dll's checks (0x10012fa0)") {
    S_limot58 l;
    std::memset(&l, 0, sizeof l);
    l.lostop = -1.0;
    l.histop = 1.0;
    fn_10012fa0(&l, 0, 2.0);  // above histop: refused
    CHECK(l.lostop == -1.0);
    fn_10012fa0(&l, 0, 0.5);
    CHECK(l.lostop == 0.5);
    fn_10012fa0(&l, 3, -1.0);  // negative fmax refused
    CHECK(l.fmax == 0.0);
    fn_10012fa0(&l, 4, 1.5);  // fudge above 1 refused
    CHECK(l.fudgeFactor == 0.0);
    fn_10012fa0(&l, 4, 0.75);
    CHECK(l.fudgeFactor == 0.75);
    fn_10012fa0(&l, 9, 1.0);  // out of range: nothing
}

TEST_CASE("riwc ode: the joint group frees in reverse order and reuses its arena") {
    S_world40* w = exactWorld(0.0, 0.0, 0.0);
    S_jgroup14* g = fn_1000d810();
    S_contactC8 c;
    std::memset(&c, 0, sizeof c);
    S_joint38* j1 = fn_1000d560(w, g, &c);
    S_joint38* j2 = fn_1000d560(w, g, &c);
    CHECK(g->num == 2);
    CHECK(w->nj == 2);
    CHECK((j1->flags & 1) == 1);
    fn_1000d890(g);
    CHECK(g->num == 0);
    CHECK(w->nj == 0);
    // the first arena is kept: the next joint lands where j1 was
    S_joint38* j3 = fn_1000d560(w, g, &c);
    CHECK(j3 == j1);
    (void)j2;
    fn_1000d840(g);
    fn_1000dba0(w);
}

// ------------------------------------------------------------------------------------------------
// the trimesh colliders (0x1001d850, 0x1001c270) over OPCODE through the seam. the mesh is a square
// in y = 0 cut along a diagonal, (-4,-4) (-4,12) (4,-4) (4,12) in x, z, both triangles wound so that
// e1 x e2 points up; every float and double the colliders compute on it below is exact

namespace {
const double kMeshVerts[] = {-4, 0, -4, -4, 0, 12, 4, 0, -4, 4, 0, 12};
const int kMeshTris[] = {0, 1, 2, 1, 3, 2};

struct Trimesh {
    S_tridata30* data;
    S_geom68* geom;
    Trimesh(S_space80* space, const double* verts, int nverts, const int* tris, int nidx) {
        bindOpcodeSeam();
        data = fn_1001a8a0();
        fn_1001a910(data, verts, nverts, tris, nidx);
        geom = fn_1001ac30(space, data, nullptr, nullptr, nullptr);
    }
};
}  // namespace

TEST_CASE("riwc ode: trimesh-sphere, one contact inside a triangle (0x1001d850)") {
    S_space80* space = fn_1001a3e0(nullptr);
    Trimesh tm(space, kMeshVerts, 4, kMeshTris, 6);
    CHECK(tm.geom->type == 7);
    S_geom68* sphere = fn_1000e430(space, 1.0);
    fn_1000c8e0(sphere, -1.0, 0.75, -1.0);

    // the first triangle: e1 = (0,0,16), e2 = (8,0,0), D = v0 - c = (-3,-0.75,-3); a 256, b 0, c 64,
    // d -48, e -24, f 18.5625, det 16384, s 3072, t 6144: the region inside, s 0.1875, t 0.375,
    // dist^2 ((24 - 48) * 0.375) + ((48 - 96) * 0.1875) + 18.5625 = 0.5625. the second triangle's
    // nearest point (on its edge v1 v2) is 3.2 away
    S_cgeom50 cg[4];
    std::memset(cg, 0, sizeof cg);
    REQUIRE(fn_1000c0f0(tm.geom, sphere, 4, cg, (int)sizeof(S_cgeom50)) == 1);
    CHECK(cg[0].depth == 0.25);
    CHECK(cg[0].normal[0] == 0.0);
    CHECK(cg[0].normal[1] == -1.0);  // e2 x e1, into the trimesh
    CHECK(cg[0].normal[2] == 0.0);
    CHECK(cg[0].pos[0] == -1.0);  // (0.375 * 4 + 0.1875 * -4) + -4 * 0.4375
    CHECK(cg[0].pos[1] == 0.0);
    CHECK(cg[0].pos[2] == -1.0);
    CHECK(cg[0].g1 == tm.geom);
    CHECK(cg[0].g2 == sphere);
    // one cache entry for this sphere, found again on the next call
    auto* t = static_cast<S_trimesh90*>(tm.geom);
    REQUIRE(t->cacheA.size == 1);
    CHECK(static_cast<S_sphereEntry2c*>(t->cacheA.data)[0].geom == sphere);
    CHECK(static_cast<S_sphereEntry2c*>(t->cacheA.data)[0].cache.fatCoeff == 1.1f);
    S_cgeom50 rc;
    std::memset(&rc, 0, sizeof rc);
    REQUIRE(fn_1000c0f0(sphere, tm.geom, 1, &rc, (int)sizeof(S_cgeom50)) == 1);
    CHECK(rc.normal[1] == 1.0);
    CHECK(rc.depth == 0.25);
    CHECK(rc.g1 == sphere);
    CHECK(rc.g2 == tm.geom);
    CHECK(t->cacheA.size == 1);
    // above the mesh: nothing
    fn_1000c8e0(sphere, -1.0, 1.5, -1.0);
    CHECK(fn_1000c0f0(tm.geom, sphere, 4, cg, (int)sizeof(S_cgeom50)) == 0);
    // a second sphere gets its own entry
    S_geom68* other = fn_1000e430(space, 0.5);
    fn_1000c8e0(other, 100.0, 0.0, 100.0);
    CHECK(fn_1000c0f0(tm.geom, other, 4, cg, (int)sizeof(S_cgeom50)) == 0);
    CHECK(t->cacheA.size == 2);
    fn_1001a450(space);
    fn_1001a8d0(tm.data);
}

TEST_CASE("riwc ode: a sphere resting on the trimesh, one contact step") {
    S_world40* w = exactWorld(0.0, -8.0, 0.0);
    S_space80* space = fn_1001a3e0(nullptr);
    Trimesh tm(space, kMeshVerts, 4, kMeshTris, 6);
    S_body250* b = fn_1000cab0(w);
    S_mass88 m;
    fn_10018b10(&m, 2.0, 1.0);
    fn_1000d0d0(b, &m);
    S_geom68* sphere = fn_1000e430(space, 1.0);
    fn_1000c750(sphere, b);
    fn_1000cd80(b, -1.0, 0.75, -1.0);

    S_cgeom50 cg;
    std::memset(&cg, 0, sizeof cg);
    REQUIRE(fn_1000c0f0(sphere, tm.geom, 4, &cg, (int)sizeof(S_cgeom50)) == 1);
    S_contactC8 c;
    std::memset(&c, 0, sizeof c);
    c.geom = cg;
    S_jgroup14* group = fn_1000d810();
    S_joint38* j = fn_1000d560(w, group, &c);
    fn_1000d970(j, b, nullptr);
    S_feedback80 fb;
    std::memset(&fb, 0, sizeof fb);
    fn_1000da90(j, &fb);
    fn_1000dd30(w, 0.25);
    // the contact is straight below the centre, so the row is the sphere-plane one: A = 0.5,
    // rhs = 4 * (0.5 * 4 * 0.25) + 8 = 10, lambda 20, lvel (20 - 16) * 0.25 * 0.5 = 0.5,
    // pos 0.75 + 0.25 * 0.5
    CHECK(fb.f1[1] == 20.0);
    CHECK(fb.f1[0] == 0.0);
    CHECK(fb.t1[0] == 0.0);
    CHECK(b->lvel[1] == 0.5);
    CHECK(b->pos[0] == -1.0);
    CHECK(b->pos[1] == 0.875);
    CHECK(b->pos[2] == -1.0);
    fn_1000d840(group);
    fn_1001a450(space);
    fn_1001a8d0(tm.data);
    fn_1000dba0(w);
}

TEST_CASE("riwc ode: trimesh-box, the clipped triangle's vertices (0x1001c270, 0x1001d360)") {
    S_space80* space = fn_1001a3e0(nullptr);
    Trimesh tm(space, kMeshVerts, 4, kMeshTris, 6);
    S_geom68* box = fn_1000e620(space, 4.0, 4.0, 4.0);
    fn_1000c8e0(box, -2.0, 1.75, -2.0);

    // the box's faces through the origin (x <= 0, z <= 0) have d = -0, so no epsilon: the first
    // triangle (-4,-4) (-4,12) (4,-4) is cut at t = 0.5, 0.5, then 0.75, 0.5 into the square
    // (-4,-4) (-4,0) (0,0) (0,-4); the other four faces leave it. the deepest corner is 0.25 below
    // y = 0; a vertex on a triangle edge is 0 from it, (0,0,0) is 4, 1.79 and 4 from the edges
    S_cgeom50 cg[8];
    std::memset(cg, 0, sizeof cg);
    REQUIRE(fn_1000c0f0(tm.geom, box, 8, cg, (int)sizeof(S_cgeom50)) == 4);
    const double px[] = {-4, -4, 0, 0}, pz[] = {-4, 0, 0, -4}, depth[] = {0, 0, 0.25, 0};
    for (int i = 0; i < 4; i++) {
        CAPTURE(i);
        CHECK(cg[i].pos[0] == px[i]);
        CHECK(cg[i].pos[1] == 0.0);
        CHECK(cg[i].pos[2] == pz[i]);
        CHECK(cg[i].pos[3] == 0.0);
        CHECK(cg[i].normal[0] == 0.0);
        CHECK(cg[i].normal[1] == -1.0);
        CHECK(cg[i].normal[2] == 0.0);
        CHECK(cg[i].depth == depth[i]);
        CHECK(cg[i].g1 == tm.geom);
        CHECK(cg[i].g2 == box);
    }
    auto* t = static_cast<S_trimesh90*>(tm.geom);
    REQUIRE(t->cacheB.size == 1);
    CHECK(static_cast<S_obbEntry58*>(t->cacheB.data)[0].geom == box);
    CHECK(static_cast<S_obbEntry58*>(t->cacheB.data)[0].cache.fatCoeff == 5.0f);
    // the reversed pair, and the contact limit
    REQUIRE(fn_1000c0f0(box, tm.geom, 2, cg, (int)sizeof(S_cgeom50)) == 2);
    CHECK(cg[0].normal[1] == 1.0);
    CHECK(cg[1].pos[2] == 0.0);
    CHECK(cg[0].g1 == box);
    CHECK(t->cacheB.size == 1);
    // lifted clear of the mesh
    fn_1000c8e0(box, -2.0, 2.5, -2.0);
    CHECK(fn_1000c0f0(tm.geom, box, 8, cg, (int)sizeof(S_cgeom50)) == 0);
    fn_1001a450(space);
    fn_1001a8d0(tm.data);
}

// a triangle in x + y + z = 0 through a 2x2x2 box at the origin: the box's section is a hexagon, the triangle's
// corners stick out past three of its vertices and each of its edges cuts off one of the other three, so 0x1001d360's
// six clips end with nine vertices
namespace {
const double kNineVerts[] = {1.5, -1.5, 0, 0, 1.5, -1.5, -1.5, 0, 1.5};
const int kNineTris[] = {0, 1, 2};
int nineClip() {
    S_space80* space = fn_1001a3e0(nullptr);
    Trimesh tm(space, kNineVerts, 3, kNineTris, 3);
    S_geom68* box = fn_1000e620(space, 2.0, 2.0, 2.0);
    fn_1000c8e0(box, 0.0, 0.0, 0.0);
    // the max contacts check is the no-op assert: room for every clipped vertex
    S_cgeom50 cg[16];
    std::memset(cg, 0, sizeof cg);
    const int n = fn_1000c0f0(tm.geom, box, 16, cg, (int)sizeof(S_cgeom50));
    fn_1001a450(space);
    fn_1001a8d0(tm.data);
    return n;
}
}  // namespace

TEST_CASE("riwc ode: a ninth clipped vertex (0x1001d360): the guard keeps eight, BLOOMOO_STRICT=1 crashes") {
    REQUIRE(!bloomoo::objects::strictMode());
    const int n = nineClip();
    CHECK(n > 0);
    CHECK(n <= 8);
#ifndef _WIN32
    std::fflush(stdout);
    std::fflush(stderr);
    const pid_t pid = fork();
    if (pid == 0) {
        std::signal(SIGABRT, SIG_DFL);
        std::freopen("/dev/null", "w", stderr);
        bloomoo::objects::strictMode() = true;
        nineClip();
        _exit(0);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    CHECK(WIFSIGNALED(st));
    CHECK(WTERMSIG(st) == SIGABRT);
#endif
}

TEST_CASE("riwc ode: trimesh-box merges contacts closer than 0.001 (squared)") {
    // the first triangle twice: the second copy's vertices merge into the first's contacts. the merge
    // adds normal and depth into the old contact and counts it in the new slot (the dll's quirk), so
    // the old contact's depth comes out summed and divided by 1
    const double verts[] = {-4, 0, -4, -4, 0, 12, 4, 0, -4, -4, 0, -4, -4, 0, 12, 4, 0, -4};
    const int tris[] = {0, 1, 2, 3, 4, 5};
    S_space80* space = fn_1001a3e0(nullptr);
    Trimesh tm(space, verts, 6, tris, 6);
    S_geom68* box = fn_1000e620(space, 4.0, 4.0, 4.0);
    fn_1000c8e0(box, -2.0, 1.75, -2.0);
    S_cgeom50 cg[8];
    std::memset(cg, 0, sizeof cg);
    REQUIRE(fn_1000c0f0(tm.geom, box, 8, cg, (int)sizeof(S_cgeom50)) == 4);
    CHECK(cg[2].depth == 0.5);
    CHECK(cg[0].depth == 0.0);
    CHECK(cg[2].normal[1] == -1.0);  // (0,-2,0) normalised
    fn_1001a450(space);
    fn_1001a8d0(tm.data);
}

TEST_CASE("riwc ode: a trimesh world end to end (hash space, contact joints, steps)") {
    S_world40* w = fn_1000db50();
    fn_1000dc40(w, 0.0, -9.81, 0.0);
    S_space80* space = fn_1001a3e0(nullptr);
    Trimesh tm(space, kMeshVerts, 4, kMeshTris, 6);
    S_body250* sb = fn_1000cab0(w);
    S_mass88 m;
    fn_10018b10(&m, 1.0, 0.5);
    fn_1000d0d0(sb, &m);
    S_geom68* sphere = fn_1000e430(space, 0.5);
    fn_1000c750(sphere, sb);
    fn_1000cd80(sb, -2.0, 1.0, -2.0);
    S_body250* bb = fn_1000cab0(w);
    fn_10018d50(&m, 1.0, 1.0, 1.0, 1.0);
    fn_1000d0d0(bb, &m);
    S_geom68* box = fn_1000e620(space, 1.0, 1.0, 1.0);
    fn_1000c750(box, bb);
    fn_1000cd80(bb, 1.0, 1.0, 6.0);
    S_jgroup14* group = fn_1000d810();
    struct Ctx {
        S_world40* w;
        S_jgroup14* group;
        int contacts;
    } ctx{w, group, 0};
    for (int step = 0; step < 60; step++) {
        fn_1001a5b0(space, &ctx, [](void* d, S_geom68* o1, S_geom68* o2) {
            auto* x = static_cast<Ctx*>(d);
            S_cgeom50 cg[8];
            std::memset(cg, 0, sizeof cg);
            const int n = fn_1000c0f0(o1, o2, 8, cg, (int)sizeof(S_cgeom50));
            for (int i = 0; i < n; i++) {
                S_contactC8 c;
                std::memset(&c, 0, sizeof c);
                c.surface.mu = 0.5;
                c.geom = cg[i];
                S_joint38* j = fn_1000d560(x->w, x->group, &c);
                fn_1000d970(j, fn_1000c8b0(o1), fn_1000c8b0(o2));
                x->contacts++;
            }
        });
        fn_1000dd30(w, 0.02);
        fn_1000d890(group);
    }
    CHECK(ctx.contacts > 0);
    // both came down onto y = 0 and rest there
    CHECK(sb->pos[1] == doctest::Approx(0.5).epsilon(0.05));
    CHECK(bb->pos[1] == doctest::Approx(0.5).epsilon(0.1));
    CHECK(sb->pos[0] == doctest::Approx(-2.0));
    CHECK(sb->pos[2] == doctest::Approx(-2.0));
    CHECK(bb->pos[0] == doctest::Approx(1.0));
    CHECK(bb->pos[2] == doctest::Approx(6.0));
    fn_1000d840(group);
    fn_1001a450(space);
    fn_1001a8d0(tm.data);
    fn_1000dba0(w);
}

TEST_CASE("riwc ode: trimesh colliders on a shipped level mesh (SAMOCHODZIK/gora.sek)") {
    // the first object chunk of gora.sek (v4, type 1, block type 0: a trimesh of 32 triangles, a prism
    // between z = 0 and z = 300). read as 0x100048f0 reads it: property block, a dword, the triangle
    // count, then per triangle a name, three 32 byte vertex records (x, y, z first) and 12 bytes.
    // built here straight from the file's floats at the origin
    const std::string path = std::string(BLOOMOO_GAME_DIR) + "/../RiWC-Patched/Dane/Game/Przygoda/SAMOCHODZIK/gora.sek";
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        MESSAGE("no RiWC-Patched next to the game folder, skipped: " << path);
        return;
    }
    std::vector<uint8_t> b((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    REQUIRE(b.size() > 0x40);
    REQUIRE(std::memcmp(b.data(), "SEKAI81080701915", 16) == 0);
    REQUIRE(std::string((const char*)b.data() + 16, 3) == "004");
    size_t o = 19;
    auto u32 = [&]() {
        uint32_t v;
        std::memcpy(&v, b.data() + o, 4);
        o += 4;
        return v;
    };
    auto cstr = [&]() {
        while (b[o] != 0) o++;
        o++;
    };
    REQUIRE(u32() > 0);    // chunks
    REQUIRE(u32() == 1);   // type
    (void)u32();           // size (not what the reader consumes)
    (void)u32();           // id
    REQUIRE(u32() == 0);   // block type: trimesh
    o += 36;
    for (uint32_t n = u32(); n > 0; n--) {
        cstr();
        if (u32() == 2)
            cstr();
        else
            o += 4;
    }
    (void)u32();
    const uint32_t ntri = u32();
    REQUIRE(ntri == 32);
    std::vector<double> verts;
    std::vector<int> tris;
    for (uint32_t i = 0; i < ntri; i++) {
        cstr();
        for (int k = 0; k < 3; k++) {
            float p[3];
            std::memcpy(p, b.data() + o + 32 * k, 12);
            verts.insert(verts.end(), {p[0], p[1], p[2]});
            tris.push_back((int)tris.size());
        }
        o += 96 + 12;
    }

    S_space80* space = fn_1001a3e0(nullptr);
    Trimesh tm(space, verts.data(), (int)ntri * 3, tris.data(), (int)tris.size());
    // a sphere of radius 2, 1.5 above the top cap, over triangle 9 ((-480,239) (-491,318) (-511,305),
    // more than 7 from its edges): one contact, depth 0.5, normal e2 x e1 = (0, 0, -1723) / 1723
    S_geom68* sphere = fn_1000e430(space, 2.0);
    fn_1000c8e0(sphere, -494.0, 287.0, 301.5);
    S_cgeom50 cg[8];
    std::memset(cg, 0, sizeof cg);
    REQUIRE(fn_1000c0f0(tm.geom, sphere, 8, cg, (int)sizeof(S_cgeom50)) == 1);
    CHECK(cg[0].normal[0] == 0.0);
    CHECK(cg[0].normal[1] == 0.0);
    CHECK(cg[0].normal[2] == -1.0);
    CHECK(cg[0].depth == doctest::Approx(0.5).epsilon(1e-6));
    CHECK(cg[0].pos[0] == doctest::Approx(-494.0).epsilon(1e-7));
    CHECK(cg[0].pos[1] == doctest::Approx(287.0).epsilon(1e-7));
    CHECK(cg[0].pos[2] == doctest::Approx(300.0).epsilon(1e-7));
    // a 2 x 2 x 2 box 0.25 into the same cap: its footprint, 4 contacts, each 0.25 deep (the plane is
    // (0, 0, 1723) / 1723 at 516900 / 1723 = 300, the corners 0.25 below it)
    S_geom68* box = fn_1000e620(space, 2.0, 2.0, 2.0);
    fn_1000c8e0(box, -494.0, 287.0, 300.75);
    REQUIRE(fn_1000c0f0(tm.geom, box, 8, cg, (int)sizeof(S_cgeom50)) == 4);
    for (int i = 0; i < 4; i++) {
        CAPTURE(i);
        CHECK(cg[i].depth == 0.25);
        CHECK(cg[i].normal[2] == -1.0);
        CHECK(std::fabs(std::fabs(cg[i].pos[0] + 494.0) - 1.0) < 1e-4);
        CHECK(std::fabs(std::fabs(cg[i].pos[1] - 287.0) - 1.0) < 1e-4);
        CHECK(cg[i].pos[2] == doctest::Approx(300.0));
    }
    fn_1001a450(space);
    fn_1001a8d0(tm.data);
}
