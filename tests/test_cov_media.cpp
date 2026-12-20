// IMAGE / CANVAS_OBSERVER / SEQUENCE / SOUND / TIMER / EDITBOX runner methods against the dll
#include <doctest.h>

#include "audio/pcm.h"
#include "engine/engine.h"
#include "engine/game.h"
#include "objects/msvcr80_sincos.h"
#include "engine/paths.h"
#include "engine/scene.h"
#include "formats/font.h"
#include "formats/image.h"
#include "objects/animo.h"
#include "objects/behaviour.h"
#include "objects/canvasobserver.h"
#include "objects/collections.h"
#include "objects/container.h"
#include "objects/editbox.h"
#include "objects/image.h"
#include "objects/misc.h"
#include "objects/sequence.h"
#include "objects/sound.h"
#include "objects/timer.h"
#include "objects/variable.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/interp.h"

#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <csignal>
#include <filesystem>
#include <fstream>
#include <functional>

using namespace bloomoo;
using objects::Container;
using objects::EditBox;
using objects::EditBox6;
using script::Value;
using script::VType;

// ---- IMAGE -----------------------------------------------------------------------

namespace {
const char* kImgMapa11 = "$DANE\\GAME\\PRZYGODA\\KOLEJ\\IMGMAPA11.IMG";  // 20x15 at 0,0, no alpha
const char* kImgMapa12 = "$DANE\\GAME\\PRZYGODA\\KOLEJ\\IMGMAPA12.IMG";  // 20x15 at 0,0, no alpha
const char* kImgMapa21 = "$DANE\\GAME\\PRZYGODA\\KOLEJ\\IMGMAPA21.IMG";  // 20x15 at 0,0, alpha
const char* kImgKropa = "$DANE\\GAME\\PRZYGODA\\LOTBALONEM\\KROPA.IMG";  // 13x13 at 97,56, alpha

struct ImgEnv {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    explicit ImgEnv(std::vector<std::string> lines) {
#ifdef BLOOMOO_GAME_DIR
        platform::vfs().mount(BLOOMOO_GAME_DIR);
#endif
        scene.setEngine(&eng);
        ctx.cont = &scene;
        lines.insert(lines.begin(), {"OBJECT=LOG", "LOG:TYPE=STRING", "OBJECT=AR", "AR:TYPE=ARRAY"});
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
        eng.initObjects(eng.createObjects(&scene, f));
    }
    script::Value run(const std::string& s) { return script::runText(s, ctx); }
    objects::Image* img(const std::string& n) { return dynamic_cast<objects::Image*>(scene.getObject(n)); }
    std::string logged() { return run("LOG^GET()").s; }
    std::vector<script::Value>& array() { return dynamic_cast<objects::Array*>(scene.getObject("AR"))->items; }
};

std::vector<std::string> imgDef(const std::string& n, const std::string& file, bool toCanvas = false, int prio = 0,
                                std::vector<std::string> more = {}) {
    std::vector<std::string> v{"OBJECT=" + n,
                               n + ":TYPE=IMAGE",
                               n + ":FILENAME=" + file,
                               n + ":VISIBLE=TRUE",
                               n + ":TOCANVAS=" + std::string(toCanvas ? "TRUE" : "FALSE"),
                               n + ":PRIORITY=" + std::to_string(prio)};
    for (auto& s : more) v.push_back(n + ":" + s);
    return v;
}

std::vector<std::string> imgCat(std::vector<std::string> a, const std::vector<std::string>& b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}

std::shared_ptr<formats::Bitmap> imgBmp(const char* file) {
    auto d = platform::vfs().read(engine::resolveFile(file, ""));
    REQUIRE(d);
    auto img = formats::loadImg(*d);
    REQUIRE(img);
    return std::make_shared<formats::Bitmap>(img->bmp);
}

std::string imgStr(const char* s) { return "\"" + std::string(s) + "\""; }
}

#ifdef BLOOMOO_GAME_DIR

TEST_CASE("IMAGE: type 2008 and the signal list of getBehavioursList 0x100047c8") {
    ImgEnv e(imgDef("K", kImgKropa));
    auto* k = e.img("K");
    REQUIRE(k);
    CHECK(k->type() == 2008);
    CHECK(k->signalNames() == std::vector<std::string>{"ONINIT", "ONDONE", "ONSIGNAL", "ONCOLLISION",
                                                       "ONCOLLISIONFINISHED", "ONFOCUSON", "ONFOCUSOFF", "ONCLICK",
                                                       "ONRELEASE"});
}

TEST_CASE("IMAGE: properties of the constructor 0x10004c14 (PRIORITY, ASBUTTON, MONITORCOLLISION, PRELOAD)") {
    ImgEnv e(imgDef("K", kImgKropa, true, 7,
                    {"ASBUTTON=TRUE", "MONITORCOLLISIONALPHA=TRUE", "PRELOAD=TRUE"}));
    auto* k = e.img("K");
    CHECK(k->priority == 7);
    CHECK(e.eng.canvas().priority(k) == 7);
    CHECK(k->asButton);
    CHECK(k->monitorCollisionAlpha);
    CHECK(k->monitorCollisions);  // armed by load from the property
    CHECK(k->preload);
    CHECK(k->activeCursor);
    CHECK(k->fileX == 97);
    CHECK(k->fileY == 56);
}

TEST_CASE("IMAGE SHOW: Visible(true), null (show 0x10001136)") {
    ImgEnv e(imgDef("K", kImgKropa));
    e.run("K^HIDE()");
    CHECK(e.run("K^SHOW()").type == script::VType::None);
    CHECK(e.run("K^ISVISIBLE()").b);
}

TEST_CASE("IMAGE SETPOSITION: the point minus the anchor (setPosition 0x10007810, SetPosition 0x100076f8)") {
    ImgEnv e(imgDef("K", kImgKropa));
    CHECK(e.run("K^SETPOSITION(10,20)").type == script::VType::None);
    CHECK(e.run("K^GETPOSITIONX()").i == 10);
    CHECK(e.run("K^GETPOSITIONY()").i == 20);
    e.run("K^SETANCHOR(3,4)");
    e.run("K^SETPOSITION(10,20)");
    CHECK(e.run("K^GETPOSITIONX()").i == 7);
    CHECK(e.run("K^GETPOSITIONY()").i == 16);
}

TEST_CASE("IMAGE RESETPOSITION / SETRESETPOSITION: +0x58/+0x5c through SetPosition (0x1000694c 0x10004fbb)") {
    ImgEnv e(imgDef("K", kImgKropa));
    e.run("K^SETPOSITION(1,2)");
    CHECK(e.run("K^RESETPOSITION()").type == script::VType::None);
    CHECK(e.run("K^GETPOSITIONX()").i == 97);
    CHECK(e.run("K^GETPOSITIONY()").i == 56);
    CHECK(e.run("K^SETRESETPOSITION(30,40)").type == script::VType::None);
    CHECK(e.run("K^GETPOSITIONX()").i == 97);  // only stored
    e.run("K^RESETPOSITION()");
    CHECK(e.run("K^GETPOSITIONX()").i == 30);
    CHECK(e.run("K^GETPOSITIONY()").i == 40);
    e.run("K^SETANCHOR(5,5)");
    e.run("K^RESETPOSITION()");
    CHECK(e.run("K^GETPOSITIONX()").i == 25);
}

TEST_CASE("IMAGE MOVE: Move adds, the anchor does not enter (move 0x10001181, Move 0x1000555b)") {
    ImgEnv e(imgDef("K", kImgKropa));
    e.run("K^SETANCHOR(50,50)");
    CHECK(e.run("K^MOVE(3,-6)").type == script::VType::None);
    CHECK(e.run("K^GETPOSITIONX()").i == 100);
    CHECK(e.run("K^GETPOSITIONY()").i == 50);
}

TEST_CASE("IMAGE GETPOSITIONX: GetPosition().x (getPositionX 0x1000777a)") {
    ImgEnv e(imgDef("K", kImgKropa));
    CHECK(e.run("K^GETPOSITIONX()").type == script::VType::Int);
    CHECK(e.run("K^GETPOSITIONX()").i == 97);
}

TEST_CASE("IMAGE LOAD: a new CImage at its file position, the canvas priority kept (load 0x10001500 / 0x10003de6)") {
    ImgEnv e(imgCat(imgDef("K", kImgKropa, true, 4), imgDef("L", kImgMapa12, true, 4)));
    auto* k = e.img("K");
    e.run("K^SETPOSITION(1,1)");
    e.run("K^SETOPACITY(10)");
    e.run("K^FLIPH()");
    CHECK(e.run("K^LOAD(" + imgStr(kImgMapa11) + ")").type == script::VType::None);
    CHECK(e.run("K^GETWIDTH()").i == 20);
    CHECK(e.run("K^GETPOSITIONX()").i == 0);
    CHECK(e.run("K^GETOPACITY()").i == 255);
    CHECK_FALSE(k->cimage()->flippedH);
    CHECK(e.eng.canvas().priority(k->cimage()) == 4);
    // operator>> then put: it lands after the other image of the same priority
    CHECK(e.eng.canvas().items().back().d == k->cimage());
    // L of K's first file held K's CImage: it keeps it, on the screen as it was
    ImgEnv s(imgCat(imgDef("K", kImgKropa, true, 4), imgDef("L", kImgKropa, true, 4)));
    s.run("K^FLIPH()");
    s.run("K^LOAD(" + imgStr(kImgMapa11) + ")");
    CHECK(s.img("L")->cimage() == s.img("K"));
    CHECK(s.img("K")->cimage() != s.img("K"));
    CHECK(s.img("K")->flippedH);
    CHECK(s.eng.canvas().items().size() == 2);
}

TEST_CASE("IMAGE SETCLIPPING / CLEARCLIPPING: bitmap rect, or a graphics object's box (0x10001c26 0x1000317a)") {
    ImgEnv e(imgCat(imgDef("M", kImgMapa11, true, 1), imgDef("K", kImgKropa)));
    auto* m = e.img("M");
    CHECK(e.run("M^SETCLIPPING(2,3,10,8)").type == script::VType::None);
    CHECK(m->clip.x0 == 2);
    CHECK(m->clip.y1 == 8);
    gfx::Rect b = m->boundingBox();
    CHECK(b.x0 == 2);
    CHECK(b.y0 == 3);
    CHECK(b.x1 == 10);
    CHECK(b.y1 == 8);
    // drawing only takes the clipped part of the bitmap
    gfx::Surface s;
    s.resize(20, 15);
    std::fill(s.px.begin(), s.px.end(), 0x1234);
    m->draw(s);
    auto bmp = imgBmp(kImgMapa11);
    CHECK(s.px[0] == 0x1234);
    CHECK(s.px[3 * 20 + 2] == bmp->px[3 * 20 + 2]);
    CHECK(s.px[8 * 20 + 9] == 0x1234);
    CHECK(e.run("M^CLEARCLIPPING()").type == script::VType::None);
    CHECK(m->clip.empty());
    CHECK(m->boundingBox().x1 == 20);
    // one argument: the box of that object as given, a screen rect used as bitmap coordinates
    e.run("M^SETCLIPPING(\"K\")");
    CHECK(m->clip.x0 == 97);
    CHECK(m->clip.y0 == 56);
    CHECK(m->clip.x1 == 110);
    e.run("M^SETCLIPPING(\"NOPE\")");
    CHECK(m->clip.empty());
}

TEST_CASE("IMAGE ISNEAR: common area * 100 / own area >= percent, by name or rect (isNear 0x10004e71, 0x100028dd)") {
    ImgEnv e(imgCat(imgDef("M", kImgMapa11), imgDef("N", kImgMapa12)));
    e.run("N^SETPOSITION(10,0)");  // half of M covered
    CHECK(e.run("M^ISNEAR(\"N\",50)").b);
    CHECK_FALSE(e.run("M^ISNEAR(\"N\",51)").b);
    CHECK(e.run("M^ISNEAR(0,0,20,15,100)").b);
    CHECK(e.run("M^ISNEAR(0,0,5,15,25)").b);
    CHECK_FALSE(e.run("M^ISNEAR(0,0,5,15,26)").b);
    CHECK(e.run("M^ISNEAR(100,100,200,200,0)").b);  // no overlap is 0%, 0 <= 0
    CHECK_FALSE(e.run("M^ISNEAR(\"NOPE\",0)").b);
}

TEST_CASE("IMAGE ISINSIDE: box, then the alpha byte from the box origin (isInside 0x100036a7, 0x10004601)") {
    ImgEnv e(imgDef("A", kImgMapa21));
    auto bmp = imgBmp(kImgMapa21);
    REQUIRE(bmp->hasAlpha());
    CHECK(e.run("A^ISINSIDE(0,0,FALSE)").b);
    CHECK_FALSE(e.run("A^ISINSIDE(20,0,FALSE)").b);
    for (int i = 0; i < 300; i++) {
        bool want = bmp->alpha[i] > 0;
        CHECK(e.run("A^ISINSIDE(" + std::to_string(i % 20) + "," + std::to_string(i / 20) + ",TRUE)").b == want);
    }
    // half off the screen: the box starts at 0, so the byte is taken from x - 0, not x - pos
    e.run("A^SETPOSITION(-5,0)");
    CHECK(e.run("A^ISINSIDE(0,0,TRUE)").b == (bmp->alpha[0] > 0));
    CHECK(e.run("A^ISINSIDE(3,1,TRUE)").b == (bmp->alpha[20 + 3] > 0));
}

TEST_CASE("IMAGE ISAT: box, then GetPixel(alpha, point - position) (isAt 0x100027b6, 0x10001023)") {
    ImgEnv e(imgDef("A", kImgMapa21));
    auto bmp = imgBmp(kImgMapa21);
    e.run("A^SETPOSITION(-5,0)");
    CHECK(e.run("A^ISAT(3,1,TRUE)").b == (bmp->alpha[20 + 8] != 0));
    CHECK(e.run("A^ISAT(3,1,FALSE)").b);
    CHECK_FALSE(e.run("A^ISAT(-1,1,FALSE)").b);  // the box is floored at 0
    CHECK_FALSE(e.run("A^ISAT(15,1,FALSE)").b);
}

TEST_CASE("IMAGE MONITORCOLLISION / REMOVEMONITORCOLLISION: setMonitorCollisions flag (0x10002e00 0x1000605a)") {
    ImgEnv e(imgDef("K", kImgKropa));
    auto* k = e.img("K");
    CHECK_FALSE(k->monitorCollisions);
    CHECK(e.run("K^MONITORCOLLISION(TRUE)").type == script::VType::None);
    CHECK(k->monitorCollisions);
    CHECK(e.run("K^REMOVEMONITORCOLLISION()").type == script::VType::None);
    CHECK_FALSE(k->monitorCollisions);
}

TEST_CASE("IMAGE SETSCALEFACTOR: case 28 is not in run 0x10004f3e, CMC_Runner default null") {
    ImgEnv e(imgDef("K", kImgKropa));
    CHECK(e.run("K^SETSCALEFACTOR(2.0)").type == script::VType::None);
    CHECK(e.run("K^GETWIDTH()").i == 13);
}

TEST_CASE("IMAGE SETPRIORITY / GETPRIORITY: CRefreshScreen only, +0x60 untouched (0x10001cc6 0x100065f5)") {
    ImgEnv e(imgDef("K", kImgKropa, true, 3));
    auto* k = e.img("K");
    CHECK(e.run("K^GETPRIORITY()").i == 3);
    CHECK(e.run("K^SETPRIORITY(9)").type == script::VType::None);
    CHECK(e.run("K^GETPRIORITY()").i == 9);
    CHECK(k->priority == 3);
    ImgEnv f(imgDef("N", kImgKropa));
    CHECK(f.run("N^GETPRIORITY()").i == -1);
}

TEST_CASE("IMAGE GETALPHA: position bounds, raw x + w*y index, signed byte (getAlpha 0x1000292d)") {
    ImgEnv e(imgCat(imgDef("A", kImgMapa21), imgDef("M", kImgMapa11)));
    auto bmp = imgBmp(kImgMapa21);
    CHECK(e.run("A^GETALPHA(3,2)").i == (int)(int8_t)bmp->alpha[2 * 20 + 3]);
    CHECK(e.run("A^GETALPHA(20,0)").i == 0);
    e.run("A^SETPOSITION(2,1)");
    CHECK(e.run("A^GETALPHA(0,0)").i == 0);
    CHECK(e.run("A^GETALPHA(4,3)").i == (int)(int8_t)bmp->alpha[3 * 20 + 4]);
    CHECK(e.run("M^GETALPHA(1,1)").i == 0);  // no alpha: a null read in the dll, 0 here
}

TEST_CASE("IMAGE GETPIXEL: past the data reads foreign memory, 0 by default (getPixel 0x100026f3)") {
    ImgEnv e(imgDef("M", kImgMapa11));
    e.run("M^SETPOSITION(0,14)");
    // inside the positioned box, but x + 20 * 28 is past the 300 pixels
    CHECK(e.run("M^GETPIXEL(5,28)").i == 0);
}

TEST_CASE("IMAGE MERGEALPHA: the mask's alpha copied in at x, y, the previous merge undone (0x1000541b 0x10006136)") {
    ImgEnv e(imgCat(imgDef("A", kImgMapa21), imgDef("K", kImgKropa)));
    auto a = imgBmp(kImgMapa21);
    auto k = imgBmp(kImgKropa);
    auto* img = e.img("A");
    CHECK(e.run("A^MERGEALPHA(10,5,\"K\")").type == script::VType::None);
    const auto& al = img->bitmap()->alpha;
    for (int y = 0; y < 15; y++)
        for (int x = 0; x < 20; x++) {
            bool in = x >= 10 && y >= 5;  // 10..19 x 5..14, cut to the image
            uint8_t want = in ? k->alpha[(size_t)(y - 5) * 13 + (x - 10)] : a->alpha[(size_t)y * 20 + x];
            CHECK(al[(size_t)y * 20 + x] == want);
        }
    // a negative offset starts inside the mask
    e.run("A^MERGEALPHA(-2,-3,\"K\")");
    for (int y = 0; y < 15; y++)
        for (int x = 0; x < 20; x++) {
            bool in = x < 11 && y < 10;
            uint8_t want = in ? k->alpha[(size_t)(y + 3) * 13 + (x + 2)] : a->alpha[(size_t)y * 20 + x];
            CHECK(al[(size_t)y * 20 + x] == want);
        }
    // out of range: only the restore
    e.run("A^MERGEALPHA(20,0,\"K\")");
    CHECK(al == a->alpha);
    CHECK(img->bitmap()->px == a->px);
}

TEST_CASE("IMAGE MERGEALPHA2: non zero alpha takes the mask's byte, optional reset to 0xff (0x10001ded 0x10005484)") {
    ImgEnv e(imgCat(imgDef("A", kImgMapa21), imgDef("K", kImgKropa)));
    auto a = imgBmp(kImgMapa21);
    auto k = imgBmp(kImgKropa);
    auto* img = e.img("A");
    e.run("K^SETPOSITION(0,0)");
    CHECK(e.run("A^MERGEALPHA2(2,1,\"K\")").type == script::VType::None);
    const auto& al = img->bitmap()->alpha;
    for (int y = 0; y < 15; y++)
        for (int x = 0; x < 20; x++) {
            uint8_t old = a->alpha[(size_t)y * 20 + x];
            bool in = x >= 2 && x < 15 && y >= 1 && y < 14;
            uint8_t want = in && old > 0 ? k->alpha[(size_t)(y - 1) * 13 + (x - 2)] : old;
            CHECK(al[(size_t)y * 20 + x] == want);
        }
    e.run("A^MERGEALPHA2(0,0,\"K\",TRUE)");
    CHECK(al[0] == k->alpha[0]);
    CHECK(al[19] == 0xff);  // reset, outside the mask
}

TEST_CASE("IMAGE INVALIDATE: Invalidate(), null (invalidate 0x100019f6)") {
    ImgEnv e(imgDef("K", kImgKropa));
    CHECK(e.run("K^INVALIDATE()").type == script::VType::None);
}

TEST_CASE("IMAGE GETCENTERX / GETCENTERY: (position + size) / 2 truncated (0x10005713 0x10006875)") {
    ImgEnv e(imgDef("K", kImgKropa));
    CHECK(e.run("K^GETCENTERX()").i == (97 + 13) / 2);
    CHECK(e.run("K^GETCENTERY()").i == (56 + 13) / 2);
    e.run("K^SETPOSITION(-20,-30)");
    CHECK(e.run("K^GETCENTERX()").i == -3);  // -7 / 2 toward zero
    CHECK(e.run("K^GETCENTERY()").i == -8);
}

TEST_CASE("IMAGE ISVISIBLE: +0x154 (isVisible 0x1000491c)") {
    ImgEnv e(imgDef("K", kImgKropa));
    CHECK(e.run("K^ISVISIBLE()").type == script::VType::Bool);
    CHECK(e.run("K^ISVISIBLE()").b);
    e.run("K^HIDE()");
    CHECK_FALSE(e.run("K^ISVISIBLE()").b);
}

TEST_CASE("IMAGE LINK: the other image's pixels, own size, anchor taken off once (link 0x100016cc)") {
    ImgEnv e(imgCat(imgCat(imgDef("M", kImgMapa11), imgDef("N", kImgMapa12)), imgDef("K", kImgKropa)));
    auto n = imgBmp(kImgMapa12);
    e.run("M^SETANCHOR(2,3)");
    CHECK(e.run("M^LINK(\"N\")").type == script::VType::None);
    CHECK(e.img("M")->bitmap()->px == n->px);
    CHECK(e.run("M^GETPOSITIONX()").i == -2);
    CHECK(e.run("M^GETPOSITIONY()").i == -3);
    // another size: this width over the other's buffer
    e.run("K^LINK(\"N\")");
    CHECK(e.run("K^GETWIDTH()").i == 13);
    const auto* kb = e.img("K")->bitmap();
    CHECK(kb->px[0] == n->px[0]);
    CHECK(kb->px[13] == n->px[13]);  // row 1 of K is still the first row of N
    CHECK_FALSE(kb->hasAlpha());     // N has no alpha pointer
    e.run("K^LINK(\"NOPE\")");
}

TEST_CASE("IMAGE SETASBUTTON: +0x66 = 1, argument 1 into +0x67; ONFOCUSON / ONCLICK / ONRELEASE (0x10001b81)") {
    ImgEnv e(imgDef("B", kImgMapa11, true, 1,
                    {"ONFOCUSON={LOG^SET([LOG+\"on\"]);}", "ONFOCUSOFF={LOG^SET([LOG+\"off\"]);}",
                     "ONCLICK={LOG^SET([LOG+\"c\"]);}", "ONRELEASE^LEFT={LOG^SET([LOG+\"r\"]);}"}));
    auto* b = e.img("B");
    CHECK(b->listening);  // verifyBehaviour 0x100624a0 registered it
    auto& in = e.eng.input();
    auto& cv = e.eng.canvas();
    in.onMouseMove(cv, 5, 5);
    in.onLButtonDown(cv, 5, 5);
    CHECK(e.logged() == "");  // not a button yet
    CHECK(e.run("B^SETASBUTTON(FALSE,FALSE)").type == script::VType::None);
    CHECK(b->asButton);
    CHECK_FALSE(b->activeCursor);
    in.onMouseMove(cv, 6, 6);
    CHECK(e.logged() == "on");
    in.onMouseMove(cv, 7, 7);
    CHECK(e.logged() == "on");
    in.onLButtonDown(cv, 7, 7);
    CHECK(e.logged() == "onc");
    in.onLButtonUp(cv, 7, 7);
    CHECK(e.logged() == "oncr");
    in.onMouseMove(cv, 50, 50);
    CHECK(e.logged() == "oncroff");
    e.run("B^HIDE()");
    in.onMouseMove(cv, 6, 6);
    CHECK(e.logged() == "oncroff");
}

TEST_CASE("IMAGE onRelease 0x100047f5 asks ONFOCUSOFF's flag, not ONRELEASE's") {
    ImgEnv e(imgDef("B", kImgMapa11, true, 1, {"ASBUTTON=TRUE", "ONRELEASE={LOG^SET([LOG+\"r\"]);}"}));
    auto& in = e.eng.input();
    in.onLButtonUp(e.eng.canvas(), 5, 5);
    CHECK(e.logged() == "");
}

TEST_CASE("IMAGE SETOPACITY / GETOPACITY: SetOpacity byte +0xf8 (0x10005e89 0x10001212)") {
    ImgEnv e(imgDef("K", kImgKropa));
    CHECK(e.run("K^GETOPACITY()").i == 255);
    CHECK(e.run("K^SETOPACITY(128)").type == script::VType::None);
    CHECK(e.run("K^GETOPACITY()").i == 128);
    e.run("K^SETOPACITY(300)");
    CHECK(e.run("K^GETOPACITY()").i == 44);
}

TEST_CASE("IMAGE SAVE: uncompressed PIK with the position (save 0x100035ee, Save 0x100070cc)") {
    auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_covmedia_img";
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
    platform::vfs().putDir("t");  // the game's folder the saves go into
    ImgEnv e(imgDef("K", kImgKropa));
    e.run("K^SETPOSITION(5,6)");
    CHECK(e.run("K^SAVE(\"$t\\k.img\")").type == script::VType::None);
    auto d = platform::vfs().read("t/k.img");
    REQUIRE(d);
    auto f = formats::loadImg(*d);
    REQUIRE(f);
    auto k = imgBmp(kImgKropa);
    CHECK(f->packed.compression == 0);
    CHECK(f->x == 5);
    CHECK(f->y == 6);
    CHECK(f->bmp.px == k->px);
    CHECK(f->bmp.alpha == k->alpha);
}

