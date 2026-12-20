// risp-int2b: the rows risp-int left open: CMC_Expression::compare
// 0x100314d0, the unit's resolveObjects 0x1005def0 with what it makes, the scene's MULTIIMAGE
#include <doctest.h>

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/game_core_risp.h"
#include "engine/unit_risp.h"
#include "objects/button.h"
#include "objects/container.h"
#include "objects/switchbutton_ric_riu_risp.h"
#include "script/cnv.h"
#include "formats/compression.h"
#include "formats/image.h"
#include "objects/image.h"
#include "objects/image_save_risp.h"
#include "script/interp.h"
#include "script/interp_risp.h"

#include <memory>

using namespace bloomoo;
using namespace bloomoo::script;

namespace {
struct RispGame {
    const engine::GameProfile* was = engine::swapGame(&engine::rispRow());
    ~RispGame() { engine::swapGame(was); }
};

// a CMC_Expression in an argument: calculated when it is read
Value lazyOf(Value v) {
    Value x;
    auto lz = std::make_shared<LazyExpr>();
    lz->riu = [v] { return v; };
    x.lazy = lz;
    return x;
}
}

TEST_CASE("risp-int2b: CMC_Expression::compare 0x100314d0") {
    RispGame g;
    // the same type: the result's compare
    CHECK(expressionCompareRisp(lazyOf(Value::ofInt(3)), Value::ofInt(3)) == 0);
    CHECK(expressionCompareRisp(lazyOf(Value::ofInt(3)), Value::ofInt(5)) == -1);
    CHECK(expressionCompareRisp(lazyOf(Value::ofInt(7)), Value::ofInt(5)) == 1);
    // another type: converted to the result's (vt 0x58) first
    CHECK(expressionCompareRisp(lazyOf(Value::ofInt(5)), Value::ofStr("5")) == 0);
    CHECK(expressionCompareRisp(lazyOf(Value::ofStr("B")), Value::ofInt(1)) == 1);
    // an expression on the right: its convert 0x10031430 calculates it
    CHECK(expressionCompareRisp(lazyOf(Value::ofInt(4)), lazyOf(Value::ofInt(4))) == 0);
    CHECK(expressionCompareRisp(lazyOf(Value::ofInt(4)), lazyOf(Value::ofStr("9"))) == -1);
    // a result with no type (a calculate that made nothing): no convert, -1
    CHECK(expressionCompareRisp(lazyOf(Value{}), Value::ofInt(1)) == -1);
}

TEST_CASE("risp-int2b: CImage::Save 0x10023e10 / Save3 0x10024080, compression 1") {
    RispGame g;
    auto bmp = std::make_shared<formats::Bitmap>();
    bmp->w = 4;
    bmp->h = 2;
    bmp->px.assign(8, 0x1234);
    auto read32 = [](const std::string& s, size_t at) {
        return (uint32_t)(uint8_t)s[at] | (uint32_t)(uint8_t)s[at + 1] << 8 | (uint32_t)(uint8_t)s[at + 2] << 16 |
               (uint32_t)(uint8_t)s[at + 3] << 24;
    };
    std::vector<uint8_t> raw;
    for (int i = 0; i < 8; i++) raw.push_back(0x34), raw.push_back(0x12);
    const std::vector<uint8_t> coded = formats::rleCompressRisp(raw, 16);
    {
        objects::Image im(nullptr, nullptr);
        im.setBitmapRef(bmp, true);
        im.x = 5;
        im.y = 6;
        // compression 0: the header and the raw pixels, the image untouched
        std::string d = objects::imageSaveDataRisp(im, 0);
        REQUIRE(d.size() == 0x28 + 16);
        CHECK(d.substr(0, 4) == std::string("PIK\0", 4));
        CHECK(read32(d, 0x10) == 16);
        CHECK(read32(d, 0x20) == 5);
        CHECK(read32(d, 0x24) == 6);
        CHECK(im.bitmap()->px[0] == 0x1234);
        // compression 1: the header keeps the raw size, the coded bytes follow and are the image's pixels after
        d = objects::imageSaveDataRisp(im, 1);
        CHECK(read32(d, 0x10) == 16);
        CHECK(read32(d, 0x18) == 1);
        CHECK(d.size() == 0x28 + coded.size());
        CHECK(std::string(d.begin() + 0x28, d.end()) == std::string(coded.begin(), coded.end()));
        CHECK(im.bitmap()->px[0] == (uint16_t)(coded[0] | (coded.size() > 1 ? coded[1] << 8 : 0)));
        CHECK(bmp->px[0] == 0x1234);
    }
    {
        objects::Image im(nullptr, nullptr);
        auto b2 = std::make_shared<formats::Bitmap>(*bmp);
        b2->alpha.assign(8, 0xff);
        im.setBitmapRef(b2, true);
        // Save3 compression 1: both sizes in the block are the coded ones
        std::string d = objects::imageSave3DataRisp(im, 1);
        const std::vector<uint8_t> codedAlpha = formats::rleCompressRisp(std::vector<uint8_t>(8, 0xff), 8);
        CHECK(d.substr(0, 4) == std::string("NVI\0", 4));
        CHECK(read32(d, 9) == coded.size());
        CHECK(read32(d, 0xd) == codedAlpha.size());
        CHECK(d.size() == 0x25 + coded.size() + codedAlpha.size());
        CHECK(im.bitmap()->alpha[0] == codedAlpha[0]);
    }
}

