// risp-btn3a: PIKLib61's CImageFile::Load, CImage::Load3 and the
// shared CSwitchButton, driven with risp's row (risp does not run yet)
#include <doctest.h>

#include "engine/engine.h"
#include "engine/game.h"
#include "formats/image.h"
#include "objects/switchbutton_ric_riu_risp.h"

#include <string>

using namespace bloomoo;

namespace {
struct RispRow {
    const engine::GameProfile* was;
    RispRow() { was = engine::swapGame(&engine::gameRisp); }
    ~RispRow() { engine::swapGame(was); }
};

// a 0x25 byte NVI header (w 2, h 1, depth 16, packed size 4, no alpha, at 0 / 0, compression 2) and 4 data bytes
std::string nvi() {
    std::string f(0x25, '\0');
    f[0] = 'N', f[1] = 'V', f[2] = 'I';
    f[4] = 2, f[6] = 1, f[8] = 16, f[9] = 4, f[0x15] = 2;
    f += std::string("\x11\x22\x33\x44", 4);
    return f;
}
}  // namespace

TEST_CASE("risp-btn3a: the fields, untouched in the other rows") {
    for (const engine::GameProfile* g : {&engine::gameRikn, &engine::gameRikwa, &engine::gameRiwc, &engine::gameRiu}) {
        CHECK(!g->imageFileRisp);
        CHECK(!g->nviNoLzw);
    }
    CHECK(engine::gameRisp.imageFileRisp);
    CHECK(engine::gameRisp.imageFileTgaBmp);
    CHECK(engine::gameRisp.nviNoLzw);
    // CTarga::Load(CFile*) 0x10057580 = riu 0x10097930
    CHECK(engine::gameRisp.targaLoad == engine::gameRiu.targaLoad);
    // CSwitchButton's copy ctor 0x10012b20 / operator= 0x10012c40: the rect by value, as riu's
    CHECK(!engine::gameRisp.switchButtonSharesRect);
}

TEST_CASE("risp-btn3a: CImage::Load3 0x10023f80 keeps an NVI's compression 2 blocks as read") {
    RispRow row;
    auto f = formats::loadCImage(nvi());
    REQUIRE(f);
    CHECK(f->compression == 2);
    CHECK(f->jpegSize == 4);
    REQUIRE(f->packed.data.size() >= 4);
    CHECK(f->packed.data[0] == 0x11);
    CHECK(f->packed.data[3] == 0x44);
}

TEST_CASE("risp-btn3a: CSwitchButton(CWindow*, CXRect, int, int) 0x10056c90 and its copy 0x10012b20") {
    RispRow row;
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::SwitchButtonRicRiuRisp a(&eng.input(), &eng.canvas(), {1, 2, 30, 40}, 7, 0);
    CHECK(a.getID() == 7);
    CHECK(a.priority == 0x66);
    CHECK(a.event == 0x43);
    // operator= 0x10012c40: the rect copied, the hotspot shared (the target's own stays listed)
    objects::SwitchButtonRicRiuRisp b(&eng.input(), &eng.canvas(), 2, 0);
    b = a;
    CHECK(b.hs == a.hs);
    b.setActiveRect({0, 0, 5, 5});
    CHECK(a.rect().x1 == 30);
    // both dtors delete the one hotspot; the second is the strict stop riu's test checks (off here)
}
