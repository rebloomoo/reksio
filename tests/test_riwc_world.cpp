// riwc's World.dll port (src/world), driven through a fake ISekai and a fake BlooMoo host: the ISekai call
// sequences, the coordinate flips (x - 400, 300 - y, and the camera's offsets), the float roundings (every script number
// stored with fstp dword) and the link signals MOVEOBJECTS raises
#include <doctest.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <variant>
#include <vector>

#include "objects/behaviour.h"
#include "objects/x87_math.h"
#include "crt/msvcrt_xp.h"
#include "world/coverage.h"
#include "world/cworld.h"
#include "world/world.h"
#include "world_fakes_riwc_ric.h"

TEST_CASE("riwc world: method table, 73 puts, the first SETPOSITION wins") {
    FakeHost host;
    WorldRunner* r = WorldRunner::getOrCreate(host);
    CHECK(r->methods().size() == 73);
    CHECK(r->methodId("SETPOSITION") == 0x18);
    CHECK(r->methodId("RESUMELINK") == 0x2b);
    CHECK(r->methodId("GETROTATIONX") == 0x54);
    CHECK(r->methodId("JOINTSPEED") == 0x53);
    std::set<std::string> names;
    for (const auto& m : r->methods()) names.insert(m.first);
    CHECK(names.size() == 72);
    CHECK(host.log == Log{"CMC_Runner", "CMC_Runner::prepareMthHashSet"});
    WorldRunner::destroyInstance();
    CHECK(host.runnersAlive == 0);
}

TEST_CASE("riwc world: ids with no handler go to CMC_Runner::run") {
    Fixture fx;
    FakeParams p{};
    WorldRunner* r = fx.w->getRunner();
    for (int id : {0, 0x3a, 0x3f, 0x4a, 0x4f, 0x56, -1}) {
        fx.host.log.clear();
        CHECK(!r->run(id, fx.w, nullptr, p));
        CHECK(fx.host.log == Log{"CMC_Runner::run(" + std::to_string(id) + ")"});
    }
    // case 0x40 has a handler though no name maps to it: it reads parameter 0 and does nothing
    fx.host.log.clear();
    FakeParams q{5};
    CHECK(!r->run(0x40, fx.w, nullptr, q));
    CHECK(fx.host.log.empty());
}

TEST_CASE("riwc world: construction and destruction") {
    FakeHost host;
    create(host, nullptr);
    CWorld* cw = getModuleInterface();
    REQUIRE(cw != nullptr);
    create(host, nullptr);
    CHECK(getModuleInterface() == cw);
    CHECK(cw->getImplementedTypes()->size() == 1);
    CHECK(cw->isSupported("WORLD"));
    CHECK(!cw->isSupported("world"));

    host.props["TYPE"] = "ANIMO";
    CHECK(cw->resolve(nullptr, nullptr) == nullptr);
    CHECK(host.log == Log{"getPropertyValue(TYPE)"});
    host.log.clear();
    host.props["TYPE"] = "WORLD";
    CMC_World* w = cw->resolve(nullptr, nullptr);
    REQUIRE(w != nullptr);
    CHECK(host.log == Log{"getPropertyValue(TYPE)", "CMC_Object(10003)", "getPropertyValue(FILENAME)", "ISekai::ISekai",
                          "Create(test.sek)", "initializeBehaviours"});
    CHECK(CMC_World::getBehavioursList() == std::vector<std::string>{"ONINIT", "ONDONE", "ONSIGNAL"});
    CHECK(!w->doneFirst());
    const Camera& c = w->camera();
    CHECK(c.offX == 400.0f);
    CHECK(c.offY == 300.0f);
    CHECK(c.maxX == 800.0f);
    CHECK(c.maxY == 600.0f);
    CHECK(c.flags == 0);
    CHECK(c.refId == 0);

    // every World's dtor drops the shared runner first
    w->getRunner();
    host.log.clear();
    CMC_World::deletingDtor(w, 1);
    CHECK(host.log == Log{"~CMC_Runner", "~ISekai", "~CMC_Object"});
    CHECK(WorldRunner::instance() == nullptr);
    release();
    CHECK(getModuleInterface() == nullptr);
}

