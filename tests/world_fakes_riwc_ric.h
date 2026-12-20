#pragma once
// the fakes the World.dll tests run over (test_riwc_world.cpp, test_ric_plug.cpp): an ISekai that logs each call,
// BlooMoo's side of the runner (host, parameters, gfx, objects) and a WORLD built the way BlooMoo builds it
#include <cstdio>
#include <functional>
#include <map>
#include <string>
#include <variant>
#include <vector>

#include "sekai/sekai.h"
#include "world/cworld.h"
#include "world/world.h"

using namespace bloomoo::riwc::world;
// glibc has a ulong of its own (unsigned long, 64 bit) at the top: the dll's is named in full
namespace world = bloomoo::riwc::world;

namespace {

// %.9g gives a float back bit for bit
std::string F(float v) {
    char b[32];
    std::snprintf(b, sizeof b, "%.9g", (double)v);
    return b;
}
std::string D(double v) {
    char b[40];
    std::snprintf(b, sizeof b, "%.17g", v);
    return b;
}
std::string B(bool v) { return v ? "1" : "0"; }
std::string U(world::ulong v) { return std::to_string(v); }

struct Pos {
    float x = 0, y = 0, z = 0;
    HRESULT hr = 0;
};

struct FakeSekai : ISekai {
    std::vector<std::string>& log;
    explicit FakeSekai(std::vector<std::string>& l) : log(l) {}
    ~FakeSekai() override { log.push_back("~ISekai"); }

    float dt = 0.04f;
    std::map<world::ulong, Pos> pos;
    std::map<world::ulong, float> speed;
    std::map<world::ulong, HRESULT> collHr;
    std::map<world::ulong, bool> coll;
    std::map<world::ulong, std::vector<world::ulong>> all;
    std::map<world::ulong, world::ulong> goal;
    float angle = 0;
    HRESULT angleHr = 0;
    float moveDist = 0, mvx = 0, mvy = 0, mvz = 0;
    float outValue = 0;
    // each object's own vector, as Sekai's GetAllCollisions 0x1000b360 hands out the object's +0x158 block
    std::map<world::ulong, IVectorUL> vecs;

