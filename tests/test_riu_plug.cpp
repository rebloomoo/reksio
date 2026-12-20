// riu's plug group, PIKLIB71's dll holders (objects/dllmodule_riu_risp.cpp): CMC_DLLExModuleInterface 0x10048300 and
// CDLLUnitInterface 0x100186f0 against RiU-piklib71/PIKLIB71.dll
#include <doctest.h>

#include "objects/dllmodule_riu_risp.h"

using namespace bloomoo;

TEST_CASE("riu plug: a DLLS module loads through its loader: create, then the interface (0x10048300, 0x1005e6f0)") {
    int created = 0, released = 0;
    int iface = 7;
    objects::DllLoader load = [&](const std::string& n, objects::DllExports& out) {
        if (n != "MATRIX.DLL") return false;
        out.create = [&]() { created++; };
        out.release = [&]() { released++; };
        out.getInterface = [&]() -> void* { return &iface; };
        return true;
    };
    {
        objects::DllExModuleRiu m("MATRIX.DLL", load);
        CHECK(m.loaded());
        CHECK(created == 1);
        CHECK(m.getModuleInterface() == &iface);
        // the memberwise copy shares the entries: both dtors release
        objects::DllExModuleRiu c(m);
        CHECK(c.getModuleInterface() == &iface);
    }
    CHECK(released == 2);
    // a name the loader does not answer: logged, nothing made (the interface unset outside strict mode reads null)
    objects::DllExModuleRiu bad("OTHER.DLL", load);
    CHECK_FALSE(bad.loaded());
    CHECK(created == 1);
}

TEST_CASE("riu plug: a unit dll: create, the unit and its name (0x100186f0, 0x10018930)") {
    int unit = 3;
    objects::DllLoader load = [&](const std::string&, objects::DllExports& out) {
        out.release = []() {};
        out.getInterface = [&]() -> void* { return &unit; };
        return true;
    };
    objects::DllUnitRiu u("RUNIT.DLL", load, [](void*) { return std::string("UNIT"); });
    CHECK(u.getUnitInterface() == &unit);
    CHECK(u.unitName() == "UNIT");
}
