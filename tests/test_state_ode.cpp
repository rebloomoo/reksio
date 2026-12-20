// save states, w3 ode: an ode world and its space saved, loaded into a new world and stepped on beside the saved
// one (src/ode/ode_state.cpp). the world has what riwc's and ric's scenes have: boxes and a sphere resting and
// sliding on a trimesh, a hinge with a feedback block, a hinge2, a capped cylinder, a disabled body with a force
// waiting, a plane, and a trimesh cache entry of a geom that is gone
#include <doctest.h>

#include "engine/state/bytes.h"
#include "ode/ode.h"
#include "ode/ode_state.h"
#include "ode/opcode_seam.h"

#include <cstring>
#include <string>
#include <vector>

using namespace bloomoo::riwc::ode;
using bloomoo::engine::state::Reader;
using bloomoo::engine::state::Writer;

namespace {

// a contact as the near callback saw it: the two geoms' labels and the contact's bits
struct Seen {
    intptr_t a, b;
    double v[9];
    bool operator==(const Seen& o) const { return a == o.a && b == o.b && std::memcmp(v, o.v, sizeof v) == 0; }
};

struct Sim {
    S_world40* world = nullptr;
    S_space80* space = nullptr;
    S_jgroup14* group = nullptr;
    S_tridata30* mesh = nullptr;
    S_feedback80 fb{};
    std::vector<Seen> seen;
    // the ground: a flat square and a ramp up from its +x edge, the vertices and triangles the mesh keeps
    std::vector<double> verts;
    std::vector<int> idx;

    Sim() {
        bindOpcodeSeam();
        world = fn_1000db50();
        space = fn_1001a3e0(nullptr);
        group = fn_1000d810();
        fn_1000dc40(world, 0.0, 0.0, -9.81);
        fn_1000dce0(world, 1e-5);
        fn_1000dc90(world, 0.8);
        const double q[6][3] = {{-20, -20, 0}, {20, -20, 0}, {20, 20, 0}, {-20, 20, 0}, {40, -20, 8}, {40, 20, 8}};
        for (auto& p : q)
            for (double c : p) verts.push_back(c);
        idx = {0, 1, 2, 0, 2, 3, 1, 4, 5, 1, 5, 2};
        mesh = fn_1001a8a0();
        fn_1001a910(mesh, verts.data(), 6, idx.data(), (int)idx.size());
    }
    ~Sim() {
        fn_1000d840(group);
        fn_1001a450(space);
        fn_1000dba0(world);
        fn_1001a8d0(mesh);
    }

    S_body250* box(intptr_t label, double x, double y, double z, double l) {
        S_body250* b = fn_1000cab0(world);
        fn_1000cd80(b, x, y, z);
        S_mass88 m;
        fn_10018760(&m);
        fn_10018d50(&m, 1.0, l, l, l);
        fn_1000d0d0(b, &m);
        S_geom68* g = fn_1000e620(space, l, l, l);
        g->data = reinterpret_cast<void*>(label);
        fn_1000c750(g, b);
        return b;
    }
    S_body250* sphere(intptr_t label, double x, double y, double z, double rad) {
        S_body250* b = fn_1000cab0(world);
        fn_1000cd80(b, x, y, z);
        S_mass88 m;
        fn_10018760(&m);
        fn_10018b10(&m, 1.0, rad);
        fn_1000d0d0(b, &m);
        S_geom68* g = fn_1000e430(space, rad);
        g->data = reinterpret_cast<void*>(label);
        fn_1000c750(g, b);
        return b;
    }