    HRESULT put(const std::string& s) {
        log.push_back(s);
        return 0;
    }
    HRESULT Create(const char* f) override { return put(std::string("Create(") + f + ")"); }
    HRESULT Load(const char* f) override { return put(std::string("Load(") + f + ")"); }
    HRESULT Start() override { return put("Start()"); }
    HRESULT Stop() override { return put("Stop()"); }
    // Sekai's timer at 0 (before START, after STOP): MoveObjects 0x1000acc0 returns without writing *t
    bool timerAtZero = false;
    HRESULT MoveObjects(float* t) override {
        if (!timerAtZero) *t = dt;
        return put("MoveObjects()");
    }
    HRESULT UseFF(bool on) override { return put("UseFF(" + B(on) + ")"); }
    HRESULT SetGravity(float x, float y, float z) override {
        return put("SetGravity(" + F(x) + "," + F(y) + "," + F(z) + ")");
    }
    HRESULT AddObject(world::ulong id, int fl) override { return put("AddObject(" + U(id) + "," + std::to_string(fl) + ")"); }
    HRESULT AddBody(world::ulong id, float a, float b, float c, float d, float e, float f, int g, int h, float i, float j,
                    float k) override {
        return put("AddBody(" + U(id) + "," + F(a) + "," + F(b) + "," + F(c) + "," + F(d) + "," + F(e) + "," + F(f) + "," +
                   std::to_string(g) + "," + std::to_string(h) + "," + F(i) + "," + F(j) + "," + F(k) + ")");
    }
    HRESULT RemoveObject(world::ulong id) override { return put("RemoveObject(" + U(id) + ")"); }
    HRESULT SetPosition(world::ulong id, float x, float y, float z) override {
        return put("SetPosition(" + U(id) + "," + F(x) + "," + F(y) + "," + F(z) + ")");
    }
    HRESULT GetPosition(world::ulong id, float* x, float* y, float* z) override {
        log.push_back("GetPosition(" + U(id) + ")");
        auto it = pos.find(id);
        if (it == pos.end()) return -1;
        if (it->second.hr < 0) return it->second.hr;
        *x = it->second.x;
        *y = it->second.y;
        *z = it->second.z;
        return 0;
    }
    HRESULT SetRadius(world::ulong id, float a, float b, float c) override {
        return put("SetRadius(" + U(id) + "," + F(a) + "," + F(b) + "," + F(c) + ")");
    }
    HRESULT SetMass(world::ulong id, float m) override { return put("SetMass(" + U(id) + "," + F(m) + ")"); }
    HRESULT SetRigid(world::ulong id, float r) override { return put("SetRigid(" + U(id) + "," + F(r) + ")"); }
    HRESULT SetMaxSpeed(world::ulong id, float v) override { return put("SetMaxSpeed(" + U(id) + "," + F(v) + ")"); }
    HRESULT SetForce(world::ulong id, float x, float y, float z) override {
        return put("SetForce(" + U(id) + "," + F(x) + "," + F(y) + "," + F(z) + ")");
    }
    HRESULT GetAngle(world::ulong id, float* a) override {
        log.push_back("GetAngle(" + U(id) + ")");
        if (angleHr < 0) return angleHr;
        *a = angle;
        return 0;
    }
    HRESULT SetAngle(world::ulong id, float a) override { return put("SetAngle(" + U(id) + "," + F(a) + ")"); }
    HRESULT Rotate(world::ulong id, int ax, float a) override {
        return put("Rotate(" + U(id) + "," + std::to_string(ax) + "," + F(a) + ")");
    }
    HRESULT SetSpeed(world::ulong id, float v) override { return put("SetSpeed(" + U(id) + "," + F(v) + ")"); }
    HRESULT GetSpeed(world::ulong id, float* v) override {
        log.push_back("GetSpeed(" + U(id) + ")");
        auto it = speed.find(id);
        if (it == speed.end()) return -1;  // fails without writing
        *v = it->second;
        return 0;
    }
    HRESULT GetCollision(world::ulong id, bool* hit) override {
        log.push_back("GetCollision(" + U(id) + ")");
        auto h = collHr.find(id);
        if (h != collHr.end() && h->second < 0) return h->second;
        *hit = coll[id];
        return 0;
    }
    HRESULT GetCollision(world::ulong id, world::ulong other, bool* hit) override {
        log.push_back("GetCollision(" + U(id) + "," + U(other) + ")");
        *hit = coll[id];
        return 0;
    }
    HRESULT GetAllCollisions(world::ulong id, IVectorUL** out) override {
        log.push_back("GetAllCollisions(" + U(id) + ")");
        IVectorUL& vec = vecs[id];
        vec.count = (int32_t)all[id].size();
        vec.data = all[id].data();
        *out = &vec;
        return 0;
    }
    HRESULT SetDispersion(world::ulong id, float d) override { return put("SetDispersion(" + U(id) + "," + F(d) + ")"); }
    HRESULT EnableMesh(world::ulong id, bool on) override { return put("EnableMesh(" + U(id) + "," + B(on) + ")"); }
    HRESULT CollideMesh(world::ulong id, bool on) override { return put("CollideMesh(" + U(id) + "," + B(on) + ")"); }
    HRESULT IsMeshEnabled(world::ulong id, bool*) override { return put("IsMeshEnabled(" + U(id) + ")"); }
    HRESULT IsMeshColliding(world::ulong id, bool* on) override {
        *on = true;
        return put("IsMeshColliding(" + U(id) + ")");
    }
    HRESULT SetVelocity(world::ulong id, float x, float y, float z, bool f) override {
        return put("SetVelocity(" + U(id) + "," + F(x) + "," + F(y) + "," + F(z) + "," + B(f) + ")");
    }
    HRESULT Follow(world::ulong id, float x, float y, float a, float b, float c, float d, float* out) override {
        *out = outValue;
        return put("Follow(" + U(id) + "," + F(x) + "," + F(y) + "," + F(a) + "," + F(b) + "," + F(c) + "," + F(d) + ")");
    }
    HRESULT SetLimit(world::ulong id, float a, float b, float c, float d, float e, float f) override {
        return put("SetLimit(" + U(id) + "," + F(a) + "," + F(b) + "," + F(c) + "," + F(d) + "," + F(e) + "," + F(f) + ")");
    }
    HRESULT SetCollisionType(world::ulong id, world::ulong t) override { return put("SetCollisionType(" + U(id) + "," + U(t) + ")"); }
    HRESULT AddMeshWayPoint(world::ulong id, float x, float y, float z) override {
        return put("AddMeshWayPoint(" + U(id) + "," + F(x) + "," + F(y) + "," + F(z) + ")");
    }
    HRESULT AddMeshWayPoint(world::ulong id) override { return put("AddMeshWayPoint(" + U(id) + ")"); }
    HRESULT FollowPath(world::ulong id, float a, float b, float c, float* out) override {
        *out = outValue;
        return put("FollowPath(" + U(id) + "," + F(a) + "," + F(b) + "," + F(c) + ")");
    }
    HRESULT GotoPath(world::ulong id, float a, float* out) override {
        *out = outValue;
        return put("GotoPath(" + U(id) + "," + F(a) + ")");
    }
    HRESULT FindPath(world::ulong id, world::ulong t, float x, float y, float z, bool f) override {
        return put("FindPath(" + U(id) + "," + U(t) + "," + F(x) + "," + F(y) + "," + F(z) + "," + B(f) + ")");
    }
    HRESULT SetAlwaysActive(world::ulong id, bool on) override { return put("SetAlwaysActive(" + U(id) + "," + B(on) + ")"); }
    HRESULT SetActive(world::ulong id, bool a, bool b) override {
        return put("SetActive(" + U(id) + "," + B(a) + "," + B(b) + ")");
    }
    HRESULT SetActivePath(world::ulong id, world::ulong p, bool on) override {
        return put("SetActivePath(" + U(id) + "," + U(p) + "," + B(on) + ")");
    }
    HRESULT GetMoveDistance(world::ulong id, float* d) override {
        *d = moveDist;
        return put("GetMoveDistance(" + U(id) + ")");
    }
    HRESULT GetMoveVector(world::ulong id, float* x, float* y, float* z) override {
        *x = mvx;
        *y = mvy;
        *z = mvz;
        return put("GetMoveVector(" + U(id) + ")");
    }
    HRESULT SetBodyProperties(world::ulong id, float a, float b, float c, float d) override {
        return put("SetBodyProperties(" + U(id) + "," + F(a) + "," + F(b) + "," + F(c) + "," + F(d) + ")");
    }
    HRESULT SetBodyDynamics(world::ulong id, float a, float b, float c, float d, float e) override {
        return put("SetBodyDynamics(" + U(id) + "," + F(a) + "," + F(b) + "," + F(c) + "," + F(d) + "," + F(e) + ")");
    }
    HRESULT AddForce(world::ulong id, float x, float y, float z) override {
        return put("AddForce(" + U(id) + "," + F(x) + "," + F(y) + "," + F(z) + ")");
    }
    HRESULT AddForceAt(world::ulong id, float a, float b, float c, float d, float e, float f) override {
        return put("AddForceAt(" + U(id) + "," + F(a) + "," + F(b) + "," + F(c) + "," + F(d) + "," + F(e) + "," + F(f) +
                   ")");
    }
    HRESULT GetRotationX(world::ulong id, float* r) override {
        *r = angle;
        return put("GetRotationX(" + U(id) + ")");
    }
    HRESULT GetRotationY(world::ulong id, float* r) override {
        *r = angle;
        return put("GetRotationY(" + U(id) + ")");
    }
    HRESULT GetRotationZ(world::ulong id, float* r) override {
        log.push_back("GetRotationZ(" + U(id) + ")");
        if (angleHr < 0) return angleHr;
        *r = angle;
        return 0;
    }
    HRESULT SetGravityCenter(world::ulong id, bool on) override { return put("SetGravityCenter(" + U(id) + "," + B(on) + ")"); }
    HRESULT SetG(world::ulong id, double g) override { return put("SetG(" + U(id) + "," + D(g) + ")"); }
    HRESULT Join(world::ulong a, world::ulong b, float c, float d, float e, float f, float g, float h, float i, float j,
                 float k) override {
        return put("Join(" + U(a) + "," + U(b) + "," + F(c) + "," + F(d) + "," + F(e) + "," + F(f) + "," + F(g) + "," +
                   F(h) + "," + F(i) + "," + F(j) + "," + F(k) + ")");
    }
    // ric's 8-argument import
    HRESULT Join(world::ulong a, world::ulong b, float c, float d, float e, float f, float g, float h) override {
        return put("Join8(" + U(a) + "," + U(b) + "," + F(c) + "," + F(d) + "," + F(e) + "," + F(f) + "," + F(g) + "," +
                   F(h) + ")");
    }
    HRESULT Join2(world::ulong a, world::ulong b, float c, float d, float e, float f, float g, float h, float i, float j,
                  float k) override {
        return put("Join2(" + U(a) + "," + U(b) + "," + F(c) + "," + F(d) + "," + F(e) + "," + F(f) + "," + F(g) + "," +
                   F(h) + "," + F(i) + "," + F(j) + "," + F(k) + ")");
    }
    HRESULT Break(world::ulong id) override { return put("Break(" + U(id) + ")"); }
    HRESULT ZeroAll(world::ulong id) override { return put("ZeroAll(" + U(id) + ")"); }
    HRESULT MoveTo(world::ulong id, float a, float b, float c, float d, float e, float* out) override {
        *out = outValue;
        return put("MoveTo(" + U(id) + "," + F(a) + "," + F(b) + "," + F(c) + "," + F(d) + "," + F(e) + ")");
    }
    HRESULT MoveToPath(world::ulong id, float a, float b, float* out) override {
        *out = outValue;
        return put("MoveToPath(" + U(id) + "," + F(a) + "," + F(b) + ")");
    }
    HRESULT AddToPath(world::ulong id, float x, float y, float z) override {
        return put("AddToPath(" + U(id) + "," + F(x) + "," + F(y) + "," + F(z) + ")");
    }
    HRESULT AddWayPoint(world::ulong id, float x, float y, float z) override {
        return put("AddWayPoint(" + U(id) + "," + F(x) + "," + F(y) + "," + F(z) + ")");
    }
    HRESULT RemoveWayPoint(world::ulong id, world::ulong n) override { return put("RemoveWayPoint(" + U(id) + "," + U(n) + ")"); }
    HRESULT FollowRoute(world::ulong id, float a, float b, float* out) override {
        *out = outValue;
        return put("FollowRoute(" + U(id) + "," + F(a) + "," + F(b) + ")");
    }
    HRESULT AddGravityEx(world::ulong id, world::ulong o, bool on) override {
        return put("AddGravityEx(" + U(id) + "," + U(o) + "," + B(on) + ")");
    }
    HRESULT JointSteer(world::ulong id, float v) override { return put("JointSteer(" + U(id) + "," + F(v) + ")"); }
    HRESULT JointSpeed(world::ulong id, float v) override { return put("JointSpeed(" + U(id) + "," + F(v) + ")"); }
    HRESULT IsAtGoal(world::ulong id, world::ulong* st) override {
        log.push_back("IsAtGoal(" + U(id) + ")");
        *st = goal[id];
        return 0;
    }
};

using Value = std::variant<int, double, bool, std::string>;

struct FakeParams : Params {
    std::vector<Value> v;
    std::map<int, int> types;
    std::map<int, double> outs;
    FakeParams(std::initializer_list<Value> l) : v(l) {}
    int count() const override { return (int)v.size(); }
    int typeAt(int i) const override {
        auto it = types.find(i);
        return it == types.end() ? 0 : it->second;
    }
    void setDoubleAt(int i, double d) override { outs[i] = d; }
};

struct FakeGfx : GraphicsObject {
    std::vector<std::string>& log;
    std::string name;
    FakeGfx(std::vector<std::string>& l, std::string n) : log(l), name(std::move(n)) {}
    void invalidate() override { log.push_back(name + ".invalidate"); }
    void setPosition(int x, int y) override {
        log.push_back(name + ".setPosition(" + std::to_string(x) + "," + std::to_string(y) + ")");
    }
};

struct FakeObj : SignalTarget {
    std::vector<std::string>& log;
    std::string name;
    FakeObj(std::vector<std::string>& l, std::string n) : log(l), name(std::move(n)) {}
    std::function<void(const std::string&)> hook;  // runs after the log line, if set
    void onSignal(const std::string& s) override {
        log.push_back(name + "^" + s);
        if (hook) hook(s);
    }
};

struct FakeHost : Host {
    std::vector<std::string> log;
    std::map<std::string, std::string> props{{"FILENAME", "test.sek"}, {"TYPE", "WORLD"}};
    std::map<std::string, FakeGfx*> gfx;
    std::map<std::string, FakeObj*> objs;
    FakeSekai* sekai = nullptr;
    int runnersAlive = 0;

