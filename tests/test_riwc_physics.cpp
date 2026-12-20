// riwc's physics stack end to end: World.dll's CMC_World (src/world) on the real Sekai.dll wrapper (src/sekai), its
// ode and OPCODE (src/ode, src/opcode) and xp msvcrt's crt (src/crt), wired as the dlls link (sekai/dll.cpp,
// world/sekai_link.cpp). a host stub stands for BlooMooDLL; the WORLD is built through create and CWorld::resolve as
// the scene does, its methods run through World's runner, and Sekai's clock is a fixed one. RiWC-Patched is read only
#include <doctest.h>

#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <variant>
#include <vector>

#include "sekai/dll.h"
#include "sekai/host.h"
#include "sekai/internal.h"
#include "sekai/sekai.h"
#include "world/cworld.h"
#include "world/sekai_link.h"
#include "world/world.h"

using namespace bloomoo::riwc;
using world::HRESULT;
using world::IVectorUL;

namespace {

std::string riwcDir() { return BLOOMOO_RIWC_DIR; }

struct SekFile {
    const char* path;
    long size;
    int entities, trimeshes, meshes, nodes, edges;
};
const SekFile kFiles[] = {
#include "riwc_sek_files.inc"
};

// QueryPerformanceCounter at 1 MHz, moved by the test only
struct FixedClock : sekai::Clock {
    int64_t now = 5000000;
    bool queryPerformanceFrequency(int64_t* f) override {
        *f = 1000000;
        return true;
    }
    void queryPerformanceCounter(int64_t* c) override { *c = now; }
    uint32_t timeGetTime() override { return (uint32_t)(now / 1000); }
};

// World's ISekai imports, recorded on their way into the linked Sekai: Create's and Load's hresults, which World drops
struct Probe : world::ISekai {
    world::ISekai* in;
    std::vector<HRESULT>& results;
    Probe(world::ISekai* s, std::vector<HRESULT>& r) : in(s), results(r) {}
    ~Probe() override { delete in; }
    HRESULT Create(const char* file) override {
        const HRESULT r = in->Create(file);
        results.push_back(r);
        return r;
    }
    HRESULT Load(const char* file) override {
        const HRESULT r = in->Load(file);
        results.push_back(r);
        return r;
    }
    HRESULT Start() override { return in->Start(); }
    HRESULT Stop() override { return in->Stop(); }
    HRESULT MoveObjects(float* dt) override { return in->MoveObjects(dt); }
    HRESULT UseFF(bool on) override { return in->UseFF(on); }
    HRESULT SetGravity(float x, float y, float z) override { return in->SetGravity(x, y, z); }
    HRESULT AddObject(world::ulong id, int flags) override { return in->AddObject(id, flags); }
    HRESULT AddBody(world::ulong id, float a, float b, float c, float d, float e, float f, int g, int h, float i, float j,
                    float k) override {
        return in->AddBody(id, a, b, c, d, e, f, g, h, i, j, k);
    }
    HRESULT RemoveObject(world::ulong id) override { return in->RemoveObject(id); }
    HRESULT SetPosition(world::ulong id, float x, float y, float z) override { return in->SetPosition(id, x, y, z); }
    HRESULT GetPosition(world::ulong id, float* x, float* y, float* z) override { return in->GetPosition(id, x, y, z); }
    HRESULT SetRadius(world::ulong id, float a, float b, float c) override { return in->SetRadius(id, a, b, c); }
    HRESULT SetMass(world::ulong id, float m) override { return in->SetMass(id, m); }
    HRESULT SetRigid(world::ulong id, float r) override { return in->SetRigid(id, r); }
    HRESULT SetMaxSpeed(world::ulong id, float v) override { return in->SetMaxSpeed(id, v); }
    HRESULT SetForce(world::ulong id, float x, float y, float z) override { return in->SetForce(id, x, y, z); }
    HRESULT GetAngle(world::ulong id, float* a) override { return in->GetAngle(id, a); }
    HRESULT SetAngle(world::ulong id, float a) override { return in->SetAngle(id, a); }
    HRESULT Rotate(world::ulong id, int axis, float a) override { return in->Rotate(id, axis, a); }
    HRESULT SetSpeed(world::ulong id, float v) override { return in->SetSpeed(id, v); }
    HRESULT GetSpeed(world::ulong id, float* v) override { return in->GetSpeed(id, v); }
    HRESULT GetCollision(world::ulong id, bool* hit) override { return in->GetCollision(id, hit); }
    HRESULT GetCollision(world::ulong id, world::ulong other, bool* hit) override { return in->GetCollision(id, other, hit); }
    HRESULT GetAllCollisions(world::ulong id, IVectorUL** out) override { return in->GetAllCollisions(id, out); }
    HRESULT SetDispersion(world::ulong id, float d) override { return in->SetDispersion(id, d); }
    HRESULT EnableMesh(world::ulong id, bool on) override { return in->EnableMesh(id, on); }
    HRESULT CollideMesh(world::ulong id, bool on) override { return in->CollideMesh(id, on); }
    HRESULT IsMeshEnabled(world::ulong id, bool* on) override { return in->IsMeshEnabled(id, on); }
    HRESULT IsMeshColliding(world::ulong id, bool* on) override { return in->IsMeshColliding(id, on); }
    HRESULT SetVelocity(world::ulong id, float x, float y, float z, bool flag) override {
        return in->SetVelocity(id, x, y, z, flag);
    }
    HRESULT Follow(world::ulong id, float x, float y, float a, float b, float c, float d, float* out) override {
        return in->Follow(id, x, y, a, b, c, d, out);
    }
    HRESULT SetLimit(world::ulong id, float x1, float y1, float z1, float x2, float y2, float z2) override {
        return in->SetLimit(id, x1, y1, z1, x2, y2, z2);
    }
    HRESULT SetCollisionType(world::ulong id, world::ulong type) override { return in->SetCollisionType(id, type); }
    HRESULT AddMeshWayPoint(world::ulong id, float x, float y, float z) override { return in->AddMeshWayPoint(id, x, y, z); }
    HRESULT AddMeshWayPoint(world::ulong id) override { return in->AddMeshWayPoint(id); }
    HRESULT FollowPath(world::ulong id, float a, float b, float c, float* out) override {
        return in->FollowPath(id, a, b, c, out);
    }
    HRESULT GotoPath(world::ulong id, float a, float* out) override { return in->GotoPath(id, a, out); }
    HRESULT FindPath(world::ulong id, world::ulong target, float x, float y, float z, bool flag) override {
        return in->FindPath(id, target, x, y, z, flag);
    }
    HRESULT SetAlwaysActive(world::ulong id, bool on) override { return in->SetAlwaysActive(id, on); }
    HRESULT SetActive(world::ulong id, bool a, bool b) override { return in->SetActive(id, a, b); }
    HRESULT SetActivePath(world::ulong id, world::ulong path, bool on) override { return in->SetActivePath(id, path, on); }
    HRESULT GetMoveDistance(world::ulong id, float* d) override { return in->GetMoveDistance(id, d); }
    HRESULT GetMoveVector(world::ulong id, float* x, float* y, float* z) override { return in->GetMoveVector(id, x, y, z); }
    HRESULT SetBodyProperties(world::ulong id, float a, float b, float c, float d) override {
        return in->SetBodyProperties(id, a, b, c, d);
    }
    HRESULT SetBodyDynamics(world::ulong id, float a, float b, float c, float d, float e) override {
        return in->SetBodyDynamics(id, a, b, c, d, e);
    }
    HRESULT AddForce(world::ulong id, float x, float y, float z) override { return in->AddForce(id, x, y, z); }
    HRESULT AddForceAt(world::ulong id, float fx, float fy, float fz, float px, float py, float pz) override {
        return in->AddForceAt(id, fx, fy, fz, px, py, pz);
    }
    HRESULT GetRotationX(world::ulong id, float* r) override { return in->GetRotationX(id, r); }
    HRESULT GetRotationY(world::ulong id, float* r) override { return in->GetRotationY(id, r); }
    HRESULT GetRotationZ(world::ulong id, float* r) override { return in->GetRotationZ(id, r); }
    HRESULT SetGravityCenter(world::ulong id, bool on) override { return in->SetGravityCenter(id, on); }
    HRESULT SetG(world::ulong id, double g) override { return in->SetG(id, g); }
    HRESULT Join(world::ulong a, world::ulong b, float c, float d, float e, float f, float g, float h, float i, float j,
                    float k) override {
        return in->Join(a, b, c, d, e, f, g, h, i, j, k);
    }
    HRESULT Join2(world::ulong a, world::ulong b, float c, float d, float e, float f, float g, float h, float i, float j,
                    float k) override {
        return in->Join2(a, b, c, d, e, f, g, h, i, j, k);
    }
    HRESULT Break(world::ulong id) override { return in->Break(id); }
    HRESULT ZeroAll(world::ulong id) override { return in->ZeroAll(id); }
    HRESULT MoveTo(world::ulong id, float a, float b, float c, float d, float e, float* out) override {
        return in->MoveTo(id, a, b, c, d, e, out);
    }
    HRESULT MoveToPath(world::ulong id, float a, float b, float* out) override { return in->MoveToPath(id, a, b, out); }
    HRESULT AddToPath(world::ulong id, float x, float y, float z) override { return in->AddToPath(id, x, y, z); }
    HRESULT AddWayPoint(world::ulong id, float x, float y, float z) override { return in->AddWayPoint(id, x, y, z); }
    HRESULT RemoveWayPoint(world::ulong id, world::ulong n) override { return in->RemoveWayPoint(id, n); }
    HRESULT FollowRoute(world::ulong id, float a, float b, float* out) override { return in->FollowRoute(id, a, b, out); }
    HRESULT AddGravityEx(world::ulong id, world::ulong other, bool on) override { return in->AddGravityEx(id, other, on); }
    HRESULT JointSteer(world::ulong id, float v) override { return in->JointSteer(id, v); }
    HRESULT JointSpeed(world::ulong id, float v) override { return in->JointSpeed(id, v); }
    HRESULT IsAtGoal(world::ulong id, world::ulong* state) override { return in->IsAtGoal(id, state); }
};

using Value = std::variant<int, double, bool, std::string>;

struct Args : world::Params {
    std::vector<Value> v;
    Args(std::initializer_list<Value> l) : v(l) {}
    int count() const override { return (int)v.size(); }
    int typeAt(int) const override { return 0; }
    void setDoubleAt(int, double) override {}
};

struct Gfx : world::GraphicsObject {
    std::vector<std::string>& log;
    std::string name;
    Gfx(std::vector<std::string>& l, std::string n) : log(l), name(std::move(n)) {}
    void invalidate() override {}
    void setPosition(int x, int y) override {
        log.push_back(name + ".setPosition(" + std::to_string(x) + "," + std::to_string(y) + ")");
    }
};

struct Obj : world::SignalTarget {
    std::vector<std::string>& log;
    std::string name;
    Obj(std::vector<std::string>& l, std::string n) : log(l), name(std::move(n)) {}
    void onSignal(const std::string& s) override { log.push_back(name + ":" + s); }
};

// BlooMooDLL as World reaches it: no game, only what the calls need
struct Host : world::Host {
    std::string filename;
    std::vector<HRESULT> results;
    std::vector<std::string> log;
    std::map<std::string, std::unique_ptr<Gfx>> gfx;
    std::map<std::string, std::unique_ptr<Obj>> objs;

