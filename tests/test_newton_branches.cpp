// branches of Newton.dll that no recording reaches. the expected values are read from the listing, none of this
// was compared with the dll
#include <doctest.h>

#include "objects/newton_rikwa.h"
#include "objects/x87_math.h"

#include <cmath>
#include <cstring>
#include <limits>
#include <vector>

using namespace bloomoo::objects::newton;

namespace {
uint32_t bits(float f) {
    uint32_t u;
    std::memcpy(&u, &f, 4);
    return u;
}
float fromBits(uint32_t u) {
    float f;
    std::memcpy(&f, &u, 4);
    return f;
}
const float kNan = std::numeric_limits<float>::quiet_NaN();
// createTree's faces are the ones of WORLD.INE's five points
const std::vector<float> kWall = {-5.0f, -1.0f, 5.0f, -1.0f, 5.0f, 5.0f, -5.0f, 5.0f, -5.0f, -1.0f};

float dampDouble(float d) {
    return (float)(1.0 - ((double)d * (double)fromBits(0x3ca30553) + (double)fromBits(0x38d1b717)));
}
float dampFloat(float d) {
    volatile float a = d * fromBits(0x3ca30553);
    volatile float b = a + fromBits(0x38d1b717);
    volatile float c = 1.0f - b;
    return c;
}
}

TEST_CASE("0x10008040: a new body's first quaternion is -0, -0, -0, 1") {
    World w;
    Body* b = w.createSphere(1.0f);
    CHECK(bits(b->q[0]) == 0x80000000u);
    CHECK(bits(b->q[1]) == 0x80000000u);
    CHECK(bits(b->q[2]) == 0x80000000u);
    CHECK(b->q[3] == 1.0f);
}

TEST_CASE("0x100048b0: limits, and a nan damping stays") {
    World w;
    Body* b = w.createSphere(1.0f);
    w.setLinearDamping(b, kNan);
    CHECK(std::isnan(b->linDamp));
    w.setLinearDamping(b, -1.0f);
    CHECK(bits(b->linDamp) == bits(dampDouble(0.0f)));
    w.setLinearDamping(b, 2.0f);
    CHECK(bits(b->linDamp) == bits(dampDouble(1.0f)));
}

TEST_CASE("0x100048b0, 0x10003db0, 0x10023970: 24 bits inside a step, 53 in a script") {
    World w;
    w.setGravity(0.0f, 0.0f);
    Body* outside = w.createSphere(1.0f);
    w.setMass(outside, 1.0f, 1.0f, 1.0f, 1.0f);
    w.setLinearDamping(outside, 0.3f);
    CHECK(bits(outside->linDamp) == bits(dampDouble(0.3f)));
    CHECK(bits(outside->angDamp[0]) == bits(dampDouble(0.1f)));
    w.addJoint2D(outside);
    const float stiffnessD = (float)(100.0 - (double)fromBits(0x3f666666) * 99.0);
    CHECK(bits(outside->ring->joint->stiffness) == bits(stiffnessD));

    Body* inside = nullptr;
    float linDamp = 0;
    w.onTransform = [&](Body*) {
        if (inside) return;
        inside = w.createSphere(1.0f);
        w.setLinearDamping(inside, 0.3f);
        linDamp = inside->linDamp;
        w.addJoint2D(inside);
    };
    w.update();
    REQUIRE(inside != nullptr);
    CHECK(bits(linDamp) == bits(dampFloat(0.3f)));
    CHECK(bits(inside->angDamp[0]) == bits(dampFloat(0.1f)));
    volatile float product = fromBits(0x3f666666) * 99.0f;
    volatile float stiffnessF = 100.0f - product;
    CHECK(bits(inside->ring->joint->stiffness) == bits((float)stiffnessF));
}

TEST_CASE("0x100026d0, 0x1000ff00: nan inertia stays, a nan mass takes the finite arm") {
    World w;
    Body* b = w.createSphere(1.0f);
    w.setMass(b, 1.0f, kNan, 0.0f, 1000.0f);
    CHECK(std::isnan(b->mass[0]));
    CHECK(b->mass[1] == fromBits(0x3c23d70a));  // under the low limit, 1 * 0.01
    CHECK(b->mass[2] == 100.0f);
    CHECK(b->mass[3] == 1.0f);

    w.setMass(b, kNan, 1.0f, 1.0f, 1.0f);
    CHECK(std::isnan(b->mass[3]));
    CHECK(std::isnan(b->inv[3]));

    // under 0.01 it becomes 1.5e15, so the infinite arm
    w.setMass(b, 0.005f, 1.0f, 1.0f, 1.0f);
    CHECK(bits(b->mass[3]) == 0x58635fa9u);
    CHECK(b->inv[3] == 0.0f);
}