TEST_CASE("riwc world: CWorld::serialize builds the archive World with a message box and no ISekai") {
    FakeHost host;
    create(host, nullptr);
    CHECK(getModuleInterface()->serialize(1, nullptr) == nullptr);
    CMC_World* w = getModuleInterface()->serialize(0x2713, nullptr);
    REQUIRE(w != nullptr);
    CHECK(host.log == Log{"CMC_Object(10003)", "MessageBoxA(CMC_World::CMC_World( CMS_Scene ),Test)"});
    CHECK(w->sekai() == nullptr);
    delete w;
    release();
}

TEST_CASE("riwc world: dll entry and _CRT_INIT") {
    // the attaches of a World.dll an earlier test of this process loaded (loadWorldDll, a riwc engine) are
    // detached first and attached again after
    int held = 0;
    while (dllEntry(0) == 1) held++;
    CHECK(dllEntry(0) == 0);  // detach before attach: _CRT_INIT(0) with no attach fails
    CHECK(dllEntry(1) == 1);
    CHECK(dllEntry(2) == 1);
    CHECK(dllEntry(3) == 1);
    CHECK(dllEntry(0) == 1);
    for (; held > 0; held--) dllEntry(1);
}

TEST_CASE("riwc world: SETPOSITION flips into sekai space, each number rounded to float once") {
    Fixture fx;
    fx.call("SETPOSITION", {7, 100.1, 250.7, 0.3});
    CHECK(fx.sekaiCalls() == Log{"SetPosition(7," + F((float)100.1 - 400.0f) + "," + F(300.0f - (float)250.7) + "," +
                                 F((float)0.3) + ")"});
    // the double rounds to float before the subtraction
    CHECK(F((float)100.1 - 400.0f) == "-299.899994");
    fx.host.log.clear();
    // rel = false given explicitly, then rel = true with the default camera: the same numbers
    fx.call("SETPOSITION", {7, 10, 20, 0, false});
    fx.call("SETPOSITION", {7, 10, 20, 0, true});
    CHECK(fx.sekaiCalls() == Log{"SetPosition(7,-390,280,0)", "SetPosition(7,-390,280,0)"});
}

TEST_CASE("riwc world: SETGRAVITY, SETVELOCITY, SETG, ADDBODY: no transform, floats rounded, SetG a double") {
    Fixture fx;
    fx.call("SETGRAVITY", {0.1, -9.81, 0});
    fx.call("SETVELOCITY", {3, 1.5, 2, 0.1});
    fx.call("SETG", {3, 0.1});
    fx.call("ADDBODY", {201, 1.1, 2, 3, 4, 5, 6, 7, 8, 0.1, 0.2, 0.3});
    CHECK(fx.sekaiCalls() == Log{
                                 "SetGravity(" + F(0.1f) + "," + F(-9.81f) + ",0)",
                                 "SetVelocity(3,1.5,2," + F(0.1f) + ",0)",
                                 "SetG(3,0.10000000000000001)",
                                 "AddBody(201," + F(1.1f) + ",2,3,4,5,6,7,8," + F(0.1f) + "," + F(0.2f) + "," + F(0.3f) + ")",
                             });
}

TEST_CASE("riwc world: SETLIMIT swaps the y bounds") {
    Fixture fx;
    fx.call("SETLIMIT", {5, 10, 20, 1, 700, 580, 2});
    CHECK(fx.sekaiCalls() == Log{"SetLimit(5,-390,-280,1,300,280,2)"});
}

TEST_CASE("riwc world: JOIN by parameter count") {
    Fixture fx;
    const std::string lo = F((float)((double)-90.0f * (double)0.017453292f));
    const std::string hi = F((float)((double)90.0f * (double)0.017453292f));
    fx.call("JOIN", {1, 2, 410, 290, 3, 4});
    fx.call("JOIN", {1, 2, 410, 290, 3, 4, -45, 45});
    fx.call("JOIN", {1, 2, 410, 290, 3, 4, -180, 180, 0, 1, 0});
    fx.call("JOIN", {1, 2, 410, 290, 3, 4, 5});
    const std::string q = F((float)((double)-45.0f * (double)0.017453292f));
    const std::string Q = F((float)((double)45.0f * (double)0.017453292f));
    const std::string h = F((float)((double)-180.0f * (double)0.017453292f));
    const std::string H = F((float)((double)180.0f * (double)0.017453292f));
    CHECK(fx.sekaiCalls() == Log{
                                 "Join(1,2,10,10,3,4," + lo + "," + hi + ",0,0,1)",
                                 "Join(1,2,10,10,3,4," + q + "," + Q + ",0,0,1)",
                                 "Join(1,2,10,10,3,4," + h + "," + H + ",0,1,0)",
                             });
    CHECK(H == "3.14159274");
}