    world::ISekai* newSekai() override { return new Probe(world::newLinkedSekai(), results); }
    void objectCtor(world::CMC_World*, world::Container*, world::Element*, int) override {}
    void objectDtor(world::CMC_World*) override {}
    void initializeBehaviours(world::CMC_World*, world::Container*, world::Element*) override {}
    std::string getPropertyValue(world::Element*, const std::string& name) override {
        return name == "FILENAME" ? filename : name == "TYPE" ? "WORLD" : "";
    }
    void messageBox(const std::string& text, const std::string& caption) override {
        log.push_back("MessageBoxA(" + text + "," + caption + ")");
    }
    world::GraphicsObject* getGraphicsObject(world::Container*, const std::string& name) override {
        auto& g = gfx[name];
        if (!g) g = std::make_unique<Gfx>(log, name);
        return g.get();
    }
    world::SignalTarget* getObject(world::Container*, const std::string& name) override {
        auto& o = objs[name];
        if (!o) o = std::make_unique<Obj>(log, name);
        return o.get();
    }
    void runnerCtor() override {}
    void runnerPrepareBase() override {}
    void runnerDtor() override {}
    world::Result runnerBaseRun(int, world::CMC_World*, world::Container*, world::Params&) override {
        return std::nullopt;
    }
    static const Value& at(world::Params& p, int i) { return static_cast<Args&>(p).v.at(i); }
    int getParameterInteger(world::Params& p, int i) override {
        const Value& v = at(p, i);
        if (auto d = std::get_if<double>(&v)) return (int)*d;
        if (auto b = std::get_if<bool>(&v)) return *b;
        return std::get<int>(v);
    }
    double getParameterDouble(world::Params& p, int i) override {
        const Value& v = at(p, i);
        if (auto n = std::get_if<int>(&v)) return *n;
        return std::get<double>(v);
    }
    bool getParameterBool(world::Params& p, int i) override { return std::get<bool>(at(p, i)); }
    std::string getParameterString(world::Params& p, int i) override { return std::get<std::string>(at(p, i)); }
};

// a WORLD as the scene builds it: World.dll loaded (Sekai.dll first), create, then CWorld::resolve for TYPE=WORLD
struct Scene {
    Host host;
    FixedClock clock;
    world::CMC_World* w = nullptr;
    explicit Scene(const std::string& file) {
        world::loadWorldDll();
        sekai::timeSource() = &clock;
        // a riwc engine made earlier in the same process (registerWorldDll) leaves its packed-file opener
        sekai::openFile() = sekai::openRb;
        host.filename = file;
        world::create(host, nullptr);
        w = world::getModuleInterface()->resolve(nullptr, nullptr);
    }
    ~Scene() {
        delete w;
        world::release();
        sekai::timeSource() = &sekai::systemClock();
    }
    world::Result call(const std::string& method, std::initializer_list<Value> args) {
        Args p(args);
        world::WorldRunner* r = w->getRunner();
        const int id = r->methodId(method);
        REQUIRE_MESSAGE(id > 0, method);
        return r->run(id, w, nullptr, p);
    }
};

// SAMOCHODZIK.cnv's BEH_WORLDINIT with its BEH_ADDDINO and BEH_ADDMOTO, the wheels' masses at "A" (0.1), the scene's
// numbers as the script passes them
void samochodzikInit(Scene& s) {
    s.call("SETBKGSIZE", {-400, 1200, -300, 900});
    auto dino = [&](int id, const char* name, int x, int y) {
        s.call("ADDBODY", {id, 0.5, 0.0, 0.0, 0.0, 0.0, 100.0, 1, 2, 30, 30, 30});
        s.call("SETLIMIT", {id, -400, -300, 0, 1200, 900, 500});
        s.call("LINK", {id, std::string(name)});
        s.call("SETPOSITION", {id, x, y, 250});
    };
    dino(520, "ANN_EO_TREX", 220, 820);
    dino(521, "ANN_EO_KURAPTOR", 1068, 600);
    dino(522, "ANN_EO_KRETOZAUR", 660, 230);
    dino(523, "ANN_EO_KOGUTODONT", 250, 250);
    s.call("ADDBODY", {501, 0.1, 0.0, 0.0, 0.0, 0.0, 170.0, 1, 0, 35, 22, 1});
    s.call("SETLIMIT", {501, -400, -300, 0, 1200, 900, 500});
    s.call("LINK", {501, std::string("ANN_H_SAMOCHODZIK")});
    s.call("SETPOSITION", {501, 50 - 300, 50 - 200, 6});
    const struct {
        int id;
        const char* name;
        int x, y;
    } wheels[] = {{502, "ANN_H_KOLOUR", 50 + 12, 50 + 15},
                  {503, "ANN_H_KOLOUL", 50 + 12, 50 - 15},
                  {504, "ANN_H_KOLODR", 50 - 12, 50 + 15},
                  {505, "ANN_H_KOLODL", 50 - 12, 50 - 15}};
    for (const auto& k : wheels) {
        s.call("ADDBODY", {k.id, 0.1, 0.2, 50.0, 0.0, 0.0, 170.0, 1, 2, 6, 6, 6});
        s.call("SETLIMIT", {k.id, -400, -300, 0, 1200, 900, 500});
        s.call("LINK", {k.id, std::string(k.name)});
        s.call("SETPOSITION", {k.id, k.x - 300, k.y - 200, 6});
    }
    s.call("JOIN", {502, 501, 50 + 12 - 300, 50 + 10 - 200, 0, 0, 0, 0, 0, 0, 0});
    s.call("JOIN", {503, 501, 50 + 12 - 300, 50 - 10 - 200, 0, 0, 0, 0, 0, 0, 0});
    s.call("JOIN", {504, 501, 50 - 12 - 300, 50 + 10 - 200, 0, 0, 0, 0, 0, 0, 0});
    s.call("JOIN", {505, 501, 50 - 12 - 300, 50 - 10 - 200, 0, 0, 0, 0, 0, 0, 0});
    s.call("SETREFOBJECT", {501});
    s.call("SETMOVEFLAGS", {true, true});
    s.call("SETGRAVITY", {0, 0, -200});
    s.call("SETACTIVE", {12, false});
    s.call("SETACTIVE", {2, false});
    s.call("SETGRAVITYCENTER", {501, true});
    s.call("SETG", {501, 6000000});
    for (int id = 502; id <= 505; id++) s.call("ADDGRAVITYEX", {id, 501, true});
}

const int kIds[] = {501, 502, 503, 504, 505, 520, 521, 522, 523};
// per body and tick: Sekai's float position, then ode's double position, velocity and rotation
const size_t kPerBody = 3 + 3 + 3 + 12;

// one run: the scene's init, START, then `ticks` MOVEOBJECTS 1/60 s apart, the wheels pushed along x for the first
// half (as BFITMP17, UP held, does with ADDFORCE). the state after each tick, and what World signalled and moved
struct Run {
    std::vector<uint64_t> state;  // the doubles' bits
    std::vector<std::string> log;
    std::vector<double> elapsed;
    bool finite = true;
    int objects = 0;
};

void put(Run& r, double v) {
    uint64_t b;
    std::memcpy(&b, &v, 8);
    r.state.push_back(b);
    if (!std::isfinite(v)) r.finite = false;
}

Run runSamochodzik(const std::string& file, int ticks) {
    Run out;
    Scene s(file);
    REQUIRE(s.host.results.size() == 1);
    CHECK(s.host.results[0] == 0);
    samochodzikInit(s);
    s.call("START", {});
    for (int t = 0; t < ticks; t++) {
        s.clock.now += 16667;
        const world::Result r = s.call("MOVEOBJECTS", {});
        REQUIRE(r.has_value());
        out.elapsed.push_back(r->d);
        if (t < ticks / 2) {
            for (int id = 502; id <= 505; id++) s.call("ADDFORCE", {id, 80.0, 0.0, 0});
        }
        for (int id : kIds) {
            sekai::Entity* e = sekai::lookup((uint32_t)id);
            REQUIRE(e != nullptr);
            const float* p = e->v20();
            for (int k = 0; k < 3; k++) put(out, (double)p[k]);
            REQUIRE(e->body != nullptr);
            const double* bp = sekai::linkedOde().fn_1000d040(e->body);
            const double* bv = sekai::linkedOde().fn_1000d0a0(e->body);
            const double* br = sekai::linkedOde().fn_1000d070(e->body);
            for (int k = 0; k < 3; k++) put(out, bp[k]);
            for (int k = 0; k < 3; k++) put(out, bv[k]);
            for (int k = 0; k < 12; k++) put(out, br[k]);
        }
        out.log.push_back("tick " + std::to_string(t));
        for (auto& l : s.host.log) out.log.push_back(l);
        s.host.log.clear();
    }
    out.objects = sekai::g().objects->count;
    return out;
}

int count(const std::vector<std::string>& log, const std::string& what) {
    int n = 0;
    for (const auto& l : log)
        if (l.find(what) != std::string::npos) n++;
    return n;
}

}  // namespace