namespace {
CnvElement element(const std::string& name, std::vector<CnvProperty> props) {
    CnvElement e;
    e.name = name;
    e.props = std::move(props);
    return e;
}
}

TEST_CASE("risp-int2b: CUnit6::resolveObjects 0x1005def0 on a unit cnv (_IMAGE, _ANIMO, SWITCHBUTTON, _BUTTON)") {
    RispGame g;
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container window(nullptr, "W", objects::TScene);
    window.setEngine(&eng);
    engine::UnitRisp& u = engine::unitRisp();
    u = engine::UnitRisp{};
    u.name = "UNIT";
    // a unit cnv's elements, as CMElementsLoader leaves them (upper cased)
    CnvElement bg = element("BG", {{"TYPE", "_IMAGE"}, {"TOCANVAS", "TRUE"}, {"PRIORITY", "5"}});
    CnvElement an = element("AN", {{"TYPE", "_ANIMO"}, {"TOCANVAS", "TRUE"}, {"ALWAYSONTOP", "TRUE"}, {"PLAY", "TRUE"}});
    CnvElement sw = element("SW", {{"TYPE", "SWITCHBUTTON"}, {"GOONA", "BG"}, {"GOONB", "AN"}, {"RECT", "1,2,30,40"},
                                   {"ENABLED", "TRUE"}, {"DRAGGING", "TRUE"}, {"PRIORITY", "9"}});
    CnvElement bt = element("BT", {{"TYPE", "_BUTTON"}, {"GOSTANDARD", "BG"}, {"GOONMOVE", "AN"}, {"KEY", "x"},
                                   {"RETURN", "ENTER,3"}, {"ENABLED", "TRUE"}});
    CnvElement mu = element("MUSIC", {{"TYPE", "MUSIC"}, {"FILENAME", "a.wav"}});
    CnvElement plain = element("PLAIN", {{"FILENAME", "x"}});
    // "type" is compared case sensitively: an IMAGE without the "_" is no unit type
    CnvElement im = element("IM", {{"TYPE", "IMAGE"}});
    std::vector<const CnvElement*> in{&bg, &an, &sw, &bt, &mu, &plain, &im};
    std::vector<const CnvElement*> left = engine::unitResolveObjectsRisp(eng, &window, u, in);
    // what no branch took is the answer, in order
    REQUIRE(left.size() == 3);
    CHECK(left[0] == &mu);
    CHECK(left[1] == &plain);
    CHECK(left[2] == &im);
    // the graphics and buttons are objects, the animo a playable, played at the initial update
    REQUIRE(u.objects.size() == 3);
    CHECK(u.objects[0].name == "BG");
    CHECK(engine::unitEntryKindRisp(u.objects[0].item) == "_IMAGE");
    CHECK(engine::unitEntryKindRisp(u.objects[1].item) == "SWITCHBUTTON");
    CHECK(engine::unitEntryKindRisp(u.objects[2].item) == "_BUTTON");
    REQUIRE(u.playables.size() == 1);
    CHECK(engine::unitEntryKindRisp(u.playables[0].item) == "_ANIMO");
    CHECK(u.toPlay.size() == 1);
    // putOnCanvas: PRIORITY, or 1000 with ALWAYSONTOP
    auto* bgD = dynamic_cast<gfx::Drawable*>(engine::unitEntryObjectRisp(u.objects[0].item));
    auto* anD = dynamic_cast<gfx::Drawable*>(engine::unitEntryObjectRisp(u.playables[0].item));
    REQUIRE(bgD);
    REQUIRE(anD);
    CHECK(eng.canvas().priority(bgD) == 5);
    CHECK(eng.canvas().priority(anD) == 1000);
    // the switch button: GOONA the object, GOONB the playable's animo; goona's graphic is the accent too
    objects::SwitchButtonRicRiuRisp* s = engine::unitEntrySwitchButtonRisp(u.objects[1].item);
    REQUIRE(s);
    CHECK(s->clickA == bgD);
    CHECK(s->clickB == anD);
    CHECK(s->current == bgD);
    CHECK(s->accentGfx == bgD);
    CHECK(s->priority == 9);
    CHECK(s->draggable);
    CHECK(s->enabled);
    CHECK(s->getID() == 0);
    // the button: the standard graphic an object (+0xa4 0), the move graphic the playable's (+0xac 1), the key and
    // ENTER 3's code (3 - 1) | 0x100
    auto* b = dynamic_cast<objects::Button*>(engine::unitEntryObjectRisp(u.objects[2].item));
    REQUIRE(b);
    CHECK(b->gfxStd == bgD);
    CHECK(!b->stdPlays);
    CHECK(b->gfxOnMove == anD);
    CHECK(b->movePlays);
    CHECK(b->hotKey == "X");
    CHECK(b->hotKeyEnds);
    CHECK(b->hotKeyRetCode == 0x102);
    CHECK(b->name() == "BT");
    // the unit's playlist sees them by name
    CHECK(engine::unitPlaylistSideRisp().getObject("bg") == u.objects[0].item);
    CHECK(engine::unitPlaylistSideRisp().getPlayable("AN") == u.playables[0].item);
    // removeObject: off the refresh screen and deleted
    engine::unitRemoveObjectRisp(u, "BT");
    CHECK(u.objects.size() == 2);
    u = engine::UnitRisp{};
    CHECK(eng.canvas().priority(bgD) != 5);
}

