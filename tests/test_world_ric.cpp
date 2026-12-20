// ric's World.dll build (world/runner_ric.cpp, world/world_ric.cpp) over riwc's test fakes, each next to riwc's
// behaviour so the split shows riwc's stays as it was
#include <doctest.h>

#include "world/coverage.h"
#include "world/world_ric.h"

#include <fstream>
#include <iterator>
#include <set>

#include "world_fakes_riwc_ric.h"

namespace {

// ric's runner build, riwc's again when a test ends
struct RicBuild {
    RicBuild() { variant() = &variantRic(); }
    ~RicBuild() { variant() = nullptr; }
};

// a runner of its own (the shared singleton keeps the table of the build that made it first)
struct OwnRunner {
    WorldRunner r;
    explicit OwnRunner(FakeHost& h) : r(h) { r.prepareMthHashSet(); }
    Result call(CMC_World* w, const std::string& m, FakeParams& p) { return r.run(r.methodId(m), w, nullptr, p); }
};

}  // namespace

TEST_CASE("ric plug world: 67 puts, no GETROTATIONX/Y, ADDGRAVITYEX, JOIN2, JOINTSTEER, JOINTSPEED") {
    RicBuild ric;
    FakeHost host;
    OwnRunner o(host);
    CHECK(o.r.methods().size() == 67);
    CHECK(o.r.methodId("SETPOSITION") == 0x18);
    CHECK(o.r.methodId("RESUMELINK") == 0x2b);
    CHECK(o.r.methodId("JOIN") == 0x34);
    CHECK(o.r.methodId("FOLLOWROUTE") == 0x49);
    for (const char* n : {"GETROTATIONX", "GETROTATIONY", "ADDGRAVITYEX", "JOIN2", "JOINTSTEER", "JOINTSPEED"})
        CHECK(o.r.methodId(n) == -1);
    CHECK(host.log == Log{"CMC_Runner", "CMC_Runner::prepareMthHashSet"});
}

TEST_CASE("ric plug world: ids past 0x49 go to CMC_Runner::run, 1..0x49 to riwc's handlers") {
    Fixture fx;
    RicBuild ric;
    OwnRunner o(fx.host);
    for (int id : {0, 0x3a, 0x4a, 0x50, 0x51, 0x54, 0x55}) {
        fx.host.log.clear();
        FakeParams p{1, 2, true};
        CHECK(!o.r.run(id, fx.w, nullptr, p));
        CHECK(fx.host.log == Log{"CMC_Runner::run(" + std::to_string(id) + ")"});
    }
    fx.host.log.clear();
    FakeParams p{7, 100.1, 250.7, 0.3};
    o.call(fx.w, "SETPOSITION", p);
    CHECK(fx.sekaiCalls() == Log{"SetPosition(7," + F((float)100.1 - 400.0f) + "," + F(300.0f - (float)250.7) + "," +
                                 F((float)0.3) + ")"});
}

TEST_CASE("ric plug world: SETACTIVE 0x1000dfb0 falls through to SetActive(id, 1, 1) after a 3-argument call") {
    Fixture fx;
    RicBuild ric;
    OwnRunner o(fx.host);
    FakeParams a{3}, b{3, false}, c{3, false, false}, d{3, 7, false};
    d.types[1] = 1;
    o.call(fx.w, "SETACTIVE", a);
    o.call(fx.w, "SETACTIVE", b);
    o.call(fx.w, "SETACTIVE", c);
    o.call(fx.w, "SETACTIVE", d);
    CHECK(fx.sekaiCalls() == Log{"SetActive(3,1,1)", "SetActive(3,0,1)", "SetActive(3,0,0)", "SetActive(3,1,1)",
                                 "SetActivePath(3,7,0)", "SetActive(3,1,1)"});
}

TEST_CASE("ric plug world: JOIN 0x1000e500, 6 or any other count, through the 8-argument Join") {
    Fixture fx;
    RicBuild ric;
    OwnRunner o(fx.host);
    const std::string lo = F((float)((double)-90.0f * (double)0.017453292f));
    const std::string hi = F((float)((double)90.0f * (double)0.017453292f));
    const std::string q = F((float)((double)-45.0f * (double)0.017453292f));
    const std::string Q = F((float)((double)45.0f * (double)0.017453292f));
    FakeParams six{1, 2, 410, 290, 3, 4}, eight{1, 2, 410, 290, 3, 4, -45, 45},
        eleven{1, 2, 410, 290, 3, 4, -45, 45, 0, 1, 0};
    o.call(fx.w, "JOIN", six);
    o.call(fx.w, "JOIN", eight);
    o.call(fx.w, "JOIN", eleven);
    CHECK(fx.sekaiCalls() == Log{
                                 "Join8(1,2,10,10,3,4," + lo + "," + hi + ")",
                                 "Join8(1,2,10,10,3,4," + q + "," + Q + ")",
                                 "Join8(1,2,10,10,3,4," + q + "," + Q + ")",
                             });
    // 7 parameters: parameter 7 is read whatever the count (the fake's vector throws past the end)
    FakeParams seven{1, 2, 410, 290, 3, 4, 5};
    CHECK_THROWS(o.call(fx.w, "JOIN", seven));
}

TEST_CASE("ric plug world: riwc's build unchanged with no variant") {
    Fixture fx;
    variant() = nullptr;
    OwnRunner o(fx.host);
    CHECK(o.r.methods().size() == 73);
    FakeParams c{3, false, false};
    o.call(fx.w, "SETACTIVE", c);
    FakeParams j{1, 2, 410, 290, 3, 4, 5};
    o.call(fx.w, "JOIN", j);  // riwc's odd count: no call
    CHECK(fx.sekaiCalls() == Log{"SetActive(3,0,0)"});
}

TEST_CASE("ric plug world: the ric coverage table, one row per RiC World.dll function") {
    size_t n = 0;
    const CoverageRow* rows = coverageRowsRic(n);
    CHECK(n == 497);
    std::set<uint32_t> seen;
    int reached = 0;
    for (size_t i = 0; i < n; i++) {
        CHECK(seen.insert(rows[i].addr).second);
        if (rows[i].status == CoverageRow::Reached) reached++;
    }
    CHECK(reached == 99);
    // the ric functions that differ from riwc and are reached have their port in the _ric files
    std::string src;
    for (const char* f : {"/src/world/runner_ric.cpp", "/src/world/world_ric.cpp"}) {
        std::ifstream in(std::string(BLOOMOO_SOURCE_DIR) + f);
        src += std::string(std::istreambuf_iterator<char>(in), {});
    }
    int differs = 0;
    for (size_t i = 0; i < n; i++) {
        if (std::string(rows[i].name).find("(ric differs)") == std::string::npos) continue;
        if (rows[i].status != CoverageRow::Reached) continue;
        differs++;
        char a[16];
        std::snprintf(a, sizeof a, "0x%08x", rows[i].addr);
        CHECK_MESSAGE(src.find(a) != std::string::npos, a);
    }
    CHECK(differs == 5);
}