TEST_CASE("riwc world: FINDPATH defaults to flag 1 and camera-relative") {
    Fixture fx;
    fx.call("FINDPATH", {101, 0, 410, 290, 0});
    fx.call("FINDPATH", {101, 0, 410, 290, 0, false});
    fx.call("FINDPATH", {101, 0, 410, 290, 0, true, false});
    CHECK(fx.sekaiCalls() == Log{"FindPath(101,0,10,10,0,1)", "FindPath(101,0,10,10,0,0)", "FindPath(101,0,10,10,0,1)"});
}

TEST_CASE("riwc world: GETPOSITIONX/Y/Z: screen space, _ftol toward zero, 0 on failure") {
    Fixture fx;
    fx.sk().pos[4] = {-400.7f, 300.9f, -2.9f, 0};
    CHECK(fx.call("GETPOSITIONX", {4})->i == 0);   // 400 + -400.7 = -0.7 -> 0
    CHECK(fx.call("GETPOSITIONY", {4})->i == 0);   // 300 - 300.9 -> 0
    CHECK(fx.call("GETPOSITIONZ", {4})->i == -2);
    fx.sk().pos[4] = {100.9f, -50.5f, 0, 0};
    CHECK(fx.call("GETPOSITIONX", {4})->i == 500);
    CHECK(fx.call("GETPOSITIONY", {4})->i == 350);
    CHECK(fx.call("GETPOSITIONX", {9})->i == 0);  // no such object
    CHECK(fx.call("GETPOSITIONX", {4})->kind == Variable::Integer);
}

TEST_CASE("riwc world: GETANGLE, GETROTATIONZ, GETSPEED, GETBKGPOS* results") {
    Fixture fx;
    fx.sk().angle = -3.99f;
    CHECK(fx.call("GETANGLE", {1})->i == -3);
    CHECK(fx.call("GETROTATIONZ", {1})->i == -3);
    fx.sk().angleHr = -5;
    CHECK(fx.call("GETANGLE", {1})->i == 0);
    CHECK(fx.call("GETROTATIONZ", {1})->i == 0);
    fx.sk().speed[1] = 0.1f;
    Result r = fx.call("GETSPEED", {1});
    CHECK(r->kind == Variable::Double);
    CHECK(r->d == (double)0.1f);
    CHECK(fx.call("GETBKGPOSX", {})->d == 0.0);
}

TEST_CASE("riwc world: SETACTIVE by count and parameter type") {
    Fixture fx;
    fx.call("SETACTIVE", {3});
    fx.call("SETACTIVE", {3, false});
    fx.call("SETACTIVE", {3, false, false});
    FakeParams p{3, 7, false};
    p.types[1] = 1;
    fx.call("SETACTIVE", p);
    CHECK(fx.sekaiCalls() == Log{"SetActive(3,1,1)", "SetActive(3,0,1)", "SetActive(3,0,0)", "SetActivePath(3,7,0)"});
}

TEST_CASE("riwc world: ADDFORCE with 4 or more parameters, GETMOVEDISTANCE's out parameters") {
    Fixture fx;
    fx.call("ADDFORCE", {2, 1, 2, 3});
    fx.call("ADDFORCE", {2, 1, 2, 3, 4, 5, 6});
    CHECK(fx.sekaiCalls() == Log{"AddForce(2,1,2,3)", "AddForceAt(2,1,2,3,4,5,6)"});
    fx.host.log.clear();
    fx.sk().moveDist = 2.5f;
    fx.sk().mvx = 0.1f;
    fx.sk().mvy = -1;
    fx.sk().mvz = 3;
    FakeParams p{101, 0.0, 0.0, 0.0};
    Result r = fx.call("GETMOVEDISTANCE", p);
    CHECK(r->d == 2.5);
    CHECK(p.outs == std::map<int, double>{{1, (double)0.1f}, {2, -1.0}, {3, 3.0}});
    CHECK(fx.sekaiCalls() == Log{"GetMoveVector(101)", "GetMoveDistance(101)"});
    fx.host.log.clear();
    fx.call("GETMOVEDISTANCE", {101});
    CHECK(fx.sekaiCalls() == Log{"GetMoveDistance(101)"});
}