TEST_CASE("0x1000ff00: the mesh type test makes a tree massless") {
    World w;
    Body* t = w.createTree(kWall);
    w.setMass(t, 5.0f, 1.0f, 1.0f, 1.0f);
    CHECK(bits(t->mass[3]) == 0x58635fa9u);
    CHECK(t->inv[3] == 0.0f);
}

TEST_CASE("0x100104a0 over 0x1001ca20: a moved tree's bounds move") {
    World w;
    Body* t = w.createTree(kWall);
    const float mn0 = -5.0f - 0.125f, mx0 = 5.0f + 0.125f;
    CHECK(t->min[0] == mn0);
    CHECK(t->max[0] == mx0);
    w.setPosition(t, 10.0f, 20.0f, 30.0f);
    CHECK(t->min[0] == mn0 + 10.0f);
    CHECK(t->max[0] == mx0 + 10.0f);
    CHECK(t->min[1] == -1.125f + 20.0f);
    CHECK(t->max[1] == 5.125f + 20.0f);
    CHECK(t->min[2] == -1.125f + 30.0f);
    CHECK(t->max[2] == 1.125f + 30.0f);
}

TEST_CASE("0x100027d0: the force callback's mass is 0 above 5e14") {
    World w;
    w.setGravity(0.0f, -10.0f);
    Body* tiny = w.createSphere(1.0f);
    w.setPosition(tiny, 0.0f, 0.0f, 0.0f);
    w.setMass(tiny, 0.005f, 1.0f, 1.0f, 1.0f);
    Body* normal = w.createSphere(1.0f);
    w.setPosition(normal, 50.0f, 0.0f, 0.0f);
    w.setMass(normal, 2.0f, 1.0f, 1.0f, 1.0f);
    w.update();
    CHECK(normal->v[1] < 0.0f);
    // a massless body leaves the active list, gravity never reached it
    CHECK(tiny->v[1] == 0.0f);
}

TEST_CASE("0x10035540: a nan speed is not calm") {
    World w;
    w.setGravity(0.0f, 0.0f);
    Body* calm = w.createSphere(1.0f);
    w.setMass(calm, 1.0f, 1.0f, 1.0f, 1.0f);
    w.setPosition(calm, 50.0f, 0.0f, 0.0f);
    Body* wild = w.createSphere(1.0f);
    w.setMass(wild, 1.0f, 1.0f, 1.0f, 1.0f);
    w.setPosition(wild, -50.0f, 0.0f, 0.0f);
    w.setVelocity(wild, kNan, 0.0f);
    w.update();
    CHECK_FALSE(calm->inActive);
    CHECK(wild->inActive);
}

TEST_CASE("0x1003ef50: the tree's contact keeps the face's int attribute") {
    World w;
    w.setGravity(0.0f, 0.0f);
    Body* t = w.createTree(kWall);
    Body* s = w.createSphere(1.0f);
    w.setMass(s, 1.0f, 1.0f, 1.0f, 1.0f);
    w.setPosition(s, 0.0f, -0.5f, 0.0f);
    w.update();
    Joint* contact = nullptr;
    if (Node* first = s->ring) {
        Node* n = first;
        do {
            if (n->joint->type == 3) contact = n->joint;
            n = n->twin->next;
        } while (n != first);
    }
    REQUIRE(contact != nullptr);
    REQUIRE(contact->head != nullptr);
    CHECK(bits(contact->head->unused) == 1u);
    (void)t;
}

TEST_CASE("0x1003e740: an inside contact's normal w is the plane's, not 1") {
    World w;
    w.setGravity(0.0f, 0.0f);
    Body* box = w.createBox(4.0f, 4.0f, 4.0f);
    w.setMass(box, 0.0f, 1.0f, 1.0f, 1.0f);
    Body* s = w.createSphere(0.5f);
    w.setMass(s, 1.0f, 1.0f, 1.0f, 1.0f);
    w.setPosition(s, 1.0f, 0.25f, 0.125f);
    w.update();
    Joint* contact = nullptr;
    if (Node* first = s->ring) {
        Node* n = first;
        do {
            if (n->joint->type == 3) contact = n->joint;
            n = n->twin->next;
        } while (n != first);
    }
    REQUIRE(contact != nullptr);
    REQUIRE(contact->head != nullptr);
    // the box at the origin with no rotation: w is -(n . point), the point near x = 1.5 to 2 on the +x side
    CHECK(contact->head->normal[3] != 1.0f);
    CHECK(std::isfinite(contact->head->normal[3]));
    CHECK(std::fabs(contact->head->normal[3]) > 1.0f);
    CHECK(std::fabs(contact->head->normal[3]) <= 2.5f);
}

