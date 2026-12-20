// risp's plug rows (objects/dllmodule_risp.cpp): CDLLUnitInterface 0x10017260 of RiSP-piklib61/PIKLib61.dll, riu's
// holder with 6.1's log lines
#include <doctest.h>

#include "objects/dllmodule_risp.h"

using namespace bloomoo;

TEST_CASE("risp plug: CDLLUnitInterface 0x10017260: the unit, its name, 6.1's two log lines") {
    int unit = 3, created = 0;
    objects::DllLoader load = [&](const std::string& n, objects::DllExports& out) {
        if (n != "RUNIT.DLL") return false;
        out.create = [&]() { created++; };
        out.release = []() {};
        out.getInterface = [&]() -> void* { return &unit; };
        return true;
    };
    auto u = objects::makeDllUnitRisp("RUNIT.DLL", load, [](void*) { return std::string("UNIT"); });
    CHECK(created == 1);
    CHECK(u->getUnitInterface() == &unit);
    CHECK(u->unitName() == "UNIT");
    CHECK(objects::dllUnitLoadedLogRisp("RUNIT.DLL", "UNIT") == "Loading dll RUNIT.DLL => UNIT - successfull.\n");
    CHECK(objects::dllUnitFailedLogRisp("R2.DLL") == "Error while loading dll R2.DLL.\n");
    auto bad = objects::makeDllUnitRisp("R2.DLL", load);
    CHECK(created == 1);
}