TEST_CASE("riwc world: START, STOP, LOAD, SETGRAVITYCENTER, ADDGRAVITYEX, SETBODYDYNAMICS, FOLLOWPATH") {
    Fixture fx;
    fx.sk().outValue = 0.25f;
    fx.call("START", {});
    fx.call("STOP", {});
    fx.call("LOAD", {std::string("TEMPLATE.SEK")});
    fx.call("SETGRAVITYCENTER", {501});
    fx.call("SETGRAVITYCENTER", {501, false});
    fx.call("ADDGRAVITYEX", {501, 502, true});
    fx.call("SETBODYDYNAMICS", {1, 1, 0.1, 2, 2, 0});
    CHECK(fx.call("FOLLOWPATH", {101, 20, 0.5, 3})->d == 0.25);
    CHECK(fx.sekaiCalls() == Log{"Start()", "Stop()", "Load(TEMPLATE.SEK)", "SetGravityCenter(501,1)",
                                 "SetGravityCenter(501,0)", "AddGravityEx(501,502,1)",
                                 "SetBodyDynamics(1,1," + F(0.1f) + ",2,2,0)", "FollowPath(101,20,0.5,3)"});
}

TEST_CASE("riwc world: MOVEOBJECTS without links only steps") {
    Fixture fx;
    fx.sk().dt = 0.031f;
    Result r = fx.call("MOVEOBJECTS", {});
    CHECK(r->kind == Variable::Double);
    CHECK(r->d == (double)0.031f);
    CHECK(fx.sekaiCalls() == Log{"MoveObjects()"});
}

TEST_CASE("riwc world: MOVEOBJECTS with Sekai's timer at 0 reads its dt slot unset (no strict stop, 0)") {
    // the dll hands back stack garbage there without crashing: no strict stop, strict or not the port's 0
    for (bool strict : {false, true}) {
        Fixture fx;
        fx.sk().dt = 0.031f;
        fx.sk().timerAtZero = true;
        const bool was = bloomoo::objects::strictMode();
        bloomoo::objects::strictMode() = strict;
        Result r = fx.call("MOVEOBJECTS", {});
        bloomoo::objects::strictMode() = was;
        CHECK(r->kind == Variable::Double);
        CHECK(r->d == 0.0);
    }
}

TEST_CASE("riwc world: LINK, the gfx follows its sekai object, flipped") {
    Fixture fx;
    Log& log = fx.host.log;
    FakeGfx g(log, "A");
    FakeObj o(log, "A");
    fx.host.gfx["A"] = &g;
    fx.host.objs["A"] = &o;
    fx.call("LINK", {11, std::string("A"), 1});
    REQUIRE(fx.w->linkCount() == 1);
    CHECK(fx.w->linkAt(0)->flags == 1);
    CHECK(fx.w->linkCapacity() == 10);
    fx.sk().pos[11] = {-100.6f, 50.4f, 0, 0};
    fx.sk().pos[0] = {0, 0, 0, 0};
    log.clear();
    fx.call("MOVEOBJECTS", {});
    // 400 + -100.6 = 299.4 -> 299, 300 - 50.4 = 249.6 -> 249
    CHECK(fx.sekaiCalls() == Log{"MoveObjects()", "GetPosition(0)", "GetPosition(11)", "A.invalidate",
                                 "A.setPosition(299,249)", "A.invalidate"});
}