    ISekai* newSekai() override {
        log.push_back("ISekai::ISekai");
        sekai = new FakeSekai(log);
        return sekai;
    }
    void objectCtor(CMC_World*, Container*, Element*, int type) override {
        log.push_back("CMC_Object(" + std::to_string(type) + ")");
    }
    void objectDtor(CMC_World*) override { log.push_back("~CMC_Object"); }
    void initializeBehaviours(CMC_World*, Container*, Element*) override { log.push_back("initializeBehaviours"); }
    std::string getPropertyValue(Element*, const std::string& name) override {
        log.push_back("getPropertyValue(" + name + ")");
        return props[name];
    }
    void messageBox(const std::string& text, const std::string& caption) override {
        log.push_back("MessageBoxA(" + text + "," + caption + ")");
    }
    GraphicsObject* getGraphicsObject(Container*, const std::string& name) override { return gfx[name]; }
    SignalTarget* getObject(Container*, const std::string& name) override { return objs[name]; }
    void runnerCtor() override {
        runnersAlive++;
        log.push_back("CMC_Runner");
    }
    void runnerPrepareBase() override { log.push_back("CMC_Runner::prepareMthHashSet"); }
    void runnerDtor() override {
        runnersAlive--;
        log.push_back("~CMC_Runner");
    }
    Result runnerBaseRun(int id, CMC_World*, Container*, Params&) override {
        log.push_back("CMC_Runner::run(" + std::to_string(id) + ")");
        return std::nullopt;
    }
    static const Value& at(Params& p, int i) { return static_cast<FakeParams&>(p).v.at(i); }
    int getParameterInteger(Params& p, int i) override {
        const Value& v = at(p, i);
        if (auto d = std::get_if<double>(&v)) return (int)*d;
        return std::get<int>(v);
    }
    double getParameterDouble(Params& p, int i) override {
        const Value& v = at(p, i);
        if (auto n = std::get_if<int>(&v)) return *n;
        return std::get<double>(v);
    }
    bool getParameterBool(Params& p, int i) override { return std::get<bool>(at(p, i)); }
    std::string getParameterString(Params& p, int i) override { return std::get<std::string>(at(p, i)); }
};

// a WORLD built the way BlooMoo builds it: create, then CWorld::resolve for TYPE=WORLD
struct Fixture {
    FakeHost host;
    CMC_World* w = nullptr;
    Fixture() {
        // riwc's build unless a test says otherwise (world.h Variant)
        variant() = nullptr;
        create(host, nullptr);
        w = getModuleInterface()->resolve(nullptr, nullptr);
        host.log.clear();
    }
    ~Fixture() {
        delete w;
        release();
    }
    FakeSekai& sk() { return *host.sekai; }
    Result call(const std::string& method, std::initializer_list<Value> args) {
        FakeParams p(args);
        WorldRunner* r = w->getRunner();
        return r->run(r->methodId(method), w, nullptr, p);
    }
    Result call(const std::string& method, FakeParams& p) {
        WorldRunner* r = w->getRunner();
        return r->run(r->methodId(method), w, nullptr, p);
    }
    std::vector<std::string> sekaiCalls() const {
        std::vector<std::string> out;
        for (const auto& s : host.log)
            if (s.find("CMC_Runner") == std::string::npos) out.push_back(s);
        return out;
    }
};

using Log = std::vector<std::string>;

}  // namespace
