// port wave port-rikn-2: the gap code no class can be named for (engine/dllgap.h) and the inline accessors
#include <doctest.h>

#include "engine/dllgap.h"
#include "gfx/canvas.h"

#include <vector>

using namespace bloomoo;
using engine::dllgap::GapObj;

TEST_CASE("port-rikn-2: the list helpers N 0x10029210 / 0x100292f0 call the slots as the dll does") {
    std::vector<int> calls;
    GapObj list;
    int found = -1;
    list.vt = [&](int slot, const std::vector<uintptr_t>&) -> uint32_t {
        calls.push_back(slot);
        return slot == 0x48 ? (uint32_t)found : 0;
    };
    GapObj self, g, refresh;
    g.vt = [&](int slot, const std::vector<uintptr_t>& a) -> uint32_t {
        calls.push_back(0x1000 + slot + (int)a.at(0));
        return 0;
    };
    self.ptr[0x14] = &list;
    self.ptr[0x10] = &refresh;
    engine::dllgap::listAddOnce(self, 0x14, &g);
    CHECK(calls == std::vector<int>{0x48, 0x2c});
    calls.clear();
    found = 3;
    engine::dllgap::listAddOnce(self, 0x14, &g);
    CHECK(calls == std::vector<int>{0x48});
    calls.clear();
    CHECK_FALSE(engine::dllgap::listRemoveNotFound(self, 0x14, &g));
    found = -1;
    calls.clear();
    CHECK(engine::dllgap::listRemoveNotFound(self, 0x14, &g));
    CHECK(calls == std::vector<int>{0x48, 0x40, 0x1001});
    CHECK(refresh.removed.size() == 1);
    engine::dllgap::listAddOnce(self, 0x14, nullptr);
}

TEST_CASE("port-rikn-2: the small gap bodies (record init, getters, bit 0, set3, the string entry, comInit)") {
    GapObj o;
    engine::dllgap::recordInit(o);
    CHECK(o.u32(0xc) == 0xffffffffu);
    CHECK(o.u8(0x18) == 0xff);
    o.dw[0x14] = 5;
    o.dw[4] = 6;
    o.by[8] = 7;
    o.dw[0x30] = 8;
    CHECK(engine::dllgap::get14(o) == 5);
    CHECK(engine::dllgap::get4(o) == 6);
    CHECK(engine::dllgap::getByte8(o) == 7);
    CHECK(engine::dllgap::get30(o) == 8);
    o.dw[0xc] = 0x10;
    CHECK_FALSE(engine::dllgap::bit0Of0c(o));
    engine::dllgap::setBit0Of0c(o);
    CHECK(o.u32(0xc) == 0x11);
    engine::dllgap::clearBit0Of0c(o);
    CHECK(o.u32(0xc) == 0x10);
    engine::dllgap::set3(o, 1, 2, 3);
    CHECK(o.u32(8) == 3);
    engine::dllgap::stringEntryInit(o, "x", 9);
    CHECK(o.text[0] == "x");
    CHECK(o.u32(0x14) == 1);
    CHECK(engine::dllgap::comInit(o, 1, 2, 3, 1) == 0);
    CHECK(engine::dllgap::comInit(o, 1, 2, 3, 0) == 0x80004001u);
    CHECK(o.u32(0x88) == 1);
    GapObj a;
    int hit = 0;
    a.vt = [&](int slot, const std::vector<uintptr_t>&) -> uint32_t { return hit = slot; };
    engine::dllgap::callWhenState4(a);
    CHECK(hit == 0);
    a.dw[0xc4] = 4;
    engine::dllgap::callWhenState4(a);
    CHECK(hit == 0x2c);
    GapObj s;
    s.ptr[0x10] = &a;
    CHECK(engine::dllgap::tail10vt4c(s) == 0x4c);
    CHECK(engine::dllgap::tail10vt40(s) == 0x40);
}

TEST_CASE("port-rikn-2: CValidationElement's accessors (gfx::Canvas::Item)") {
    gfx::Canvas::Item it{nullptr, 5};
    CHECK(it.getX10());
    CHECK_FALSE(it.getX11());
    it.setX11(true);
    CHECK(it.getX11());
    it.setPriority(9);
    CHECK(it.getPriority() == 9);
    it.setFlagsOf(3);
    CHECK(it.flagBit0());
    CHECK(it.getFlagsOf() == 3);
}