TEST_CASE("riwc physics: every shipped .sek loads through World, Sekai, ode and OPCODE with result 0") {
    if (!std::filesystem::exists(riwcDir() + "/Dane")) {
        MESSAGE("RiWC-Patched not found, skipped");
        return;
    }
    int created = 0, loaded = 0;
    for (const SekFile& sf : kFiles) {
        const std::string path = riwcDir() + "/" + sf.path;
        Scene s(path);
        // CMC_World's ctor 0x10001000: ISekai::Create(FILENAME), its hresult dropped by World
        REQUIRE(s.host.results.size() == 1);
        CHECK_MESSAGE(s.host.results[0] == 0, sf.path);
        if (s.host.results[0] == 0) created++;
        // the file's objects are Sekai's objects now: the entities and one per trimesh
        CHECK_MESSAGE(sekai::g().objects->count == sf.entities + sf.trimeshes, sf.path);
        // LOAD(file) as ARCADE's WPATH^LOAD does, through the runner (0x1000e710, 0x10002cd0)
        s.call("LOAD", {path});
        REQUIRE(s.host.results.size() == 2);
        CHECK_MESSAGE(s.host.results[1] == 0, sf.path);
        if (s.host.results[1] == 0) loaded++;
        CHECK_MESSAGE(sekai::g().objects->count == sf.entities + sf.trimeshes, sf.path);
    }
    MESSAGE("created " << created << ", loaded " << loaded << " of " << std::size(kFiles));
    CHECK(std::size(kFiles) == 72);
    CHECK(created == (int)std::size(kFiles));
    CHECK(loaded == (int)std::size(kFiles));
}