TEST_CASE("IMAGE SETANCHOR: named points as screen points, or two integers (setAnchor 0x1000640b)") {
    ImgEnv e(imgDef("K", kImgKropa));
    auto* k = e.img("K");
    auto at = [&](const std::string& s, int ax, int ay) {
        CHECK(e.run("K^SETANCHOR(\"" + s + "\")").type == script::VType::None);
        CHECK(k->anchorX == ax);
        CHECK(k->anchorY == ay);
    };
    at("CENTER", 97 + 6, 56 + 6);
    at("LEFTUPPER", 97, 56);
    at("RIGHTUPPER", 110, 56);
    at("LEFTLOWER", 97, 69);
    at("RIGHTLOWER", 110, 69);
    at("LEFT", 97, 62);
    at("RIGHT", 110, 62);
    at("TOP", 103, 56);
    at("BOTTOM", 103, 69);
    at("center", 0, 0);  // exact case, unknown is (0, 0)
    e.run("K^SETANCHOR(-4,9)");
    CHECK(k->anchorX == -4);
    CHECK(k->anchorY == 9);
    // the anchor is a screen point: SETPOSITION at it lands on (0, 0) of the position
    e.run("K^SETANCHOR(\"CENTER\")");
    e.run("K^SETPOSITION(103,62)");
    CHECK(e.run("K^GETPOSITIONX()").i == 0);
}

TEST_CASE("IMAGE FLIPH: FlipH swaps the rows, +0x8c toggles (flipH 0x1000682f, 0x1000745f)") {
    ImgEnv e(imgDef("A", kImgMapa21));
    auto a = imgBmp(kImgMapa21);
    auto* img = e.img("A");
    CHECK(e.run("A^FLIPH()").type == script::VType::None);
    CHECK(img->flippedH);
    for (int y = 0; y < 15; y++) {
        CHECK(img->bitmap()->px[(size_t)y * 20 + 3] == a->px[(size_t)(14 - y) * 20 + 3]);
        CHECK(img->bitmap()->alpha[(size_t)y * 20 + 7] == a->alpha[(size_t)(14 - y) * 20 + 7]);
    }
    e.run("A^FLIPH()");
    CHECK(img->bitmap()->px == a->px);
    CHECK_FALSE(img->flippedH);
    // the resource cache keeps the file's pixels
    ImgEnv f(imgDef("B", kImgMapa21));
    f.run("B^FLIPH()");
    ImgEnv g(imgDef("C", kImgMapa21));
    CHECK(g.img("C")->bitmap()->px == a->px);
}

TEST_CASE("IMAGE FLIPV: FlipV mirrors every row, +0x8d toggles (flipV 0x100045a2, 0x10005e20)") {
    ImgEnv e(imgDef("A", kImgMapa21));
    auto a = imgBmp(kImgMapa21);
    auto* img = e.img("A");
    CHECK(e.run("A^FLIPV()").type == script::VType::None);
    CHECK(img->flippedV);
    for (int x = 0; x < 20; x++) {
        CHECK(img->bitmap()->px[2 * 20 + x] == a->px[2 * 20 + 19 - x]);
        CHECK(img->bitmap()->alpha[4 * 20 + x] == a->alpha[4 * 20 + 19 - x]);
    }
}

TEST_CASE("IMAGE RESETFLIPS: FlipV then FlipH for the set flags (resetFlip 0x10006c99, 0x10006235)") {
    ImgEnv e(imgDef("A", kImgMapa21));
    auto a = imgBmp(kImgMapa21);
    auto* img = e.img("A");
    e.run("A^FLIPV()");
    e.run("A^FLIPH()");
    CHECK(e.run("A^RESETFLIPS()").type == script::VType::None);
    CHECK_FALSE(img->flippedH);
    CHECK_FALSE(img->flippedV);
    CHECK(img->bitmap()->px == a->px);
    CHECK(img->bitmap()->alpha == a->alpha);
}

TEST_CASE("IMAGE DRAWONTO: the target's Redraw restores its pixels and draws the queue in (0x10005c0e 0x10004c50)") {
    ImgEnv e(imgCat(imgDef("T", kImgMapa11, true, 1), imgDef("P", kImgMapa12)));
    auto t = imgBmp(kImgMapa11);
    auto p = imgBmp(kImgMapa12);
    auto* ti = e.img("T");
    e.run("P^SETPOSITION(5,4)");
    CHECK(e.run("P^DRAWONTO(\"T\",7)").type == script::VType::None);
    e.run("P^DRAWONTO(\"T\")");  // queued again (CXVector::contains never matches the wrapper)
    REQUIRE(ti->queue.size() == 2);
    gfx::Surface s;
    s.resize(20, 15);
    ti->draw(s);
    for (int y = 0; y < 15; y++)
        for (int x = 0; x < 20; x++) {
            uint16_t want = (x >= 5 && y >= 4) ? p->px[(size_t)(y - 4) * 20 + (x - 5)] : t->px[(size_t)y * 20 + x];
            CHECK(ti->bitmap()->px[(size_t)y * 20 + x] == want);
            CHECK(s.px[(size_t)y * 20 + x] == want);
        }
    // it follows the queued image: moved, the next redraw starts from the saved pixels
    e.run("P^SETPOSITION(15,10)");
    ti->draw(s);
    CHECK(ti->bitmap()->px[5 * 20 + 6] == t->px[5 * 20 + 6]);
    CHECK(ti->bitmap()->px[10 * 20 + 15] == p->px[0]);
    CHECK(e.run("T^GETPIXEL(15,10)").i == (int)(int16_t)p->px[0]);
    e.run("P^DRAWONTO(\"NOPE\")");
}

TEST_CASE("IMAGE GETSLIDECOMPS: the vector turned by +-57.3 rad / 1.2 while on the image (0x10002cb6)") {
    ImgEnv e(imgDef("A", kImgMapa21));
    auto* img = e.img("A");
    // reference: the dll's loop
    double a0 = 4.0, a1 = 2.0, b0 = 4.0, b1 = 2.0, t = 0;
    using objects::msvcr80::cosEntry;
    using objects::msvcr80::fstDouble;
    using objects::msvcr80::sinEntry;
    const double c1 = fstDouble(cosEntry(57.29577951307855, 0x1f80, 0x27f)), s1 = fstDouble(sinEntry(57.29577951307855, 0x1f80, 0x27f));
    const double c2 = fstDouble(cosEntry(-57.29577951307855, 0x1f80, 0x27f)), s2 = fstDouble(sinEntry(-57.29577951307855, 0x1f80, 0x27f));
    while (true) {
        t += 1;
        double nx = (c1 * a0 + s1 * a1) / 1.2, ny = (c1 * a1 - s1 * a0) / 1.2;
        a0 = nx, a1 = ny;
        if (!img->isAt((int)a0 + 10, (int)a1 + 7, true)) break;
        double mx = (c2 * b0 + s2 * b1) / 1.2, my = (c2 * b1 - s2 * b0) / 1.2;
        b0 = mx, b1 = my;
        if (!img->isAt((int)b0 + 10, (int)b1 + 7, true)) {
            a0 = b0, a1 = b1;
            break;
        }
        if (!(t < 90)) break;
    }
    CHECK(e.run("A^GETSLIDECOMPS(4.0,2.0,10,7,\"AR\")").type == script::VType::None);
    auto& ar = e.array();
    REQUIRE(ar.size() == 2);
    CHECK(ar[0].type == script::VType::Dbl);
    CHECK(ar[0].d == a0);
    CHECK(ar[1].d == a1);
    // off the image at once: the first turned vector
    e.run("A^GETSLIDECOMPS(4.0,2.0,500,500,\"AR\")");
    REQUIRE(ar.size() == 4);
    CHECK(ar[2].d == (c1 * 4.0 + s1 * 2.0) / 1.2);
    CHECK(ar[3].d == (c1 * 2.0 - s1 * 4.0) / 1.2);
}

TEST_CASE("IMAGE GETCOLORAT: four INTEGER 0 appended to the ARRAY, no colour read (getColorAt 0x100050d8)") {
    ImgEnv e(imgDef("M", kImgMapa11));
    CHECK(e.run("M^GETCOLORAT(1,1,\"AR\")").type == script::VType::None);
    auto& ar = e.array();
    REQUIRE(ar.size() == 4);
    for (auto& v : ar) {
        CHECK(v.type == script::VType::Int);
        CHECK(v.i == 0);
    }
}

TEST_CASE("IMAGE GETCOLORRAT / GETCOLORGAT / GETCOLORBAT: an unset pooled integer, 0 here (0x100048bd 0x10004a2a 0x10002ddd)") {
    ImgEnv e(imgDef("M", kImgMapa11));
    for (const char* m : {"GETCOLORRAT", "GETCOLORGAT", "GETCOLORBAT"}) {
        auto v = e.run(std::string("M^") + m + "(1,1)");
        CHECK(v.type == script::VType::Int);
        CHECK(v.i == 0);
    }
}

TEST_CASE("IMAGE under SCROLL: add 0x10006596 sets the image's clip rect, remove 0x10007932 clears it") {
    ImgEnv e(imgCat(imgDef("M", kImgMapa11, true, 1), {"OBJECT=SC", "SC:TYPE=SCROLL", "SC:VIEWPORT=5,4,12,10"}));
    auto* m = e.img("M");
    e.run("SC^ADD(\"M\")");
    CHECK(m->clip.x0 == 5);
    CHECK(m->clip.y0 == 4);
    CHECK(m->clip.x1 == 12);
    CHECK(m->clip.y1 == 10);
    gfx::Surface s;
    s.resize(20, 15);
    m->draw(s);
    auto bmp = imgBmp(kImgMapa11);
    CHECK(s.px[0] == 0);
    CHECK(s.px[4 * 20 + 5] == bmp->px[4 * 20 + 5]);
    CHECK(s.px[10 * 20 + 12] == 0);
    // scrolled: moved and clipped again, in the image's own coordinates
    e.run("SC^SCROLLLEFT(2)");
    gfx::Rect c = m->clip;
    CHECK(c.x1 - c.x0 == 7);
    e.run("SC^REMOVE(\"M\")");
    CHECK(m->clip.empty());
}

TEST_CASE("IMAGE bounding box: cut to the destiny surface the screen redraw sets (GetBoundingBox 0x1000553d, SetDestiny 0x10006654)") {
    ImgEnv e(imgDef("M", kImgMapa11, true, 1));
    auto* m = e.img("M");
    e.run("M^SETPOSITION(790,595)");
    CHECK(m->boundingBox().x1 == 810);  // no destiny yet
    gfx::Surface screen;
    screen.resize(e.eng.canvas().width, e.eng.canvas().height);
    e.eng.canvas().render(screen);
    CHECK(m->boundingBox().x1 == 800);
    CHECK(m->boundingBox().y1 == 600);
    CHECK(m->boundingBox().x0 == 790);
    CHECK(e.run("M^ISNEAR(790,595,800,600,100)").b);  // the whole cut box
}

TEST_CASE("IMAGE redraw 0x10001933: off the destination the visible part is written into the clip rect, the screen keeps it") {
    ImgEnv e(imgCat(imgDef("T", kImgMapa11, true, 1), imgDef("P", kImgMapa12)));
    auto* p = e.img("P");
    // the screen path (__redraw 0x100cc990 saves and restores the rect)
    e.run("P^SETPOSITION(-5,-3)");
    gfx::Surface screen;
    screen.resize(800, 600);
    p->draw(screen);
    CHECK(p->clip.empty());
    // the validation queue path writes it back
    e.run("P^DRAWONTO(\"T\")");
    e.run("P^SETPOSITION(15,12)");
    gfx::Surface s;
    s.resize(20, 15);
    e.img("T")->draw(s);
    CHECK(p->clip.x0 == 0);
    CHECK(p->clip.y0 == 0);
    CHECK(p->clip.x1 == 5);  // 20 - 15
    CHECK(p->clip.y1 == 3);  // 15 - 12
    // moved back inside, it stays cut to the old part
    e.run("P^SETPOSITION(0,0)");
    e.img("T")->draw(s);
    auto t = imgBmp(kImgMapa11);
    auto pb = imgBmp(kImgMapa12);
    CHECK(e.img("T")->bitmap()->px[0] == pb->px[0]);
    CHECK(e.img("T")->bitmap()->px[2 * 20 + 6] == t->px[2 * 20 + 6]);
    // PASTE into a background (redraw(background) directly) writes back too
    e.run("P^CLEARCLIPPING()");
    gfx::Surface b;
    b.resize(10, 10);
    p->drawAt(b, 4, 6);
    CHECK(p->clip.x1 == 6);
    CHECK(p->clip.y1 == 4);
}

TEST_CASE("IMAGE DRAWONTO onto a TEXT / ANIMO: queued in the dll but their Redraw (0x10005e70 / 0x100078f6) never reads +0x144") {
    ImgEnv e(imgCat(imgDef("P", kImgMapa12), {"OBJECT=T", "T:TYPE=TEXT", "T:RECT=0,0,20,20"}));
    CHECK(e.run("P^DRAWONTO(\"T\")").type == script::VType::None);
    CHECK(e.img("P")->bitmap()->px == imgBmp(kImgMapa12)->px);
}

TEST_CASE("IMAGE mouse listener at PRIORITY (+0x60, registerMouseListener 0x10007545): the higher one takes the click") {
    ImgEnv e(imgCat(imgDef("A", kImgMapa11, true, 1, {"ASBUTTON=TRUE", "ONCLICK={LOG^SET([LOG+\"a\"]);}"}),
                    imgDef("B", kImgMapa11, true, 5, {"ASBUTTON=TRUE", "ONCLICK={LOG^SET([LOG+\"b\"]);}"})));
    e.eng.input().onLButtonDown(e.eng.canvas(), 5, 5);
    CHECK(e.logged() == "b");
    ImgEnv f(imgCat(imgDef("B", kImgMapa11, true, 5, {"ASBUTTON=TRUE", "ONCLICK={LOG^SET([LOG+\"b\"]);}"}),
                    imgDef("A", kImgMapa11, true, 1, {"ASBUTTON=TRUE", "ONCLICK={LOG^SET([LOG+\"a\"]);}"})));
    f.eng.input().onLButtonDown(f.eng.canvas(), 5, 5);
    CHECK(f.logged() == "b");  // not the newest one
}

TEST_CASE("IMAGE REPLACECOLOR in a 15 bit window: the 555 branch picked by CRefreshScreen+0x48 == 15 (0x10065ed0)") {
    ImgEnv e(imgDef("M", kImgMapa11));
    e.eng.canvas().bpp = 15;
    auto m = imgBmp(kImgMapa11);
    uint16_t from = m->px[0];
    // pick the rgb whose 555 packing is the first pixel's value
    int r = ((from >> 10) & 0x1f) << 3, g = ((from >> 5) & 0x1f) << 3, b = (from & 0x1f) << 3;
    std::string args = std::to_string(r) + "," + std::to_string(g) + "," + std::to_string(b);
    e.run("M^REPLACECOLOR(0," + args + ",255,8,0)");
    const auto& px = e.img("M")->bitmap()->px;
    uint16_t to = (uint16_t)((31 << 10) | (1 << 5) | 0);
    for (size_t i = 0; i < px.size(); i++) CHECK(px[i] == (m->px[i] == from ? to : m->px[i]));
    // r past 255 is masked here (565 keeps it unmasked): 256 packs as 0
    e.run("M^REPLACECOLOR(0,255,8,0,256,0,0)");
    for (size_t i = 0; i < px.size(); i++)
        if (m->px[i] == from) CHECK(px[i] == 0);
}

TEST_CASE("IMAGE LINK, same size: one buffer, a write through either image is seen by the other (link 0x100016cc)") {
    ImgEnv e(imgCat(imgDef("M", kImgMapa11), imgDef("N", kImgMapa12)));
    e.run("M^LINK(\"N\")");
    auto n = imgBmp(kImgMapa12);
    e.run("N^FLIPV()");
    CHECK(e.img("M")->bitmap()->px[0] == n->px[19]);
    e.run("M^FLIPV()");
    CHECK(e.img("N")->bitmap()->px == n->px);
    CHECK(e.img("M")->bitmap() == e.img("N")->bitmap());
    // the cache keeps the file's pixels
    ImgEnv f(imgDef("N", kImgMapa12));
    CHECK(f.img("N")->bitmap()->px == n->px);
}

TEST_CASE("IMAGE REPLACECOLOR: argument 0 unused, rgb 1..3 -> rgb 4..6 in 565 (replaceColor 0x100024aa, 0x10002f09)") {
    ImgEnv e(imgDef("M", kImgMapa11));
    auto m = imgBmp(kImgMapa11);
    uint16_t from = m->px[0];
    int r = (from >> 11) << 3, g = ((from >> 5) & 0x3f) << 2, b = (from & 0x1f) << 3;
    std::string args = std::to_string(r) + "," + std::to_string(g) + "," + std::to_string(b);
    CHECK(e.run("M^REPLACECOLOR(999," + args + ",255,0,8)").type == script::VType::None);
    const auto* px = &e.img("M")->bitmap()->px;
    for (size_t i = 0; i < px->size(); i++) CHECK((*px)[i] == (m->px[i] == from ? (uint16_t)0xf801 : m->px[i]));
}

#endif

// ---- CANVAS_OBSERVER -------------------------------------------------------------

namespace {
const char* kCoMapa11 = "$DANE\\GAME\\PRZYGODA\\KOLEJ\\IMGMAPA11.IMG";  // 20x15 at 0,0
const char* kCoMapa12 = "$DANE\\GAME\\PRZYGODA\\KOLEJ\\IMGMAPA12.IMG";  // 20x15 at 0,0
const char* kCoKropa = "$DANE\\GAME\\PRZYGODA\\LOTBALONEM\\KROPA.IMG";  // 13x13 at 97,56

struct CoEnv {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    explicit CoEnv(std::vector<std::string> lines) {
#ifdef BLOOMOO_GAME_DIR
        platform::vfs().mount(BLOOMOO_GAME_DIR);
#endif
        scene.setEngine(&eng);
        ctx.cont = &scene;
        lines.insert(lines.begin(), {"OBJECT=CO", "CO:TYPE=CANVAS_OBSERVER"});
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
        eng.initObjects(eng.createObjects(&scene, f));
    }
    ~CoEnv() { objects::canvasNotify(eng.canvas()) = false; }
    script::Value run(const std::string& s) { return script::runText(s, ctx); }
    template <class T> T* obj(const std::string& n) { return dynamic_cast<T*>(scene.getObject(n)); }
    gfx::Canvas& cv() { return eng.canvas(); }
};

std::vector<std::string> coImage(const std::string& n, const std::string& file, bool toCanvas = false, int prio = 0) {
    return {"OBJECT=" + n, n + ":TYPE=IMAGE", n + ":FILENAME=" + file, n + ":VISIBLE=TRUE",
            n + ":TOCANVAS=" + std::string(toCanvas ? "TRUE" : "FALSE"), n + ":PRIORITY=" + std::to_string(prio)};
}

std::shared_ptr<formats::Bitmap> coBmp(const char* file) {
    auto d = platform::vfs().read(engine::resolveFile(file, ""));
    REQUIRE(d);
    auto img = formats::loadImg(*d);
    REQUIRE(img);
    return std::make_shared<formats::Bitmap>(img->bmp);
}

std::vector<std::string> coCat(std::vector<std::string> a, const std::vector<std::string>& b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}

std::string coStr(const char* s) { return "\"" + std::string(s) + "\""; }
}

TEST_CASE("CANVAS_OBSERVER: type 103, behaviour list of getBehavioursList 0x100075db") {
    CoEnv e({});
    auto* co = e.obj<objects::CanvasObserver>("CO");
    REQUIRE(co);
    CHECK(co->type() == 103);
    CHECK(co->signalNames() == std::vector<std::string>{"ONINIT", "ONDONE", "ONSIGNAL", "ONINITIALUPDATE",
                                                       "ONUPDATE", "ONUPDATED", "ONWINDOWFOCUSON",
                                                       "ONWINDOWFOCUSOFF", "ONINITIALUPDATED"});
}

TEST_CASE("CANVAS_OBSERVER ENABLENOTIFY: CRefreshScreen+0x188 gates the notifier calls (0x10001870)") {
    CoEnv e({"OBJECT=N", "N:TYPE=INTEGER", "OBJECT=M", "M:TYPE=INTEGER", "OBJECT=F", "F:TYPE=INTEGER",
             "CO:ONUPDATE={N^INC();}", "CO:ONINITIALUPDATED={M^INC();}", "CO:ONWINDOWFOCUSOFF={F^INC();}"});
    CHECK_FALSE(objects::canvasNotify(e.cv()));  // cleared by the CRefreshScreen constructor
    objects::fireCanvasEvent(e.cv(), objects::CanvasEvent::Update);
    objects::fireCanvasEvent(e.cv(), objects::CanvasEvent::FocusOff);
    objects::fireCanvasEvent(e.cv(), objects::CanvasEvent::InitialUpdated);  // not gated
    CHECK(e.run("N").i == 0);
    CHECK(e.run("F").i == 0);
    CHECK(e.run("M").i == 1);
    CHECK(e.run("CO^ENABLENOTIFY(TRUE)").type == script::VType::None);
    CHECK(objects::canvasNotify(e.cv()));
    objects::fireCanvasEvent(e.cv(), objects::CanvasEvent::Update);
    objects::fireCanvasEvent(e.cv(), objects::CanvasEvent::FocusOff);
    objects::fireCanvasEvent(e.cv(), objects::CanvasEvent::Updated);  // no handler
    CHECK(e.run("N").i == 1);
    CHECK(e.run("F").i == 1);
    e.run("CO^ENABLENOTIFY(FALSE)");
    objects::fireCanvasEvent(e.cv(), objects::CanvasEvent::Update);
    CHECK(e.run("N").i == 1);
}

TEST_CASE("CRefreshScreen::notify N 0x100cb6c0: each code's slot, not gated by +0x188; enableNotify(bool) 0x1001d0d0") {
    CoEnv e({"OBJECT=L", "L:TYPE=STRING", "CO:ONINITIALUPDATE={L^SET([L+\"i\"]);}",
             "CO:ONINITIALUPDATED={L^SET([L+\"I\"]);}", "CO:ONUPDATE={L^SET([L+\"u\"]);}",
             "CO:ONUPDATED={L^SET([L+\"d\"]);}", "CO:ONWINDOWFOCUSON={L^SET([L+\"f\"]);}",
             "CO:ONWINDOWFOCUSOFF={L^SET([L+\"F\"]);}"});
    auto* co = e.obj<objects::CanvasObserver>("CO");
    REQUIRE(co);
    CHECK_FALSE(objects::canvasNotify(e.cv()));
    // 0 slot 0, 1 slot 8, 2 slot 0xc, 3 slot 0x10, 4 slot 0x14, 5 slot 4; others nothing
    for (int code : {0, 1, 2, 3, 4, 5, 6, -1}) objects::refreshScreenNotify(e.cv(), code);
    CHECK(e.run("L").s == "iudfFI");
    co->enableNotify(true);
    CHECK(objects::canvasNotify(e.cv()));
    co->enableNotify(false);
    CHECK_FALSE(objects::canvasNotify(e.cv()));
}

TEST_CASE("CRefreshScreen::Save N 0x100cc380: +0x15c through CGraphicsObject::Save, the compression in the header only") {
    auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_covmedia_rss";
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
    CoEnv e({});
    platform::vfs().putDir("t");  // a write needs its folder (the saves family)
    e.cv().lastFrame = nullptr;
    objects::refreshScreenSave(e.cv(), "t/none.img", 0);  // +0x15c 0: nothing
    CHECK_FALSE(platform::vfs().read("t/none.img"));
    gfx::Surface s;
    s.resize(3, 2);
    for (size_t i = 0; i < s.px.size(); i++) s.px[i] = (uint16_t)(0x1234 + i);
    e.cv().lastFrame = &s;
    e.cv().lastFrameStale = false;
    // a 3x2 game: the dump is the canvas's own surface at the game's size (checkPreScale)
    e.cv().width = 3, e.cv().height = 2;
    objects::refreshScreenSave(e.cv(), "t/rs.img", 2);
    e.cv().width = 800, e.cv().height = 600;
    e.cv().lastFrame = nullptr;
    auto d = platform::vfs().read("t/rs.img");
    REQUIRE(d);
    REQUIRE(d->size() == 0x28 + 3 * 2 * 2);
    auto u32 = [&](size_t o) {
        return (uint32_t)(uint8_t)(*d)[o] | (uint32_t)(uint8_t)(*d)[o + 1] << 8 |
               (uint32_t)(uint8_t)(*d)[o + 2] << 16 | (uint32_t)(uint8_t)(*d)[o + 3] << 24;
    };
    CHECK(u32(0) == 0x4b4950);
    CHECK(u32(4) == 3);
    CHECK(u32(8) == 2);
    CHECK(u32(0x10) == 12);
    CHECK(u32(0x14) == 0);
    CHECK(u32(0x18) == 2);  // the compression field, the pixels stay raw
    CHECK(u32(0x1c) == 0);
    CHECK((uint8_t)(*d)[0x28] == 0x34);
    CHECK((uint8_t)(*d)[0x29] == 0x12);
    std::filesystem::remove_all(dir);
}