TEST_CASE("riwc world: MOVEOBJECTS signals, in record order") {
    Fixture fx;
    Log& log = fx.host.log;
    FakeGfx g(log, "G");
    FakeObj o(log, "O");
    fx.host.gfx["O"] = &g;
    fx.host.objs["O"] = &o;
    fx.call("LINK", {5, std::string("O"), 2});
    fx.sk().pos[5] = {0, 0, 0, 0};

    auto signals = [&] {
        log.clear();
        fx.call("MOVEOBJECTS", {});
        Log out;
        for (const auto& s : log)
            if (s.rfind("O^", 0) == 0) out.push_back(s.substr(2));
        return out;
    };
    // no goal, no collision, speed from 0 to 1.5: ONSTARTED
    fx.sk().speed[5] = 1.5f;
    CHECK(signals() == Log{"ONSIGNAL^NOCOLL", "ONSIGNAL^ONSTARTED"});
    CHECK(fx.w->linkAt(0)->lastSpeed == 1.5f);
    // same speed: nothing from the speed step
    fx.sk().goal[5] = 1;
    CHECK(signals() == Log{"ONSIGNAL^ATGOAL", "ONSIGNAL^NOCOLL"});
    // stops: ONFINISHED; goal 2: NOPATH; hits 7 and 9, signalled last to first, then ANY
    fx.sk().goal[5] = 2;
    fx.sk().coll[5] = true;
    fx.sk().all[5] = {7, 9};
    fx.sk().speed[5] = -0.0f;
    CHECK(signals() == Log{"ONSIGNAL^NOPATH", "ONSIGNAL^9", "ONSIGNAL^7", "ONSIGNAL^ANY", "ONSIGNAL^ONFINISHED"});
    // moving again from a non zero speed to another: no signal; from 0 it would start
    fx.sk().goal[5] = 0;
    fx.sk().coll[5] = false;
    fx.sk().speed[5] = 2.0f;
    CHECK(signals() == Log{"ONSIGNAL^NOCOLL", "ONSIGNAL^ONSTARTED"});
    fx.sk().speed[5] = 3.0f;
    CHECK(signals() == Log{"ONSIGNAL^NOCOLL"});
    // a nan speed sends nothing and leaves lastSpeed
    fx.sk().speed[5] = std::nanf("");
    CHECK(signals() == Log{"ONSIGNAL^NOCOLL"});
    CHECK(fx.w->linkAt(0)->lastSpeed == 3.0f);
    // a failed GetCollision skips the speed step
    fx.sk().collHr[5] = -1;
    fx.sk().speed[5] = 0.0f;
    CHECK(signals().empty());
    CHECK(fx.w->linkAt(0)->lastSpeed == 3.0f);
    // a failed GetPosition skips the whole record
    fx.sk().collHr[5] = 0;
    fx.sk().pos[5].hr = -1;
    CHECK(signals().empty());
}

TEST_CASE("riwc world: a handler that steps the world again inside the collision loop") {
    // World 0x10001600 (riwc and ric World.dll alike): the collision count read once at 0x100018f6, the vector's array
    // pointer read again for each element at 0x10001910 / 0x10001914. the vector is the object's own (Sekai
    // 0x1000b360), so after a nested MOVEOBJECTS the rest of the outer loop reads this object's new collisions, not
    // the ones of the last object the nested step asked for (riwc TUNEL level 7: ANN_H_SOFA ONSIGNAL^113 at pass 846,
    // where a shared copy gave ^501, the gear's own list)
    Fixture fx;
    Log& log = fx.host.log;
    FakeGfx g(log, "G"), h(log, "H");
    FakeObj o(log, "O"), p(log, "P");
    fx.host.gfx["O"] = &g;
    fx.host.gfx["P"] = &h;
    fx.host.objs["O"] = &o;
    fx.host.objs["P"] = &p;
    fx.call("LINK", {5, std::string("O"), 2});
    fx.call("LINK", {6, std::string("P"), 2});
    fx.sk().pos[5] = {0, 0, 0, 0};
    fx.sk().pos[6] = {0, 0, 0, 0};
    fx.sk().coll[5] = true;
    fx.sk().coll[6] = true;
    fx.sk().all[5] = {7, 9};
    fx.sk().all[6] = {5};
    bool nested = false;
    o.hook = [&](const std::string& s) {
        if (nested || s != "ONSIGNAL^9") return;
        nested = true;
        fx.sk().all[5] = {3, 8, 4};
        fx.sk().all[6] = {5, 5};
        fx.call("MOVEOBJECTS", {});
    };
    log.clear();
    fx.call("MOVEOBJECTS", {});
    Log out;
    for (const auto& s : log)
        if (s.find("^ONSIGNAL") != std::string::npos) out.push_back(s);
    CHECK(out == Log{"O^ONSIGNAL^9",
                     // the nested step: both objects, the new lists
                     "O^ONSIGNAL^4", "O^ONSIGNAL^8", "O^ONSIGNAL^3", "O^ONSIGNAL^ANY", "P^ONSIGNAL^5", "P^ONSIGNAL^5",
                     "P^ONSIGNAL^ANY",
                     // the outer loop goes on with its count of 2: element 0 of object 5's own vector, now 3
                     "O^ONSIGNAL^3", "O^ONSIGNAL^ANY", "P^ONSIGNAL^5", "P^ONSIGNAL^5", "P^ONSIGNAL^ANY"});
}