TEST_CASE("risp-int2b: MULTIIMAGE (CMC_Scene::resolveObjects 0x10039d60, CMC_Image(.., CXString, ..) 0x10032b30)") {
    RispGame g;
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container scene(nullptr, "S", objects::TScene);
    scene.setEngine(&eng);
    auto f = std::make_shared<CnvFile>();
    f->elements.push_back(std::make_unique<CnvElement>(
        element("MI", {{"TYPE", "MULTIIMAGE"}, {"NAMES", "A,B"}, {"PRELOAD", "FALSE"}, {"PRIORITY", "3"}})));
    // from up to to, to not included
    f->elements.push_back(std::make_unique<CnvElement>(
        element("R", {{"TYPE", "MULTIIMAGE"}, {"FROM", "2"}, {"TO", "4"}, {"PRELOAD", "FALSE"}})));
    // "names" wins over from / to
    f->elements.push_back(std::make_unique<CnvElement>(
        element("Q", {{"TYPE", "MULTIIMAGE"}, {"NAMES", "C"}, {"FROM", "0"}, {"TO", "5"}, {"PRELOAD", "FALSE"}})));
    std::vector<objects::Object*> made = eng.createObjects(&scene, f);
    REQUIRE(made.size() == 5);
    CHECK(made[0]->name() == "A");
    CHECK(made[1]->name() == "B");
    CHECK(made[2]->name() == "R2");
    CHECK(made[3]->name() == "R3");
    CHECK(made[4]->name() == "C");
    for (objects::Object* o : made) CHECK(o->type() == objects::TImage);
    // the made image's file name is its name + ".img", the element's other properties as they are
    REQUIRE(made[0]->def);
    CHECK(made[0]->def->get("FILENAME") == "A.img");
    CHECK(made[0]->def->getInt("PRIORITY") == 3);
    // no object is named after the MULTIIMAGE
    CHECK(scene.getLocal("MI") == nullptr);
}
