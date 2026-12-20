// rikwa's physics in a save state (objects/newton_state_rikwa.cpp, inertia_state_rikwa.cpp): a world saved in the
// middle of its motion and made again from the bytes steps on bit for bit, and its own state is the same bytes
#include <doctest.h>

#include "objects/gfxref.h"
#include "objects/inertia_math.h"
#include "objects/inertia_rikwa.h"
#include "objects/newton_state_rikwa.h"
#include "objects/x87_math.h"
#include "state_game.h"

#include <cstring>

using namespace bloomoo;
using namespace bloomoo::objects::newton;
using engine::state::Reader;
using engine::state::Writer;
using namespace bloomoo::engine::state;

namespace {

// createTree's faces are the ones of WORLD.INE's five points
const std::vector<float> kWall = {-5.0f, -3.0f, 5.0f, -3.0f, 5.0f, 5.0f, -5.0f, 5.0f, -5.0f, -3.0f};

// what Inertia's CREATESPHERE and CREATEBOX do
Body* sphere(World& w, float mass, float r, float x, float y) {
    Body* b = w.createSphere(r);
    w.setGroup(b, 0.0f < mass ? 0 : 3);
    w.setMass(b, mass, objects::inertiaSphereRow(mass, r, r), objects::inertiaSphereRow(mass, r, r), objects::inertiaSphereRow(mass, r, r));
    if (0.0f < mass) w.addJoint2D(b);
    w.setPosition(b, x, y, 0.0f);
    return b;
}
Body* box(World& w, float mass, float sx, float sy, float x, float y) {
    Body* b = w.createBox(sx, sy, 0.2f);
    w.setGroup(b, 0.0f < mass ? 0 : 3);
    w.setMass(b, mass, objects::inertiaBoxRow(mass, sy, 0.2f), objects::inertiaBoxRow(mass, sx, 0.2f), objects::inertiaBoxRow(mass, sx, sy));
    if (0.0f < mass) w.addJoint2D(b);
    w.setPosition(b, x, y, 0.0f);
    return b;
}

// a wall, a floor, balls and boxes that fall on it and on each other, one bouncy, one a trigger
void fill(World& w) {
    w.setGravity(0.0f, -9.81f);
    w.createTree(kWall);
    box(w, 0.0f, 6.0f, 0.4f, 0.0f, -2.0f);
    for (int i = 0; i < 6; i++) sphere(w, 1.0f + (float)i, 0.1f + 0.05f * (float)(i % 3), -2.0f + 0.7f * (float)i, 0.5f + 0.3f * (float)i);
    for (int i = 0; i < 4; i++) box(w, 2.0f, 0.5f, 0.3f, -1.5f + 1.0f * (float)i, -1.0f + 0.45f * (float)i);
    w.setGroup(sphere(w, 1.0f, 0.2f, 0.1f, 2.0f), 1);
    w.setGroup(sphere(w, 1.0f, 0.2f, 1.1f, 2.5f), 5);
}

void step(World& w, int pass) {
    w.setClearForces(true);
    // a push now and then keeps them from all going to sleep
    if (pass % 37 == 5)
        for (int s = 0; s < slotCount(w); s++)
            if (Body* b = bodyAtSlot(w, s); b && b->inv[3] != 0.0f && s % 3 == pass % 3) w.addForce(b, (float)(pass % 7) - 3.0f, 14.0f);
    w.update();
}

std::vector<uint8_t> bytesOf(const World& w) {
    Writer out;
    std::string why = saveWorld(out, w, [](const void* user) { return user ? 1 : -1; });
    INFO(why);
    REQUIRE(why.empty());
    return out.b;
}

void loadInto(World& w, const std::vector<uint8_t>& bytes) {
    Reader r(bytes);
    // the user is the body's own address in these worlds; put right below
    static int some;
    std::string why = loadWorld(r, w, [](int32_t at) -> void* { return at < 0 ? nullptr : &some; });
    INFO(why);
    REQUIRE(why.empty());
    REQUIRE(r.done());
}

bool sameBodies(World& a, World& b) {
    if (slotCount(a) != slotCount(b)) return false;
    for (int s = 0; s < slotCount(a); s++) {
        Body* x = bodyAtSlot(a, s);
        Body* y = bodyAtSlot(b, s);
        if (!x != !y) return false;
        if (!x) continue;
        // position and rotation, the quaternion, both velocities, forces, bounds
        if (std::memcmp(x->m, y->m, sizeof x->m) || std::memcmp(x->q, y->q, sizeof x->q) || std::memcmp(x->v, y->v, sizeof x->v) ||
            std::memcmp(x->w, y->w, sizeof x->w) || std::memcmp(x->f, y->f, sizeof x->f) || std::memcmp(x->t, y->t, sizeof x->t) ||
            std::memcmp(x->min, y->min, sizeof x->min) || std::memcmp(x->max, y->max, sizeof x->max) || x->flags != y->flags ||
            x->stamp != y->stamp || x->inActive != y->inActive)
            return false;
    }
    return a.digest == b.digest && a.digestCount == b.digestCount && a.activeOrder() == b.activeOrder();
}

int contactsOf(World& w) {
    int n = 0;
    for (int s = 0; s < slotCount(w); s++)
        if (Body* b = bodyAtSlot(w, s); b && b->ring) {
            Node* e = b->ring;
            do {
                if (e->joint->type == 3 && e->joint->b0 == b) n += e->joint->count;
                e = e->twin->next;
            } while (e != b->ring);
        }
    return n;
}

}