TEST_CASE("riwc world: a GetSpeed that fails leaves the x slot to compare") {
    Fixture fx;
    Log& log = fx.host.log;
    FakeGfx g(log, "G");
    FakeObj o(log, "O");
    fx.host.gfx["O"] = &g;
    fx.host.objs["O"] = &o;
    fx.call("LINK", {5, std::string("O")});  // flags 3
    fx.sk().pos[5] = {10, 0, 0, 0};
    log.clear();
    fx.call("MOVEOBJECTS", {});
    // no speed: GetSpeed fails, v is the moved x, 400 + 10
    CHECK(fx.w->linkAt(0)->lastSpeed == 410.0f);
}

TEST_CASE("riwc world: UNLINK and REMOVEOBJECT drop the first record with the id, the array grows at 9 and 10") {
    Fixture fx;
    Log& log = fx.host.log;
    FakeGfx g(log, "G");
    fx.host.gfx["G"] = &g;
    for (int i = 0; i < 9; i++) fx.call("LINK", {i, std::string("G")});
    CHECK(fx.w->linkCapacity() == 10);
    fx.call("LINK", {9, std::string("G")});  // cap == count + 1: grows before the append
    CHECK(fx.w->linkCapacity() == 20);
    CHECK(fx.w->linkCount() == 10);
    fx.call("LINK", {3, std::string("G")});
    LinkRecord* second3 = fx.w->linkAt(10);
    fx.call("UNLINK", {3});
    CHECK(fx.w->linkCount() == 10);
    CHECK(fx.w->linkAt(3)->id == 4);
    CHECK(fx.w->linkAt(9) == second3);
    fx.call("UNLINK", {42});
    CHECK(fx.w->linkCount() == 10);
    log.clear();
    fx.call("REMOVEOBJECT", {3});
    CHECK(fx.w->linkCount() == 9);
    fx.call("REMOVEOBJECT", {77});
    CHECK(fx.sekaiCalls() == Log{"RemoveObject(3)", "RemoveObject(77)"});
}

TEST_CASE("riwc world: the camera follows the ref object and scrolls the background") {
    Fixture fx;
    Log& log = fx.host.log;
    FakeGfx g(log, "G");
    fx.host.gfx["G"] = &g;
    fx.call("LINK", {9, std::string("G"), 0});
    fx.call("SETREFOBJECT", {1});
    fx.call("SETMOVEFLAGS", {true, true});
    fx.call("SETBKGSIZE", {0, 1600, 0, 1200});
    CHECK(fx.w->camera().flags == 3);
    fx.sk().pos[9] = {0, 0, 0, 0};
    fx.sk().pos[1] = {100, -50, 0, 0};
    fx.call("MOVEOBJECTS", {});
    CHECK(fx.call("GETBKGPOSX", {})->d == 100.0);
    CHECK(fx.call("GETBKGPOSY", {})->d == 50.0);
    CHECK(fx.w->camera().offX == 300.0f);
    CHECK(fx.w->camera().offY == 250.0f);
    CHECK(fx.call("GETPOSITIONX", {1})->i == 400);  // the ref object sits at the anchor
    CHECK(fx.call("GETPOSITIONY", {1})->i == 300);
    // SETPOSITION rel and FINDPATH rel now use the offsets
    log.clear();
    fx.call("SETPOSITION", {2, 400, 300, 0, true});
    fx.call("FINDPATH", {2, 0, 400, 300, 0});
    CHECK(fx.sekaiCalls() == Log{"SetPosition(2,100,-50,0)", "FindPath(2,0,100,-50,0,1)"});

    // past the right edge: the background stops at maxX - 800 and the ref object moves on screen
    fx.sk().pos[1] = {2000, -50, 0, 0};
    fx.call("MOVEOBJECTS", {});
    CHECK(fx.call("GETBKGPOSX", {})->d == 800.0);
    CHECK(fx.w->camera().refX == 1600.0f);
    CHECK(fx.w->camera().offX == -400.0f);
    // left of the minimum: dx = minX - bx
    fx.sk().pos[1] = {-700, -50, 0, 0};
    fx.call("MOVEOBJECTS", {});
    CHECK(fx.call("GETBKGPOSX", {})->d == 0.0);
    CHECK(fx.w->camera().refX == -300.0f);  // anchorX - (minX - bx) = 400 - 700
    CHECK(fx.w->camera().offX == 400.0f);
    // flags 0: plain flip whatever the ref object does
    fx.call("SETMOVEFLAGS", {false, false});
    fx.call("MOVEOBJECTS", {});
    CHECK(fx.w->camera().offX == 400.0f);
    CHECK(fx.w->camera().offY == 300.0f);
    CHECK(fx.call("GETBKGPOSX", {})->d == 0.0);
}