TEST_CASE("0x1000bc52, 0x1000bcd6: a nan tangent speed takes the small arm of the contact's helper") {
    World w;
    w.setGravity(0.0f, 0.0f);
    Body* box = w.createBox(4.0f, 4.0f, 4.0f);
    w.setMass(box, 0.0f, 1.0f, 1.0f, 1.0f);
    Body* s = w.createSphere(0.5f);
    w.setMass(s, 1.0f, 1.0f, 1.0f, 1.0f);
    w.setPosition(s, 1.0f, 0.25f, 0.125f);
    s->w[0] = kNan;
    w.update();
    Joint* contact = nullptr;
    REQUIRE(s->ring != nullptr);
    Node* n = s->ring;
    do {
        if (n->joint->type == 3) contact = n->joint;
        n = n->twin->next;
    } while (n != s->ring);
    REQUIRE(contact != nullptr);
    REQUIRE(contact->head != nullptr);
    // the normal does not depend on the speed, and the helper's tangent only on the normal
    CHECK(std::isfinite(contact->head->t0[0]));
    CHECK(std::isfinite(contact->head->t0[1]));
    CHECK(std::isfinite(contact->head->t0[2]));
    CHECK(std::isfinite(contact->head->t1[0]));
}

TEST_CASE("0x10006b00: a solver model under 1 is 0") {
    World w;
    CHECK(w.solverModel() == 1);
    w.setSolverModel(-3);
    CHECK(w.solverModel() == 0);
    w.setSolverModel(7);
    CHECK(w.solverModel() == 7);
}

TEST_CASE("0x10033720, 0x100340f0: the other models solve a resting contact to the same push") {
    float vy[3];
    int i = 0;
    for (int model : {0, 1, 2}) {
        World w;
        w.setGravity(0.0f, 0.0f);
        w.setSolverModel(model);
        w.setFrictionModel(model == 0 ? 0 : 1);
        Body* box = w.createBox(4.0f, 4.0f, 4.0f);
        w.setMass(box, 0.0f, 1.0f, 1.0f, 1.0f);
        Body* s = w.createSphere(0.5f);
        w.setMass(s, 1.0f, 1.0f, 1.0f, 1.0f);
        w.setPosition(s, 0.0f, 2.25f, 0.0f);
        w.update();
        vy[i++] = s->v[1];
    }
    CHECK(std::isfinite(vy[0]));
    CHECK(std::fabs(vy[0] - vy[1]) < 1.0f);
    CHECK(std::fabs(vy[2] - vy[1]) < 1.0f);
}

TEST_CASE("0x10006912: a tick inside a step leaves the 24 bits on and +0xf998 off") {
    World w;
    w.setGravity(0.0f, -9.81f);
    Body* s = w.createSphere(0.5f);
    w.setMass(s, 1.0f, 1.0f, 1.0f, 1.0f);
    bool nested = false, inStepAfter = false, flagAfter = true;
    w.onTransform = [&](Body*) {
        if (nested) return;
        nested = true;
        w.update();
        inStepAfter = bloomoo::objects::x87::inStep;
        flagAfter = w.stepping();
    };
    w.update();
    REQUIRE(nested);
    CHECK(inStepAfter);
    CHECK_FALSE(flagAfter);
    CHECK_FALSE(bloomoo::objects::x87::inStep);
}

TEST_CASE("0x1000d030: every value on the way is a register, past a float's range") {
    auto reg = [](uint32_t in) { return bits((float)invSqrtRegister(fromBits(in))); };
    CHECK(reg(0x3f800000u) == 0x3f7fffffu);
    CHECK(reg(0x00800000u) == 0x5fd0b45fu);
    // f * f is under a float's normals from here on
    CHECK(reg(0x7f000000u) == 0x1fb504f2u);
    CHECK(reg(0x7f7ffff0u) == 0x1f800003u);
    CHECK(reg(0x7f7fffffu) == 0x1f800000u);
    CHECK(reg(0x7f800000u) == 0x1f7fffffu);
    // the bits of a nan with a clear sign are a finite input to the subtraction
    // 0x7fc00000 is the default nan as arm64 and wasm make it, which x86 would have with its sign set
    CHECK(reg(0x7fc00000u) == reg(0xffc00000u));
    // zero and a denormal go through what an integer subtraction made of them: -inf and a signed nan
    CHECK(std::isinf(invSqrtRegister(0.0f)));
    CHECK(invSqrtRegister(0.0f) > 0.0);
    CHECK(std::isnan(invSqrtRegister(fromBits(1u))));
    // the x87's own nan: about 1e1017 in the register, so a 0 next to it stays a 0 and anything else overflows the store
    const double huge = invSqrtRegister(fromBits(0xffc00000u));
    CHECK(std::isfinite(huge));
    CHECK(huge > 1e300);
    CHECK(huge * 0.0 == 0.0);
    CHECK(std::isinf((float)(huge * fromBits(1u))));
}