TEST_CASE("save state newton: a world with moving bodies, pins and resting contacts steps on the same from its bytes") {
    for (int at : {3, 40, 150, 400}) {
        CAPTURE(at);
        World a;
        fill(a);
        for (int i = 0; i < at; i++) step(a, i);
        if (at >= 40) CHECK(contactsOf(a) > 0);
        const std::vector<uint8_t> saved = bytesOf(a);
        World b;
        loadInto(b, saved);
        CHECK(bytesOf(b) == saved);
        REQUIRE(sameBodies(a, b));
        bool same = true;
        for (int i = at; i < at + 600 && same; i++) {
            step(a, i);
            step(b, i);
            same = sameBodies(a, b);
            if (!same) CAPTURE(i);
        }
        CHECK(same);
        CHECK(bytesOf(a) == bytesOf(b));
    }
}

TEST_CASE("save state newton: freed slots are handed out again in the saved order, a shape keeps its first maker's floats") {
    World a;
    fill(a);
    for (int i = 0; i < 60; i++) step(a, i);
    // three go, in an order that is not the slots'
    for (int s : {5, 2, 9}) a.destroy(bodyAtSlot(a, s));
    Body* fresh = sphere(a, 2.0f, 0.3f, 0.0f, 3.0f);
    CHECK(fresh->slot == 5);
    for (int i = 60; i < 90; i++) step(a, i);
    const std::vector<uint8_t> saved = bytesOf(a);
    World b;
    // a world that already holds something is emptied first
    fill(b);
    for (int i = 0; i < 7; i++) step(b, i);
    loadInto(b, saved);
    CHECK(bytesOf(b) == saved);
    for (World* w : {&a, &b}) {
        CHECK(sphere(*w, 1.0f, 0.3f, -1.0f, 3.0f)->slot == 2);
        CHECK(sphere(*w, 1.0f, 0.15f, 1.0f, 3.0f)->slot == 9);
        CHECK(sphere(*w, 1.0f, 0.15f, 2.0f, 3.0f)->slot == slotCount(*w) - 1);
    }
    bool same = sameBodies(a, b);
    for (int i = 90; i < 690 && same; i++) {
        step(a, i);
        step(b, i);
        same = sameBodies(a, b);
    }
    CHECK(same);
    CHECK(bytesOf(a) == bytesOf(b));
}

TEST_CASE("save state newton: a step under way is no save point, and cut bytes are refused") {
    World a;
    fill(a);
    for (int i = 0; i < 20; i++) step(a, i);
    CHECK(worldBusy(a).empty());
    std::string inside;
    a.onTransform = [&](Body*) {
        if (inside.empty()) inside = worldBusy(a);
    };
    step(a, 20);
    CHECK(inside == "the physics is in a step");
    a.onTransform = nullptr;
    // a body its owner let go of
    Body* gone = bodyAtSlot(a, 3);
    void* user = gone->user;
    gone->user = nullptr;
    CHECK(!worldBusy(a).empty());
    Writer out;
    CHECK(!saveWorld(out, a, [](const void*) { return -1; }).empty());
    gone->user = user;
    const std::vector<uint8_t> saved = bytesOf(a);
    for (size_t cut : {(size_t)0, (size_t)40, saved.size() / 3, saved.size() / 2, saved.size() - 5}) {
        World b;
        Reader r(saved.data(), cut);
        CHECK(!loadWorld(r, b, [](int32_t) -> void* { return nullptr; }).empty());
    }
}