    // what a scene's start and its scripts make
    S_body250* gone = nullptr;
    void build() {
        S_geom68* ground = fn_1001ac30(space, mesh, nullptr, nullptr, nullptr);
        ground->data = reinterpret_cast<void*>((intptr_t)1);
        box(10, -5, -5, 0.5, 1.0);                       // rests
        S_body250* slide = box(11, 0, 0, 0.5, 1.0);     // slides along the ground
        fn_1000cf80(slide, 6.0, 1.0, 0.0);
        S_body250* ramp = box(12, 30, 0, 5.2, 1.0);     // comes down the ramp
        fn_1000cfe0(ramp, 0.3, 0.0, 0.1);
        sphere(13, 3, -8, 0.5, 0.5);
        S_body250* roll = sphere(14, 32, 8, 6.8, 0.6);  // rolls down the ramp
        fn_1000cf80(roll, 0.0, -0.5, 0.0);
        // two boxes on a hinge whose block the step writes
        S_body250* h1 = box(15, -10, 5, 2.0, 1.0);
        S_body250* h2 = box(16, -8.5, 5, 2.0, 1.0);
        S_joint38* hinge = fn_1000d450(world, nullptr);
        fn_1000da90(hinge, &fb);
        fn_1000d970(hinge, h1, h2);
        fn_100142f0(hinge, -9.25, 5, 2.0);
        fn_100143d0(hinge, 0, 1, 0);
        fn_10014630(hinge, 0, -0.5);
        fn_10014630(hinge, 1, 0.5);
        // a hinge2 with a motor, as a car's wheel
        S_body250* c1 = box(17, 8, 10, 1.5, 1.0);
        S_body250* c2 = sphere(18, 9, 10, 0.8, 0.5);
        S_joint38* wheel = fn_1000d690(world, nullptr);
        fn_1000d970(wheel, c1, c2);
        fn_100165b0(wheel, 9, 10, 0.8);
        fn_10016910(wheel, 0, 0, 1);
        fn_10016b60(wheel, 0, 1, 0);
        fn_10016dc0(wheel, 0x102, 2.0);
        fn_10016dc0(wheel, 0x103, 0.1);
        // a capped cylinder falling, a plane far below, a body put to sleep with a force waiting on it
        {
            S_body250* b = fn_1000cab0(world);
            fn_1000cd80(b, -12, -12, 3);
            S_mass88 m;
            fn_10018760(&m);
            fn_10018cc0(&m, 1.0, 0, 0.4, 1.0);
            fn_1000d0d0(b, &m);
            S_geom68* g = fn_1000e890(space, 0.4, 1.0);
            g->data = reinterpret_cast<void*>((intptr_t)19);
            fn_1000c750(g, b);
        }
        fn_1000ea00(space, 0, 0, 1, -50)->data = reinterpret_cast<void*>((intptr_t)2);
        S_body250* asleep = box(20, 0, -15, 9, 1.0);
        fn_1000d420(asleep);
        fn_1000d160(asleep, 1.0, 2.0, 3.0);
        // a sphere that meets the ground and is removed later: its cache entry stays
        gone = sphere(21, 6, 6, 0.5, 0.5);
    }