TEST_CASE("0x10001fe0, 0x100020b0, 0x10002100: the default material setters' limits and nan arms") {
    const float small = fromBits(0x3c23d70au);
    SUBCASE("friction") {
        Material m;
        m.staticFriction = 7.0f;
        m.kineticFriction = 8.0f;
        materialSetDefaultFriction(nullptr, 1.0f, 0.5f);
        materialSetDefaultFriction(&m, 1.0f, 0.5f);
        CHECK(m.staticFriction == 1.0f);
        CHECK(m.kineticFriction == 0.5f);
        CHECK(m.flags == 6u);
        materialSetDefaultFriction(&m, -3.0f, -5.0f);
        CHECK(m.staticFriction == 2.0f);
        CHECK(m.kineticFriction == 2.0f);
        materialSetDefaultFriction(&m, 1.0f, 0.0f);
        CHECK(bits(m.kineticFriction) == bits(small));
        // the static is raised to the kinetic
        materialSetDefaultFriction(&m, 1.0f, 1.5f);
        CHECK(m.staticFriction == 1.5f);
        // a nan kinetic stays and leaves the static alone
        materialSetDefaultFriction(&m, 1.0f, kNan);
        CHECK(m.staticFriction == 1.0f);
        CHECK(std::isnan(m.kineticFriction));
        // under the limit or nan: the rows go and nothing is stored
        m.flags = 7u;
        m.kineticFriction = 0.25f;
        materialSetDefaultFriction(&m, 0.001f, 1.0f);
        CHECK(m.flags == 1u);
        CHECK(m.kineticFriction == 0.25f);
        m.flags = 7u;
        materialSetDefaultFriction(&m, kNan, 1.0f);
        CHECK(m.flags == 1u);
        CHECK(m.staticFriction == 1.0f);
    }
    SUBCASE("elasticity") {
        Material m;
        materialSetDefaultElasticity(&m, 0.0f);
        CHECK(bits(m.elasticity) == bits(small));
        materialSetDefaultElasticity(&m, 3.0f);
        CHECK(m.elasticity == 2.0f);
        materialSetDefaultElasticity(&m, kNan);
        CHECK(std::isnan(m.elasticity));
    }
    SUBCASE("softness") {
        Material m;
        materialSetDefaultSoftness(&m, 0.0f);
        CHECK(bits(m.softness) == bits(small));
        materialSetDefaultSoftness(&m, 1.5f);
        CHECK(m.softness == 1.0f);
        materialSetDefaultSoftness(&m, kNan);
        CHECK(std::isnan(m.softness));
    }
}

TEST_CASE("Inertia 0x10010cf0: a body linked at a nan position keeps a nan local pivot") {
    World w;
    w.setGravity(0.0f, 0.0f);
    Body* b = w.createSphere(1.0f);
    w.setMass(b, 1.0f, 1.0f, 1.0f, 1.0f);
    w.setPosition(b, kNan, 0.0f, 0.0f);
    w.addJoint2D(b);
    REQUIRE(b->ring != nullptr);
    const Joint* j = b->ring->joint;
    CHECK(std::isnan(j->local0[12]));
    CHECK(std::isnan(j->local0[14]));
    // 0.0 * the inverse's nan last row reaches every row's x, y and z; w only meets its 1
    CHECK(std::isnan(j->local0[0]));
    CHECK(j->local0[3] == 0.0f);
    w.setPosition(b, 0.0f, 0.0f, 0.0f);
    CHECK(std::isnan(j->local0[12]));
}

TEST_CASE("Inertia 0x10010cf0: a body turned when linked has the pin in its frame") {
    World w;
    Body* b = w.createSphere(1.0f);
    w.setMass(b, 1.0f, 1.0f, 1.0f, 1.0f);
    w.setRotation(b, 0.0f, 1.0f);
    w.setPosition(b, 2.0f, 3.0f, 0.0f);
    w.addJoint2D(b);
    const Joint* j = b->ring->joint;
    const float* m = b->m;
    // the second row times the body's rotation is again (0, 1, 0)
    const float y = j->local0[4] * m[1] + j->local0[5] * m[5] + j->local0[6] * m[9];
    CHECK(y == 1.0f);
    CHECK(std::fabs(j->local0[12]) < 1e-5f);
}