namespace {

std::string pik(int w, int h) {
    std::string s("PIK\0", 4);
    auto i32 = [&](int32_t v) { s.append((const char*)&v, 4); };
    i32(w), i32(h), i32(16);
    for (int i = 0; i < 6; i++) i32(0);
    s.append((size_t)w * (size_t)h * 2, '\x1f');
    return s;
}

const char* kScene =
    "OBJECT=EW\nEW:TYPE=INERTIA\n"
    "OBJECT=NT\nNT:TYPE=INTEGER\nNT:VALUE=0\nOBJECT=NC\nNC:TYPE=INTEGER\nNC:VALUE=0\nOBJECT=ID\nID:TYPE=INTEGER\nID:VALUE=0\n"
    "OBJECT=PX\nPX:TYPE=INTEGER\nPX:VALUE=0\nOBJECT=STEPS\nSTEPS:TYPE=INTEGER\nSTEPS:VALUE=0\n"
    "OBJECT=B1\nB1:TYPE=IMAGE\nB1:FILENAME=B.IMG\nB1:VISIBLE=TRUE\nB1:TOCANVAS=TRUE\nB1:PRIORITY=3\n"
    "B1:ONSIGNAL^TRANSFORM={NT^INC();PX^SET(EW^GETPOSITIONX(1));}\nB1:ONSIGNAL^COLLISION={NC^INC();}\n"
    "OBJECT=B2\nB2:TYPE=IMAGE\nB2:FILENAME=B.IMG\nB2:VISIBLE=TRUE\nB2:TOCANVAS=TRUE\nB2:PRIORITY=4\n"
    "OBJECT=B3\nB3:TYPE=IMAGE\nB3:FILENAME=B.IMG\nB3:VISIBLE=TRUE\nB3:TOCANVAS=TRUE\nB3:PRIORITY=5\n"
    // (runText takes one call: what a pass does is in behaviours)
    "OBJECT=BSTEP\nBSTEP:TYPE=BEHAVIOUR\nBSTEP:CODE={EW^TICK();EW^ADDFORCE(3,2,-6);STEPS^INC();}\n"
    "OBJECT=BDEL\nBDEL:TYPE=BEHAVIOUR\nBDEL:CODE={EW^DELETEBODY(2);EW^UNLINK(3);}\n"
    "OBJECT=BGRAV\nBGRAV:TYPE=BEHAVIOUR\nBGRAV:CODE={EW^SETGRAVITY(1,-5);EW^DELETEBODY(4);}\n"
    // the freed id 2 goes to the new ball
    "OBJECT=BADD\nBADD:TYPE=BEHAVIOUR\nBADD:CODE={ID^SET(EW^CREATESPHERE(1,10,10,10));EW^SETPOSITION(ID,330,50);EW^LINK(ID,\"B2\",TRUE,FALSE);"
    "EW^SETVELOCITY(ID,1,2);PX^SET(EW^GETPOSITIONX(ID));}\n"
    // body 0 the floor, 1 to 3 balls linked to the pictures, 4 a box
    "OBJECT=__INIT__\n__INIT__:TYPE=BEHAVIOUR\n__INIT__:CODE={EW^CREATEBOX(0,700,20,20);EW^SETPOSITION(0,400,500);"
    "EW^CREATESPHERE(1,10,10,10);EW^SETPOSITION(1,300,100);EW^LINK(1,\"B1\",TRUE,TRUE);"
    "EW^CREATESPHERE(2,10,10,10);EW^SETPOSITION(2,305,200);EW^LINK(2,\"B2\",TRUE,FALSE);EW^SETMATERIAL(2,\"BOUNCY\");"
    "EW^CREATESPHERE(1,10,10,10);EW^SETPOSITION(3,420,300);EW^LINK(3,\"B3\",TRUE,FALSE);EW^SETLINEARDAMPING(3,0.3);"
    "EW^CREATEBOX(3,40,30,20);EW^SETPOSITION(4,300,400);EW^RESETTIMER();}\n";

struct Scope {
    std::string was = engine::game().key;
    Scope() { REQUIRE(engine::setGame("rikwa")); }
    ~Scope() { engine::setGame(was); }
};

// the scene with Inertia.dll's module, as RTYPE has it, and the pictures' file
struct PhysGame : statetest::Game {
    PhysGame() : Game(kScene, "bloomoo_test_state_newton") {
        std::ofstream(root / "dane" / "application.def", std::ios::app) << "SC:DLLS=INERTIA\n";
        file("b.img", pik(20, 20));
    }
};

struct Phys : statetest::Side {
    objects::InertiaParts parts() {
        objects::InertiaParts p;
        REQUIRE(objects::inertiaParts(rt.currentScene()->getObject("EW"), p));
        return p;
    }
    int num(const char* n) { return var(n)->value().i; }
    // a pass as the scene's own tick would run it, with what scripts do between steps
    void step(int i) {
        run("BSTEP^RUN();");
        if (i == 70) run("BDEL^RUN();");
        if (i == 90) run("BADD^RUN();");
        if (i == 300) run("BGRAV^RUN();");
        pass(i % 3 ? 17 : 16);
    }
};

bool sameGame(Phys& a, Phys& b) {
    auto pa = a.parts(), pb = b.parts();
    if (!sameBodies(*pa.world, *pb.world) || pa.bodies->size() != pb.bodies->size()) return false;
    for (size_t i = 0; i < pa.bodies->size(); i++) {
        auto& x = *(*pa.bodies)[i];
        auto& y = *(*pb.bodies)[i];
        if (x.id != y.id || x.linkFlags != y.linkFlags || std::memcmp(&x.posX, &y.posX, 4) || std::memcmp(&x.posY, &y.posY, 4) || x.n->slot != y.n->slot ||
            !x.obj != !y.obj || (x.obj && x.obj->name() != y.obj->name()))
            return false;
    }
    for (const char* n : {"NT", "NC", "ID", "PX", "STEPS"})
        if (a.num(n) != b.num(n)) return false;
    for (const char* n : {"B1", "B2", "B3"}) {
        auto* ga = objects::gfxObject(a.rt.currentScene(), n);
        auto* gb = objects::gfxObject(b.rt.currentScene(), n);
        if (ga->boundingBox().x0 != gb->boundingBox().x0 || ga->boundingBox().y0 != gb->boundingBox().y0) return false;
    }
    return *pa.last == *pb.last && !std::memcmp(pa.remainder, pb.remainder, 4);
}

}