    static void near(void* data, S_geom68* o1, S_geom68* o2) {
        Sim& s = *static_cast<Sim*>(data);
        S_body250* b1 = fn_1000c8b0(o1);
        S_body250* b2 = fn_1000c8b0(o2);
        if (b1 && b2 && fn_1000db00(b1, b2)) return;
        if (!b1 && !b2) return;
        S_contactC8 c[4];
        std::memset(static_cast<void*>(c), 0, sizeof c);
        for (auto& k : c) {
            k.surface.mode = 0x3014;
            k.surface.mu = 0.7;
            k.surface.bounce = 0.2;
            k.surface.bounceVel = 0.1;
            k.surface.softCfm = 1e-5;
        }
        const int n = fn_1000c0f0(o1, o2, 4, &c[0].geom, (int)sizeof(S_contactC8));
        for (int i = 0; i < n; i++) {
            Seen e;
            e.a = reinterpret_cast<intptr_t>(o1->data);
            e.b = reinterpret_cast<intptr_t>(o2->data);
            std::memcpy(e.v, c[i].geom.pos, 4 * sizeof(double));
            std::memcpy(e.v + 4, c[i].geom.normal, 4 * sizeof(double));
            e.v[8] = c[i].geom.depth;
            s.seen.push_back(e);
            fn_1000d970(fn_1000d560(s.world, s.group, &c[i]), b1, b2);
        }
    }
    void step() {
        seen.clear();
        fn_1001a5b0(space, this, near);
        fn_1000dd30(world, 1.0 / 60.0);
        fn_1000d890(group);
    }
    std::vector<uint8_t> bytes() {
        Writer w;
        std::string why;
        REQUIRE_MESSAGE(state::saveWorld(w, world, space, {[](const S_geom68*) { return 7u; }}, why), why);
        return w.b;
    }
};

// the labels the saved world's geoms carry, onto the loaded world's: a geom's id is its place in the space's list
void copyLabels(Sim& from, const state::Tables& to) {
    state::Tables t;
    std::string why;
    REQUIRE(state::tablesOf(from.world, from.space, t, why));
    REQUIRE(t.geoms.size() == to.geoms.size());
    for (size_t i = 0; i < t.geoms.size(); i++) to.geoms[i]->data = t.geoms[i]->data;
}

void loadInto(Sim& b, Sim& a, const std::vector<uint8_t>& saved, bool cold = false) {
    Reader r(saved);
    state::Tables t;
    std::string why;
    state::LoadHooks hooks;
    hooks.mesh = [&](uint32_t ref) { return ref == 7 ? b.mesh : nullptr; };
    hooks.coldCaches = cold;
    REQUIRE_MESSAGE(state::loadWorld(r, b.world, b.space, hooks, t, why), why);
    REQUIRE(r.done());
    // the owner's part: the feedback block and its contents
    b.fb = a.fb;
    for (size_t i = 0; i < t.joints.size(); i++)
        if (t.feedback[i]) fn_1000da90(t.joints[i], &b.fb);
    copyLabels(a, t);
}

}  // namespace

TEST_CASE("state ode: a world saved mid-motion, loaded into a new one, steps the same for 600 steps") {
    for (int at : {1, 37, 150, 400}) {
        CAPTURE(at);
        Sim a;
        a.build();
        size_t contacts = 0;
        for (int i = 0; i < at; i++) {
            if (i == 90) {
                // the sphere goes, its entry in the ground's cache does not
                S_geom68* g = a.gone->geom;
                fn_1000cc30(a.gone);
                fn_1000c720(g);
            }
            a.step();
            contacts += a.seen.size();
        }
        if (at > 1) CHECK(contacts > 0);
        const std::vector<uint8_t> saved = a.bytes();

        Sim b;
        loadInto(b, a, saved);
        // a save of the loaded world is the same bytes
        CHECK(b.bytes() == saved);
        size_t later = 0;
        bool hingeMoved = false;
        for (int i = 0; i < 600; i++) {
            a.step();
            b.step();
            later += a.seen.size();
            REQUIRE_MESSAGE(a.seen.size() == b.seen.size(), "contact count at step " << i);
            REQUIRE_MESSAGE(a.seen == b.seen, "contacts at step " << i);
            REQUIRE_MESSAGE(std::memcmp(&a.fb, &b.fb, sizeof a.fb) == 0, "the hinge's feedback at step " << i);
            REQUIRE_MESSAGE(a.bytes() == b.bytes(), "the world's bits at step " << i);
            if (a.fb.f1[0] != 0.0 || a.fb.f1[2] != 0.0) hingeMoved = true;
        }
        CHECK(later > 0);
        CHECK(hingeMoved);
    }
}