// CMC_CanvasObserver_Runner::save (ric 0x10059850) crops through CGraphicsObject::crop when x1 - x0 and y1 - y0 are
// both non zero: rikn 0x100b7fc0 (rikwa 0x100b89d0, riwc 0x1002d4c0) raises x0 / y0 to 0 and x1 / y1 to the size, so
// a rect inside the picture copies to its edges into the asked size (a heap overrun); ric 0x10028d10 walks the rect as
// given (ric MIASTO -> MAGIC: SAVE("$COMMON\ZOOM.IMG",2,2,100,100,500,400) ran on in the original)
TEST_CASE("CANVASOBSERVER SAVE crop: rikn 0x100b7fc0 raises the rect to the size, ric 0x10028d10 takes it as given") {
    auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_covmedia_cocrop";
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
    auto saved = [&](const engine::GameProfile* g, bool strict) {
        const engine::GameProfile* was = engine::swapGame(g);
        CoEnv e({});
        gfx::Surface s;
        s.resize(8, 6);
        for (size_t i = 0; i < s.px.size(); i++) s.px[i] = (uint16_t)(0x100 + i);
        e.cv().lastFrame = &s;
        e.cv().lastFrameStale = false;
        e.cv().width = 8, e.cv().height = 6;
        bool stops = false;
        if (strict) {
            std::fflush(nullptr);
            pid_t pid = fork();
            if (pid == 0) {
                std::signal(SIGABRT, SIG_DFL);
                std::freopen("/dev/null", "w", stderr);
                objects::strictMode() = true;
                e.run("CO^SAVE(\"CROP.IMG\",1,1,1,1,5,4)");
                _exit(0);
            }
            int st = 0;
            waitpid(pid, &st, 0);
            stops = WIFSIGNALED(st) && WTERMSIG(st) == SIGABRT;
        } else {
            e.run("CO^SAVE(\"CROP.IMG\",1,1,1,1,5,4)");
        }
        e.cv().width = 800, e.cv().height = 600;
        e.cv().lastFrame = nullptr;
        engine::swapGame(was);
        return stops;
    };
    auto read = [&]() {
        auto d = platform::vfs().read(engine::resolveFile("CROP.IMG", ""));
        REQUIRE(d);
        auto f = formats::loadImg(*d);
        REQUIRE(f);
        return f->bmp;
    };
    // ric: 4 x 3 from (1, 1), no strict stop
    CHECK_FALSE(saved(&engine::ricRow(), true));
    saved(&engine::ricRow(), false);
    formats::Bitmap c = read();
    CHECK(c.w == 4);
    CHECK(c.h == 3);
    CHECK(c.px[0] == 0x100 + 1 * 8 + 1);
    CHECK(c.px[4 * 3 - 1] == 0x100 + 3 * 8 + 4);
    // rikn (and riwc): to the right and bottom edges, 7 x 5 into a buffer of 4 x 3: strict mode stops
    CHECK(saved(&engine::gameRikn, true));
    CHECK(saved(&engine::gameRiwc, true));
    saved(&engine::gameRikn, false);
    formats::Bitmap n = read();
    CHECK(n.w == 7);
    CHECK(n.h == 5);
    CHECK(n.px[0] == 0x100 + 1 * 8 + 1);
    platform::vfs().setSaveDir("");
    std::filesystem::remove_all(dir);
}

TEST_CASE("CBackgroundManager::setBackground(CDirectDrawSurface*) N 0x100ca300: the surface itself, mode 0, checkScrollMode") {
    CoEnv e({});
    gfx::Surface s;
    s.resize(e.cv().width, 10);
    e.cv().setBackgroundSurface(&s, 5, 6);
    REQUIRE(e.cv().background());
    CHECK(e.cv().background()->w == e.cv().width);
    CHECK(e.cv().backgroundX() == 5);
    CHECK(e.cv().backgroundY() == 6);
    CHECK(e.cv().scrollMode() == 2);  // the same width
    s.resize(e.cv().width + 1, e.cv().height + 1);
    e.cv().setBackgroundSurface(&s, 0, 0);
    CHECK(e.cv().scrollMode() == 3);
    s.resize(4, 4);
    e.cv().setBackgroundSurface(&s, 0, 0);
    CHECK(e.cv().scrollMode() == 0);  // none of checkScrollMode's cases
    if (!objects::strictMode()) {
        e.cv().setBackgroundSurface(nullptr, 0, 0);  // the dll calls through the null surface
        CHECK_FALSE(e.cv().background());
        CHECK(e.cv().scrollMode() == 0);
    }
    e.cv().clearBackground();
}

TEST_CASE("CANVAS_OBSERVER frame notifications: order of CRefreshScreen 0x100cd0c0 / __redraw 0x100cc990") {
    CoEnv e({"OBJECT=L", "L:TYPE=STRING", "CO:ONINITIALUPDATE={L^SET([L+\"i\"]);}",
             "CO:ONUPDATE={L^SET([L+\"u\"]);}", "CO:ONUPDATED={L^SET([L+\"d\"]);}",
             "CO:ONINITIALUPDATED={L^SET([L+\"I\"]);}"});
    auto log = [&] { return e.run("L").s; };
    std::string order;
    auto init = [&] { order += "o"; };
    auto draw = [&] { order += "r"; };
    // notify off: only InitialUpdated, and the unit's onInitialUpdate before the redraw
    objects::canvasRedrawFrame(e.cv(), true, [&] { order += "o" + log(); }, draw);
    CHECK(order == "or");
    CHECK(log() == "I");
    e.run("CO^ENABLENOTIFY(TRUE)");
    e.run("L^SET(\"\")");
    order.clear();
    // an empty screen queue: no Update / Updated
    objects::canvasRedrawFrame(e.cv(), true, [&] { order += "o" + log(); }, [&] { order += "r" + log(); });
    CHECK(order == "oiri");
    CHECK(log() == "iI");
    // with an object on the screen: Update before the drawing, Updated after
    CoEnv f(coImage("K", kCoKropa, true, 1));
    e.run("L^SET(\"\")");
    gfx::Canvas& cv = e.cv();
    gfx::Drawable* k = f.obj<objects::Image>("K");
    cv.put(k, 0);
    order.clear();
    objects::canvasRedrawFrame(cv, false, init, [&] { order += "r" + log(); });
    CHECK(order == "ru");  // no onInitialUpdate once updated
    CHECK(log() == "ud");
    e.run("L^SET(\"\")");
    objects::canvasRedrawFrame(cv, true, init, nullptr);
    CHECK(log() == "iudI");
    cv.remove(k);
}

TEST_CASE("CANVAS_OBSERVER ONWINDOWFOCUSON / OFF: CWindow::OnActivateApp 0x1000301c on a change only") {
    CoEnv e({"OBJECT=L", "L:TYPE=STRING", "CO:ONWINDOWFOCUSON={L^SET([L+\"n\"]);}",
             "CO:ONWINDOWFOCUSOFF={L^SET([L+\"f\"]);}"});
    // +0xc4 is 0 from the CWindow constructor, then nemo.exe's WinMain calls OnActivateApp(TRUE) (0x407380)
    CHECK(e.eng.appActive);
    e.eng.activateApp(false);
    e.eng.activateApp(true);
    CHECK(e.run("L").s == "");  // gated by +0x188
    e.run("CO^ENABLENOTIFY(TRUE)");
    e.eng.activateApp(false);
    e.eng.activateApp(false);
    e.eng.activateApp(true);
    e.eng.activateApp(true);
    CHECK(e.run("L").s == "fn");
}

TEST_CASE("riwc: the first focus loss after the start raises ONWINDOWFOCUSOFF (Wehikul.exe 0x402d4f)") {
    REQUIRE(engine::setGame("riwc"));
    {
        // NUREK's observer: the world stops with the focus and starts again with it
        CoEnv e({"OBJECT=L", "L:TYPE=STRING", "CO:ONWINDOWFOCUSON={L^SET([L+\"n\"]);}",
                 "CO:ONWINDOWFOCUSOFF={L^SET([L+\"f\"]);}"});
        CHECK(e.eng.appActive);  // OnActivateApp(TRUE) right after the CWindow constructor: +0xac 1
        e.run("CO^ENABLENOTIFY(TRUE)");
        // WM_ACTIVATEAPP off as the host (or a movie's focus line) hands it: 0x100ea390 -> onFocusOff 0x100d32b0 ->
        // notify(4), the screen's part before the mouse's (CMC_Mouse::reset releases the clip)
        auto& in = e.eng.input();
        in.setClipRect({10, 10, 100, 100});
        bool clipAtSignal = false;
        e.eng.input().activateScreen = [&](bool a) {
            e.eng.activateApp(a);
            clipAtSignal = in.clipOn;
        };
        in.onActivateApp(false);
        CHECK(e.run("L").s == "f");
        CHECK(clipAtSignal);  // still clipped while the screen heard it
        CHECK_FALSE(in.clipOn);
        CHECK_FALSE(in.windowActive);  // CWindow::Tick 0x100e9ae0 runs nothing now
        in.onActivateApp(false);  // the same state: nothing
        in.onActivateApp(true);
        CHECK(e.run("L").s == "fn");
        CHECK(in.windowActive);
        CHECK(in.clipOn);
    }
    engine::setGame("rikn");
}

TEST_CASE("riu / risp: OnActivateApp 0x100a45d0 / 0x10062a90 sets the flag only, no screen call") {
    for (const char* g : {"riu", "risp"}) {
        REQUIRE(engine::setGame(g));
        {
            CoEnv e({"OBJECT=L", "L:TYPE=STRING", "CO:ONINITIALUPDATE={L^SET([L+\"i\"]);}"});
            e.run("CO^ENABLENOTIFY(TRUE)");
            e.eng.input().onActivateApp(false);
            CHECK_FALSE(e.eng.appActive);
            CHECK_FALSE(e.eng.input().windowActive);
            e.eng.input().onActivateApp(true);
            CHECK(e.eng.appActive);
            CHECK(e.run("L").s == "");
        }
    }
    engine::setGame("rikn");
}

TEST_CASE("ric: OnActivateApp 0x100e1600 calls the screen whatever the state was") {
    REQUIRE(engine::setGame("ric"));
    {
        CoEnv e({"OBJECT=L", "L:TYPE=STRING", "CO:ONWINDOWFOCUSON={L^SET([L+\"n\"]);}",
                 "CO:ONWINDOWFOCUSOFF={L^SET([L+\"f\"]);}"});
        e.run("CO^ENABLENOTIFY(TRUE)");
        e.eng.activateApp(true);
        e.eng.activateApp(false);
        e.eng.activateApp(false);
        CHECK(e.run("L").s == "nff");
    }
    engine::setGame("rikn");
}

TEST_CASE("CANVAS_OBSERVER scene background: CColor(7,7,7) screen without BACKGROUND (0x100284b0, 0x10004291)") {
    CoEnv e({});
    objects::setBackgroundFill(e.cv(), 0x0020);
    gfx::Surface* b = e.cv().background();
    REQUIRE(b);
    CHECK(b->w == e.cv().width);
    CHECK(b->h == e.cv().height);
    CHECK(b->px[0] == 0x0020);
    CHECK(b->px.back() == 0x0020);
    CHECK(e.cv().backgroundX() == 0);
    // through the scene: no BACKGROUND fills, a file is copied, a missing file keeps it
    struct CoScene : engine::SceneBase {
        using SceneBase::SceneBase;
        using SceneBase::applyBackground;
    };
    CoScene sc(e.eng, "SC", objects::TScene, nullptr);
    e.cv().clearBackground();
    sc.applyBackground();
    REQUIRE(e.cv().background());
    CHECK(e.cv().background()->px[123] == 0x0020);  // ((7 >> 3) << 6 | 7 >> 2) << 5 | 7 >> 3
    sc.background = kCoMapa11;
    sc.applyBackground();
    auto m = coBmp(kCoMapa11);
    REQUIRE(e.cv().background());
    CHECK(e.cv().background()->w == 20);
    CHECK(e.cv().background()->px == m->px);
    sc.background = "$DANE\\NOPE.IMG";
    sc.applyBackground();
    CHECK(e.cv().background()->px == m->px);
}

TEST_CASE("CANVAS_OBSERVER REDRAW: Invalidate and an immediate window redraw, null result (0x100021a3)") {
    CoEnv e({});
    CHECK(e.run("CO^REDRAW()").type == script::VType::None);
    CHECK(e.cv().items().empty());
}

#ifdef BLOOMOO_GAME_DIR
TEST_CASE("CANVAS_OBSERVER REDRAW: CWindow::Redraw(false) 0x10002ff4 redraws at once only while the app is active") {
    auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_covmedia_co3";
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
    platform::vfs().putDir("t");  // the game's folder the saves go into
    CoEnv e(coImage("K", kCoKropa, true, 1));
    CHECK_FALSE(e.cv().lastFrame);
    e.eng.activateApp(false);
    e.run("CO^REDRAW()");  // +0xc4 is 0: nothing drawn
    CHECK_FALSE(e.cv().lastFrame);
    e.eng.activateApp(true);
    e.run("CO^REDRAW()");
    REQUIRE(e.cv().lastFrame);
    auto k = coBmp(kCoKropa);
    CHECK(e.cv().lastFrame->w == 800);
    CHECK(e.cv().lastFrame->px[(size_t)(56 + 6) * 800 + 97 + 6] == k->px[6 * 13 + 6]);
    // a SAVE right after sees the moved image
    e.run("K^SETPOSITION(0,0)");
    e.run("CO^REDRAW()");
    e.run("CO^SAVE(\"$t\\r.img\")");
    auto f = formats::loadImg(*platform::vfs().read("t/r.img"));
    REQUIRE(f);
    CHECK(f->bmp.px[6 * 800 + 6] == k->px[6 * 13 + 6]);
}

TEST_CASE("CANVAS_OBSERVER SAVE: the frame __redraw last drew (+0x15c), not the current state; none before the first") {
    auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_covmedia_co4";
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
    platform::vfs().putDir("t");  // the game's folder the saves go into
    CoEnv e(coImage("K", kCoKropa, true, 1));
    e.run("CO^SAVE(\"$t\\none.img\")");  // Copy(null) 0x100042fa in the dll
    CHECK_FALSE(platform::vfs().read("t/none.img"));
    gfx::Surface screen;
    screen.resize(800, 600);
    e.cv().render(screen);
    e.run("K^SETPOSITION(0,0)");  // not drawn yet
    e.run("CO^SAVE(\"$t\\last.img\")");
    auto f = formats::loadImg(*platform::vfs().read("t/last.img"));
    REQUIRE(f);
    CHECK(f->bmp.px == screen.px);
}

TEST_CASE("CANVAS_OBSERVER SETBACKGROUND img / psd / ann: CImageFile::Load 0x10007a63 (CImage, CPSD, CAnimo)") {
    auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_covmedia_co5";
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
    platform::vfs().putDir("t");  // the game's folder the saves go into
    // .img (CImage::Load 0x100c1820); a .jpg name is no ".IMG" for CImage::Load(CXString, bool) and
    // goes to the JPEG decoder (test_cov_image.cpp)
    platform::vfs().put("t/M.IMG", *platform::vfs().read(engine::resolveFile(kCoMapa11, "")));
    CoEnv e({});
    e.run("CO^SETBACKGROUND(\"$t\\M.IMG\")");
    REQUIRE(e.cv().background());
    CHECK(e.cv().background()->px == coBmp(kCoMapa11)->px);
    CHECK(e.cv().background()->w == 20);
    // .psd: the CPSD has no pixels of its own, a 0 x 0 background (file or not)
    e.run("CO^SETBACKGROUND(\"$t\\nope.psd\")");
    REQUIRE(e.cv().background());
    CHECK(e.cv().background()->w == 0);
    CHECK(e.cv().background()->h == 0);
    // .ann: the first event's first frame at its own position, in a surface of its size
    e.run("CO^SETBACKGROUND(\"$COMMON\\CURSOR.ANN\")");
    REQUIRE(e.cv().background());
    objects::Animo an(&e.scene, nullptr);
    an.load("$COMMON\\CURSOR.ANN", true);
    REQUIRE(an.currentBitmap());
    CHECK(e.cv().background()->w == an.gfxWidth());
    CHECK(e.cv().background()->h == an.gfxHeight());
    gfx::Surface want;
    want.resize(an.gfxWidth(), an.gfxHeight());
    an.redrawInto(want);
    CHECK(e.cv().background()->px == want.px);
    e.run("CO^SETBACKGROUND(\"$t\\nope.ann\")");  // a load error keeps it
    CHECK(e.cv().background()->w == an.gfxWidth());
}
#endif

TEST_CASE("CANVAS_OBSERVER GETBPP: CRefreshScreen+0x48, 16 (getBpp 0x10005fd8)") {
    CoEnv e({});
    auto v = e.run("CO^GETBPP()");
    CHECK(v.type == script::VType::Int);
    CHECK(v.i == 16);
}

TEST_CASE("CANVAS_OBSERVER SETBKGPOS: setPosition on the background, no background is a no-op (0x100041b5)") {
    CoEnv e({});
    CHECK(e.run("CO^SETBKGPOS(5,6)").type == script::VType::None);  // the dll calls through null here
    CHECK(e.cv().backgroundX() == 0);
    formats::Bitmap b;
    b.w = b.h = 4;
    b.px.assign(16, 1);
    objects::setBackgroundCopy(e.cv(), b, 0, 0);
    e.run("CO^SETBKGPOS(5,6)");
    CHECK(e.cv().backgroundX() == 5);
    CHECK(e.cv().backgroundY() == 6);
    e.run("CO^SETBKGPOS(-2,1)");  // set, not moved
    CHECK(e.cv().backgroundX() == -2);
    CHECK(e.cv().backgroundY() == 1);
}

#ifdef BLOOMOO_GAME_DIR

TEST_CASE("CANVAS_OBSERVER ADD: priority 1000, or integer argument 0 with two arguments (add 0x10001712)") {
    CoEnv e(coImage("K", kCoKropa));
    auto* k = e.obj<objects::Image>("K");
    REQUIRE(k);
    CHECK_FALSE(e.cv().contains(k));
    CHECK(e.run("CO^ADD(\"K\")").type == script::VType::None);
    CHECK(e.cv().priority(k) == 1000);
    e.run("CO^ADD(\"K\",5)");  // already there: put ignores it
    CHECK(e.cv().priority(k) == 1000);
    e.run("CO^REMOVE(\"K\")");
    e.run("CO^ADD(\"K\",5)");  // argument 0 ("K") read as the integer, 5 unused
    CHECK(e.cv().priority(k) == script::Value::ofStr("K").toInt());
    CHECK(e.cv().priority(k) != 5);
    e.run("CO^ADD(\"NOPE\")");  // null object: put returns
    CHECK(e.cv().items().size() == 1);
}

TEST_CASE("CANVAS_OBSERVER REMOVE: operator>> on the named object, unknown ignored (remove 0x10001c08)") {
    CoEnv e(coCat(coImage("K", kCoKropa, true, 3), coImage("L", kCoMapa11, true, 4)));
    auto* k = e.obj<objects::Image>("K");
    REQUIRE(e.cv().contains(k));
    CHECK(e.run("CO^REMOVE(\"K\")").type == script::VType::None);
    CHECK_FALSE(e.cv().contains(k));
    CHECK(e.cv().items().size() == 1);
    e.run("CO^REMOVE(\"NOPE\")");
    CHECK(e.cv().items().size() == 1);
}

TEST_CASE("CANVAS_OBSERVER SETBACKGROUND: a file is drawn at its position into a surface of its size") {
    CoEnv e({});
    // MAPA11 sits at 0,0: an exact copy, surface position 0
    CHECK(e.run("CO^SETBACKGROUND(" + coStr(kCoMapa11) + ")").type == script::VType::None);
    auto m = coBmp(kCoMapa11);
    gfx::Surface* b = e.cv().background();
    REQUIRE(b);
    CHECK(b->w == 20);
    CHECK(b->h == 15);
    CHECK(b->px == m->px);
    CHECK(e.cv().backgroundX() == 0);
    // KROPA is 13x13 at 97,56: Redraw puts it at 97,56 inside a 13x13 surface, all of it outside
    e.run("CO^SETBACKGROUND(" + coStr(kCoKropa) + ")");
    b = e.cv().background();
    REQUIRE(b);
    CHECK(b->w == 13);
    CHECK(b->h == 13);
    CHECK(std::all_of(b->px.begin(), b->px.end(), [](uint16_t p) { return p == 0; }));
    CHECK(e.cv().backgroundX() == 0);
    CHECK(e.cv().backgroundY() == 0);
    // a load error keeps the old surface; no known extension has no object (dll: null read)
    e.run("CO^SETBACKGROUND(\"$DANE\\GAME\\NOPE.IMG\")");
    CHECK(e.cv().background()->w == 13);
    e.run("CO^SETBACKGROUND(\"NOPE\")");
    CHECK(e.cv().background()->w == 13);
}

TEST_CASE("CANVAS_OBSERVER SETBACKGROUND: an object is copied once (CBackgroundManager::SetBackground 0x1000523b)") {
    CoEnv e(coImage("P", kCoMapa12, true, 2));
    auto src = coBmp(kCoMapa12);
    e.run("P^SETPOSITION(3,2)");
    e.run("CO^SETBACKGROUND(\"P\")");
    gfx::Surface* b = e.cv().background();
    REQUIRE(b);
    CHECK(b->w == 20);
    CHECK(b->h == 15);
    for (int y = 0; y < 15; y++)
        for (int x = 0; x < 20; x++) {
            uint16_t want = (x >= 3 && y >= 2) ? src->px[(size_t)(y - 2) * 20 + (x - 3)] : 0;
            CHECK(b->px[(size_t)y * 20 + x] == want);
        }
    auto before = b->px;
    e.run("P^SETPOSITION(0,0)");  // a copy: the object moving does not reach it
    e.run("P^HIDE()");
    CHECK(e.cv().background()->px == before);
    // the object stays an ordinary canvas item
    CHECK(e.cv().contains(e.obj<objects::Image>("P")));
}

TEST_CASE("CANVAS_OBSERVER MOVEBKG: an object background moves too, no background is a no-op (0x100058bc)") {
    CoEnv e(coImage("P", kCoMapa12));
    CHECK(e.run("CO^MOVEBKG(3,4)").type == script::VType::None);  // the dll calls through null
    CHECK(e.cv().backgroundX() == 0);
    e.run("CO^SETBACKGROUND(\"P\")");
    e.run("CO^MOVEBKG(3,-4)");
    e.run("CO^MOVEBKG(3,-4)");
    CHECK(e.cv().backgroundX() == 6);
    CHECK(e.cv().backgroundY() == -8);
}

TEST_CASE("CANVAS_OBSERVER PASTE: draws into an object background copy, object unchanged (0x10001893)") {
    CoEnv e(coCat(coImage("P", kCoMapa12), coImage("Q", kCoMapa11)));
    e.run("CO^PASTE(\"Q\",0,0)");  // no background: nothing (dll: redraw into null)
    e.run("CO^SETBACKGROUND(\"P\")");
    auto p = coBmp(kCoMapa12);
    auto q = coBmp(kCoMapa11);
    CHECK(e.run("CO^PASTE(\"Q\",5,1)").type == script::VType::None);
    gfx::Surface* b = e.cv().background();
    REQUIRE(b);
    for (int y = 0; y < 15; y++)
        for (int x = 0; x < 20; x++) {
            uint16_t want = (x >= 5 && y >= 1) ? q->px[(size_t)(y - 1) * 20 + (x - 5)] : p->px[(size_t)y * 20 + x];
            CHECK(b->px[(size_t)y * 20 + x] == want);
        }
    CHECK(e.run("Q^GETPOSITIONX()").i == 0);
    CHECK(e.obj<objects::Image>("P")->bitmap()->px == p->px);  // the object's own bitmap untouched
}

TEST_CASE("CANVAS_OBSERVER SAVE: the last drawn surface as an uncompressed PIK file, DLL crop (0x10002aa9)") {
    auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_covmedia_co";
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
    platform::vfs().putDir("t");  // the game's folder the saves go into
    CoEnv e(coImage("K", kCoKropa, true, 1));
    e.run("CO^SETBACKGROUND(" + coStr(kCoMapa11) + ")");
    gfx::Surface screen;
    screen.resize(e.cv().width, e.cv().height);
    e.cv().render(screen);

    CHECK(e.run("CO^SAVE(\"$t\\a.img\")").type == script::VType::None);
    auto d = platform::vfs().read("t/a.img");
    REQUIRE(d);
    CHECK(d->compare(0, 4, std::string("PIK\0", 4)) == 0);
    CHECK((uint8_t)(*d)[12] == 16);  // bpp field
    auto f = formats::loadImg(*d);
    REQUIRE(f);
    CHECK(f->packed.compression == 0);
    CHECK(f->x == 0);
    CHECK(f->y == 0);
    CHECK(f->bmp.w == 800);
    CHECK(f->bmp.h == 600);
    CHECK(f->bmp.px == screen.px);
    CHECK(d->size() == 0x28 + 800 * 600 * 2);

    // scale factors only land in +0x148 / +0x14c; the rect crops to (x0..800, y0..600)
    e.run("CO^SAVE(\"$t\\b.img\",0.5,2.0,2,3,800,600)");
    f = formats::loadImg(*platform::vfs().read("t/b.img"));
    REQUIRE(f);
    CHECK(f->bmp.w == 798);
    CHECK(f->bmp.h == 597);
    CHECK(f->x == 0);  // crop does not move it
    CHECK(f->bmp.px[0] == screen.px[(size_t)3 * 800 + 2]);
    CHECK(f->bmp.px[(size_t)596 * 798 + 797] == screen.px[(size_t)599 * 800 + 799]);

    // a smaller rect still runs to the right / bottom edge (crop's max), the dll overflows its buffer
    e.run("CO^SAVE(\"$t\\c.img\",1.0,1.0,100,50,110,60)");
    f = formats::loadImg(*platform::vfs().read("t/c.img"));
    REQUIRE(f);
    CHECK(f->bmp.w == 700);
    CHECK(f->bmp.h == 550);
    // a zero width rect: no crop
    e.run("CO^SAVE(\"$t\\d.img\",1.0,1.0,5,5,5,60)");
    f = formats::loadImg(*platform::vfs().read("t/d.img"));
    REQUIRE(f);
    CHECK(f->bmp.w == 800);
}