TEST_CASE("save state newton: an INERTIA object's bodies, ids, links and step accumulator come back, at three save points") {
    Scope rikwa;
    for (int at : {40, 80, 200}) {
        CAPTURE(at);
        PhysGame game;
        Phys a;
        a.enter();
        for (int i = 0; i < at; i++) a.step(i);
        CHECK(a.num("NT") > 0);
        const bool stepped = objects::inertiaStepped();
        const std::string saved = a.saved();
        Phys b;
        // the global outlives scenes: the state's, whatever the process had
        objects::inertiaStepped() = !stepped;
        b.load(saved);
        CHECK(objects::inertiaStepped() == stepped);
        statetest::checkSameState(saved, b.saved());
        REQUIRE(sameGame(a, b));
        bool same = true;
        for (int i = at; i < at + 600 && same; i++) {
            // the global is one for both sides: each pass starts from its own
            const bool g = objects::inertiaStepped();
            a.step(i);
            const bool ga = objects::inertiaStepped();
            objects::inertiaStepped() = g;
            b.step(i);
            CHECK(objects::inertiaStepped() == ga);
            same = sameGame(a, b);
            if (!same) CAPTURE(i);
        }
        CHECK(same);
        // the freed id went to the new body
        CHECK(a.num("ID") == 2);
        CHECK(a.num("STEPS") == at + 600);
        CHECK((*a.parts().table)[4] == nullptr);
        CHECK((*a.parts().table)[2] != nullptr);
        if (at >= 80) CHECK(a.num("NC") > 0);
        statetest::checkSameState(a.saved(), b.saved());
    }
}

TEST_CASE("save state newton: a body linked to an object that is gone refuses the save by name") {
    Scope rikwa;
    PhysGame game;
    Phys a;
    a.enter();
    for (int i = 0; i < 10; i++) a.step(i);
    auto p = a.parts();
    objects::Object* was = (*p.bodies)[1]->obj;
    static char gone;
    (*p.bodies)[1]->obj = (objects::Object*)&gone;
    a.host.headless = true;
    SaveCtx c(a.rt, a.host);
    Saved s;
    CHECK(!save(c, s));
    CHECK(c.why.text.find("an INERTIA body linked to an object that is gone") != std::string::npos);
    (*p.bodies)[1]->obj = was;
}