TEST_CASE("state ode: what the state holds: list orders, the sleeping body, the dead cache entry") {
    Sim a;
    a.build();
    for (int i = 0; i < 120; i++) {
        if (i == 90) {
            S_geom68* g = a.gone->geom;
            fn_1000cc30(a.gone);
            fn_1000c720(g);
        }
        a.step();
    }
    state::Tables ta;
    std::string why;
    REQUIRE(state::tablesOf(a.world, a.space, ta, why));
    Sim b;
    loadInto(b, a, a.bytes());
    state::Tables tb;
    REQUIRE(state::tablesOf(b.world, b.space, tb, why));
    // the space's order is the saved one, which is no longer the order the geoms were made in
    REQUIRE(ta.geoms.size() == tb.geoms.size());
    bool creationOrder = true;
    for (size_t i = 0; i < ta.geoms.size(); i++) {
        CHECK(ta.geoms[i]->data == tb.geoms[i]->data);
        CHECK(ta.geoms[i]->gflags == tb.geoms[i]->gflags);
        if (i > 0 && reinterpret_cast<intptr_t>(ta.geoms[i]->data) > reinterpret_cast<intptr_t>(ta.geoms[i - 1]->data))
            creationOrder = false;
    }
    CHECK_FALSE(creationOrder);
    // the body put to sleep is asleep with its force
    int asleep = 0;
    for (S_body250* body : tb.bodies)
        if (body->flags & kBodyDisabled) {
            asleep++;
            CHECK(body->facc[0] == 1.0);
            CHECK(body->facc[2] == 3.0);
        }
    CHECK(asleep == 1);
    // the ground's sphere cache: an entry per sphere that met it, the removed one's matching no geom
    auto* ga = static_cast<S_trimesh90*>(ta.geoms[(size_t)ta.geoms.size() - 1]);
    S_trimesh90* gb = nullptr;
    for (S_geom68* g : tb.geoms)
        if (g->type == 7) gb = static_cast<S_trimesh90*>(g);
    for (S_geom68* g : ta.geoms)
        if (g->type == 7) ga = static_cast<S_trimesh90*>(g);
    REQUIRE(gb);
    CHECK(ga->cacheA.size == gb->cacheA.size);
    CHECK(ga->cacheB.size == gb->cacheB.size);
    int dead = 0;
    for (int i = 0; i < gb->cacheA.size; i++)
        if (tb.idOf(static_cast<S_sphereEntry2c*>(gb->cacheA.data)[i].geom) < 0) dead++;
    CHECK(dead == 1);
}

TEST_CASE("state ode: a world in a step, or one that is not empty, refuses") {
    Sim a;
    a.build();
    a.step();
    const std::vector<uint8_t> saved = a.bytes();
    // a contact joint alive is no save point
    fn_1001a5b0(a.space, &a, Sim::near);
    {
        Writer w;
        std::string why;
        CHECK_FALSE(state::saveWorld(w, a.world, a.space, {}, why));
        CHECK(why.find("contact joint") != std::string::npos);
    }
    fn_1000d890(a.group);
    // a load into a world that has objects
    Reader r(saved);
    state::Tables t;
    std::string why;
    CHECK_FALSE(state::loadWorld(r, a.world, a.space, {}, t, why));
    CHECK(why.find("not empty") != std::string::npos);
    // a cut state
    Sim b;
    std::vector<uint8_t> half(saved.begin(), saved.begin() + (long)saved.size() / 2);
    Reader rh(half);
    state::LoadHooks hooks;
    hooks.mesh = [&](uint32_t) { return b.mesh; };
    why.clear();
    CHECK_FALSE(state::loadWorld(rh, b.world, b.space, hooks, t, why));
}

// the measurement behind keeping the caches in the state: in this world a load that leaves them empty meets the
// same contacts as the saved warm ones (the real scenes are measured by the round trip)
TEST_CASE("state ode: the trimesh caches left cold meet the same contacts in this world") {
    for (int at : {37, 150, 400, 777}) {
        Sim a;
        a.build();
        for (int i = 0; i < at; i++) a.step();
        Sim b;
        loadInto(b, a, a.bytes(), true);
        int first = -1;
        size_t n = 0;
        for (int i = 0; i < 600 && first < 0; i++) {
            a.step();
            b.step();
            n += a.seen.size();
            if (!(a.seen == b.seen)) first = i;
        }
        CAPTURE(at);
        CHECK(n > 0);
        CHECK(first == -1);
    }
}