#endif

// ---- SEQUENCE / SOUND / TIMER ----------------------------------------------------

namespace {
std::string sstWav(int ms, int rate = 22050) {
    int frames = rate * ms / 1000;
    std::string d = "RIFF";
    auto put32 = [&](uint32_t v) {
        for (int i = 0; i < 4; i++) d += (char)((v >> (8 * i)) & 0xff);
    };
    auto put16 = [&](uint16_t v) {
        d += (char)(v & 0xff);
        d += (char)(v >> 8);
    };
    put32(36 + frames * 2);
    d += "WAVEfmt ";
    put32(16);
    put16(1);
    put16(1);
    put32(rate);
    put32(rate * 2);
    put16(2);
    put16(16);
    d += "data";
    put32(frames * 2);
    d.append((size_t)frames * 2, '\0');
    return d;
}

void sstFresh() {
    auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_media_sst";
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
    platform::vfs().putDir("t");  // the game's folder the saves go into
}

struct SstEnv {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    objects::Variable* log;
    SstEnv() {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        auto lv = std::make_unique<objects::Variable>(&scene, "LOG", script::VType::Str);
        log = static_cast<objects::Variable*>(scene.adopt(std::move(lv)));
    }
    void load(const std::vector<std::string>& lines) {
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
        eng.initObjects(eng.createObjects(&scene, f));
    }
    void tick(int ms) {
        clk.t += ms;
        eng.timers().poll();
        eng.anims().domodal();
        eng.sounds().domodal();
    }
    std::string logged() const { return log->value().s; }
    script::Value run(const std::string& s) { return script::runText(s, ctx); }
    engine::SoundPlayer* player(const char* n) { return static_cast<objects::Sound*>(scene.getObject(n))->player(); }
    std::string sig(const std::string& obj, const std::string& s, const std::string& mark) {
        return obj + ":" + s + "={LOG^SET([LOG+\"" + mark + "\"]);}";
    }
};

// runs fn in a child with strict mode on; true when it aborted (strictCrash)
bool sstAbortsInStrictMode(const std::function<void()>& fn) {
    std::fflush(stdout);
    std::fflush(stderr);
    pid_t pid = fork();
    if (pid == 0) {
        std::signal(SIGABRT, SIG_DFL);
        std::freopen("/dev/null", "w", stderr);  // keep the FILE alive: strictCrash still prints to it
        objects::strictMode() = true;
        fn();
        _exit(0);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return WIFSIGNALED(st) && WTERMSIG(st) == SIGABRT;
}

TEST_CASE("CANVAS_OBSERVER ENABLENOTIFY without an argument reads past the vector (getParameter 0x1000605f)") {
    // N 0x1004cc40: vtable 0x34 getParameterBool 0x10005f10 -> getParameter 0x1000605f, index 0
    CHECK(sstAbortsInStrictMode([] {
        CoEnv e({});
        e.run("CO^ENABLENOTIFY()");
    }));
    CHECK_FALSE(sstAbortsInStrictMode([] {
        CoEnv e({});
        e.run("CO^ENABLENOTIFY(TRUE)");
    }));
    // the guard: false
    CoEnv e({});
    e.run("CO^ENABLENOTIFY(TRUE)");
    e.run("CO^ENABLENOTIFY()");
    CHECK_FALSE(objects::canvasNotify(e.cv()));
}

// one SOUND with every signal logged: s started, f finished, r resumed
SstEnv& sstSound(SstEnv& e, int ms = 100) {
    sstFresh();
    platform::vfs().put("wavs/beep.wav", sstWav(ms));
    platform::vfs().put("wavs/long.wav", sstWav(400));
    e.load({"OBJECT=SND", "SND:TYPE=SOUND", "SND:FILENAME=BEEP.WAV", e.sig("SND", "ONSTARTED", "s"),
            e.sig("SND", "ONFINISHED", "f"), e.sig("SND", "ONRESUMED", "r")});
    return e;
}

std::shared_ptr<engine::AnnData> sstTalkAnn() {
    auto d = std::make_shared<engine::AnnData>();
    formats::AnnImage im;
    im.w = im.h = 1;
    d->file.images.push_back(im);
    auto ev = [&](const char* name, int frames) {
        formats::AnnEvent e;
        e.name = name;
        e.raw.assign(0x43, 0);
        e.raw[0x20] = (uint8_t)frames;
        e.raw[0x36] = 0xff;
        for (int i = 0; i < frames; i++) {
            e.imageIndex.push_back(0);
            formats::AnnFrameRef r;
            e.frames.push_back(r);
        }
        d->file.events.push_back(e);
    };
    ev("GADA_START", 1);
    ev("GADA_1", 2);
    ev("GADA_STOP", 1);
    return d;
}

// TEST: parameter mode over two SPEAKING children A (300 ms) and B (100 ms) and a random
// group R holding C (100 ms); every signal logged
struct SstSeq {
    SstEnv e;
    objects::Animo* an = nullptr;
    explicit SstSeq(const std::string& mode = "PARAMETER") {
        sstFresh();
        platform::vfs().put("wavs/talk1.wav", sstWav(300));
        platform::vfs().put("wavs/talk2.wav", sstWav(100));
        platform::vfs().put("t/test.seq",
                              "NAME = TEST\r\nTEST:TYPE = SEQUENCE\r\nTEST:MODE = " + mode +
                                  "\r\nTEST:SEQEVENT:FIRST = 1\r\nTEST:SEQEVENT:SECOND = 2\r\n"
                                  "TEST:SEQEVENT:THIRD = 3\r\nTEST:SEQEVENT:PICK = x\r\n\r\n"
                                  "NAME = A\r\nA:TYPE = SPEAKING\r\nA:ANIMOFN = AN\r\nA:PREFIX = GADA\r\n"
                                  "A:WAVFN = TALK1\r\nA:STARTING = TRUE\r\nA:ENDING = TRUE\r\nA:ADD TEST\r\n\r\n"
                                  "NAME = B\r\nB:TYPE = SPEAKING\r\nB:ANIMOFN = AN\r\nB:PREFIX = GADA\r\n"
                                  "B:WAVFN = TALK2\r\nB:STARTING = TRUE\r\nB:ENDING = TRUE\r\nB:ADD TEST\r\n\r\n"
                                  "NAME = R\r\nR:TYPE = SEQUENCE\r\nR:MODE = RANDOM\r\nR:ADD TEST\r\n\r\n"
                                  "NAME = C\r\nC:TYPE = SPEAKING\r\nC:ANIMOFN = AN\r\nC:PREFIX = GADA\r\n"
                                  "C:WAVFN = TALK2\r\nC:STARTING = TRUE\r\nC:ENDING = TRUE\r\nC:ADD R\r\n");
        auto a = std::make_unique<objects::Animo>(&e.scene, nullptr);
        a->setName("AN");
        an = static_cast<objects::Animo*>(e.scene.adopt(std::move(a)));
        an->attachPlayer(sstTalkAnn());
        an->fps = 10;
        an->visible = true;
        e.eng.anims().add(an);
        e.load({"OBJECT=SQ", "SQ:TYPE=SEQUENCE", "SQ:FILENAME=$T\\TEST.SEQ", e.sig("SQ", "ONSTARTED", "<"),
                e.sig("SQ", "ONFINISHED", ">"), e.sig("SQ", "ONSTARTED^A", "a"), e.sig("SQ", "ONFINISHED^A", "A"),
                e.sig("SQ", "ONSTARTED^B", "b"), e.sig("SQ", "ONFINISHED^B", "B"), e.sig("SQ", "ONSTARTED^R", "r"),
                e.sig("SQ", "ONFINISHED^R", "R"), e.sig("SQ", "ONSTARTED^C", "c"), e.sig("SQ", "ONFINISHED^C", "C"),
                e.sig("SQ", "ONFINISHED^FIRST", "!")});
    }
    objects::Sequence* sq() { return static_cast<objects::Sequence*>(e.scene.getObject("SQ")); }
    objects::SeqGroup* root() { return static_cast<objects::SeqGroup*>(sq()->root()); }
    objects::SeqNode* child(const char* n) { return root()->find(n); }
    void runOut() {
        for (int i = 0; i < 200 && e.run("SQ^ISPLAYING()").b; i++) e.tick(50);
    }
};
}

// ---- SOUND -------------------------------------------------------------------------

TEST_CASE("SOUND signals: ONINIT ONDONE ONSIGNAL ONSTARTED ONFINISHED ONRESUMED (getBehavioursList 0x1000272f)") {
    objects::Sound s(nullptr, nullptr);
    CHECK(s.signalNames() ==
          std::vector<std::string>{"ONINIT", "ONDONE", "ONSIGNAL", "ONSTARTED", "ONFINISHED", "ONRESUMED"});
}

TEST_CASE("SOUND PLAY: from the start, ONSTARTED, null result (case 1, CSound4::play 0x10005e2a)") {
    SstEnv e;
    sstSound(e);
    CHECK(e.run("SND^PLAY()").isNull());
    CHECK(e.logged() == "s");
    e.tick(60);
    e.run("SND^PLAY()");  // restarts: the old position is dropped
    e.tick(60);
    CHECK(e.run("SND^ISPLAYING()").b);
    e.tick(40);
    CHECK(e.logged() == "ssf");
}

TEST_CASE("SOUND STOP: bool argument, TRUE without one, finish on the next pass (stop 0x10005b64)") {
    SstEnv e;
    sstSound(e);
    e.run("SND^PLAY()");
    CHECK(e.run("SND^STOP()").isNull());
    CHECK_FALSE(e.run("SND^ISPLAYING()").b);
    CHECK(e.logged() == "s");
    e.tick(1);
    CHECK(e.logged() == "sf");
    e.run("SND^PLAY()");
    e.run("SND^STOP(FALSE)");
    e.tick(1);
    CHECK(e.logged() == "sfs");
    e.run("SND^PLAY()");
    e.run("SND^STOP(TRUE)");
    e.tick(1);
    CHECK(e.logged() == "sfssf");
}

TEST_CASE("SOUND PAUSE: only while playing, position kept, no signal (case 3, CSound4::pause 0x10005f97)") {
    SstEnv e;
    sstSound(e);
    CHECK(e.run("SND^PAUSE()").isNull());  // not playing: nothing
    e.run("SND^RESUME()");
    CHECK(e.logged() == "");
    e.run("SND^PLAY()");
    e.tick(30);
    e.run("SND^PAUSE()");
    CHECK_FALSE(e.run("SND^ISPLAYING()").b);
    e.tick(1000);
    CHECK(e.logged() == "s");  // the manager skips a paused sound
    CHECK(e.player("SND")->isPaused());
}

TEST_CASE("SOUND RESUME: a paused sound plays on with ONRESUMED (case 4, CSound4::resume 0x1000346d)") {
    SstEnv e;
    sstSound(e);
    e.run("SND^PLAY()");
    e.tick(30);
    e.run("SND^PAUSE()");
    e.tick(500);
    CHECK(e.run("SND^RESUME()").isNull());
    CHECK(e.logged() == "sr");
    // 2205 frames; the pause at 30 ms kept frame 661 (661.5 cut), so 1544 frames are left:
    // 70.02 ms, still playing at 70
    e.tick(70);
    CHECK(e.run("SND^ISPLAYING()").b);
    e.tick(1);
    CHECK(e.logged() == "srf");
    e.run("SND^RESUME()");  // not paused: nothing
    CHECK(e.logged() == "srf");
}

TEST_CASE("SOUND PAUSE keeps the play cursor in bytes, RESUME goes on from that frame (CSound4 N 0x100edb70 / 0x100ee400)") {
    // fixed; reachable in RiKN: SCENE PAUSE (bdusa, kolej, wykopaliska) pauses every playing sound.
    // pause: GetCurrentPosition (buffer vt 0x10) into +0x94; Play: SetCurrentPosition(+0x94) (vt 0x34)
    SstEnv e;
    sstSound(e);
    e.run("SND^PLAY()");
    e.tick(30);
    e.run("SND^PAUSE()");
    // 30 ms at 22050 Hz: 661.5 frames, the cursor on frame 661, 2 bytes a frame
    CHECK(e.player("SND")->keptPosition() == 661 * 2);
    e.run("SND^RESUME()");
    e.tick(10);
    e.run("SND^PAUSE()");
    // 661 + 220.5: frame 881
    CHECK(e.player("SND")->keptPosition() == 881 * 2);
    e.run("SND^RESUME()");
    // 2205 - 881 = 1324 frames: 60.04 ms, the end once 881 * 1000 + t * 22050 reaches 2205000
    e.tick(60);
    CHECK(e.run("SND^ISPLAYING()").b);
    e.tick(1);
    CHECK_FALSE(e.run("SND^ISPLAYING()").b);
}

TEST_CASE("SOUND LOAD: string argument, bool result, a paused sound stays paused (load 0x10002c52)") {
    SstEnv e;
    sstSound(e);
    CHECK(e.run("SND^LOAD(\"$WAVS\\LONG.WAV\")").type == script::VType::Bool);
    CHECK(e.run("SND^LOAD(\"$WAVS\\LONG.WAV\")").b);
    CHECK_FALSE(e.run("SND^LOAD(\"NOPE.WAV\")").b);
    // the name opens as given (CFile::Open, current directory), not in the wavs folder
    CHECK_FALSE(e.run("SND^LOAD(\"LONG.WAV\")").b);
    e.run("SND^LOAD(\"$WAVS\\BEEP.WAV\")");
    e.run("SND^PLAY()");
    e.tick(50);
    e.run("SND^PAUSE()");
    // CSound4::Load 0x10003634 keeps +0x1c: RESUME plays the new file from the kept spot
    e.run("SND^LOAD(\"$WAVS\\LONG.WAV\")");
    e.run("SND^RESUME()");
    CHECK(e.logged() == "sr");
    e.tick(300);
    CHECK(e.run("SND^ISPLAYING()").b);  // 400 ms file from 50 ms
    // +0x94 is the bytes of frame 1102 (1102.5 cut): 7718 frames left, 350.02 ms
    e.tick(50);
    CHECK(e.logged() == "sr");
    e.tick(1);
    CHECK(e.logged() == "srf");
    // loading while playing: the new buffer never started, so the next pass finishes it
    e.run("SND^PLAY()");
    e.run("SND^LOAD(\"$WAVS\\BEEP.WAV\")");
    CHECK_FALSE(e.run("SND^ISPLAYING()").b);
    e.tick(1);
    CHECK(e.logged() == "srfsf");
}

TEST_CASE("SOUND: the file is decoded by the first PLAY unless PRELOAD (CSound4 0x10002ce3 from initSound at 0x1008a723, Play 0x10005bf5)") {
    SstEnv e;
    sstFresh();
    platform::vfs().put("wavs/beep.wav", sstWav(100));
    platform::vfs().put("wavs/beep2.wav", sstWav(100));
    e.load({"OBJECT=A", "A:TYPE=SOUND", "A:FILENAME=BEEP.WAV", "OBJECT=B", "B:TYPE=SOUND", "B:FILENAME=BEEP2.WAV",
            "B:PRELOAD=TRUE"});
    CHECK_FALSE(e.player("A")->hasBuffer());
    CHECK(e.player("B")->hasBuffer());
    e.run("A^PLAY()");
    CHECK(e.player("A")->hasBuffer());
    CHECK(e.run("A^ISPLAYING()").b);
}

TEST_CASE("SOUND FLUSHAFTERPLAYED: +0x8f, the buffer released after the end, the next PLAY decodes again (OnWAVFinished 0x100064f1)") {
    SstEnv e;
    sstFresh();
    platform::vfs().put("wavs/beep.wav", sstWav(100));
    platform::vfs().put("wavs/beep2.wav", sstWav(100));
    e.load({"OBJECT=A", "A:TYPE=SOUND", "A:FILENAME=BEEP.WAV", "A:PRELOAD=TRUE", "A:FLUSHAFTERPLAYED=TRUE",
            e.sig("A", "ONFINISHED", "f"), "OBJECT=B", "B:TYPE=SOUND", "B:FILENAME=BEEP2.WAV", "B:PRELOAD=TRUE"});
    e.run("A^PLAY()");
    e.run("B^PLAY()");
    e.tick(150);
    CHECK(e.logged() == "f");
    CHECK_FALSE(e.player("A")->hasBuffer());
    CHECK(e.player("B")->hasBuffer());
    e.run("A^PLAY()");
    CHECK(e.run("A^ISPLAYING()").b);
}

TEST_CASE("SOUND LOAD: a fresh buffer at full volume, the asked volume (+0x6c) kept (CSound4::Load 0x10003634 / load 0x10003dc3)") {
    SstEnv e;
    sstSound(e);
    e.run("SND^PLAY()");
    e.run("SND^SETVOLUME(400)");  // -1600 cb on the buffer
    // LOAD opens the name as given (CFile::Open), so the wavs folder is spelled out
    e.run("SND^LOAD(\"$WAVS\\BEEP.WAV\")");
    CHECK(e.player("SND")->volume() == -1600);
    CHECK(e.player("SND")->hasData());
    e.run("SND^SETPAN(800)");     // the new buffer takes it
    CHECK(e.player("SND")->pan() == 800);
}

TEST_CASE("SOUND SETVOLUME: ((v - 800) * 3200) / 800 cb, -3100 and below silent (setVolume 0x100066db)") {
    SstEnv e;
    sstSound(e);
    CHECK(e.run("SND^SETVOLUME(1000)").isNull());
    CHECK(e.player("SND")->volume() == 800);
    e.run("SND^SETVOLUME(800)");
    CHECK(e.player("SND")->volume() == 0);
    e.run("SND^SETVOLUME(25)");  // -3100
    CHECK(e.player("SND")->volume() == -10000);
    e.run("SND^SETVOLUME(26)");  // -3096
    CHECK(e.player("SND")->volume() == -3096);
    e.run("SND^SETVOLUME(0)");
    CHECK(e.player("SND")->volume() == -10000);
}

TEST_CASE("SOUND SETPAN: (v - 400) * 3200 / 1600, from +-3100 on fully one side (setPanning 0x100035cb)") {
    SstEnv e;
    sstSound(e);
    CHECK(e.run("SND^SETPAN(400)").isNull());
    CHECK(e.player("SND")->pan() == 0);
    e.run("SND^SETPAN(1000)");  // 1200
    CHECK(e.player("SND")->pan() == 1200);
    e.run("SND^SETPAN(1949)");  // 3098
    CHECK(e.player("SND")->pan() == 3098);
    e.run("SND^SETPAN(1950)");  // 3100
    CHECK(e.player("SND")->pan() == 10000);
    e.run("SND^SETPAN(-1150)");  // -3100
    CHECK(e.player("SND")->pan() == -10000);
    e.run("SND^SETPAN(-1149)");  // -3098
    CHECK(e.player("SND")->pan() == -3098);
    e.run("SND^SETPAN(399)");  // -3200 / 800 / 2
    CHECK(e.player("SND")->pan() == -2);
}

TEST_CASE("SOUND SETFREQ: the raw hz to CSound4::setFrequency, the length follows (setFrequency 0x10001e47)") {
    SstEnv e;
    sstSound(e);
    CHECK(e.run("SND^SETFREQ(44100)").isNull());
    CHECK(e.player("SND")->frequency() == 44100);
    // no PRELOAD: no buffer yet, the value is only stored (+0x74) and the buffer Play makes
    // runs at the file's rate
    e.run("SND^PLAY()");
    e.tick(50);
    CHECK(e.run("SND^ISPLAYING()").b);
    e.run("SND^SETFREQ(44100)");  // now on the buffer
    e.run("SND^PLAY()");
    e.tick(50);
    CHECK_FALSE(e.run("SND^ISPLAYING()").b);  // twice the rate: 50 ms
    e.run("SND^SETFREQ(0)");                   // DSBFREQUENCY_ORIGINAL
    CHECK(e.player("SND")->frequency() == 0);
}

TEST_CASE("SOUND ISPLAYING: bool, inside its length and not paused (case 11, CSound4::IsPlaying 0x10007793)") {
    SstEnv e;
    sstSound(e);
    CHECK(e.run("SND^ISPLAYING()").type == script::VType::Bool);
    CHECK_FALSE(e.run("SND^ISPLAYING()").b);
    e.run("SND^PLAY()");
    CHECK(e.run("SND^ISPLAYING()").b);
    e.tick(99);
    CHECK(e.run("SND^ISPLAYING()").b);
    e.tick(1);
    CHECK_FALSE(e.run("SND^ISPLAYING()").b);
}

TEST_CASE("SOUND LOAD of a file under 12 bytes: FALSE, no buffer, PLAY sends nothing (CSound4::load 0x100edca0)") {
    SstEnv e;
    sstSound(e);
    // rikn's wavs/_pusty1.wav is 0 bytes
    platform::vfs().put("wavs/empty.wav", "");
    platform::vfs().put("wavs/short.wav", "RIFF\x04");
    CHECK_FALSE(e.run("SND^LOAD(\"$WAVS\\EMPTY.WAV\")").b);
    CHECK_FALSE(e.player("SND")->hasBuffer());
    CHECK(e.run("SND^PLAY()").isNull());
    CHECK_FALSE(e.player("SND")->hasBuffer());
    CHECK_FALSE(e.run("SND^ISPLAYING()").b);
    e.tick(200);
    CHECK(e.logged() == "");  // no ONSTARTED, no ONFINISHED
    CHECK_FALSE(e.run("SND^LOAD(\"$WAVS\\SHORT.WAV\")").b);
    // a real wav loads again and plays
    CHECK(e.run("SND^LOAD(\"$WAVS\\BEEP.WAV\")").b);
    e.run("SND^PLAY()");
    e.tick(100);
    CHECK(e.logged() == "sf");
}

TEST_CASE("CSound4::Play(bool): from 0, looping when asked, ONSTARTED, no manager finish, state kept (0x100ee4b0)") {
    engine::ManualClock clk;
    engine::SoundManager mgr;
    engine::SoundPlayer p(clk, nullptr, &mgr);
    std::string codes;
    p.addNotifier(&codes, [&](int c) { codes += std::to_string(c); });
    auto pcm = std::make_shared<audio::Pcm>();
    pcm->samples.assign(2205, 0);  // 100 ms at 22050
    p.setFile(pcm);
    CHECK_FALSE(p.hasBuffer());
    p.playLooped(true);  // the buffer loaded first
    CHECK(p.hasBuffer());
    CHECK(codes == "1");
    CHECK(p.state() == 0);
    CHECK_FALSE(p.active);
    clk.t += 1000;
    CHECK(p.isPlaying());  // DSBPLAY_LOOPING: on until stopped
    mgr.domodal();
    CHECK(codes == "1");
    p.playLooped(false);
    CHECK(codes == "11");
    clk.t += 99;
    CHECK(p.isPlaying());
    clk.t += 1;
    CHECK_FALSE(p.isPlaying());
    mgr.domodal();  // never added to the manager's play: no finish
    CHECK(codes == "11");
    p.stop(true);
    p.playLooped(true);
    CHECK(p.isPlaying());
    p.halt();
    CHECK_FALSE(p.isPlaying());
    // a file that does not load: nothing
    auto empty = std::make_shared<audio::Pcm>();
    empty->loads = false;
    p.setData(empty);
    p.playLooped(true);
    CHECK(codes == "111");
    CHECK_FALSE(p.isPlaying());
}

TEST_CASE("SOUND PAUSE without a buffer: RiKN calls through it (0x100edb70), RiKWA skips GetCurrentPosition (0x100edbf0)") {
    // a FLUSHAFTERPLAYED sound that played out: the buffer released, +0x1c still 1
    auto flushed = [](SstEnv& e) {
        sstFresh();
        platform::vfs().put("wavs/beep.wav", sstWav(100));
        e.load({"OBJECT=A", "A:TYPE=SOUND", "A:FILENAME=BEEP.WAV", "A:FLUSHAFTERPLAYED=TRUE", e.sig("A", "ONRESUMED", "r")});
        e.run("A^PLAY()");
        e.tick(150);
        REQUIRE_FALSE(e.player("A")->hasBuffer());
        REQUIRE(e.player("A")->state() == 1);
    };
    {
        SstEnv e;
        flushed(e);
        CHECK(sstAbortsInStrictMode([&] { e.run("A^PAUSE()"); }));
        e.run("A^PAUSE()");  // the guard: paused at 0
        CHECK(e.player("A")->isPaused());
    }
    REQUIRE(engine::setGame("rikwa"));
    struct Back {
        ~Back() { engine::setGame("rikn"); }
    } back;
    {
        SstEnv e;
        flushed(e);
        CHECK_FALSE(sstAbortsInStrictMode([&] { e.run("A^PAUSE()"); }));
        e.run("A^PAUSE()");
        CHECK(e.player("A")->isPaused());
        // RESUME loads the buffer again and plays from +0x94
        e.run("A^RESUME()");
        CHECK(e.logged() == "r");
        CHECK(e.player("A")->hasBuffer());
        CHECK(e.run("A^ISPLAYING()").b);
    }
    engine::setGame("rikn");
}

TEST_CASE("SOUND: a clone going deletes the shared CSound4, the original's next PLAY uses freed memory (~CMC_Sound 0x1008a9e0)") {
    SstEnv e;
    sstSound(e);
    auto* snd = static_cast<objects::Sound*>(e.scene.getObject("SND"));
    auto dropClone = [&] {
        auto c = snd->cloneObject();
        c->isClone = true;
        CHECK(static_cast<objects::Sound*>(c.get())->player() == snd->player());
    };
    // strict: freed with the clone, so the original's PLAY crashes
    CHECK(sstAbortsInStrictMode([&] {
        dropClone();
        e.run("SND^PLAY()");
    }));
    // a clone that stays frees nothing
    CHECK_FALSE(sstAbortsInStrictMode([&] {
        auto c = snd->cloneObject();
        c->isClone = true;
        e.run("SND^PLAY()");
    }));
    // the guard keeps it for the original
    dropClone();
    e.run("SND^PLAY()");
    e.tick(100);
    CHECK(e.logged() == "sf");
}

// ---- TIMER -------------------------------------------------------------------------

namespace {
struct SstTimer : SstEnv {
    SstTimer(const std::string& extra = "") {
        std::vector<std::string> l{"OBJECT=N", "N:TYPE=INTEGER", "OBJECT=T", "T:TYPE=TIMER", "T:ELAPSE=100",
                                   "T:ONTICK={N^INC();}"};
        if (!extra.empty()) l.push_back(extra);
        load(l);
    }
    int n() { return scene.getObject("N")->value().i; }
};
}

TEST_CASE("TIMER signals: ONINIT ONDONE ONSIGNAL ONTICK (getBehavioursList 0x10001a41)") {
    SstTimer e;
    CHECK(e.scene.getObject("T")->signalNames() == std::vector<std::string>{"ONINIT", "ONDONE", "ONSIGNAL", "ONTICK"});
}

TEST_CASE("TIMER ENABLE: only when disabled, ticks to 0 and the timer restarted (enable 0x10002720)") {
    SstTimer e("T:ENABLED=FALSE");
    e.tick(100);
    CHECK(e.n() == 0);
    CHECK(e.run("T^ENABLE()").isNull());
    e.tick(99);
    CHECK(e.n() == 0);
    e.tick(1);
    CHECK(e.n() == 1);
    e.tick(50);
    e.run("T^ENABLE()");  // already on: no restart
    e.tick(50);
    CHECK(e.n() == 2);
    CHECK(e.run("T^GETTICKS()").i == 2);
}

TEST_CASE("TIMER DISABLE: +0x50 cleared, count kept (case 2, disable 0x100077a7)") {
    SstTimer e;
    e.tick(100);
    CHECK(e.run("T^DISABLE()").isNull());
    e.tick(300);
    CHECK(e.n() == 1);
    CHECK(e.run("T^GETTICKS()").i == 1);
}

TEST_CASE("TIMER PAUSE: disabled, then CXTimer::pause over every timer (pause 0x1000153c)") {
    SstTimer e;
    e.tick(100);
    CHECK(e.run("T^PAUSE()").isNull());
    e.tick(500);
    CHECK(e.n() == 1);
    CHECK_FALSE(static_cast<objects::Timer*>(e.scene.getObject("T"))->enabled);
}

TEST_CASE("TIMER RESUME: only when disabled, enabled and CXTimer::resume (resume 0x1000296e)") {
    SstTimer e;
    e.tick(100);
    e.run("T^PAUSE()");
    e.tick(500);
    CHECK(e.run("T^RESUME()").isNull());
    CHECK(static_cast<objects::Timer*>(e.scene.getObject("T"))->enabled);
    for (int i = 0; i < 5; i++) e.tick(100);
    CHECK(e.n() > 1);
    CHECK(e.run("T^GETTICKS()").i == e.n());
}

TEST_CASE("TIMER GETTICKS: a new integer with +0x54 (case 5, getTick 0x10002e64)") {
    SstTimer e;
    CHECK(e.run("T^GETTICKS()").type == script::VType::Int);
    CHECK(e.run("T^GETTICKS()").i == 0);
    e.tick(100);
    e.tick(100);
    CHECK(e.run("T^GETTICKS()").i == 2);
}

TEST_CASE("TIMER RESET: CXTimer::reset then ticks 0 (reset 0x10005ec5)") {
    SstTimer e;
    e.tick(100);
    e.tick(50);
    CHECK(e.run("T^RESET()").isNull());
    CHECK(e.run("T^GETTICKS()").i == 0);
    e.tick(99);  // the period starts over at the reset
    CHECK(e.n() == 1);
    e.tick(1);
    CHECK(e.n() == 2);
}

TEST_CASE("TIMER SET: integer, the timer restarted, +0x58 the tick limit (set 0x1000709a)") {
    SstTimer e;
    CHECK(e.run("T^SET(2)").isNull());
    for (int i = 0; i < 5; i++) e.tick(100);
    CHECK(e.n() == 2);  // stops itself at the limit
    CHECK(e.run("T^GETTICKS()").i == 2);
}

TEST_CASE("TIMER SETELAPSE: integer, the CTimerObject's period (setElapse 0x1000149c)") {
    SstTimer e;
    CHECK(e.run("T^SETELAPSE(50)").isNull());
    e.tick(50);
    CHECK(e.n() == 1);
    e.tick(50);
    CHECK(e.n() == 2);
}

// ---- SEQUENCE ----------------------------------------------------------------------

TEST_CASE("SEQUENCE signals: ONINIT ONDONE ONSIGNAL ONSTARTED ONFINISHED (getBehavioursList 0x10006d48)") {
    objects::Sequence s(nullptr, nullptr);
    CHECK(s.signalNames() == std::vector<std::string>{"ONINIT", "ONDONE", "ONSIGNAL", "ONSTARTED", "ONFINISHED"});
}

TEST_CASE("SEQUENCE PLAY: the root sends ONSTARTED, every other node ^NAME, finishes root first (0x10001e92 0x10006fff)") {
    SstSeq s;
    CHECK(s.e.run("SQ^PLAY(\"FIRST\")").isNull());
    CHECK(s.e.logged() == "<a");
    s.runOut();
    // the child reports to its parent first, which ends the root
    CHECK(s.e.logged() == "<a>A");
    // a group child: R sends its own pair around C's
    s.e.run("LOG^SET(\"\")");
    s.e.run("SQ^PLAY(\"THIRD\")");
    CHECK(s.e.logged() == "<rc");
    s.runOut();
    CHECK(s.e.logged() == "<rc>RC");
}

TEST_CASE("SEQUENCE PLAY: an event without a child still reads as playing (CPlayable::play 0x10002ced)") {
    SstSeq s;
    s.e.run("SQ^PLAY(\"NOPE\")");
    CHECK(s.e.logged() == "<");
    CHECK(s.e.run("SQ^ISPLAYING()").b);  // +0x1c = 1 before play()
    s.e.run("SQ^STOP()");                // current is still -1: stop does nothing
    CHECK(s.e.run("SQ^ISPLAYING()").b);
    s.e.run("SQ^PLAY(\"SECOND\")");
    CHECK(s.e.logged() == "<<b");
}

TEST_CASE("SEQUENCE PLAY: two arguments, ARRAY items fill the 'x', written into the event (play 0x100051af)") {
    SstSeq s;
    s.e.load({"OBJECT=ARR", "ARR:TYPE=ARRAY"});
    s.e.run("ARR^ADD(1)");
    auto* r = s.root();
    s.e.run("SQ^PLAY(\"PICK\",\"ARR\")");  // item 1 -> '2' -> B
    CHECK(s.e.logged() == "<b");
    CHECK(r->lookupEvent("PICK") == "2");  // setParameter 0x100051b4 keeps it
    s.e.run("SQ^STOP(FALSE)");
    s.e.run("SQ^PLAY(\"PICK\")");
    CHECK(s.e.logged() == "<b<b");
    // no such object: the second argument is the parameter itself
    s.e.run("SQ^STOP(FALSE)");
    s.e.run("SQ^PLAY(\"PICK\",\"1\")");
    CHECK(s.e.logged() == "<b<b<a");
    CHECK(r->lookupEvent("PICK") == "1");
    // the key match is exact: a lower case event plays but stores nothing
    s.e.run("SQ^STOP(FALSE)");
    s.e.run("SQ^PLAY(\"pick\",\"2\")");
    CHECK(r->lookupEvent("PICK") == "1");
}

TEST_CASE("SEQUENCE STOP: bool, TRUE without one, only while playing (stop 0x10005c22)") {
    SstSeq s;
    CHECK(s.e.run("SQ^STOP()").isNull());
    s.e.run("SQ^PLAY(\"FIRST\")");
    s.e.run("SQ^STOP(FALSE)");
    CHECK_FALSE(s.e.run("SQ^ISPLAYING()").b);
    s.e.tick(50);
    CHECK(s.e.logged() == "<a");
    s.e.run("SQ^PLAY(\"SECOND\")");
    s.e.run("SQ^STOP()");
    CHECK_FALSE(s.e.run("SQ^ISPLAYING()").b);
}

TEST_CASE("SEQUENCE PAUSE: the playing child paused, +0x1c bit 1, nothing advances (case 3, 0x10006aeb)") {
    SstSeq s;
    s.e.run("SQ^PLAY(\"FIRST\")");
    s.e.tick(50);
    CHECK(s.e.run("SQ^PAUSE()").isNull());
    CHECK(s.root()->isPaused());
    CHECK(s.root()->isPlaying());
    CHECK(s.an->state == 2);
    for (int i = 0; i < 20; i++) s.e.tick(50);
    CHECK(s.e.logged() == "<a");
    // neither the paused wav nor the paused animo plays: no leaf
    CHECK(s.e.run("SQ^GETPLAYING()").s == "");
}

TEST_CASE("SEQUENCE RESUME: only when paused, the child resumed (case 4, 0x10003440)") {
    SstSeq s;
    s.e.run("SQ^RESUME()");
    s.e.run("SQ^PLAY(\"FIRST\")");
    s.e.tick(50);
    s.e.run("SQ^PAUSE()");
    s.e.tick(1000);
    CHECK(s.e.run("SQ^RESUME()").isNull());
    CHECK_FALSE(s.root()->isPaused());
    CHECK(s.an->state == 0);
    s.runOut();
    CHECK(s.e.logged() == "<a>A");
}

TEST_CASE("SEQUENCE SHOW / HIDE: Visible on each child that differs, +0x58 kept (setVisibility 0x10006681)") {
    SstSeq s;
    CHECK(s.e.run("SQ^HIDE()").isNull());
    CHECK_FALSE(s.an->visible);
    CHECK_FALSE(s.root()->isVisible());
    CHECK(s.e.run("SQ^SHOW()").isNull());
    CHECK(s.an->visible);
    CHECK(s.root()->isVisible());
}

TEST_CASE("SEQUENCE ISPLAYING: the root's +0x1c bit 0 (isPlaying 0x10001ec4)") {
    SstSeq s;
    CHECK(s.e.run("SQ^ISPLAYING()").type == script::VType::Bool);
    CHECK_FALSE(s.e.run("SQ^ISPLAYING()").b);
    s.e.run("SQ^PLAY(\"SECOND\")");
    CHECK(s.e.run("SQ^ISPLAYING()").b);
    s.runOut();
    CHECK_FALSE(s.e.run("SQ^ISPLAYING()").b);
}

TEST_CASE("SEQUENCE SETVOLUME: the root's +0x6c, handed to a child after its play (0x10001bef, accure 0x10001659)") {
    SstSeq s;
    CHECK(s.e.run("SQ^SETVOLUME(1000)").isNull());
    CHECK(s.root()->volumeCb == 800);
    s.e.run("SQ^SETVOLUME(0)");
    CHECK(s.root()->volumeCb == -10000);
    s.e.run("SQ^SETVOLUME(1000)");
    CHECK(s.child("A")->volumeCb == 0);
    s.e.run("SQ^PLAY(\"FIRST\")");
    CHECK(s.child("A")->volumeCb == 800);
}

TEST_CASE("SEQUENCE SETPAN: the root's +0x70, +-10000 from 3100 (setPanning 0x10002d65)") {
    SstSeq s;
    CHECK(s.e.run("SQ^SETPAN(1000)").isNull());
    CHECK(s.root()->panCb == 1200);
    s.e.run("SQ^SETPAN(1950)");
    CHECK(s.root()->panCb == 10000);
    s.e.run("SQ^SETPAN(-1150)");
    CHECK(s.root()->panCb == -10000);
    s.e.run("SQ^PLAY(\"SECOND\")");
    CHECK(s.child("B")->panCb == -10000);
}

TEST_CASE("SEQUENCE SETFREQ: the root's +0x74 raw, a child takes it when positive (setFrequency 0x100054f7)") {
    SstSeq s;
    CHECK(s.e.run("SQ^SETFREQ(0)").isNull());
    CHECK(s.root()->freq == 0);
    s.child("B")->freq = 11025;
    s.e.run("SQ^PLAY(\"SECOND\")");
    CHECK(s.child("B")->freq == 11025);  // 0 is not handed over
    s.e.run("SQ^STOP(FALSE)");
    s.e.run("SQ^SETFREQ(44100)");
    CHECK(s.root()->freq == 44100);
    s.e.run("SQ^PLAY(\"SECOND\")");
    CHECK(s.child("B")->freq == 44100);
}

TEST_CASE("SEQUENCE GETEVENTNAME: the last event, or getLastPlayedEvent(name) 0x10007b08 (getEventName 0x100053e4)") {
    SstSeq s;
    CHECK(s.e.run("SQ^GETEVENTNAME()").s == "");
    s.e.run("SQ^PLAY(\"THIRD\")");
    CHECK(s.e.run("SQ^GETEVENTNAME()").s == "THIRD");
    // "" or the root's own name: the playing leaf through the group child
    CHECK(s.e.run("SQ^GETEVENTNAME(\"\")").s == "C");
    CHECK(s.e.run("SQ^GETEVENTNAME(\"TEST\")").s == "C");
    CHECK(s.e.run("SQ^GETEVENTNAME(\"test\")").s == "");  // exact name compare
    // another name asks the group children
    CHECK(s.e.run("SQ^GETEVENTNAME(\"R\")").s == "C");
    CHECK(s.e.run("SQ^GETEVENTNAME(\"NOPE\")").s == "");
    s.e.run("SQ^STOP(FALSE)");
    CHECK(s.e.run("SQ^GETEVENTNAME(\"\")").s == "");
    CHECK(s.e.run("SQ^GETEVENTNAME()").s == "THIRD");
}

TEST_CASE("SEQUENCE GETPLAYING: the playing leaf's name, \"\" when none (getPlaying 0x10003afd)") {
    SstSeq s;
    CHECK(s.e.run("SQ^GETPLAYING()").type == script::VType::Str);
    CHECK(s.e.run("SQ^GETPLAYING()").s == "");
    s.e.run("SQ^PLAY(\"THIRD\")");
    CHECK(s.e.run("SQ^GETPLAYING()").s == "C");
    s.e.run("SQ^STOP(FALSE)");
    s.e.run("SQ^PLAY(\"FIRST\")");
    CHECK(s.e.run("SQ^GETPLAYING()").s == "A");
    s.runOut();
    CHECK(s.e.run("SQ^GETPLAYING()").s == "");
}

TEST_CASE("SEQUENCE SPEAKING without STARTING: setNotifier on the sound drops the scene SOUND's listener (CSpeakingAnimation::play 0x100e1a70)") {
    SstEnv e;
    sstFresh();
    platform::vfs().put("wavs/talk1.wav", sstWav(300));
    platform::vfs().put("t/talk.seq", "NAME = TALK\r\nTALK:TYPE = SEQUENCE\r\nTALK:MODE = SEQUENCE\r\n\r\n"
                                        "NAME = A\r\nA:TYPE = SPEAKING\r\nA:ANIMOFN = AN\r\nA:PREFIX = GADA\r\n"
                                        "A:WAVFN = SND\r\nA:STARTING = FALSE\r\nA:ENDING = FALSE\r\nA:ADD TALK\r\n");
    auto a = std::make_unique<objects::Animo>(&e.scene, nullptr);
    a->setName("AN");
    auto* an = static_cast<objects::Animo*>(e.scene.adopt(std::move(a)));
    an->attachPlayer(sstTalkAnn());
    an->fps = 10;
    an->visible = true;
    e.eng.anims().add(an);
    e.load({"OBJECT=SND", "SND:TYPE=SOUND", "SND:FILENAME=TALK1.WAV", e.sig("SND", "ONSTARTED", "s"), "OBJECT=SQ",
            "SQ:TYPE=SEQUENCE", "SQ:FILENAME=$T\\TALK.SEQ"});
    auto* sq = static_cast<objects::Sequence*>(e.scene.getObject("SQ"));
    auto* node = static_cast<objects::SeqSpeaking*>(sq->root()->find("A"));
    REQUIRE(node);
    REQUIRE(node->sound() == e.player("SND"));  // the scene SOUND of that name
    e.run("SND^PLAY()");
    CHECK(e.logged() == "s");
    e.run("SND^STOP(FALSE)");
    e.run("SQ^PLAY(\"GO\")");
    CHECK(node->isPlaying());
    // the SOUND is no longer told: its PLAY sends no ONSTARTED
    e.run("SND^PLAY()");
    CHECK(e.logged() == "s");
}

TEST_CASE("SEQUENCE next on a group stopped after its due mark: the next child starts all the same (CSequencedPlayable::next 0x100e0870)") {
    struct Leaf : objects::SeqNode {
        int plays = 0;
        int type() const override { return 1; }
        void play() override {
            plays++;
            playingFlag = true;
        }
        void stop(bool) override { playingFlag = false; }
    };
    engine::ManualClock clk;
    engine::AnimationManager am(clk);
    objects::SeqGroup g(&am);
    Leaf a, b;
    g.addChild(&a);
    g.addChild(&b);
    g.mode = 1;
    g.play();  // a waits (WAIT = TRUE): only a started
    CHECK(a.plays == 1);
    CHECK(b.plays == 0);
    // a STOP from a handler of an earlier entry's step in the same pass, then this group's step
    g.stop(false);
    CHECK_FALSE(g.isPlaying());
    g.step();
    CHECK(b.plays == 1);
    CHECK(g.current == 1);
    CHECK(g.counter == 1);
    // the last child over: stop(true) on a group that is not playing does nothing
    b.playingFlag = false;
    g.step();
    CHECK(b.plays == 1);
}

TEST_CASE("SEQUENCE in the animation manager: CPlayable::getFPS 10, next due every 100 ms (vt 0x7c 0x10012ac0 / 0x10012c60, 0x10001f46)") {
    struct Leaf : objects::SeqNode {
        int plays = 0;
        int type() const override { return 1; }
        void play() override {
            plays++;
            playingFlag = true;
        }
        void stop(bool) override { playingFlag = false; }
    };
    engine::ManualClock clk;
    engine::AnimationManager am(clk);
    objects::SeqGroup g(&am);  // the ctor 0x100df400 adds it, its tick "now"
    CHECK(g.playableFps() == 10);
    Leaf a, b;
    g.addChild(&a);
    g.addChild(&b);
    g.mode = 1;
    g.play();
    REQUIRE(a.plays == 1);
    // a over without a finish signal: only the manager's next moves on
    a.playingFlag = false;
    clk.t += 67;
    am.domodal();
    CHECK(b.plays == 0);  // 15 a second would have been due here
    clk.t += 32;
    am.domodal();
    CHECK(b.plays == 0);
    clk.t += 1;
    am.domodal();
    CHECK(b.plays == 1);
    CHECK(g.current == 1);
}

TEST_CASE("SEQUENCE before its init: getSequence calls init, the tree loads and ONINIT comes, init loads again (0x100891e0, 0x10089580)") {
    SstEnv e;
    sstFresh();
    platform::vfs().put("t/one.seq", "NAME = ONE\r\nONE:TYPE = SEQUENCE\r\nONE:MODE = SEQUENCE\r\n");
    // N's ONINIT asks SQ before SQ's own init has run
    e.load({"OBJECT=N", "N:TYPE=INTEGER", "N:ONINIT={SQ^ISPLAYING();}", "OBJECT=SQ", "SQ:TYPE=SEQUENCE",
            "SQ:FILENAME=$T\\ONE.SEQ", e.sig("SQ", "ONINIT", "i")});
    CHECK(e.logged() == "ii");
    auto* sq = static_cast<objects::Sequence*>(e.scene.getObject("SQ"));
    REQUIRE(sq->root());
    // a loaded tree is not loaded again
    e.run("SQ^ISPLAYING()");
    CHECK(e.logged() == "ii");
    // a file that is not there: every call tries again
    e.load({"OBJECT=SQ2", "SQ2:TYPE=SEQUENCE", "SQ2:FILENAME=$T\\NONE.SEQ", e.sig("SQ2", "ONINIT", "j")});
    CHECK(e.logged() == "iij");
    auto* sq2 = static_cast<objects::Sequence*>(e.scene.getObject("SQ2"));
    CHECK_FALSE(sq2->root());
    CHECK(e.logged() == "iijj");
}

// a SPEAKING node played again while it talks. CPlayable::play(name) 0x10002ced stops the root
// with false: CSpeakingAnimation::stop 0x100e1120 (rikwa 0x10004192) gives the sound Stop
// (vtable 0xc8), which leaves its finish signal (+0x90) armed, and Flush. play 0x10007068 (rikwa
// 0x10007135) loads the sound again and starts the START event; the sound manager's pass then
// finds the sound over (OnWAVFinished 0x100064f1), finish 0x10004561 cuts START and plays STOP,
// whose end finishes the node. both dlls (rtype's SEQKOMENTARZ, KOMENT_U122 picked twice)
namespace {
// the animation steps every 100 ms (fps 10): START ends at 100, the talk is under way at 200, and
// a START begun there lasts past the next 50 ms pass
objects::SeqSpeaking* sstTalking(SstSeq& s, const char* ev, const char* node, int ms = 200) {
    s.e.run(std::string("SQ^PLAY(\"") + ev + "\")");
    for (int t = 0; t < ms; t += 50) s.e.tick(ms - t < 50 ? ms - t : 50);
    auto* n = static_cast<objects::SeqSpeaking*>(s.child(node));
    REQUIRE(n->sound()->isPlaying());
    REQUIRE(s.an->eventName(-1) == "GADA_1");
    return n;
}
}

TEST_CASE("SEQUENCE PLAY while the node talks, the same node again: done on the STOP event's end, the wav not played out") {
    SstSeq s;
    auto* a = sstTalking(s, "FIRST", "A");
    s.e.run("SQ^PLAY(\"FIRST\")");
    CHECK(s.e.logged() == "<a<a");
    CHECK(s.an->eventName(-1) == "GADA_START");
    CHECK_FALSE(a->sound()->isPlaying());
    CHECK(a->sound()->hasBuffer());  // load 0x10003dc3 after the Flush
    s.e.tick(50);  // the manager's pass: START cut, STOP plays (no GADA_END)
    CHECK(s.e.logged() == "<a<a");
    CHECK(s.an->eventName(-1) == "GADA_STOP");
    s.e.tick(50);
    // STOP's end: the sound started (+0x99 clear) and at once stopped, the node finished
    CHECK(s.e.logged() == "<a<a>A");
    CHECK_FALSE(a->sound()->isPlaying());
    CHECK_FALSE(s.root()->isPlaying());
    s.runOut();
    CHECK(s.e.logged() == "<a<a>A");
}

TEST_CASE("SEQUENCE PLAY while the node talks, a random group picking the same node: the same early finish") {
    SstSeq s;
    sstTalking(s, "THIRD", "C", 120);  // C's wav: 100 to 200 ms
    s.e.run("SQ^PLAY(\"THIRD\")");  // R holds only C
    CHECK(s.e.logged() == "<rc<rc");
    s.e.tick(70);
    CHECK(s.e.logged() == "<rc<rc");
    CHECK(s.an->eventName(-1) == "GADA_STOP");
    s.e.tick(10);
    s.e.tick(100);
    CHECK(s.e.logged() == "<rc<rc>RC");
}

TEST_CASE("SEQUENCE PLAY while the node talks, the same node, START over before the manager's pass: the sound restarted, the wav plays out") {
    // the animation manager runs first in a pass (CWindow::Tick): START's end starts the sound
    // (onPlayableFinished 0x10001ed3), so the sound manager finds it playing
    SstSeq s;
    auto* a = sstTalking(s, "FIRST", "A", 150);
    s.e.run("SQ^PLAY(\"FIRST\")");
    s.e.tick(50);
    CHECK(s.an->eventName(-1) == "GADA_1");
    CHECK(a->sound()->isPlaying());
    for (int i = 0; i < 5; i++) s.e.tick(50);
    CHECK(s.e.logged() == "<a<a");
    s.runOut();
    CHECK(s.e.logged() == "<a<a>A");
}

TEST_CASE("SEQUENCE PLAY while the first node of a SEQUENCE mode group talks: its early finish moves on to the next node (onPlayableFinished 0x100059c0)") {
    // narrator.seq's START groups; the sequence played again restarts at its first child
    SstSeq s("SEQUENCE");
    sstTalking(s, "FIRST", "A");
    s.e.run("SQ^PLAY(\"FIRST\")");
    CHECK(s.e.logged() == "<a<a");
    s.e.tick(50);
    s.e.tick(50);
    // the parent hears first (CPlayable::notify 0x100050a6): B starts inside A's finish
    CHECK(s.e.logged() == "<a<abA");
    s.runOut();
    CHECK(s.e.logged() == "<a<abArcB>RC");
}

TEST_CASE("SEQUENCE STOP(FALSE) then PLAY in one pass, the same node (the scripts' priority behaviours): the same early finish") {
    SstSeq s;
    sstTalking(s, "FIRST", "A");
    s.e.run("SQ^STOP(FALSE)");
    s.e.run("SQ^PLAY(\"FIRST\")");
    CHECK(s.e.logged() == "<a<a");
    s.e.tick(50);
    s.e.tick(50);
    CHECK(s.e.logged() == "<a<a>A");
}

TEST_CASE("SEQUENCE PLAY while the node talks, another node: the old one cut without a finish, the new one plays out") {
    SstSeq s;
    auto* a = sstTalking(s, "FIRST", "A");
    s.e.run("SQ^PLAY(\"SECOND\")");
    CHECK(s.e.logged() == "<a<b");
    CHECK_FALSE(a->sound()->isPlaying());
    CHECK_FALSE(a->sound()->hasBuffer());  // Flush 0x10005416
    // A's sound ends armed on the next pass, but A no longer listens (stop removed it)
    for (int i = 0; i < 4; i++) s.e.tick(50);
    CHECK(s.e.logged() == "<a<b");
    s.runOut();
    CHECK(s.e.logged() == "<a<b>B");
}

TEST_CASE("SEQUENCE STOP(FALSE) while the node talks, PLAY a pass later: the armed finish is spent, the wav plays out") {
    SstSeq s;
    auto* a = sstTalking(s, "FIRST", "A");
    s.e.run("SQ^STOP(FALSE)");
    s.e.tick(50);
    CHECK(s.e.logged() == "<a");
    s.e.run("SQ^PLAY(\"FIRST\")");
    for (int i = 0; i < 4; i++) s.e.tick(50);
    CHECK(s.e.logged() == "<a<a");
    CHECK(a->sound()->isPlaying());  // 300 ms from START's end
    s.runOut();
    CHECK(s.e.logged() == "<a<a>A");
}

TEST_CASE("SEQUENCE PLAY during the node's START event, the same node: its sound never started, the new play runs out") {
    SstSeq s;
    s.e.run("SQ^PLAY(\"FIRST\")");
    s.e.tick(50);
    REQUIRE(s.an->eventName(-1) == "GADA_START");
    s.e.run("SQ^PLAY(\"FIRST\")");
    for (int i = 0; i < 5; i++) s.e.tick(50);
    CHECK(s.e.logged() == "<a<a");
    s.runOut();
    CHECK(s.e.logged() == "<a<a>A");
}

TEST_CASE("SEQUENCE STOP during the START event (+0x99 clear): the sound and the animation stopped again (stop 0x100040fc)") {
    {
        // STOP(TRUE): the animation's finish starts the sound and a talk event (onPlayableFinished
        // 0x10001ed3), then stop(false) on both and the node's finish
        SstSeq s;
        s.e.run("SQ^PLAY(\"FIRST\")");
        auto* a = static_cast<objects::SeqSpeaking*>(s.child("A"));
        s.e.run("SQ^STOP()");
        CHECK(s.e.logged() == "<a>A");
        CHECK_FALSE(a->sound()->isPlaying());
        CHECK(s.an->state == 1);
        for (int i = 0; i < 8; i++) s.e.tick(50);
        CHECK(s.e.logged() == "<a>A");
    }
    {
        SstSeq s;
        s.e.run("SQ^PLAY(\"FIRST\")");
        auto* a = static_cast<objects::SeqSpeaking*>(s.child("A"));
        s.e.run("SQ^STOP(FALSE)");
        CHECK(s.e.logged() == "<a");
        CHECK_FALSE(a->sound()->isPlaying());
        CHECK(s.an->state == 1);
        CHECK(s.an->eventName(-1) == "GADA_START");
        for (int i = 0; i < 8; i++) s.e.tick(50);
        CHECK(s.e.logged() == "<a");
    }
}

TEST_CASE("SEQUENCE STOP(TRUE) while the node talks: the animation's finish draws, finds the sound gone, the node finishes") {
    SstSeq s;
    auto* a = sstTalking(s, "FIRST", "A");
    s.e.run("SQ^STOP(TRUE)");
    CHECK(s.e.logged() == "<a>A");
    CHECK_FALSE(a->sound()->isPlaying());
    for (int i = 0; i < 8; i++) s.e.tick(50);
    CHECK(s.e.logged() == "<a>A");
}

TEST_CASE("SEQUENCE PLAY from the sequence's own ONFINISHED^NODE (the dialog chains): the next node plays out") {
    SstSeq s;
    s.e.load({"OBJECT=SQ2", "SQ2:TYPE=SEQUENCE", "SQ2:FILENAME=$T\\TEST.SEQ", s.e.sig("SQ2", "ONFINISHED", ">"),
              "SQ2:ONFINISHED^A={LOG^SET([LOG+\"A\"]);SQ2^PLAY(\"SECOND\");}", s.e.sig("SQ2", "ONSTARTED^B", "b"),
              s.e.sig("SQ2", "ONFINISHED^B", "B")});
    s.e.run("SQ2^PLAY(\"FIRST\")");
    for (int i = 0; i < 200 && s.e.logged().find('B') == std::string::npos; i++) s.e.tick(50);
    CHECK(s.e.logged() == ">Ab>B");
    CHECK_FALSE(s.e.run("SQ2^ISPLAYING()").b);
}

// .seq parsing (CMultimediaSequenceCreator::load 0x100031ca) and the simple leaves

namespace {
// a .seq parsed straight into a tree, every node's notifications logged as <code><name>
struct SstParse {
    SstEnv e;
    objects::SeqTree tree;
    std::string notes;
    objects::Animo* an = nullptr;
    SstParse() {
        sstFresh();
        platform::vfs().put("wavs/talk2.wav", sstWav(100));
        auto a = std::make_unique<objects::Animo>(&e.scene, nullptr);
        a->setName("AN");
        an = static_cast<objects::Animo*>(e.scene.adopt(std::move(a)));
        an->attachPlayer(sstTalkAnn());
        an->fps = 10;
        an->visible = true;
        e.eng.anims().add(an);
    }
    objects::SeqNode* parse(const std::string& text, const std::string& file = "$\\X\\TEST.SEQ") {
        tree = objects::loadSequence(e.eng, &e.scene, text, file, [this](objects::SeqNode* n, int code) {
            notes += std::to_string(code) + n->name;
        });
        return tree.root;
    }
    objects::SeqNode* node(size_t i) { return i < tree.pool.size() ? tree.pool[i].get() : nullptr; }
};
}

TEST_CASE("SEQUENCE load: fopen \"r\" lines, '#' lines skipped, separators \" =\\n:\" collapse (0x100031ca, CStringTokenizer 0x100064dd)") {
    SstParse p;
    // CR LF read as LF, ':' '=' ' ' all separate, a '#' line skipped, ^Z ends the file
    auto* r = p.parse("# NAME = NOPE\r\nNAME=TEST\r\nTEST::TYPE  ==  SEQUENCE\r\nTEST:SEQEVENT:Ev = 1\r\n\x1aNAME = LATE\r\n");
    REQUIRE(r);
    CHECK(r->type() == 7);
    CHECK(r->name == "TEST");
    REQUIRE(r->events.size() == 1);
    CHECK(r->events[0].first == "Ev");  // the case is kept (the old parser upper cased it)
    CHECK(r->events[0].second == "1");
    CHECK(p.tree.pool.size() == 1);
    CHECK(objects::seqPureFileName("$\\A\\B.C\\TEST.SEQ.BAK") == "TEST");
}

TEST_CASE("SEQUENCE load: the root is the entry named exactly like the file (getPureFileName 0x100040f7, find 0x10005bff)") {
    SstParse p;
    CHECK(p.parse("NAME = TEST\nTEST:TYPE = SEQUENCE\n", "test.seq") == nullptr);  // exact case
    CHECK(p.parse("NAME = A\nA:TYPE = SEQUENCE\n", "TEST.SEQ") == nullptr);        // no first node fallback
    CHECK(p.parse("NAME = TEST\nTEST:TYPE = SEQUENCE\n", "TEST.SEQ") != nullptr);
}

TEST_CASE("SEQUENCE load: TYPE creates at its line, a name reused makes a new playable each TYPE (setType 0x100057b3, create 0x10005204)") {
    SstParse p;
    auto* r = p.parse(
        "NAME = TEST\nTEST:MODE = RANDOM\nTEST:TYPE = SEQUENCE\n"  // MODE before TYPE: no playable yet
        "NAME = S\nS:TYPE = SPEAKING\nS:PREFIX = ONE\nS:ADD TEST\n"
        "NAME = S\nS:TYPE = SPEAKING\nS:PREFIX = TWO\nS:ADD TEST\n"
        "NAME = Q\nQ:TYPE = sequence\nQ:ADD TEST\n");  // unknown type: nothing made
    REQUIRE(r);
    CHECK(r->mode == 1);
    auto* g = static_cast<objects::SeqGroup*>(r);
    REQUIRE(g->children.size() == 2);
    CHECK(static_cast<objects::SeqSpeaking*>(g->children[0])->prefix == "ONE");
    CHECK(static_cast<objects::SeqSpeaking*>(g->children[1])->prefix == "TWO");
    CHECK(g->children[1]->parent == g);
    CHECK(g->children[0]->sequence);  // create gives every playable the observer (+0x7c)
}

TEST_CASE("SEQUENCE load: a repeated NAME is one entry, its next TYPE leaves the old playable in the group, both play (load 0x100031ca, contains 0x10007b3a, create 0x10005204)") {
    // the shape of PRZEGRANA_9 in rtype/narrator.seq: two _0 with their own WAVFN, then _2
    SstParse p;
    platform::vfs().put("wavs/talk1.wav", sstWav(300));
    auto* r = p.parse(
        "NAME = TEST\nTEST:TYPE = SEQUENCE\nTEST:MODE = SEQUENCE\nTEST:SEQEVENT:Ev = 1\n"
        "NAME = S0\nS0:TYPE = SPEAKING\nS0:ANIMOFN = AN\nS0:PREFIX = TALK\nS0:WAVFN = TALK1.WAV\n"
        "S0:STARTING = TRUE\nS0:ADD TEST\n"
        "NAME = S0\nS0:TYPE = SPEAKING\nS0:ANIMOFN = AN\nS0:PREFIX = TALK\nS0:WAVFN = TALK2.WAV\n"
        "S0:ADD TEST\n"
        "NAME = S2\nS2:TYPE = SPEAKING\nS2:ANIMOFN = AN\nS2:PREFIX = TALK\nS2:WAVFN = TALK1.WAV\nS2:ADD TEST\n");
    REQUIRE(r);
    auto* g = static_cast<objects::SeqGroup*>(r);
    REQUIRE(g->children.size() == 3);
    auto* first = static_cast<objects::SeqSpeaking*>(g->children[0]);
    auto* second = static_cast<objects::SeqSpeaking*>(g->children[1]);
    // not deleted and not reused: each keeps what was set while it was the entry's (+0x34)
    CHECK(first != second);
    CHECK(first->name == "S0");
    CHECK(second->name == "S0");
    CHECK(first->starting);
    CHECK_FALSE(second->starting);
    REQUIRE(first->sound());
    REQUIRE(second->sound());
    CHECK(first->sound() != second->sound());
    CHECK(static_cast<objects::SeqSpeaking*>(g->children[2])->sound() == first->sound());  // TALK1 shared
    // the entry's fields stay through the repeat (add 0x10003387 only runs for a new name)
    r = p.parse("NAME = TEST\nTEST:TYPE = SEQUENCE\n"
                "NAME = W\nW:FILENAME = TALK2.WAV\nW:TYPE = SIMPLE\nW:ADD TEST\n"
                "NAME = W\nW:TYPE = SIMPLE\nW:ADD TEST\n");
    REQUIRE(r);
    g = static_cast<objects::SeqGroup*>(r);
    REQUIRE(g->children.size() == 2);
    CHECK(g->children[0] == g->children[1]);  // the same file gives the tree's same CSound4
    CHECK(g->children[0]->type() == 1);
}

TEST_CASE("SEQUENCE load: MODE exact names on a made playable (setMode 0x10005547)") {
    SstParse p;
    auto* r = p.parse("NAME = TEST\nTEST:TYPE = SEQUENCE\nTEST:MODE = PARAMETER\n");
    CHECK(r->mode == 3);
    r = p.parse("NAME = TEST\nTEST:TYPE = SEQUENCE\nTEST:MODE = random\n");
    CHECK(r->mode == 1);
}

TEST_CASE("SEQUENCE load: ADD defaults to ROOT, a non group parent adds nothing (add 0x1000137a, addChild 0x10003bc5 / 0x1000411a)") {
    SstParse p;
    auto* r = p.parse(
        "NAME = TEST\nTEST:TYPE = SEQUENCE\n"
        "NAME = S\nS:TYPE = SPEAKING\nS:ADD\n"           // ROOT: no such entry
        "NAME = T\nT:TYPE = SPEAKING\nT:ADD S\n"         // a speaking parent: CPlayable::addChild is empty
        "NAME = U\nU:TYPE = SPEAKING\nU:ADD TEST\nU:ADD TEST\n");  // twice
    auto* g = static_cast<objects::SeqGroup*>(r);
    REQUIRE(g->children.size() == 2);
    CHECK(g->children[0] == g->children[1]);
    CHECK(g->children[0]->name == "U");
    CHECK(p.node(1)->parent == nullptr);
}

TEST_CASE("SEQUENCE load: SHOW / HIDE on SIMPLE and SPEAKING only, STARTING / ENDING / WAIT TRUE or FALSE (0x10005d03 0x100070ae 0x10002fc7 0x10005957 0x10001406)") {
    SstParse p;
    auto* r = p.parse(
        "NAME = TEST\nTEST:TYPE = SEQUENCE\nTEST:HIDE\nTEST:WAIT = FALSE\n"
        "NAME = S\nS:TYPE = SPEAKING\nS:ANIMOFN = AN\nS:HIDE\nS:STARTING = TRUE\nS:ENDING = yes\n");
    CHECK(r->isVisible());  // a SEQUENCE is not hidden by the tree
    CHECK_FALSE(r->waitMode);
    auto* s = static_cast<objects::SeqSpeaking*>(p.node(1));
    CHECK_FALSE(p.an->visible);  // setVisibility on the speaking animation
    CHECK(s->starting);
    CHECK_FALSE(s->ending);  // neither TRUE nor FALSE: untouched
    p.parse("NAME = S\nS:TYPE = SPEAKING\nS:ANIMOFN = AN\nS:SHOW\n", "S.SEQ");
    CHECK(p.an->visible);
}

TEST_CASE("SEQUENCE mode 1: the start loop goes on while a started child does not wait (play 0x10006c44, +0x38)") {
    SstParse p;
    for (const char* f : {"wavs/w1.wav", "wavs/w2.wav", "wavs/w3.wav"}) platform::vfs().put(f, sstWav(100));
    auto* r = p.parse(
        "NAME = TEST\nTEST:TYPE = SEQUENCE\n"
        "NAME = A\nA:TYPE = SIMPLE\nA:WAIT = FALSE\nA:ADD TEST\n"  // no FILENAME: nothing made, no WAIT
        "NAME = W1\nW1:FILENAME = W1.WAV\nW1:TYPE = SIMPLE\nW1:WAIT = FALSE\nW1:ADD TEST\n"
        "NAME = W2\nW2:FILENAME = W2.WAV\nW2:TYPE = SIMPLE\nW2:ADD TEST\n"
        "NAME = W3\nW3:FILENAME = W3.WAV\nW3:TYPE = SIMPLE\nW3:ADD TEST\n");
    auto* g = static_cast<objects::SeqGroup*>(r);
    REQUIRE(g->children.size() == 3);
    r->playEvent("");
    CHECK(p.notes == "1TEST1W11W2");  // W1 does not wait, W2 does: W3 waits for next()
    CHECK(g->current == 1);
    CHECK(g->counter == 1);
}

TEST_CASE("SEQUENCE SIMPLE: a scene ANIMO plays its EVENT, finished goes up (createSimple 0x10001ab4, 0x10004d22 0x1000685c)") {
    SstParse p;
    auto* r = p.parse(
        "NAME = TEST\nTEST:TYPE = SEQUENCE\n"
        "NAME = E\nE:FILENAME = AN\nE:EVENT = GADA_1\nE:TYPE = SIMPLE\nE:ADD TEST\n"
        "NAME = F\nF:FILENAME = AN\nF:EVENT = 2\nF:TYPE = SIMPLE\n");  // a number when no event has that name
    auto* e = dynamic_cast<objects::SeqAnimoEvent*>(p.node(1));
    REQUIRE(e);
    CHECK(e->type() == 6);
    CHECK(e->animo == p.an);
    CHECK(e->event == 1);
    CHECK(static_cast<objects::SeqAnimoEvent*>(p.node(2))->event == 2);
    r->playEvent("");
    CHECK(p.notes == "1TEST1E");
    CHECK(p.an->ev == 1);
    CHECK(e->isPlaying());
    for (int i = 0; i < 20 && e->isPlaying(); i++) p.e.tick(100);
    CHECK_FALSE(e->isPlaying());
    CHECK(p.notes == "1TEST1E3TEST3E");  // notify: the parent first, then the sequence
}

TEST_CASE("fix4 risp createSimple 0x1005bb00: no scene object is asked, a FILENAME without .ann / .wav makes nothing") {
    // riu's 0x1009cfa0 plays the scene ANIMO of that name; risp's goes by the extension alone
    for (const engine::GameProfile* g : {&engine::gameRiu, &engine::gameRisp}) {
        const engine::GameProfile* was = engine::swapGame(g);
        {
            SstParse p;
            p.parse("NAME = E\nE:FILENAME = AN\nE:EVENT = GADA_1\nE:TYPE = SIMPLE\n");
            auto* e = dynamic_cast<objects::SeqAnimoEvent*>(p.node(0));
            if (g == &engine::gameRiu) CHECK(e != nullptr);
            else CHECK(e == nullptr);
        }
        engine::swapGame(was);
    }
}

TEST_CASE("SEQUENCE SIMPLE: the animo leaf's stop / pause / resume / visibility go to the animation (0x1000199c 0x10001591 0x1000405c 0x100062da)") {
    SstParse p;
    p.parse("NAME = E\nE:FILENAME = AN\nE:EVENT = GADA_1\nE:TYPE = SIMPLE\n");
    auto* e = p.node(0);
    e->play();
    e->pause();
    CHECK(p.an->state == 2);
    e->resume();
    CHECK(p.an->state == 0);
    e->setVisibility(false);
    CHECK_FALSE(p.an->visible);
    p.notes.clear();
    e->stop(false);
    CHECK_FALSE(p.an->isPlaying());
    p.e.tick(500);
    CHECK(p.notes == "");  // not listened to any more
}

TEST_CASE("SEQUENCE SIMPLE: a .WAV is the CSound4 itself, type 1, the volume reaches it at once (createSimple 0x10001ab4, setVolume 0x10004755)") {
    SstParse p;
    auto* r = p.parse(
        "NAME = TEST\nTEST:TYPE = SEQUENCE\n"
        "NAME = W\nW:FILENAME = TALK2.WAV\nW:TYPE = SIMPLE\nW:ADD TEST\n"
        "NAME = X\nX:FILENAME = TALK2.wav\nX:TYPE = SIMPLE\n"); // the extension compares exactly
    auto* w = dynamic_cast<objects::SeqWav*>(p.node(1));
    REQUIRE(w);
    CHECK(w->type() == 1);
    CHECK(p.tree.pool.size() == 2);
    r->setVolume(-500);
    r->playEvent("");
    CHECK(w->player->volume() == -500);
    CHECK(p.notes == "1TEST1W");
    p.e.tick(150);
    p.e.tick(10);
    CHECK(p.notes == "1TEST1W3TEST3W");
    // the same file again is the same CSound4 playable, renamed by its last TYPE line
    p.parse("NAME = W\nW:FILENAME = TALK2.WAV\nW:TYPE = SIMPLE\nNAME = V\nV:FILENAME = TALK2.WAV\nV:TYPE = SIMPLE\n");
    REQUIRE(p.tree.pool.size() == 1);
    CHECK(p.node(0)->name == "V");
}

TEST_CASE("SEQUENCE SIMPLE: an .ANN file goes on the screen at 1000, shared by name; another extension makes nothing (createSimple 0x10001ab4)") {
    SstParse p;
    p.parse("NAME = A\nA:FILENAME = $\\NONE\\X.ANN\nA:TYPE = SIMPLE\n"
            "NAME = B\nB:FILENAME = $\\NONE\\X.ANN\nB:TYPE = SIMPLE\n"
            "NAME = C\nC:FILENAME = X.BMP\nC:TYPE = SIMPLE\n");
    REQUIRE(p.tree.pool.size() == 2);
    auto* a = static_cast<objects::SeqAnimoEvent*>(p.node(0));
    CHECK(a->animo == static_cast<objects::SeqAnimoEvent*>(p.node(1))->animo);
    CHECK(p.e.eng.canvas().priority(a->animo) == 1000);
}

TEST_CASE("SEQUENCE SPEAKING: ANIMOFN resolved at the line, a file one on the screen unless PIXEL.ANN (setAnimation 0x100012df)") {
    SstParse p;
    p.parse("NAME = S\nS:TYPE = SPEAKING\nS:ANIMOFN = AN\n"
            "NAME = T\nT:TYPE = SPEAKING\nT:ANIMOFN = $\\X\\PIXEL.ANN\n"
            "NAME = U\nU:TYPE = SPEAKING\nU:ANIMOFN = pixel.ann\n");
    auto* s = static_cast<objects::SeqSpeaking*>(p.node(0));
    auto* t = static_cast<objects::SeqSpeaking*>(p.node(1));
    auto* u = static_cast<objects::SeqSpeaking*>(p.node(2));
    CHECK(s->animation() == p.an);
    REQUIRE(t->animation());
    CHECK(p.e.eng.canvas().priority(t->animation()) == 1000);  // the whole name is compared
    REQUIRE(u->animation());
    CHECK(p.e.eng.canvas().priority(u->animation()) == -1);
}

TEST_CASE("SEQUENCE SPEAKING: a scene ANIMO with no player gives null, the resources' file is taken (setAnimation 0x100012df)") {
    SstParse p;
    auto a = std::make_unique<objects::Animo>(&p.e.scene, nullptr);
    a->setName("BARE");
    auto* bare = static_cast<objects::Animo*>(p.e.scene.adopt(std::move(a)));
    REQUIRE_FALSE(bare->hasPlayer());
    p.parse("NAME = S\nS:TYPE = SPEAKING\nS:ANIMOFN = BARE\n");
    auto* s = static_cast<objects::SeqSpeaking*>(p.node(0));
    REQUIRE(s->animation());
    CHECK(s->animation() != bare);
    CHECK(p.e.eng.canvas().priority(s->animation()) == 1000);
}

TEST_CASE("SEQUENCE SPEAKING: the talk event's prefix is compared case sensitive, 10000 draws then the last (playOnOf 0x100e1670)") {
    // the events are GADA_START, GADA_1, GADA_STOP (sstTalkAnn)
    auto run = [](const char* prefix) {
        SstParse p;
        p.parse(std::string("NAME = S\nS:TYPE = SPEAKING\nS:ANIMOFN = AN\nS:WAVFN = TALK2\nS:PREFIX = ") + prefix + "\n");
        auto* s = static_cast<objects::SeqSpeaking*>(p.node(0));
        objects::seedCrtRand(0);
        s->play();
        return std::make_pair(p.an->ev, objects::crtSeed());
    };
    // the msvcrt draws after srand(0): 38, 7719, ... the first one % 3 is 2, GADA_STOP, the
    // second 0, GADA_START, then until one lands on 1
    uint32_t seed = 0;
    int draws = 0, last = 0;
    do {
        seed = seed * 214013u + 2531011u;
        last = (int)((seed >> 16) & 0x7fff) % 3;
        draws++;
    } while (last != 1);
    auto [ev, after] = run("GADA");
    CHECK(ev == 1);
    CHECK(after == seed);
    CHECK(draws > 1);
    // "gada" never matches "GADA_": all 10000 draws, the last one is played whatever it is
    seed = 0;
    for (int i = 0; i < 10000; i++) {
        seed = seed * 214013u + 2531011u;
        last = (int)((seed >> 16) & 0x7fff) % 3;
    }
    std::tie(ev, after) = run("gada");
    CHECK(after == seed);
    CHECK(ev == last);
}

TEST_CASE("SEQUENCE SPEAKING: WAVFN takes a tree WAV, else a scene SOUND, else the file (setWAVFN 0x100068fc, apply 0x10002bad / 0x10002842)") {
    SstParse p;
    p.e.load({"OBJECT=SND", "SND:TYPE=SOUND", "SND:FILENAME=TALK2.WAV"});
    p.parse("NAME = W\nW:FILENAME = TALK2.WAV\nW:TYPE = SIMPLE\n"
            "NAME = S\nS:TYPE = SPEAKING\nS:WAVFN = W\n"
            "NAME = T\nT:TYPE = SPEAKING\nT:WAVFN = SND\n"
            "NAME = U\nU:TYPE = SPEAKING\nU:WAVFN = TALK2\n");
    auto* w = static_cast<objects::SeqWav*>(p.node(0));
    CHECK(static_cast<objects::SeqSpeaking*>(p.node(1))->sound() == w->player);
    CHECK(static_cast<objects::SeqSpeaking*>(p.node(2))->sound() == p.e.player("SND"));
    auto* u = static_cast<objects::SeqSpeaking*>(p.node(3));
    REQUIRE(u->sound());
    CHECK(u->sound()->hasData());
    // CApplication::getWAVPath 0x10003049 -> GetSoundFXFullPath 0x10004322
    CHECK(u->wav == engine::resolveSoundFX("TALK2"));
}

TEST_CASE("SEQUENCE / ANIMO LOAD: addSeq 0x1000702c keeps the nodes, load 0x10002ff9 hands them the new CAnimo (substAnimation 0x10005114 / 0x100075ef)") {
    SstParse p;
    p.parse("NAME = S\nS:TYPE = SPEAKING\nS:ANIMOFN = AN\n"
            "NAME = W\nW:FILENAME = AN\nW:EVENT = 0\nW:TYPE = SIMPLE\n");
    auto* s = static_cast<objects::SeqSpeaking*>(p.node(0));
    auto* w = static_cast<objects::SeqAnimoEvent*>(p.node(1));
    REQUIRE(s->animation() == p.an);
    REQUIRE(w->animo == p.an);
    CHECK(w->owner == p.an);
    // the new CAnimo has no notifiers and no +0x254 sound of the old one
    int told = 0;
    p.an->addObserver(&told, [&](int) { told++; });
    p.an->load("OTHER.ANN", false);
    CHECK(p.an->soundSlot() == nullptr);
    CHECK(s->animation() == p.an);
    CHECK(w->animo == p.an);
    p.an->play(0, 0);
    CHECK(told == 0);
    // the animo deleted first: the nodes let go of it (the dll's would dangle)
    auto gone = p.e.scene.removeObject(p.an);
    gone.reset();
    CHECK(s->animation() == nullptr);
    CHECK(w->animo == nullptr);
    CHECK(w->owner == nullptr);
}

TEST_CASE("SEQUENCE: file animos and CSound4s come from the default unit's resources, shared by every tree (CUnit6 +0x84, get 0x10004f66 / add 0x10003d5a)") {
    SstParse p;
    objects::flushUnitResources(p.e.eng);
    auto& ur = objects::unitResources(p.e.eng);
    p.e.load({"OBJECT=SND", "SND:TYPE=SOUND", "SND:FILENAME=TALK2.WAV"});
    auto t1 = objects::loadSequence(p.e.eng, &p.e.scene,
                                    "NAME = A\nA:TYPE = SPEAKING\nA:ANIMOFN = X.ANN\n"
                                    "NAME = W\nW:FILENAME = TALK2.WAV\nW:TYPE = SIMPLE\n",
                                    "$\\X\\A.SEQ");
    auto t2 = objects::loadSequence(p.e.eng, &p.e.scene,
                                    "NAME = B\nB:TYPE = SPEAKING\nB:ANIMOFN = x.ann\nB:WAVFN = TALK2.WAV\n",
                                    "$\\X\\B.SEQ");
    auto* a = static_cast<objects::SeqSpeaking*>(t1.pool[0].get());
    auto* w = static_cast<objects::SeqWav*>(t1.pool[1].get());
    auto* b = static_cast<objects::SeqSpeaking*>(t2.pool[0].get());
    REQUIRE(a->animation());
    CHECK(a->animation() == b->animation());  // the name compared ignoring case
    CHECK(ur.uses(a->animation()) == 2);
    // the SOUND made the CSound4 under getWAVPath of its name; the tree's WAV entry and the
    // speaking node's WAVFN find it
    CHECK(w->player == p.e.player("SND"));
    CHECK(b->sound() == p.e.player("SND"));
    CHECK(ur.uses(p.e.player("SND")) == 3);
    // CUnit6::done 0x10028000 flushes them: the file animation leaves the screen
    CHECK(p.e.eng.canvas().priority(a->animation()) == 1000);
    objects::flushUnitResources(p.e.eng);
    CHECK(ur.size() == 0);
    CHECK(p.e.eng.canvas().priority(a->animation()) == -1);
}

TEST_CASE("SOUND: one CSound4 per file in a scene, every SOUND told (initSound 0x10005565, addNotifier 0x100053f8, done 0x10003251)") {
    SstEnv e;
    sstFresh();
    objects::flushUnitResources(e.eng);
    platform::vfs().put("wavs/beep.wav", sstWav(100));
    e.load({"OBJECT=A", "A:TYPE=SOUND", "A:FILENAME=BEEP.WAV", e.sig("A", "ONSTARTED", "a"), "OBJECT=B",
            "B:TYPE=SOUND", "B:FILENAME=beep.wav", "B:PRELOAD=TRUE", e.sig("B", "ONSTARTED", "b")});
    CHECK(e.player("A") == e.player("B"));
    // B found A's CSound4: A's flags (no PRELOAD) stay
    CHECK_FALSE(e.player("B")->hasBuffer());
    e.run("B^PLAY()");
    CHECK(e.logged() == "ab");  // notifiers in the order added
    auto& ur = objects::unitResources(e.eng);
    CHECK(ur.uses(e.player("A")) == 2);
    e.scene.getObject("A")->done();
    CHECK(ur.uses(e.player("B")) == 1);
    e.scene.getObject("B")->done();
    CHECK_FALSE(ur.contains(e.player("B")));
    // outside a scene nothing is shared
    Container g{&e.scene, "G", objects::TGroup};
    g.setEngine(&e.eng);
    auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(
        {"OBJECT=C", "C:TYPE=SOUND", "C:FILENAME=BEEP.WAV", "OBJECT=D", "D:TYPE=SOUND", "D:FILENAME=BEEP.WAV"}));
    e.eng.initObjects(e.eng.createObjects(&g, f));
    CHECK(static_cast<objects::Sound*>(g.getObject("C"))->player() != static_cast<objects::Sound*>(g.getObject("D"))->player());
}

