// ric's Sekai.dll build (sekai/sim_ric.cpp and the variant flags in entity.cpp) over riwc's test stand-ins, each next
// to riwc's behaviour so the split shows riwc's stays as it was
#include <doctest.h>

#include "sekai/sekai_ric.h"

#include "sekai_fakes_riwc_ric.h"

namespace sk = bloomoo::riwc::sekai;

TEST_CASE("ric plug sekai: the tick 0x10006da0 steps once with dt, riwc's 0x10006ef0 n times") {
    for (bool ric : {false, true}) {
        Fixture fx;
        if (ric) sk::variant() = &sk::variantRic();
        sk::ISekai s;
        float g3[3] = {0, -9.81f, 0};
        sk::fn_10006d70(g3);
        s.Start();
        float dt = -1;
        fx.clk.now += 20000;  // 0.02 s
        CHECK(s.MoveObjects(&dt) == 0);
        CHECK(dt == 0.02f);
        if (ric) {
            CHECK(fx.fake.steps == 1);
            CHECK(fx.fake.lastStep == (double)0.02f);
        } else {
            CHECK(fx.fake.steps == 2);
            CHECK(fx.fake.lastStep == (double)(0.02f / 2.0));
        }
        // clamped to 0.03 in both
        fx.fake.steps = 0;
        sk::variant() ? sk::fn_10006da0(0.5f) : sk::fn_10006ef0(0.5f);
        CHECK(fx.fake.steps == (ric ? 1 : 2));
        if (ric) CHECK(fx.fake.lastStep == (double)0.03f);
        // nothing for a dt of 0
        fx.fake.steps = 0;
        sk::variant() ? sk::fn_10006da0(0.0f) : sk::fn_10006ef0(0.0f);
        CHECK(fx.fake.steps == 0);
        sk::variant() = nullptr;
    }
}

TEST_CASE("ric plug sekai: no gravEx ignore test in ric's tick, the entity has no gravEx") {
    Fixture fx;
    sk::variant() = &sk::variantRic();
    sk::ISekai s;
    float g3[3] = {0, -9.81f, 0};
    sk::fn_10006d70(g3);
    s.AddBody(10, 2, 1, 0, 0, 0, 100, 1, 2, 1, 1, 1);
    s.AddBody(11, 3, 1, 0, 0, 0, 100, 1, 2, 1, 1, 1);
    s.AddBody(12, 4, 1, 0, 0, 0, 100, 1, 2, 1, 1, 1);
    // 0x10007bf0 builds no gravEx: the member stays as it was made
    CHECK(sk::lookup(11)->gravEx.vtbl == 0);
    s.SetPosition(11, 2, 0, 0);
    s.SetPosition(12, 0, 0, 0);
    s.SetGravityCenter(12, true);
    s.SetG(12, 1.0);
    sk::fn_10006da0(0.01f);
    FakeOde::Body* b11 = fx.fake.bodies[sk::lookup(11)->body];
    FakeOde::Body* b10 = fx.fake.bodies[sk::lookup(10)->body];
    CHECK(b11->force[0] == doctest::Approx(-3.0));
    CHECK(b10->force[0] == 0.0);
    // riwc's exclusion list (riwc's AddGravityEx, no ric export) is not asked by ric's tick
    s.AddGravityEx(11, 12, true);
    b11->force[0] = 0;
    sk::fn_10006da0(0.01f);
    CHECK(b11->force[0] == doctest::Approx(-3.0));
    // riwc's tick asks it
    sk::variant() = nullptr;
    b11->force[0] = 0;
    sk::fn_10006ef0(0.01f);
    CHECK(b11->force[0] == 0.0);
}

TEST_CASE("ric plug sekai: Join 0x1000b3f0 makes a hinge on (0, 0, 1) before the anchor") {
    Fixture fx;
    sk::variant() = &sk::variantRic();
    sk::ISekai s;
    float g3[3] = {0, -9.81f, 0};
    sk::fn_10006d70(g3);
    s.AddBody(1, 1, 1, 0, 0, 0, 10, 1, 2, 1, 1, 1);
    s.AddBody(2, 1, 1, 0, 0, 0, 10, 0, 2, 1, 1, 1);
    CHECK(s.Join(2, 1, 1, 2, 3, 5, -0.5f, 0.5f) == sk::kEFail);  // obj1 without a body
    CHECK(s.Join(7, 1, 1, 2, 3, 5, -0.5f, 0.5f) == sk::kEFail);  // no obj1
    fx.fake.log.clear();
    CHECK(s.Join(1, 2, 1, 2, 3, 5, -0.5f, 0.5f) == 0);
    CHECK(fx.fake.log == std::vector<std::string>{"attach", "hingeAxis 0 0 1", "hingeAnchor 1 3 2",
                                                  "hingeParam 0 -0.5", "hingeParam 1 0.5"});
    CHECK(sk::lookup(1)->breakForce == 5.0f);
    // obj2 missing: attached to the world; the joint before is destroyed first (0x10008260)
    fx.fake.log.clear();
    CHECK(s.Join(1, 9, 0, 0, 0, 1, 0, 0) == 0);
    CHECK(fx.fake.log == std::vector<std::string>{"jointDestroy", "attach", "hingeAxis 0 0 1", "hingeAnchor 0 0 0",
                                                  "hingeParam 0 0", "hingeParam 1 0"});
    // riwc's 11-argument Join: the axis from the caller, after the anchor
    sk::variant() = nullptr;
    fx.fake.log.clear();
    CHECK(s.Join(1, 2, 1, 2, 3, 5, -0.5f, 0.5f, 0, 1, 0) == 0);
    CHECK(fx.fake.log == std::vector<std::string>{"jointDestroy", "attach", "hingeAnchor 1 3 2", "hingeAxis 0 1 0",
                                                  "hingeParam 0 -0.5", "hingeParam 1 0.5"});
}

TEST_CASE("ric plug sekai: slot 0x10002e50 multiplies by 180.0f in ric (unreachable), 57.295776f in riwc") {
    Fixture fx;
    sk::ISekai s;
    float g3[3] = {0, -9.81f, 0};
    sk::fn_10006d70(g3);
    s.AddBody(1, 1, 1, 0, 0, 0, 10, 1, 2, 1, 1, 1);
    double* r = fx.fake.bodies[sk::lookup(1)->body]->rot;
    r[1] = 1;
    r[2] = 1;  // fpatan(1, 1) = pi / 4
    const double riwc = sk::lookup(1)->v7c();
    sk::variant() = &sk::variantRic();
    const double ric = sk::lookup(1)->v7c();
    sk::variant() = nullptr;
    CHECK(riwc == doctest::Approx(45.0).epsilon(1e-6));
    CHECK(ric == doctest::Approx(0.78539816 * 180.0).epsilon(1e-6));
    CHECK(sk::variantRic().rotationXScale == 180.0f);
}