TEST_CASE("riwc physics: ARCADE's TEMPLATE.SEK, which does not exist, fails in Sekai and World goes on (doc 8.2)") {
    Scene s("TEMPLATE.SEK");
    REQUIRE(s.host.results.size() == 1);
    CHECK((uint32_t)s.host.results[0] == 0x80004005u);
    // FINDPATH on an id nobody added: Sekai's lookup misses, nothing is signalled
    s.call("FINDPATH", {100, 1, 0.0, 0.0, 0.0});
    CHECK(s.host.log.empty());
}

TEST_CASE("riwc physics: SAMOCHODZIK's world on shipped terrains, finite, signalled and deterministic") {
    if (!std::filesystem::exists(riwcDir() + "/Dane")) {
        MESSAGE("RiWC-Patched not found, skipped");
        return;
    }
    for (const std::string f : {"SAMOCHODZIK/teren.sek", "SAMOCHODZIK/gora.sek", "SAMOCHODZIK/gora2.sek",
                                "NUREK/nurek.sek", "TUNEL/tunel.sek"}) {
        CAPTURE(f);
        const std::string path = riwcDir() + "/Dane/Game/Przygoda/" + f;
        const int ticks = 240;
        const Run a = runSamochodzik(path, ticks);
        const Run b = runSamochodzik(path, ticks);
        CHECK(a.finite);
        CHECK(a.objects >= 9);
        // the fixed clock's 1/60 s is MOVEOBJECTS's elapsed time
        CHECK(a.elapsed.front() == (double)(float)(16667 / 1000000.0));
        // World raised signals on the linked objects: speed changes and contacts
        const int started = count(a.log, "ONSIGNAL^ONSTARTED");
        const int any = count(a.log, "ONSIGNAL^ANY");
        const int nocoll = count(a.log, "ONSIGNAL^NOCOLL");
        const int moves = count(a.log, ".setPosition(");
        MESSAGE(f << ": ONSTARTED " << started << ", ANY " << any << ", NOCOLL " << nocoll << ", moves " << moves);
        CHECK(started > 0);
        CHECK(any + nocoll > 0);
        CHECK(moves > 0);
        // the bodies moved
        const size_t per = kPerBody * std::size(kIds);
        REQUIRE(a.state.size() == per * ticks);
        bool moved = false;
        for (size_t k = 0; k < per; k++)
            if (a.state[k] != a.state[a.state.size() - per + k]) moved = true;
        CHECK(moved);
        // two runs in one process, bit for bit
        CHECK(a.state == b.state);
        CHECK(a.log == b.log);
        CHECK(a.elapsed == b.elapsed);
    }
}