#ifdef BLOOMOO_GAME_DIR
TEST_CASE("SEQUENCE load: every game .seq parses to its tree (59 files, SEQUENCE and SPEAKING only)") {
    SstEnv e;
    platform::vfs().mount(BLOOMOO_GAME_DIR);
    std::vector<std::string> files;
    for (auto& f : std::filesystem::recursive_directory_iterator(BLOOMOO_GAME_DIR)) {
        std::string s = f.path().string();
        if (s.size() > 4 && (s.substr(s.size() - 4) == ".seq" || s.substr(s.size() - 4) == ".SEQ")) files.push_back(s);
    }
    CHECK(files.size() == 59);
    int groups = 0, speaking = 0, attached = 0;
    for (auto& path : files) {
        std::ifstream in(path, std::ios::binary);
        std::string text((std::istreambuf_iterator<char>(in)), {});
        std::string base = std::filesystem::path(path).stem().string();
        for (auto& ch : base) ch = (char)std::toupper((unsigned char)ch);
        auto tree = objects::loadSequence(e.eng, &e.scene, text, base + ".SEQ");
        CHECK(tree.root);
        for (auto& n : tree.pool) {
            if (n->type() == 7) groups++;
            else if (n->type() == 5) speaking++;
            if (n->parent || n.get() == tree.root) attached++;
        }
    }
    CHECK(groups == 137);
    CHECK(speaking == 527);
    CHECK(attached == 137 + 527);
}
#endif