TEST_CASE("riwc world: the camera's dy stays unrounded on the x87 stack") {
    Camera c;
    c.setFlags(2);
    c.setBkgSize(0, 800, 0.1f, 1200);
    // by = 300 - (300 - y) ... with y chosen so by < minY: dy = minY - by, kept in double; py = anchorY - dy rounds once
    c.update(0, 0.05f, 0);
    const float py = (float)(300.0 - 0.05f);
    const float by = (float)(py - 300.0);
    const double dy = (double)0.1f - (double)by;
    CHECK(c.bkgY == (float)((double)by + dy));
    CHECK(c.refY == (float)(300.0 - dy));
    CHECK(c.offY == (float)((double)0.05f + (double)c.refY));
}

TEST_CASE("riwc world: unreachable handlers keep their dll behaviour") {
    Fixture fx;
    Log& log = fx.host.log;
    FakeGfx g(log, "G");
    fx.host.gfx["G"] = &g;
    fx.call("LINK", {4, std::string("G")});
    fx.call("PAUSELINK", {4});
    CHECK(fx.w->linkAt(0)->paused == 1);
    fx.call("RESUMELINK", {4});
    CHECK(fx.w->linkAt(0)->paused == 0);
    fx.call("PAUSELINK", {4, 0});
    CHECK(fx.w->linkAt(0)->flags == 1);
    fx.call("RESUMELINK", {4, 0});
    CHECK(fx.w->linkAt(0)->flags == 3);
    log.clear();
    // ADDWAYPOINT with only the id reads GETPOSITIONZ, Y, X back as ints
    fx.sk().pos[4] = {10.7f, -20.2f, 3.9f, 0};
    fx.call("ADDWAYPOINT", {4});
    CHECK(fx.sekaiCalls() == Log{"GetPosition(4)", "GetPosition(4)", "GetPosition(4)", "AddWayPoint(4,10,-20,3)"});
    log.clear();
    fx.call("ADDOBJECT", {1, 410, 290, 1, 2, 3, 4, 5, 6, 7});
    fx.call("SETOBJECTPROPERTIES", {1, std::string("POSITION"), 410, 290, 1});
    fx.call("SETOBJECTPROPERTIES", {1, std::string("MASS"), 410, 290, 1});
    fx.call("SETPOSITIONCOORD", {4, 0, 500});
    fx.call("SETPOSITIONCOORD", {4, 1, 500});
    fx.call("SETPOSITIONCOORD", {4, 2, 500});
    fx.call("ENABLEMESH", {1});
    CHECK(fx.call("ISMESHENABLED", {1})->b == false);
    CHECK(fx.call("ISMESHCOLLIDING", {1})->b == true);
    CHECK(fx.call("GETCOLLISION", {1})->b == false);
    CHECK(fx.sekaiCalls() == Log{
                                 "AddObject(1,983040)", "SetPosition(1,10,10,1)", "SetRadius(1,2,3,4)", "SetMass(1,5)",
                                 "SetRigid(1,6)", "SetMaxSpeed(1,7)", "SetPosition(1,10,10,1)",
                                 "GetPosition(4)", "SetPosition(4,100,-20.2000008,3.9000001)",
                                 "GetPosition(4)", "SetPosition(4,10.6999998,-200,3.9000001)",
                                 "GetPosition(4)", "SetPosition(4,10.6999998,-20.2000008,3.9000001)",
                                 "EnableMesh(1,1)", "IsMeshEnabled(1)", "IsMeshColliding(1)", "GetCollision(1)",
                             });
}

