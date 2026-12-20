#pragma once
// the stand-ins the Sekai.dll wrapper tests run over (test_riwc_sekai.cpp, test_ric_plug.cpp): a recording ode seam,
// a clock, and a fixture that points the wrapper at them
#include "sekai/host.h"
#include "sekai/internal.h"
#include "sekai/sekai.h"
#include "sekai/variant.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <vector>

using namespace bloomoo::riwc::sekai;

namespace {

// a stand-in for ode: handles are heap cells, the calls are logged by name
struct FakeOde : Ode {
    struct Body {
        double pos[3] = {0, 0, 0};
        double vel[3] = {0, 0, 0};
        double rot[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
        double force[3] = {0, 0, 0};
        void* data = nullptr;
    };
    struct Geom {
        int cls = -1;
        double size[4] = {0, 0, 0, 0};
        S_body250* body = nullptr;
    };
    std::vector<std::string> log;
    std::map<void*, Body*> bodies;
    std::map<void*, Geom*> geoms;
    std::vector<S_geom68*> geomOrder;
    S_feedback* feedback = nullptr;
    int steps = 0;
    double lastStep = 0;
    int contacts = 0;  // what fn_1000c0f0 reports
    std::vector<std::vector<uint8_t>> contactJoints;
    std::function<void(void*, NearCallback)> collide;
    int tris = 0;

    template <class T>
    T* cell() {
        return reinterpret_cast<T*>(new char[8]);
    }
    S_geom68* geom(int cls, double a = 0, double b = 0, double c = 0) {
        S_geom68* h = cell<S_geom68>();
        Geom* g = new Geom;
        g->cls = cls;
        g->size[0] = a;
        g->size[1] = b;
        g->size[2] = c;
        geoms[h] = g;
        geomOrder.push_back(h);
        return h;
    }