TEST_CASE("SOUND clone: the copy constructor 0x10005790 takes the CSound4 (+0x4c) and does not listen to it") {
    SstEnv e;
    sstSound(e);
    e.run("SND^CLONE(1)");
    auto* c = dynamic_cast<objects::Sound*>(e.scene.getObject("SND_1"));
    REQUIRE(c);
    CHECK(c->player() == e.player("SND"));
    e.run("SND_1^PLAY()");
    // the original hears it once, the clone's copied handlers are not on the CSound4
    CHECK(e.logged() == "s");
    CHECK(e.player("SND")->isPlaying());
}

TEST_CASE("TEXT SETCOLOR in a 15 bit window: 555 with every channel masked (setColor 0x10007621, 0x10096cdf)") {
    SstEnv e;
    e.load({"OBJECT=T", "T:TYPE=TEXT"});
    auto* t = dynamic_cast<objects::Text*>(e.scene.getObject("T"));
    REQUIRE(t);
    e.eng.canvas().bpp = 15;
    e.run("T^SETCOLOR(255,255,255)");
    CHECK(t->color == 0x7fff);
    e.run("T^SETCOLOR(256,8,248)");  // r masked here, 565 keeps it
    CHECK(t->color == ((1 << 5) | 31));
    e.eng.canvas().bpp = 16;
    e.run("T^SETCOLOR(255,255,255)");
    CHECK(t->color == 0xffff);
}