TEST_CASE("riwc world: the coverage table, one row per World.dll function") {
    size_t n = 0;
    const CoverageRow* rows = coverageRows(n);
    REQUIRE(n == 515);
    int reached = 0, eh = 0, unreachable = 0, undetermined = 0;
    std::set<uint32_t> seen;
    for (size_t i = 0; i < n; i++) {
        seen.insert(rows[i].addr);
        switch (rows[i].status) {
        case CoverageRow::Reached: reached++; break;
        case CoverageRow::ReachedEhOnly: eh++; break;
        case CoverageRow::Unreachable: unreachable++; break;
        case CoverageRow::Undetermined: undetermined++; break;
        }
    }
    CHECK(seen.size() == 515);
    CHECK(reached == 111);
    CHECK(eh == 1);
    CHECK(unreachable == 403);
    CHECK(undetermined == 0);  // doc 8.4 settled [W-ser] and [W-und] as unreachable

    // every World-own function has its address in src/world; an unreachable one says so right there
    std::string src;
    for (const auto& e : std::filesystem::directory_iterator(std::string(BLOOMOO_SOURCE_DIR) + "/src/world")) {
        if (e.path().extension() != ".cpp") continue;
        std::ifstream f(e.path());
        std::stringstream ss;
        ss << f.rdbuf();
        src += ss.str();
    }
    int own = 0;
    for (size_t i = 0; i < n; i++) {
        const CoverageRow& r = rows[i];
        const std::string port = coveragePort(r);
        if (port != "world" && port != "crt") continue;
        own++;
        char a[16];
        std::snprintf(a, sizeof a, "0x%08x", r.addr);
        INFO(a << " " << r.name);
        REQUIRE(src.find(a) != std::string::npos);
        // some comment around one of the address's mentions says what riwc does with it
        auto marked = [&](const char* what) {
            for (size_t at = src.find(a); at != std::string::npos; at = src.find(a, at + 1)) {
                const size_t from = at < 300 ? 0 : at - 300;
                if (src.substr(from, 700).find(what) != std::string::npos) return true;
            }
            return false;
        };
        if (r.status == CoverageRow::Unreachable) CHECK(marked("unreachable in riwc"));
        if (r.status == CoverageRow::Undetermined) CHECK(marked("undetermined in riwc"));
    }
    CHECK(own == 180);
}

TEST_CASE("riwc crt: xp msvcrt _ftol truncates to 64 bits and keeps the low half") {
    namespace crt = bloomoo::riwc::crt;
    const double inf = INFINITY;
    // ordinary values: toward zero, -0.0 is 0
    CHECK(crt::ftol(2.9) == 2);
    CHECK(crt::ftol(-2.9) == -2);
    CHECK(crt::ftol(0.999999) == 0);
    CHECK(crt::ftol(-0.5) == 0);
    CHECK(crt::ftol(-0.0) == 0);
    CHECK(crt::ftol(2147483647.9) == 2147483647);
    CHECK(crt::ftol(-2147483648.9) == INT32_MIN);
    // above INT_MAX and below INT_MIN: the int64 wraps modulo 2^32
    CHECK(crt::ftol(2147483648.0) == INT32_MIN);
    CHECK(crt::ftol(4294967296.0 + 5.5) == 5);
    CHECK(crt::ftol(-2147483649.0) == INT32_MAX);
    CHECK(crt::ftol(-4294967296.0 - 7.2) == -7);
    CHECK(crt::ftol(1e18) == (int32_t)(uint32_t)(1000000000000000000ull & 0xffffffffu));
    // the int64 edge: -2^63 fits, 2^63 is the indefinite; both have a low half of 0
    CHECK(crt::ftol64(-9223372036854775808.0) == INT64_MIN);
    CHECK(crt::ftol64(9223372036854775808.0) == INT64_MIN);
    CHECK(crt::ftol64(9223372036854774784.0) == 9223372036854774784);
    CHECK(crt::ftol(9223372036854775808.0) == 0);
    CHECK(crt::ftol(1e30) == 0);
    CHECK(crt::ftol(-1e30) == 0);
    // nan and the infinities: the indefinite, 0 in eax
    CHECK(crt::ftol(std::nan("")) == 0);
    CHECK(crt::ftol(-std::nan("")) == 0);
    CHECK(crt::ftol(inf) == 0);
    CHECK(crt::ftol(-inf) == 0);
    // where msvcr80's _ftol2 (the engine's) answers otherwise
    CHECK(bloomoo::objects::x87::ftol(2147483648.0) == INT32_MIN);
    CHECK(bloomoo::objects::x87::ftol(4294967301.5) == INT32_MIN);
    CHECK(bloomoo::objects::x87::ftol(inf) == INT32_MIN);
    CHECK(bloomoo::objects::x87::ftol(std::nan("")) == INT32_MIN);
    CHECK(crt::ftol(4294967301.5) == 5);
    // World goes through it: GETPOSITIONZ of a far object wraps, an infinite one gives 0
    Fixture fx;
    fx.sk().pos[4] = {0, 0, 3e9f, 0};
    CHECK(fx.call("GETPOSITIONZ", {4})->i == (int32_t)(uint32_t)3000000000u);
    fx.sk().pos[4] = {0, 0, INFINITY, 0};
    CHECK(fx.call("GETPOSITIONZ", {4})->i == 0);
}
