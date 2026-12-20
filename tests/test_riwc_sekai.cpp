// riwc's Sekai.dll wrapper: the .sek loader on the shipped files (read only), A*, the timer and the tick, the contact
// callback and the export quirks, over a recording stand-in for the ode seam
#include <doctest.h>

#include "sekai/fpu.h"
#include "sekai/host.h"
#include "sekai/internal.h"
#include "sekai/sekai.h"

#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <vector>

#ifndef _WIN32
#include <sys/wait.h>
#include <unistd.h>
#endif

#include "sekai_fakes_riwc_ric.h"

namespace {

std::string riwc() { return BLOOMOO_RIWC_DIR; }

struct SekFile {
    const char* path;
    long size;
    int entities, trimeshes, meshes, nodes, edges;
};
const SekFile kFiles[] = {
#include "riwc_sek_files.inc"
};

#ifndef _WIN32
bool aborts(const std::function<void()>& fn) {
    std::fflush(stdout);
    std::fflush(stderr);
    pid_t pid = fork();
    if (pid == 0) {
        std::signal(SIGABRT, SIG_DFL);
        std::freopen("/dev/null", "w", stderr);
        fn();
        _exit(0);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return WIFSIGNALED(st) && WTERMSIG(st) == SIGABRT;
}
#endif

// a little writer for synthetic .sek files
struct Sek {
    std::string b;
    void u32(uint32_t v) { b.append((const char*)&v, 4); }
    void f32(float v) { b.append((const char*)&v, 4); }
    void str(const std::string& s) { b.append(s.c_str(), s.size() + 1); }
    std::string write(const std::string& name) {
        auto p = std::filesystem::temp_directory_path() / ("riwc_sekai_" + name);
        std::FILE* f = std::fopen(p.string().c_str(), "wb");
        std::fwrite(b.data(), 1, b.size(), f);
        std::fclose(f);
        return p.string();
    }
};
void header(Sek& s, const char* ver = "004") {
    s.b = std::string("SEKAI810807019150") .substr(0, 16) + ver;
}
void propBlock(Sek& s, uint32_t id, uint32_t type, const float* pos, const float* size,
               std::vector<std::pair<std::string, std::string>> props) {
    s.u32(id);
    s.u32(type);
    for (int i = 0; i < 3; i++) s.f32(pos ? pos[i] : 0);
    for (int i = 0; i < 3; i++) s.f32(0);
    for (int i = 0; i < 3; i++) s.f32(size ? size[i] : 0);
    s.u32((uint32_t)props.size());
    for (auto& p : props) {
        s.str(p.first);
        s.u32(2);
        s.str(p.second);
    }
}
void triangles(Sek& s, int n) {
    s.u32(0);
    s.u32((uint32_t)n);
    for (int t = 0; t < n; t++) {
        s.str("mat");
        for (int v = 0; v < 3; v++) {
            float rec[8] = {(float)(t + v), (float)v, (float)(2 * v), 0, 0, 0, 0, 0};
            s.b.append((const char*)rec, 32);
        }
        float tail[3] = {1, 1, 1};
        s.b.append((const char*)tail, 12);
    }
}
std::string entityFile(const std::string& name, const std::string& def, float sx = 10) {
    Sek s;
    header(s);
    s.u32(1);
    s.u32(1);
    s.u32(0);
    const float pos[3] = {5, 6, 7}, size[3] = {sx, sx, sx};
    propBlock(s, 100, 3, pos, size, {{"entityDef", def}, {"entityName", "x"}});
    triangles(s, 2);
    return s.write(name);
}

}

TEST_CASE("sekai: every shipped .sek file loads as the doc's parse says") {
    if (!std::filesystem::exists(riwc() + "/Dane")) {
        MESSAGE("RiWC-Patched not found, skipped");
        return;
    }
    int n = 0;
    for (const SekFile& sf : kFiles) {
        Fixture fx;
        const std::string path = riwc() + "/" + sf.path;
        CHECK_MESSAGE(std::filesystem::file_size(path) == (uintmax_t)sf.size, sf.path);
        ISekai s;
        CHECK_MESSAGE(s.Load(path.c_str()) == 0, sf.path);
        CHECK(s.world->loaded == 1);
        // every chunk read exactly what the file holds
        int ents = 0, tms = 0;
        for (int i = 0; i < g().objects->count; i++) {
            Entity* e = g().objects->data[i];
            if (e->type == 3) {
                tms++;
            } else {
                ents++;
                CHECK(e->type == 2);
                CHECK((e->id == 100 || e->id == 101));
                CHECK(e->maxVel == 10000.0);
                CHECK(e->friction == 2500.0);
                CHECK(std::isinf(e->mu));
                CHECK(e->limitOn == 1);
                CHECK(e->limMin[0] == -400.0f);
                CHECK(e->limMin[1] == -300.0f);
                CHECK(e->limMin[2] == 0.0f);
                CHECK(e->limMax[0] == 400.0f);
                CHECK(e->limMax[1] == 300.0f);
                CHECK(e->limMax[2] == 0.0f);
                CHECK(fx.fake.geoms[e->geom]->size[0] == 10.0);
            }
        }
        CHECK_MESSAGE(ents == sf.entities, sf.path);
        CHECK_MESSAGE(tms == sf.trimeshes, sf.path);
        CHECK_MESSAGE(s.world->meshes.meshes.count == sf.meshes, sf.path);
        if (sf.meshes == 1) {
            Mesh* m = s.world->meshes.meshes.data[0];
            CHECK(m->id == 9000);
            CHECK_MESSAGE(m->nodes.count == sf.nodes, sf.path);
            int links = 0;
            for (int i = 0; i < m->nodes.count; i++) links += m->nodes.data[i].nb.count;
            // every edge has flags 3, so each one links both ways
            CHECK_MESSAGE(links == 2 * sf.edges, sf.path);
        }
        // a second Create does nothing, Load reloads
        CHECK(s.Create(path.c_str()) == 0);
        n++;
    }
    CHECK(n == 72);
}

TEST_CASE("sekai: a bad magic, a missing file and an unknown version") {
    Fixture fx;
    ISekai s;
    CHECK(s.Load("/nonexistent/x.sek") == kEFail);
    Sek bad;
    bad.b = "SEKAI8108070191X004";
    CHECK(s.Load(bad.write("bad.sek").c_str()) == kEFail);
    CHECK(g().simInit == 0);
    Sek v9;
    header(v9, "009");
    v9.u32(0);
    // the simulation is made before the version is looked at
    CHECK(s.Load(v9.write("v9.sek").c_str()) == kEFail);
    CHECK(g().simInit == 1);
    CHECK(s.world->loaded == 0);
}

TEST_CASE("sekai: the entityDef text, its comments and the keyword quirks") {
    Fixture fx;
    ISekai s;
    // the last statement of a keyword wins; a wrong argc drops it; comments go
    std::string def = "mass(3); mass(4.5); // mass(9);\r\nfriction(7); maxVel(1,2); /* bounce(5); */bounceVel( 2.5 );"
                      "limit(-1,-2,-3,1,2,3); mu(0.25);";
    CHECK(s.Load(entityFile("e1.sek", def).c_str()) == 0);
    Entity* e = lookup(100);
    REQUIRE(e);
    CHECK(e->mass == 4.5f);
    CHECK(e->friction == 7.0);
    CHECK(e->maxVel == 0.0);
    CHECK(e->bounce == 0.0);
    CHECK(e->bounceVel == 2.5);
    CHECK(e->mu == 0.25);
    CHECK(e->limMin[0] == -1.0f);
    CHECK(e->limMax[2] == 3.0f);
    CHECK(e->pos[0] == 5.0f);
    CHECK(fx.fake.bodies[e->body]->pos[1] == 7.0);  // (x, z, y)
    CHECK(fx.fake.geoms[e->geom]->cls == 0);        // sphere
    // the entity's triangles are dropped
    CHECK(g().objects->count == 1);

    // geomType box, then an empty text keeps the defaults
    CHECK(s.Load(entityFile("e2.sek", "geomType(box);", 4).c_str()) == 0);
    e = lookup(100);
    CHECK(e->type == 0);
    CHECK(fx.fake.geoms[e->geom]->size[0] == 4.0);
    CHECK(s.Load(entityFile("e3.sek", "// nothing\n").c_str()) == 0);
    e = lookup(100);
    CHECK(e->type == 2);
    CHECK(e->mass == 1.0f);
    CHECK(e->limMin[0] == -100000.0f);
    CHECK(e->limitOn == 1);
}

TEST_CASE("sekai: the parser's pieces") {
    CString s;
    fn_100090f0(&s);
    fn_10005590(&s, "a/*x*/bc//d\ne/*/f");
    fn_100093a0(&s);
    // "*/" keeps the character after it; "/*/" opens and closes at once; the // comment keeps its \n
    CHECK(std::string(s.p) == "abc\nef");
    CHECK(fn_10009150(&s, '\n') == 1);
    CHECK(std::string(s.p) == "abcef");
    CString t;
    fn_10009210(&s, &t, 1, -1);
    CHECK(std::string(t.p) == "bcef");
    fn_10009120(&t);
    fn_10009210(&s, &t, 3, (int32_t)0xfffffffe);  // wraps: ""
    CHECK(std::string(t.p) == "");
    fn_10009120(&t);
    fn_10009210(&s, &t, 9, 2);
    CHECK(t.len == 0);
    fn_10009120(&t);
    CHECK(fn_100091e0(&s, 'e', 0) == 3);
    CHECK(fn_100091e0(&s, 'z', 0) == 0xffffffffu);
    fn_10009120(&s);
}

TEST_CASE("sekai: A* over a small mesh") {
    MeshSet m;
    fn_10001300(&m);
    // a line 0-1-2-3 and a detour 1-4-3
    IVector<Node16> nodes{kVtVecNode16, 0, 0, nullptr};
    nodes.data = new Node16[5]{{{0, 0, 0}, 0}, {{1, 0, 0}, 0}, {{2, 0, 0}, 10}, {{3, 0, 0}, 0}, {{2, 5, 0}, 0}};
    nodes.cap = nodes.count = 5;
    IVector<Edge> edges{kVtVecEdge, 0, 0, nullptr};
    edges.data = new Edge[5]{{0, 1, 3}, {1, 2, 3}, {2, 3, 3}, {1, 4, 3}, {4, 3, 3}};
    edges.cap = edges.count = 5;
    fn_10001c40(&m, 7, &nodes, &edges);
    CHECK(m.loaded == 1);
    CHECK(m.meshes.data[0]->nodes.data[1].nb.count == 3);
    CHECK(m.meshes.data[0]->nodes.data[1].cost.data[0] == 1.0f);

    IVector<Vec3> path{kVtVecVec3, 0, 0, nullptr};
    const float from[3] = {0.1f, 0, 0}, to[3] = {3.2f, 0, 0};
    float cost = -1;
    CHECK(fn_10001400(&m, 7, from, to, &path, &cost, 1) == 1);
    REQUIRE(path.count == 5);
    CHECK(path.data[0].v[0] == 0.0f);
    CHECK(path.data[3].v[0] == 3.0f);
    CHECK(path.data[4].v[0] == 3.2f);  // `to` appended
    CHECK(cost == 0.0f);               // only the shortcut adds to the cost

    // the middle node off: the detour
    Mesh* mesh = m.meshes.data[0];
    mesh->nodes.data[2].enabled = 0;
    CHECK(fn_10001400(&m, 7, from, to, &path, nullptr, 0) == 1);
    REQUIRE(path.count == 4);
    CHECK(path.data[2].v[1] == 5.0f);
    mesh->nodes.data[2].enabled = 1;

    // start and goal the same node: an empty path
    const float near0[3] = {0.2f, 0, 0};
    CHECK(fn_10001400(&m, 7, from, near0, &path, nullptr, 1) == 1);
    CHECK(path.count == 0);
    // a neighbour of start is the goal: the goal, then `to`, no start node
    const float at1[3] = {1.1f, 0, 0};
    CHECK(fn_10001400(&m, 7, from, at1, &path, &cost, 1) == 1);
    REQUIRE(path.count == 2);
    CHECK(path.data[0].v[0] == 1.0f);
    CHECK(cost == 1.0f);
    // no such mesh
    CHECK(fn_10001400(&m, 8, from, to, &path, nullptr, 1) == 0);
    // node 0 off and nothing nearer than it: no start
    mesh->nodes.data[0].enabled = 0;
    const float behind[3] = {-1, 0, 0};
    CHECK(fn_10001400(&m, 7, behind, to, &path, nullptr, 1) == 0);
    mesh->nodes.data[0].enabled = 1;
    // an unreachable goal: failure, the path holds `to` alone
    edges.count = 1;
    fn_10001c40(&m, 9, &nodes, &edges);
    path.count = 0;
    CHECK(fn_10001400(&m, 9, from, to, &path, nullptr, 1) == 0);
    REQUIRE(path.count == 1);
    CHECK(path.data[0].v[0] == 3.2f);
    delete[] path.data;
    delete[] nodes.data;
    delete[] edges.data;
    fn_10001340(&m);
}

TEST_CASE("sekai: FindPath signals and SetActivePath") {
    Fixture fx;
    ISekai s;
    float g3[3] = {0, -9.81f, 0};
    fn_10006d70(g3);
    CHECK(s.AddBody(1, 1, 1, 0, 0, 0, 10, 1, 2, 1, 1, 1) == 0);
    // a duplicate id: E_INVALIDARG; a bad type too
    CHECK(s.AddBody(1, 1, 1, 0, 0, 0, 10, 1, 2, 1, 1, 1) == kEInvalidArg);
    CHECK(s.AddBody(2, 1, 1, 0, 0, 0, 10, 1, 3, 1, 1, 1) == kEInvalidArg);
    IVector<Node16> nodes{kVtVecNode16, 0, 0, nullptr};
    nodes.data = new Node16[2]{{{0, 0, 0}, 5}, {{10, 0, 0}, 5}};
    nodes.cap = nodes.count = 2;
    IVector<Edge> edges{kVtVecEdge, 0, 0, nullptr};
    edges.data = new Edge[1]{{0, 1, 3}};
    edges.cap = edges.count = 1;
    fn_10001c40(&s.world->meshes, 3, &nodes, &edges);
    uint32_t sig = 9;
    CHECK(s.FindPath(1, 3, 10, 0, 0, true) == 0);
    CHECK(s.IsAtGoal(1, &sig) == 0);
    CHECK(sig == 0);
    CHECK(lookup(1)->path.count == 1);
    CHECK(s.SetActivePath(3, 5, false) == 0);
    CHECK(s.FindPath(1, 3, 10, 0, 0, true) == 0);
    s.IsAtGoal(1, &sig);
    CHECK(sig == 2);
    s.IsAtGoal(1, &sig);
    CHECK(sig == 0);
    CHECK(s.SetActivePath(4, 5, false) == kEFail);
    CHECK(s.FindPath(99, 3, 0, 0, 0, true) == kEFail);
    delete[] nodes.data;
    delete[] edges.data;
}

TEST_CASE("sekai: the timer, MoveObjects' average and the tick's steps") {
    Fixture fx;
    ISekai s;
    float g3[3] = {0, -9.81f, 0};
    fn_10006d70(g3);
    float dt = -1;
    // stopped until Start: nothing
    fx.clk.now += 20000;
    CHECK(s.MoveObjects(&dt) == 0);
    CHECK(dt == -1);
    s.Start();
    fx.clk.now += 20000;  // 0.02 s
    CHECK(s.MoveObjects(&dt) == 0);
    CHECK(dt == 0.02f);
    CHECK(fx.fake.steps == 2);  // n = 1 - ftol(0.02 * -59.999996) = 2
    CHECK(fx.fake.lastStep == (double)(0.02f / 2.0));
    // a spike past twice the average of the earlier frames is replaced by it
    fx.clk.now += 100000;
    s.MoveObjects(&dt);
    CHECK(dt == 0.01f);
    CHECK(s.world->frames == 2);
    // 0.03 and more is clamped inside the tick only
    fx.fake.steps = 0;
    fx.clk.now += 30000;
    s.MoveObjects(&dt);
    CHECK(fx.fake.steps == 2);
    // paused time is skipped
    s.Stop();
    fx.clk.now += 5000000;
    s.Start();
    fx.clk.now += 10000;
    s.MoveObjects(&dt);
    CHECK(dt == 0.01f);
    CHECK(s.Step(1.0f) == 0);
}

TEST_CASE("sekai: gravity centres, the damping and the limit") {
    Fixture fx;
    ISekai s;
    float g3[3] = {0, -9.81f, 0};
    fn_10006d70(g3);
    s.AddBody(10, 2, 1, 0, 0, 0, 100, 1, 2, 1, 1, 1);  // object 0: never a target
    s.AddBody(11, 3, 1, 0, 0, 0, 100, 1, 2, 1, 1, 1);
    s.AddBody(12, 4, 1, 0, 0, 0, 100, 1, 2, 1, 1, 1);
    s.SetPosition(11, 2, 0, 0);
    s.SetPosition(12, 0, 0, 0);
    CHECK(s.SetGravityCenter(12, true) == 0);
    CHECK(s.SetG(12, 1.0) == 0);
    fn_10006ef0(0.01f);
    FakeOde::Body* b11 = fx.fake.bodies[lookup(11)->body];
    FakeOde::Body* b10 = fx.fake.bodies[lookup(10)->body];
    CHECK(b11->force[0] == doctest::Approx(-3.0));  // 3 * 4 * 1 / 4 towards 12
    CHECK(b10->force[0] == 0.0);
    // the exclusion list
    s.AddGravityEx(11, 12, true);
    b11->force[0] = 0;
    fn_10006ef0(0.01f);
    CHECK(b11->force[0] == 0.0);
    // the damping: speed 10 less friction 20 * dt
    s.SetVelocity(11, 10, 0, 0, false);
    s.SetBodyDynamics(11, 1, 20, 0, 0, 100);
    fn_10006ef0(0.01f);
    CHECK(b11->vel[0] == doctest::Approx(9.8));
    CHECK(lookup(11)->speed == 10.0f);
    // the own limit teleports
    s.SetLimit(11, -1, -1, -1, 1, 1, 1);
    b11->pos[0] = 5;
    fn_10006ef0(0.01f);
    float x, y, z;
    s.GetPosition(11, &x, &y, &z);
    CHECK(x == 1.0f);
    float mv;
    CHECK(s.GetMoveDistance(11, &mv) == 0);
    s.SetLimit(11, 0, 0, 0, 0, 0, 0);
    CHECK(lookup(11)->limitOn == 0);
}

TEST_CASE("sekai: the contact callback's surface and reports") {
    Fixture fx;
    ISekai s;
    float g3[3] = {0, -9.81f, 0};
    fn_10006d70(g3);
    s.AddBody(1, 1, 0.5f, 0, 0.2f, 1, 10, 1, 2, 1, 1, 1);
    s.AddBody(2, 1, 0.8f, 0, 0.6f, 3, 10, 0, 0, 1, 1, 1);
    S_geom68* g1 = lookup(1)->geom;
    S_geom68* g2 = lookup(2)->geom;
    fx.fake.contacts = 2;
    fx.fake.collide = [&](void* d, NearCallback cb) { cb(d, g1, g2); };
    fn_10006ef0(0.01f);
    REQUIRE(fx.fake.contactJoints.size() == 2);  // one step (dt 0.01), two contacts
    const uint8_t* c = fx.fake.contactJoints[0].data();
    int32_t mode;
    double mu, bounce, bv, erp;
    std::memcpy(&mode, c, 4);
    std::memcpy(&mu, c + 8, 8);
    std::memcpy(&bounce, c + 0x18, 8);
    std::memcpy(&bv, c + 0x20, 8);
    std::memcpy(&erp, c + 0x28, 8);
    CHECK(mode == 0x3014);
    CHECK(mu == (double)0.5f);
    CHECK(bounce == (double)0.6f);
    CHECK(bv == 3.0);
    CHECK(erp == 0.9);
    bool hit = false;
    CHECK(s.GetCollision(1, &hit) == 0);
    CHECK(hit);
    CHECK(s.GetCollision(1, 2, &hit) == 0);
    CHECK(hit);
    IVecU32* all = nullptr;
    CHECK(s.GetAllCollisions(2, &all) == 0);
    CHECK(all->count == 1);
    CHECK(all->data[0] == 1);
    // inactive: still reported, no joints
    fx.fake.contactJoints.clear();
    s.SetActive(2, false, true);
    fn_10006ef0(0.01f);
    CHECK(fx.fake.contactJoints.empty());
}

TEST_CASE("sekai: the joint break and the export quirks") {
    Fixture fx;
    ISekai s;
    float g3[3] = {0, -9.81f, 0};
    fn_10006d70(g3);
    s.AddBody(1, 1, 1, 0, 0, 0, 10, 1, 2, 1, 1, 1);
    s.AddBody(2, 1, 1, 0, 0, 0, 10, 0, 2, 1, 1, 1);
    CHECK(s.Join(2, 1, 0, 0, 0, 5, 0, 1, 0, 1, 0) == kEFail);  // obj1 without a body
    CHECK(s.Join(1, 2, 0, 0, 0, 5, 0, 1, 0, 1, 0) == 0);
    REQUIRE(fx.fake.feedback == &lookup(1)->fb);
    lookup(1)->fb.d[8] = 6;  // f2 past the break force
    fn_10006ef0(0.01f);
    CHECK(lookup(1)->joint == nullptr);
    // Rotate always E_FAIL; SetForce adds; the stubs fail
    CHECK(s.Rotate(1, 0, 90) == kEFail);
    s.SetForce(1, 1, 2, 3);
    s.SetForce(1, 1, 2, 3);
    CHECK(fx.fake.bodies[lookup(1)->body]->force[1] == 6.0);
    CHECK(s.SetSpeed(1, 1) == kEFail);
    CHECK(s.GetRadius(1, nullptr, nullptr, nullptr) == kEFail);
    CHECK(s.UseFF(true) == kEFail);
    float mv[3];
    CHECK(s.GetMoveVector(1, &mv[0], &mv[1], &mv[2]) == 0);
    // RemoveObject
    CHECK(s.RemoveObject(2) == 0);
    CHECK(s.RemoveObject(2) == kEFail);
    // FollowRoute does nothing on a body
    float out = 5;
    CHECK(s.FollowRoute(1, 1, 1, &out) == 0);
    CHECK(out == 0.0f);
}

TEST_CASE("sekai: FollowPath walks the path") {
    Fixture fx;
    ISekai s;
    float g3[3] = {0, -9.81f, 0};
    fn_10006d70(g3);
    s.AddBody(1, 1, 1, 0, 0, 0, 10, 1, 2, 1, 1, 1);
    s.AddToPath(1, 0.5f, 0, 0);
    s.AddToPath(1, 10, 0, 0);
    float d = 0;
    CHECK(s.FollowPath(1, 1, 0.5f, 2, &d) == 0);
    CHECK(d == 10.0f);
    CHECK(lookup(1)->path.count == 1);
    FakeOde::Body* b = fx.fake.bodies[lookup(1)->body];
    CHECK(b->vel[0] == doctest::Approx(2.0));
    lookup(1)->path.data[0].v[0] = 0.2f;
    s.FollowPath(1, 1, 0.5f, 2, &d);
    uint32_t sig = 0;
    s.IsAtGoal(1, &sig);
    CHECK(sig == 1);
    float sp;
    CHECK(s.GetSpeed(1, &sp) == 0);
    float a;
    CHECK(s.GetAngle(1, &a) == 0);
    CHECK(s.GetRotationZ(1, &a) == 0);
}

TEST_CASE("sekai: GetAngle multiplies by the dll's float 57.2957763671875 (riwc 0x10002ee0, [0x1003d18c] 0x42652ee0)") {
    // riwc SAMOLOCIK: ANN_EO_KURAPTOR moves straight along z (x velocity +0); the dll's heading is 89.999995 (its
    // fpatan's pi/2 times 0x42652ee0), stored as the float 89.99999237 and GETANGLE's _ftol makes it 89, so FROTATE
    // turns the dino by -89. 57.29578f (0x42652ee1) gave 90.000001, a float 90
    Fixture fx;
    ISekai s;
    float g3[3] = {0, 0, 0};
    fn_10006d70(g3);
    s.AddBody(1, 1, 1, 0, 0, 0, 10, 1, 2, 1, 1, 1);
    FakeOde::Body* b = fx.fake.bodies[lookup(1)->body];
    b->vel[0] = 0.0;
    b->vel[1] = -43.07;
    b->vel[2] = 6.626;
    float a = 0;
    CHECK(s.GetAngle(1, &a) == 0);
    CHECK(a == 89.99999237060547f);
    CHECK(fpu::ftol(a) == 89);
    // a heading of 180 (x velocity -1, z +0): the same factor, 179.99999
    b->vel[0] = -1.0;
    b->vel[2] = 0.0;
    CHECK(s.GetAngle(1, &a) == 0);
    CHECK(a < 180.0f);
}

TEST_CASE("sekai: x87 helpers") {
    using namespace bloomoo::riwc::sekai::fpu;
    CHECK(ftol(-1.2) == -1);
    CHECK(ftol(1e30) == 0);
    CHECK(c0(1.0, NAN));
    CHECK(c3(NAN, 1.0));
    CHECK(!c0c3(2.0, 1.0));
    pc = Pc::p24;
    CHECK(add(1.0, 1e-9) == 1.0);
    CHECK((float)fpu::sqrt(2.0) == std::sqrt(2.0f));
    pc = Pc::p53;
    CHECK(add(1.0, 1e-9) != 1.0);
    // the clamp sends a nan to the low end
    CHECK(fn_100011c0(NAN, 1.0f, 2.0f) == 1.0);
}

#ifndef _WIN32
TEST_CASE("sekai: where the original faults") {
    CHECK(aborts([] {
        Fixture fx;
        ISekai s;
        float g3[3] = {0, -9.81f, 0};
        fn_10006d70(g3);
        // a trimesh's route with no points: the route entry is read through a null array
        const uint32_t buf[10] = {3, 0, 0, 0, 0, 0, 0, 0, 0, 0};
        fn_100074e0(5, 1, -1, 0, 0, 0, 0, 0, 3, reinterpret_cast<const float*>(buf));
        float d;
        s.FollowRoute(5, 1, 1, &d);
    }));
    CHECK(aborts([] {
        Fixture fx;
        ISekai s;
        s.Release();
    }));
}
#endif