// ---- EDITBOX ---------------------------------------------------------------------

namespace {
// a font of 6 pixel wide letters, 10 high, no trims or kerning: every letter (and a space,
// as wide as an 'l') adds 6 + 2 to CText6::getLength
std::shared_ptr<formats::FntFile> editFont() {
    auto f = std::make_shared<formats::FntFile>();
    f->letters = "abcdefghijklmnopqrstuvwxyz<>|";
    int n = f->count();
    f->w = 6 * n;
    f->h = 10;
    f->kerning.assign((size_t)n * n, 0);
    f->left.assign(n, 0);
    f->right.assign(n, 0);
    f->bmp.w = f->w;
    f->bmp.h = f->h;
    f->bmp.px.assign((size_t)f->w * f->h, 0xffff);
    return f;
}

struct EditEnv {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    objects::Variable* log = nullptr;
    objects::Image* cur = nullptr;
    explicit EditEnv(const std::vector<std::string>& lines, bool withFont = true) {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        auto lv = std::make_unique<objects::Variable>(&scene, "LOG", VType::Str);
        log = static_cast<objects::Variable*>(scene.adopt(std::move(lv)));
        if (withFont) {
            auto f = std::make_unique<objects::Font>(&scene, nullptr);
            f->setName("F");
            f->fonts->addFont(std::make_unique<objects::SimpleFont>(editFont()));
            scene.adopt(std::move(f));
        }
        auto c = std::make_unique<objects::Image>(&scene, nullptr);
        c->setName("CUR");
        cur = static_cast<objects::Image*>(scene.adopt(std::move(c)));
        auto file = std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
        eng.initObjects(eng.createObjects(&scene, file));
    }
    EditBox* obj(const std::string& n) { return dynamic_cast<EditBox*>(scene.getObject(n)); }
    EditBox6* box(const std::string& n) { return obj(n)->box(); }
    Value run(const std::string& s) { return script::runText(s, ctx); }
    void on(objects::Object* o, const std::string& sig, const std::string& text) {
        auto b = std::make_unique<objects::Behaviour>(&scene, "B_" + o->name() + sig,
                                                      "{LOG^SET([LOG+\"" + text + "\"]);}");
        b->init();
        o->addHandler(sig, static_cast<objects::Behaviour*>(scene.adopt(std::move(b))));
    }
    std::string logged() const { return log->value().s; }
    void key(int code) { box("E")->onKeyDown(code); }
    void type(const std::string& s) {
        for (char ch : s) box("E")->onChar((unsigned char)ch);
    }
};

std::vector<std::string> editbox(const std::string& n, const std::string& rect, const std::string& text = "",
                                 int prio = 7) {
    return {"OBJECT=" + n,          n + ":TYPE=EDITBOX",   n + ":RECT=" + rect, n + ":PRIORITY=" + std::to_string(prio),
            n + ":TEXT=" + text,    n + ":FONT=F",         n + ":CURSOR=CUR"};
}

std::vector<std::string> operator+(std::vector<std::string> a, const std::vector<std::string>& b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}
}

TEST_CASE("EDITBOX: TYPE, properties, text on the canvas at PRIORITY, signal list (ctor 0x10002b76)") {
    EditEnv e(editbox("E", "10,20,110,40", "ab", 7));
    auto* o = e.obj("E");
    REQUIRE(o);
    CHECK(o->type() == objects::TEditBox);
    CHECK(o->type() == 2009);
    CHECK(o->fontName == "F");
    CHECK(o->cursorName == "CUR");
    EditBox6* b = o->box();
    REQUIRE(b);
    CHECK(b->rect.x0 == 10);
    CHECK(b->rect.y0 == 20);
    CHECK(b->rect.x1 == 110);
    CHECK(b->rect.y1 == 40);
    CHECK(b->text == "ab");
    CHECK(b->cursorPos == 0);
    CHECK_FALSE(b->active);
    CHECK(b->boxEnabled);
    CHECK_FALSE(b->readOnly);
    CHECK_FALSE(b->noNewLine);
    // the CMultilineText6: LEFT / TOP in the rect, visible, on the canvas
    REQUIRE(b->label());
    CHECK(b->label()->text == "ab");
    CHECK(b->label()->visible);
    CHECK(b->label()->posX == 10);
    CHECK(b->label()->posY == 20);
    CHECK(e.eng.canvas().priority(b->label()) == 7);
    // the button covers the rect and is enabled from the start
    CHECK(b->button.enabled);
    CHECK(b->button.rect.x1 == 110);
    CHECK(b->cursor() == e.cur);
    // getBehavioursList 0x100025e5
    CHECK(o->signalNames() == std::vector<std::string>{"ONINIT", "ONDONE", "ONSIGNAL", "ONFOCUSON", "ONFOCUSOFF",
                                                      "ONCHANGED", "ONENTER", "ONESC"});
    REQUIRE(b->unit());
    CHECK(b->unit()->boxes.size() == 1);
    CHECK(b->unit()->current == nullptr);
}

TEST_CASE("EDITBOX: a RECT naming a graphics object takes its bounding box (ctor 0x10002b76)") {
    EditEnv e(editbox("E", "CUR"));
    e.cur->x = 0;
    // an IMAGE without a file is 0 x 0 at 0,0
    CHECK(e.box("E")->rect.x0 == 0);
    CHECK(e.box("E")->rect.x1 == 0);
}

TEST_CASE("EDITBOX: RECT through getPropertyRectValue (0x100da1c0): \", \\n\\r\" separators, elements 0..3") {
    EditEnv e(editbox("E", "10 20,,110\r40"));
    CHECK(e.box("E")->rect.x0 == 10);
    CHECK(e.box("E")->rect.y0 == 20);
    CHECK(e.box("E")->rect.x1 == 110);
    CHECK(e.box("E")->rect.y1 == 40);
    // a dot is no separator: atoi stops at it
    EditEnv f(editbox("E", "1.5,2,3,4"));
    CHECK(f.box("E")->rect.x0 == 1);
    CHECK(f.box("E")->rect.y0 == 2);
}

TEST_CASE("EDITBOX SETTEXT / GETTEXT: the text only, no cursor move, no ONCHANGED (0x1000276b 0x100078b5)") {
    EditEnv e(editbox("E", "0,0,200,20", "abc"));
    e.on(e.obj("E"), "ONCHANGED", "c");
    CHECK(e.run("E^GETTEXT()").type == VType::Str);
    CHECK(e.run("E^GETTEXT()").s == "abc");
    e.run("E^ACTIVE()");
    CHECK(e.box("E")->cursorPos == 3);
    CHECK(e.run("E^SETTEXT(\"x\")").type == VType::None);
    CHECK(e.run("E^GETTEXT()").s == "x");
    CHECK(e.box("E")->label()->text == "x");
    CHECK(e.box("E")->cursorPos == 3);
    CHECK(e.logged() == "");
}

TEST_CASE("EDITBOX ADDTEXT: setText(getText() + arg) (0x10002315)") {
    EditEnv e(editbox("E", "0,0,200,20", "ab"));
    CHECK(e.run("E^ADDTEXT(\"cd\")").type == VType::None);
    CHECK(e.run("E^GETTEXT()").s == "abcd");
    CHECK(e.box("E")->label()->text == "abcd");
}

TEST_CASE("EDITBOX ACTIVE / DEACTIVE: activate() itself, cursor to the end, blink timer, signals (0x10005f79 0x1000201d)") {
    EditEnv e(editbox("E", "10,20,200,40", "abc"));
    e.on(e.obj("E"), "ONFOCUSON", "i");
    e.on(e.obj("E"), "ONFOCUSOFF", "o");
    e.cur->visible = true;
    CHECK(e.run("E^ACTIVE()").type == VType::None);
    auto* b = e.box("E");
    CHECK(b->active);
    CHECK(b->cursorPos == 3);
    CHECK(e.logged() == "i");
    // the unit is not told
    CHECK(b->unit()->current == nullptr);
    // updateCursor: after "abc" (3 * 8), first line
    CHECK(e.cur->x == 34);
    CHECK(e.cur->y == 21);
    // onTimer 0x1000706d every 400 ms toggles the cursor
    e.clk.t += 400;
    e.eng.timers().poll();
    CHECK_FALSE(e.cur->visible);
    e.clk.t += 400;
    e.eng.timers().poll();
    CHECK(e.cur->visible);
    CHECK(e.run("E^DEACTIVE()").type == VType::None);
    CHECK_FALSE(b->active);
    CHECK(e.logged() == "io");
    e.clk.t += 800;
    e.eng.timers().poll();
    CHECK(e.cur->visible);  // timer gone, the cursor left as it was
    // no check of the old state: DEACTIVE again signals again
    e.run("E^DEACTIVE()");
    CHECK(e.logged() == "ioo");
}

TEST_CASE("EDITBOX ENABLE / DISABLE: +0x7e, the button, an active box loses the focus (0x10002dba 0x10002563)") {
    EditEnv e(editbox("E", "0,0,200,20", ""));
    e.on(e.obj("E"), "ONFOCUSOFF", "o");
    auto* b = e.box("E");
    e.run("E^ACTIVE()");
    CHECK(e.run("E^DISABLE()").type == VType::None);
    CHECK_FALSE(b->boxEnabled);
    CHECK_FALSE(b->button.enabled);
    CHECK_FALSE(b->button.btnEnabled);
    CHECK_FALSE(b->active);
    CHECK(e.logged() == "o");
    e.run("E^DISABLE()");  // not active: no signal
    CHECK(e.logged() == "o");
    e.run("E^ACTIVE()");
    e.type("a");  // disabled: no letters
    CHECK(b->text == "");
    // CEditBox6::enable 0x10004313 drops the focus whatever the new state
    CHECK(e.run("E^ENABLE()").type == VType::None);
    CHECK(b->boxEnabled);
    CHECK(b->button.enabled);
    CHECK_FALSE(b->active);
    CHECK(e.logged() == "oo");
}

TEST_CASE("EDITBOX MOVE / SETPOSITION / SETRECT: rect, text, button and cursor follow (0x1000658c 0x10004318 0x10004e8a)") {
    EditEnv e(editbox("E", "10,20,110,40", "ab"));
    auto* b = e.box("E");
    CHECK(e.run("E^MOVE(5,-3)").type == VType::None);
    CHECK(b->rect.x0 == 15);
    CHECK(b->rect.y0 == 17);
    CHECK(b->rect.x1 == 115);
    CHECK(b->rect.y1 == 37);
    CHECK(b->label()->posX == 15);
    CHECK(b->label()->posY == 17);
    CHECK(b->button.rect.x0 == 15);
    CHECK(e.cur->x == 15);  // cursor position 0: rect.x0, rect.y0 + 1
    CHECK(e.cur->y == 18);
    CHECK(e.run("E^SETPOSITION(100,200)").type == VType::None);
    CHECK(b->rect.x0 == 100);
    CHECK(b->rect.y0 == 200);
    CHECK(b->rect.x1 == 200);
    CHECK(b->rect.y1 == 220);
    CHECK(b->button.rect.y1 == 220);
    CHECK(e.cur->y == 201);
    CHECK(e.run("E^SETRECT(1,2,30,40)").type == VType::None);
    CHECK(b->rect.x0 == 1);
    CHECK(b->rect.y0 == 2);
    CHECK(b->rect.x1 == 30);
    CHECK(b->rect.y1 == 40);
    CHECK(b->label()->rect.x1 == 30);
    CHECK(b->button.rect.x1 == 30);
    CHECK(e.cur->x == 1);
}

TEST_CASE("EDITBOX SETPRIORITY: CRefreshScreen::SetPriority on the text (0x10005529)") {
    EditEnv e(editbox("E", "0,0,10,10", "", 3));
    CHECK(e.eng.canvas().priority(e.box("E")->label()) == 3);
    CHECK(e.run("E^SETPRIORITY(42)").type == VType::None);
    CHECK(e.eng.canvas().priority(e.box("E")->label()) == 42);
}

TEST_CASE("EDITBOX SETCURSORPOS: +0x2c, cursor after its line, lines (font h - 4) apart (0x100022cf 0x10006d3e)") {
    EditEnv e(editbox("E", "10,20,60,80", "ab|cde"));
    auto* b = e.box("E");
    CHECK(e.run("E^SETCURSORPOS(2)").type == VType::None);
    CHECK(b->cursorPos == 2);
    // "ab" is 16 wide; the line count is every '|' of the text, not the cursor's line
    CHECK(e.cur->x == 26);
    CHECK(e.cur->y == (10 - 4) * 1 + 20 + 1);
    e.run("E^SETCURSORPOS(5)");  // "cd" after the bar
    CHECK(e.cur->x == 26);
    e.run("E^SETCURSORPOS(0)");
    CHECK(e.cur->x == 10);
    CHECK(e.cur->y == 21);
    // past the right edge (10 + 56 is not < 60) the cursor stays put
    e.run("E^SETTEXT(\"abcdefg\")");
    e.run("E^SETCURSORPOS(7)");
    CHECK(e.cur->x == 10);
    e.run("E^SETCURSORPOS(5)");
    CHECK(e.cur->x == 50);
    CHECK(e.cur->y == 21);
}

TEST_CASE("riwc CEditBox6::updateCursor 0x1001dbc0: one line, the cursor at the rect bottom - height - 5") {
    const engine::GameProfile* was = engine::swapGame(&engine::gameRiwc);
    {
        EditEnv e(editbox("E", "10,20,60,80", "ab|cde"));
        auto* b = e.box("E");
        // the label is a plain CText6 (0x100e0c50), one line
        CHECK(b->label()->singleLine);
        // no '|' lines: x after Left(2) "ab" (16 wide), y = 80 - 0 (the cursor's height) - 5
        b->setCursorPos(2);
        CHECK(e.cur->x == 26);
        CHECK(e.cur->y == 75);
        // Left(5) "ab|cd" is measured whole, the bar too
        b->setCursorPos(5);
        CHECK(e.cur->x > 26);
        CHECK(e.cur->y == 75);
        b->setCursorPos(0);
        CHECK(e.cur->x == 10);
        CHECK(e.cur->y == 75);
        // past the right edge the cursor stays put, as rikn's
        b->setText("abcdefg");
        b->setCursorPos(7);
        CHECK(e.cur->x == 10);
        b->setCursorPos(5);
        CHECK(e.cur->x == 50);
    }
    engine::swapGame(was);
}

TEST_CASE("EDITBOX SETCOLOR: 565 with r unmasked, g & 0x3f, b & 0x1f, through a short (0x100063de)") {
    EditEnv e(editbox("E", "0,0,10,10"));
    auto* b = e.box("E");
    CHECK(e.run("E^SETCOLOR(255,255,255)").type == VType::None);
    CHECK(b->color == (int)(int16_t)0xffff);
    CHECK(b->label()->color == 0xffff);
    e.run("E^SETCOLOR(8,4,8)");
    CHECK(b->color == 0x0821);
    e.run("E^SETCOLOR(0,256,0)");
    CHECK(b->color == 0);
    e.run("E^SETCOLOR(0,0,256)");
    CHECK(b->color == 0);
    e.run("E^SETCOLOR(248,0,0)");
    CHECK(b->color == (int)(int16_t)0xf800);
}

TEST_CASE("EDITBOX: a box deleted under its object raises ONFOCUSOFF (~CEditBox6 N 0x100a61e0)") {
    {
        EditEnv e(editbox("E", "0,0,100,20", "ab"));
        e.on(e.obj("E"), "ONFOCUSOFF", "f");
        auto* unit = e.box("E")->unit();
        REQUIRE(unit);
        // the unit's flush deletes every box; the EDITBOX is still its notifier
        unit->flush();
        CHECK(e.logged() == "f");
        CHECK(e.obj("E")->box() == nullptr);
    }
    {
        // ~CMC_EditBox takes itself off the notifiers before the box goes: no signal
        EditEnv e(editbox("E", "0,0,100,20", "ab"));
        e.on(e.obj("E"), "ONFOCUSOFF", "f");
        auto owned = e.scene.removeObject(e.obj("E"));
        owned.reset();
        CHECK(e.logged() == "");
    }
}