    int fn_1000c0f0(S_geom68*, S_geom68*, int, uint8_t*, int) override {
        log.push_back("collide");
        return contacts;
    }
    void fn_1000caa0() override { log.push_back("caa0"); }
    void fn_1000c720(S_geom68*) override { log.push_back("geomDestroy"); }
    void fn_1000c750(S_geom68* g, S_body250* b) override { geoms[g]->body = b; }
    S_body250* fn_1000c8b0(S_geom68* g) override { return geoms.count(g) ? geoms[g]->body : nullptr; }
    void fn_1000c8e0(S_geom68*, double x, double y, double z) override {
        char b[96];
        std::snprintf(b, sizeof b, "geomPos %g %g %g", x, y, z);
        log.push_back(b);
    }
    S_body250* fn_1000cab0(S_world40*) override {
        S_body250* h = cell<S_body250>();
        bodies[h] = new Body;
        return h;
    }
    void fn_1000cc30(S_body250*) override { log.push_back("bodyDestroy"); }
    void fn_1000cd40(S_body250* b, void* d) override { bodies[b]->data = d; }
    void fn_1000cd80(S_body250* b, double x, double y, double z) override {
        bodies[b]->pos[0] = x;
        bodies[b]->pos[1] = y;
        bodies[b]->pos[2] = z;
    }
    void fn_1000ce00(S_body250* b, const double* r) override { std::memcpy(bodies[b]->rot, r, sizeof bodies[b]->rot); }
    void fn_1000ced0(S_body250*, const double*) override {}
    void fn_1000cf80(S_body250* b, double x, double y, double z) override {
        bodies[b]->vel[0] = x;
        bodies[b]->vel[1] = y;
        bodies[b]->vel[2] = z;
    }
    void fn_1000cfe0(S_body250*, double, double, double) override {}
    const double* fn_1000d040(S_body250* b) override { return bodies[b]->pos; }
    const double* fn_1000d070(S_body250* b) override { return bodies[b]->rot; }
    const double* fn_1000d0a0(S_body250* b) override { return bodies[b]->vel; }
    void fn_1000d0d0(S_body250*, const S_mass*) override {}
    void fn_1000d160(S_body250* b, double x, double y, double z) override {
        bodies[b]->force[0] += x;
        bodies[b]->force[1] += y;
        bodies[b]->force[2] += z;
    }
    void fn_1000d220(S_body250*, double, double, double, double, double, double) override {}
    void fn_1000d330(S_body250*, double, double, double) override {}
    void fn_1000d390(S_body250*, double, double, double) override {}
    void fn_1000d3f0(S_body250*) override {}
    void fn_1000d420(S_body250*) override {}
    S_joint38* fn_1000d450(S_world40*, S_jgroup*) override { return cell<S_joint38>(); }
    S_joint38* fn_1000d560(S_world40*, S_jgroup*, const S_contactC8* c) override {
        contactJoints.emplace_back(c->raw, c->raw + 200);
        return cell<S_joint38>();
    }
    S_joint38* fn_1000d690(S_world40*, S_jgroup*) override { return cell<S_joint38>(); }
    void fn_1000d7a0(S_joint38*) override { log.push_back("jointDestroy"); }
    S_jgroup* fn_1000d810() override { return cell<S_jgroup>(); }
    void fn_1000d840(S_jgroup*) override {}
    void fn_1000d890(S_jgroup*) override {}
    void fn_1000d970(S_joint38*, S_body250*, S_body250*) override { log.push_back("attach"); }
    void fn_1000da90(S_joint38*, S_feedback* f) override { feedback = f; }
    S_feedback* fn_1000dad0(S_joint38*) override { return feedback; }
    int fn_1000db00(S_body250*, S_body250*) override { return 0; }
    S_world40* fn_1000db50() override { return cell<S_world40>(); }
    void fn_1000dba0(S_world40*) override {}
    void fn_1000dc40(S_world40*, double x, double y, double z) override {
        char b[96];
        std::snprintf(b, sizeof b, "gravity %g %g %g", x, y, z);
        log.push_back(b);
    }
    void fn_1000dc90(S_world40*, double) override {}
    void fn_1000dce0(S_world40*, double) override {}
    void fn_1000dd30(S_world40*, double h) override {
        steps++;
        lastStep = h;
    }
    S_geom68* fn_1000e430(S_space80*, double r) override { return geom(0, r); }
    void fn_1000e4a0(S_geom68*, double) override {}
    double fn_1000e510(S_geom68* g) override { return geoms[g]->size[0]; }
    S_geom68* fn_1000e620(S_space80*, double a, double b, double c) override { return geom(1, a, b, c); }
    void fn_1000e6e0(S_geom68*, double, double, double) override {}
    void fn_1000e790(S_geom68* g, double* o) override {
        for (int i = 0; i < 3; i++) o[i] = geoms[g]->size[i];
    }
    S_geom68* fn_1000e890(S_space80*, double r, double l) override { return geom(2, r, l); }
    void fn_1000e920(S_geom68*, double, double) override {}
    void fn_1000e9b0(S_geom68*, double*, double*) override {}
    S_geom68* fn_1000ea00(S_space80*, double, double, double, double) override { return geom(4); }
    void fn_100142f0(S_joint38*, double x, double y, double z) override {
        char b[96];
        std::snprintf(b, sizeof b, "hingeAnchor %g %g %g", x, y, z);
        log.push_back(b);
    }
    void fn_100143d0(S_joint38*, double x, double y, double z) override {
        char b[96];
        std::snprintf(b, sizeof b, "hingeAxis %g %g %g", x, y, z);
        log.push_back(b);
    }
    void fn_10014630(S_joint38*, int p, double v) override {
        char b[96];
        std::snprintf(b, sizeof b, "hingeParam %d %.9g", p, v);
        log.push_back(b);
    }
    void fn_100165b0(S_joint38*, double, double, double) override {}
    void fn_10016910(S_joint38*, double, double, double) override {}
    void fn_10016b60(S_joint38*, double, double, double) override {}
    void fn_10016dc0(S_joint38*, int, double) override {}
    double fn_10016e90(S_joint38*) override { return 0; }
    void fn_10018760(S_mass*) override {}
    void fn_10018b10(S_mass*, double, double) override {}
    void fn_10018cc0(S_mass*, double, int, double, double) override {}
    void fn_10018d50(S_mass*, double, double, double, double) override {}
    void fn_10018e90(double* r, double, double, double, double a) override {
        std::memset(r, 0, 12 * sizeof(double));
        r[0] = std::cos(a);
        r[2] = std::sin(a);
        r[8] = -std::sin(a);
        r[10] = std::cos(a);
        r[5] = 1;
    }
    void fn_10019120(double*, double, double, double, double) override {}
    S_space80* fn_1001a3e0(S_space80*) override { return cell<S_space80>(); }
    void fn_1001a450(S_space80*) override {}
    void fn_1001a5b0(S_space80*, void* data, NearCallback cb) override {
        if (collide) collide(data, cb);
    }
    S_trimeshdata* fn_1001a8a0() override { return cell<S_trimeshdata>(); }
    void fn_1001a8d0(S_trimeshdata*) override {}
    void fn_1001a910(S_trimeshdata*, const double*, int, const int32_t*, int icount) override { tris += icount / 3; }
    S_geom68* fn_1001ac30(S_space80*, S_trimeshdata*, void*, void*, void*) override { return geom(7); }
    void fn_1001ac70() override {}
};

struct FakeClock : Clock {
    int64_t now = 1000;
    bool queryPerformanceFrequency(int64_t* f) override {
        *f = 1000000;
        return true;
    }
    void queryPerformanceCounter(int64_t* c) override { *c = now; }
    uint32_t timeGetTime() override { return (uint32_t)(now / 1000); }
};

struct Fixture {
    FakeOde fake;
    FakeClock clk;
    // the ode a World.dll load earlier in this process set (sekai_link's dllLoad), put back after
    Ode* const before = ode();
    Fixture() {
        // riwc's build unless a test says otherwise (sekai/variant.h)
        variant() = nullptr;
        ode() = &fake;
        timeSource() = &clk;
        messageBox() = [](const char*, const char*) {};
        // a riwc engine made earlier in the same process (registerWorldDll) leaves its packed-file opener
        openFile() = openRb;
    }
    ~Fixture() {
        timeSource() = &systemClock();
        ode() = before;
    }
};

}  // namespace