TEST_CASE("EDITBOX SETCOLOR in a 15 bit window: 555 with every channel masked (N 0x10057ba0 / W 0x10058020)") {
    EditEnv e(editbox("E", "0,0,10,10"));
    auto* b = e.box("E");
    e.eng.canvas().bpp = 15;
    e.run("E^SETCOLOR(255,255,255)");
    CHECK(b->color == 0x7fff);
    CHECK(b->label()->color == 0x7fff);
    e.run("E^SETCOLOR(256,8,248)");  // r masked to 5 bits, 565 would keep it
    CHECK(b->color == ((1 << 5) | 31));
    e.run("E^SETCOLOR(255,0,0)");
    CHECK(b->color == 0x7c00);
    e.eng.canvas().bpp = 16;
    e.run("E^SETCOLOR(255,0,0)");
    CHECK(b->color == (int)(int16_t)0xf800);
}

TEST_CASE("EDITBOX SETREADONLY: +0x7c stops letters and keys, ESC included (0x1000607d)") {
    EditEnv e(editbox("E", "0,0,200,20", "ab"));
    e.on(e.obj("E"), "ONESC", "x");
    e.run("E^ACTIVE()");
    CHECK(e.run("E^SETREADONLY(TRUE)").type == VType::None);
    CHECK(e.box("E")->readOnly);
    e.type("c");
    e.key(0x0e);
    e.key(0x01);
    CHECK(e.box("E")->text == "ab");
    CHECK(e.logged() == "");
    e.run("E^SETREADONLY(FALSE)");
    e.key(0x01);
    CHECK(e.logged() == "x");
}

TEST_CASE("EDITBOX ENABLENL: +0x7d = !arg; ENTER adds '|' at the end, then ONENTER (0x100039f4 0x10003085)") {
    EditEnv e(editbox("E", "0,0,200,20", "ab"));
    e.on(e.obj("E"), "ONENTER", "n");
    auto* b = e.box("E");
    e.run("E^ACTIVE()");
    e.run("E^SETCURSORPOS(1)");
    e.key(0x1c);
    CHECK(b->text == "ab|");  // at the end, the cursor only moves on by one
    CHECK(b->cursorPos == 2);
    CHECK(e.logged() == "n");
    CHECK(e.run("E^ENABLENL(FALSE)").type == VType::None);
    CHECK(b->noNewLine);
    e.key(0x1c);
    CHECK(b->text == "ab|");
    CHECK(e.logged() == "nn");
    e.run("E^ENABLENL(TRUE)");
    CHECK_FALSE(b->noNewLine);
}

TEST_CASE("EDITBOX onChar 0x10004093: insert at the cursor, the last-letter quirk, '<' '>' kept as '@' '$', ONCHANGED") {
    EditEnv e(editbox("E", "0,0,200,20", ""));
    e.on(e.obj("E"), "ONCHANGED", "c");
    auto* b = e.box("E");
    e.type("a");  // not active: nothing
    CHECK(b->text == "");
    e.run("E^ACTIVE()");
    e.type("abc");
    CHECK(b->text == "abc");
    CHECK(b->cursorPos == 3);
    CHECK(e.logged() == "ccc");
    CHECK(e.cur->x == 24);
    e.run("E^SETCURSORPOS(0)");
    e.type("x");
    CHECK(b->text == "xabc");
    CHECK(b->cursorPos == 1);
    e.run("E^SETCURSORPOS(2)");
    e.type("y");
    CHECK(b->text == "xaybc");
    // the cursor on the last letter (len - 1) appends after it
    e.run("E^SETCURSORPOS(4)");
    e.type("z");
    CHECK(b->text == "xaybcz");
    CHECK(b->cursorPos == 5);
    e.run("E^SETTEXT(\"\")");
    e.run("E^SETCURSORPOS(0)");
    e.type("<>");
    CHECK(b->text == "@$");
    CHECK(EditBox6::verify('<') == "@");
    CHECK(EditBox6::verify('>') == "$");
    CHECK(EditBox6::verify('q') == "q");
}

TEST_CASE("EDITBOX onChar: a line wider than the rect breaks at its last space, else before the letter") {
    // 40 wide: 5 letters of 8 fit, the 6th does not
    EditEnv e(editbox("E", "0,0,40,40", ""));
    auto* b = e.box("E");
    e.run("E^ACTIVE()");
    e.type("ab cd");
    CHECK(b->text == "ab cd");
    e.type("e");
    CHECK(b->text == "ab |cde");
    CHECK(b->cursorPos == 7);  // + 2
    EditEnv f(editbox("E", "0,0,40,40", ""));
    auto* c = f.box("E");
    f.run("E^ACTIVE()");
    f.type("abcde");
    f.type("f");
    CHECK(c->text == "abcde|f");
    // ENABLENL(FALSE): the letter is dropped
    EditEnv g(editbox("E", "0,0,40,40", ""));
    g.run("E^ACTIVE()");
    g.run("E^ENABLENL(FALSE)");
    g.type("abcdef");
    CHECK(g.box("E")->text == "abcde");
}

TEST_CASE("EDITBOX onKeyDown 0x10003085: LEFT RIGHT HOME END DELETE BACKSPACE ESC") {
    EditEnv e(editbox("E", "0,0,200,20", "abcd"));
    e.on(e.obj("E"), "ONESC", "e");
    e.on(e.obj("E"), "ONCHANGED", "c");
    auto* b = e.box("E");
    e.key(0xcb);  // not active
    CHECK(b->cursorPos == 0);
    e.run("E^ACTIVE()");
    CHECK(b->cursorPos == 4);
    e.key(0xcd);  // at the end
    CHECK(b->cursorPos == 4);
    e.key(0xcb);
    CHECK(b->cursorPos == 3);
    e.key(0xc7);
    CHECK(b->cursorPos == 0);
    e.key(0xcb);
    CHECK(b->cursorPos == 0);
    e.key(0xcf);
    CHECK(b->cursorPos == 4);
    e.key(0x0e);  // backspace
    CHECK(b->text == "abc");
    CHECK(b->cursorPos == 3);
    e.run("E^SETCURSORPOS(1)");
    e.key(0xd3);  // delete
    CHECK(b->text == "ac");
    CHECK(b->cursorPos == 1);
    e.key(0xd3);
    CHECK(b->text == "a");
    e.key(0xd3);  // at the end: nothing
    CHECK(b->text == "a");
    CHECK(b->label()->text == "a");
    e.key(0x01);
    CHECK(e.logged() == "e");  // edits by key send no ONCHANGED
}

TEST_CASE("EDITBOX button / mouse: a release inside asks the unit, a click outside drops it (0x10002d74 0x10007af4)") {
    EditEnv e(editbox("E", "10,10,50,30", "ab") + editbox("G", "100,10,150,30", "xy"));
    e.on(e.obj("E"), "ONFOCUSON", "Ei");
    e.on(e.obj("E"), "ONFOCUSOFF", "Eo");
    e.on(e.obj("G"), "ONFOCUSON", "Gi");
    auto* b = e.box("E");
    auto* g = e.box("G");
    auto& in = e.eng.input();
    auto& cv = e.eng.canvas();
    in.onLButtonDown(cv, 20, 20);
    CHECK_FALSE(b->active);
    in.onLButtonUp(cv, 20, 20);
    CHECK(b->active);
    CHECK(b->unit()->current == b);
    CHECK(e.logged() == "Ei");
    in.onLButtonDown(cv, 120, 20);
    in.onLButtonUp(cv, 120, 20);
    CHECK_FALSE(b->active);
    CHECK(g->active);
    CHECK(e.logged() == "EiEoGi");
    // outside every box: the unit's box loses the focus
    in.onLButtonDown(cv, 300, 300);
    CHECK_FALSE(g->active);
    CHECK(g->unit()->current == nullptr);
    // a disabled box's button does nothing
    e.run("E^DISABLE()");
    in.onLButtonDown(cv, 20, 20);
    in.onLButtonUp(cv, 20, 20);
    CHECK_FALSE(b->active);
}

TEST_CASE("EDITBOX TAB: CUnit6 next / prev skip disabled boxes and wrap (0x10003887 0x100052f9 0x1000699c)") {
    EditEnv e(editbox("A", "0,0,10,10") + editbox("B", "20,0,30,10") + editbox("C", "40,0,50,10"));
    auto* a = e.box("A");
    auto* b = e.box("B");
    auto* c = e.box("C");
    auto* u = a->unit();
    REQUIRE(u == b->unit());
    CHECK(u->boxes.size() == 3);
    CHECK(u->currentIndex() == -1);
    u->onKeyDown(0x0f);  // nothing active: nothing
    CHECK(u->current == nullptr);
    u->activate(a);
    CHECK(u->currentIndex() == 0);
    u->onKeyDown(0x0f);
    CHECK(u->current == b);
    CHECK_FALSE(a->active);
    CHECK(b->active);
    e.run("C^DISABLE()");
    u->onKeyDown(0x0f);  // C skipped, wraps to A
    CHECK(u->current == a);
    e.eng.input().key(0x2a, true);  // left shift: backwards, C skipped
    u->onKeyDown(0x0f);
    CHECK(u->current == b);
    e.eng.input().key(0x2a, false);
    e.run("A^DISABLE()");
    e.run("B^ACTIVE()");
    u->onKeyDown(0x0f);  // only B is enabled: stays
    CHECK(u->current == b);
    CHECK(c->boxEnabled == false);
}

TEST_CASE("EDITBOX: unit removal on destruction, flushEditBoxes 0x100046a1 leaves runner calls harmless") {
    EditEnv e(editbox("E", "0,0,10,10", "t"));
    auto* b = e.box("E");
    auto* u = b->unit();
    auto keep = u->shared_from_this();  // the last box's going takes the unit with it
    u->activate(b);
    {
        auto file = std::make_shared<script::CnvFile>(script::parseCnvLines(editbox("X", "0,0,1,1")));
        auto objs = e.eng.createObjects(&e.scene, file);
        CHECK(u->boxes.size() == 2);
        e.scene.removeObject(objs[0]);
    }
    CHECK(u->boxes.size() == 1);
    // the last box held the unit: flush lets go of it
    u->flush();
    CHECK(u->boxes.empty());
    CHECK(u->current == nullptr);
    CHECK(e.obj("E")->box() == nullptr);
    // the dll would use the freed box; here nothing happens
    CHECK(e.run("E^GETTEXT()").s == "");
    CHECK(e.run("E^SETTEXT(\"a\")").type == VType::None);
}

TEST_CASE("EDITBOX: no FONT object (a null font in the dll) measures 0") {
    EditEnv e(editbox("E", "0,0,10,10", ""), false);
    auto* b = e.box("E");
    REQUIRE(b);
    CHECK(b->textLength("abc") == 0);
    e.run("E^ACTIVE()");
    e.type("abc");
    CHECK(b->text == "abc");
}

TEST_CASE("EDITBOX: a FONT without DEF_ fonts has no base, CFontCollection::getLetterWidth 0x10006d1b gives 0") {
    EditEnv e(editbox("E", "0,0,10,10", ""), false);
    auto f = std::make_unique<objects::Font>(&e.scene, nullptr);
    f->setName("F");
    e.scene.adopt(std::move(f));
    auto file = std::make_shared<script::CnvFile>(script::parseCnvLines(editbox("G", "0,0,10,10")));
    e.eng.initObjects(e.eng.createObjects(&e.scene, file));
    auto* b = e.box("G");
    REQUIRE(b);
    CHECK(b->textLength("abc") == 6);  // only the + 2 of each letter
}

TEST_CASE("EDITBOX: the text is a CMultilineText6 clipped to the rect, '|' breaks lines (0x10004ac5 0x100073e2)") {
    EditEnv e(editbox("E", "10,20,110,60", "ab|cd"));
    auto* l = e.box("E")->label();
    CHECK(l->clip.x0 == 0);
    CHECK(l->clip.y0 == 0);
    CHECK(l->clip.x1 == 100);
    CHECK(l->clip.y1 == 40);
    CHECK(l->lines.size() > 1);
    e.run("E^SETRECT(0,0,30,15)");
    CHECK(l->clip.x1 == 30);
    CHECK(l->clip.y1 == 15);
    CHECK(l->posX == 0);
    CHECK(l->posY == 0);
}

TEST_CASE("EDITBOX: letters reach onChar through the window's key listeners (Input::onChar)") {
    EditEnv e(editbox("E", "0,0,200,20", ""));
    e.run("E^ACTIVE()");
    e.eng.input().onChar('k');
    CHECK(e.box("E")->text == "k");
}

TEST_CASE("EDITBOX CText6::getLength 0x100d0c50: letter widths + 2, a space as wide as 'l'") {
    EditEnv e(editbox("E", "0,0,10,10"));
    auto* b = e.box("E");
    CHECK(b->textLength("") == 0);
    CHECK(b->textLength("a") == 8);
    CHECK(b->textLength("a b") == 24);
}

namespace {
std::string editLe(uint32_t v) {
    std::string s;
    for (int i = 0; i < 4; i++) s.push_back((char)((v >> (8 * i)) & 0xff));
    return s;
}
std::string editStr(const std::string& s) { return editLe((uint32_t)s.size()) + s; }
}

TEST_CASE("EDITBOX serialize storing: FONT, box rect, text, CURSOR (0x10004db8, CXArchive << 0x10001c76 0x10005051)") {
    EditEnv e(editbox("E", "10,20,110,40", "ab"));
    objects::XArchive ar;
    e.obj("E")->serialize(ar);
    std::string want = editStr("F") + editLe(10) + editLe(20) + editLe(110) + editLe(40) + editStr("ab") + editStr("CUR");
    CHECK(ar.data == want);
}

TEST_CASE("EDITBOX serialize loading: writes instead of reading, then a new empty box from the unit (0x10004db8)") {
    EditEnv e(editbox("E", "10,20,110,40", "ab"));
    EditBox6* old = e.box("E");
    objects::XArchive ar;
    ar.storing = false;
    e.obj("E")->serialize(ar);
    CHECK(ar.data == editStr("F") + editLe(0) + editLe(0) + editLe(0) + editLe(0) + editStr("") + editStr("CUR"));
    EditBox6* b = e.box("E");
    REQUIRE(b);
    CHECK(b != old);
    CHECK(b->rect.x1 == 0);
    CHECK(b->text == "");
    CHECK(b->cursor() == e.cur);
    // the old box is not freed: both stay in the unit's list
    CHECK(b->unit()->boxes.size() == 2);
    CHECK(e.run("E^GETTEXT()").s == "");
}

TEST_CASE("EDITBOX typeToString: no case in CMC_Object::typeToString 0x100039c2, the number") {
    CHECK(objects::typeToString(objects::TEditBox) == "2009");
    CHECK(objects::typeToString(2014) == "2014");  // FILTER falls through to the number too
    CHECK(objects::typeToString(77) == "77");
    CHECK(objects::typeToString(objects::TImage) == "IMAGE");
    // the condition operator 7 ("type is") compares with it
    EditEnv e(editbox("E", "10,20,110,40"));
    CHECK(script::conditionValid("E", 7, "2009", e.ctx));
    CHECK_FALSE(script::conditionValid("E", 7, "EDITBOX", e.ctx));
}

TEST_CASE("EDITBOX cursor: the +0x30 pointer of setCursor 0x10003797 is kept, no lookup by name again") {
    EditEnv e(editbox("E", "10,20,110,40", "ab"));
    auto* b = e.box("E");
    CHECK(b->cursor() == e.cur);
    e.cur->setName("OTHER");  // the name no longer finds it: still the same graphic
    e.run("E^SETCURSORPOS(1)");
    CHECK(b->cursor() == e.cur);
    CHECK(e.cur->x == 10 + 8);
    // an IMAGE cursor goes through SetPosition 0x100076f8, its anchor taken off
    e.cur->anchorX = 3;
    e.run("E^SETCURSORPOS(0)");
    CHECK(e.cur->x == 7);
    // destroyed: a dangling pointer in the dll, dropped here (Input::forget reaches the button)
    auto gone = e.scene.removeObject(e.cur);
    gone.reset();
    CHECK(b->cursor() == nullptr);
    e.run("E^SETCURSORPOS(1)");  // nothing touched
}

TEST_CASE("EDITBOX mouse listener at 0x186a1 (registerMouseListener 0x10007545 from 0x100a4eb4)") {
    struct Eat : engine::MouseListener {
        bool onClick(int, int, int) override { return true; }
    };
    EditEnv e(editbox("E", "10,10,50,30", "ab"));
    auto* b = e.box("E");
    auto& in = e.eng.input();
    auto& cv = e.eng.canvas();
    Eat low, high;
    in.addMouseListener(&low, 0x186a0);
    in.onLButtonUp(cv, 20, 20);
    REQUIRE(b->active);
    in.onLButtonDown(cv, 300, 300);  // the box is asked before the lower one
    CHECK_FALSE(b->active);
    in.removeMouseListener(&low);
    in.addMouseListener(&high, 0x186a2);
    in.onLButtonUp(cv, 20, 20);
    REQUIRE(b->active);
    in.onLButtonDown(cv, 300, 300);  // the higher one takes the click first
    CHECK(b->active);
    in.removeMouseListener(&high);
}

TEST_CASE("EDITBOX DISABLE: CButton::Enable 0x100a3d50 ends the active cursor (via CEditBox6::enable 0x10004313)") {
    EditEnv e(editbox("E", "10,10,50,30", "ab"));
    auto& in = e.eng.input();
    in.beginActiveCursor();
    REQUIRE(in.cursorShape == engine::CursorActive);
    e.run("E^DISABLE()");
    CHECK(in.cursorShape == engine::CursorMain);
}

#ifdef BLOOMOO_GAME_DIR
TEST_CASE("EDITBOX ANIMO cursor: CAnimo::SetPosition 0x100ab910 puts every frame image at the point") {
    platform::vfs().mount(BLOOMOO_GAME_DIR);
    EditEnv e(std::vector<std::string>{"OBJECT=AC", "AC:TYPE=ANIMO", "AC:FILENAME=$COMMON\\CURSOR.ANN", "AC:VISIBLE=TRUE",
                                       "OBJECT=E", "E:TYPE=EDITBOX", "E:RECT=10,20,110,40", "E:TEXT=ab", "E:FONT=F",
                                       "E:CURSOR=AC"});
    auto* a = dynamic_cast<objects::Animo*>(e.scene.getObject("AC"));
    REQUIRE(a);
    REQUIRE(a->numImages() > 0);
    int gx = a->globalX();
    e.run("E^SETCURSORPOS(1)");
    for (int i = 0; i < a->numImages(); i++) {
        CHECK(a->imageX(i) == 18);
        CHECK(a->imageY(i) == 21);
    }
    CHECK(a->globalX() == gx);  // +0x230 untouched
}
#endif

// CMC_ObjectsContainer::unload 0x10025f10: the sequence's done(true) deletes its nodes before the
// SOUND declared ahead of it is deleted (c034743 guarded a port gap); both dlls
TEST_CASE("SEQUENCE: done first, its nodes go before the scene's SOUND and ANIMO") {
    SstSeq s;
    CHECK(s.sq()->doneFirst());
    CHECK(s.sq()->root() != nullptr);
    s.sq()->doneOnUnload();
    CHECK(s.sq()->tree().root == nullptr);
    // done() alone, done(false), keeps them: dropObject's delete follows
    SstSeq t;
    t.sq()->done();
    CHECK(t.sq()->tree().root != nullptr);
}

// CMC_Animo::done 0x1002edb0: substAnimation(0) for each holder, once the player exists
TEST_CASE("ANIMO: done gives each listed playable no animation") {
    SstSeq s;
    int gone = 0, kept = 0;
    int key = 0, key2 = 0;
    s.an->addSeq(&key, [] {}, [&] { gone++; });
    s.an->addSeq(&key2, nullptr, [&] { kept++; });
    s.an->seqFreed(&key2);  // not in the dll's list: leaves, no crash later
    s.an->done();
    CHECK(gone == 1);
    CHECK(kept == 0);
    // not loaded, +0x58 clear: no pass
    objects::Animo bare(&s.e.scene, nullptr);
    bare.addSeq(&key, [] {}, [&] { gone++; });
    bare.done();
    CHECK(gone == 1);
    bare.removeSeq(&key);
}

TEST_CASE("CSoundManager::add's owned flag: Flush deletes only owned nodes' sounds, the CSound4 ctor adds not owned") {
    // add N 0x100eeae0 (+5 owned), Flush 0x100eed30: domodal, owned sounds deleted, the list emptied
    engine::ManualClock clk;
    engine::SoundManager mgr;
    engine::SoundPlayer kept(clk, nullptr, &mgr);  // the ctor's add(this, false)
    REQUIRE(mgr.list().size() == 1);
    auto* owned = new engine::SoundPlayer(clk, nullptr, nullptr);
    mgr.add(owned, true);
    REQUIRE(mgr.list().size() == 2);
    mgr.flush();
    CHECK(mgr.list().empty());
    CHECK_FALSE(engine::SoundPlayer::alive(owned));
    CHECK(engine::SoundPlayer::alive(&kept));
}

TEST_CASE("CRandomizedSound::Play(bool): rand() % count picks the child, its vtable 0xc0 (0x100ec500)") {
    engine::ManualClock clk;
    engine::SoundManager mgr;
    engine::SoundPlayer parent(clk, nullptr, nullptr);
    std::vector<std::unique_ptr<engine::SoundPlayer>> kids;
    for (int i = 0; i < 3; i++) {
        auto k = std::make_unique<engine::SoundPlayer>(clk, nullptr, &mgr);
        auto pcm = std::make_shared<audio::Pcm>();
        pcm->samples.assign(2205, (int16_t)i);
        k->setData(pcm);
        kids.push_back(std::move(k));
    }
    parent.makeRandomized(std::move(kids));
    objects::seedCrtRand(3);
    int want = objects::crtRand() % 3;
    objects::seedCrtRand(3);
    parent.playLooped(true);
    REQUIRE(parent.randomCurrent() == parent.randomChildren()[(size_t)want].get());
    clk.t += 1000;
    CHECK(parent.randomCurrent()->isPlaying());
    CHECK_FALSE(parent.isPlaying());
    // stop(bool) is CSound4's: +0x90, then Stop (0xc8) overridden: the pick stops
    parent.stop(false);
    CHECK_FALSE(parent.randomCurrent()->isPlaying());
    // no children: nothing picked
    engine::SoundPlayer empty(clk, nullptr, nullptr);
    empty.makeRandomized({});
    empty.play();
    CHECK(empty.randomCurrent() == nullptr);
}

TEST_CASE("IMAGE DRAWONTO onto itself: queued, and its redraw copies the image into itself in the kernel's order") {
    // addObject 0x10004c50 has no self check; Redraw 0x100058cb then calls redraw(this) 0x10001933
    // with the image as its own destination: __copy_bpp15_16 0x10001a2d copies an odd first pixel,
    // then two pixels at a time, so a shift of one smears the row in pairs
    ImgEnv e(imgDef("A", kImgMapa11));  // 20x15, no alpha
    auto o = imgBmp(kImgMapa11);
    auto* img = e.img("A");
    e.run("A^SETPOSITION(1,0)");
    e.run("A^DRAWONTO(\"A\")");
    REQUIRE(img->queue.size() == 1);
    gfx::Surface s;
    s.resize(64, 64);
    img->draw(s);
    // the dll's loop over each row, on a copy of the saved pixels: 19 pixels from x 0 to x 1
    std::vector<uint16_t> want = o->px;
    for (int y = 0; y < 15; y++) {
        uint16_t* r = &want[(size_t)y * 20];
        int sx = 0, dx = 1;
        r[dx++] = r[sx++];
        for (int k = 0; k < 9; k++, sx += 2, dx += 2) {
            uint16_t a0 = r[sx], a1 = r[sx + 1];
            r[dx] = a0;
            r[dx + 1] = a1;
        }
    }
    CHECK(img->bitmap()->px == want);
    // the next redraw starts from the saved pixels again
    img->draw(s);
    CHECK(img->bitmap()->px == want);
}

TEST_CASE("IMAGE DRAWONTO onto itself with alpha: copyToCanvas reads the alpha it writes") {
    // the destination has an alpha plane, so copyToCanvas 0x100018c5 pixel by pixel, the source
    // alpha being the same plane
    ImgEnv e(imgDef("A", kImgMapa21));
    auto o = imgBmp(kImgMapa21);
    auto* img = e.img("A");
    e.run("A^SETPOSITION(0,1)");
    e.run("A^DRAWONTO(\"A\")");
    gfx::Surface s;
    s.resize(64, 64);
    img->draw(s);
    std::vector<uint16_t> P = o->px;
    std::vector<uint8_t> A = o->alpha;
    for (int y = 0; y < 14; y++)
        for (int x = 0; x < 20; x++) {
            size_t si = (size_t)y * 20 + x, di = (size_t)(y + 1) * 20 + x;
            uint8_t a = A[si];
            if (a == 0) continue;
            if (a == 0xff || A[di] == 0) {
                P[di] = P[si];
                A[di] = a == 0xff ? 0xff : a;
            } else {
                P[di] = gfx::blendAlpha16(P[di], P[si], a);
                unsigned t = (unsigned)A[di] + a;
                A[di] = (uint8_t)(t > 0xff ? 0xff : t);
            }
        }
    CHECK(img->bitmap()->px == P);
}
