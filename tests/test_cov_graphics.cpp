// IMAGE / CANVAS_OBSERVER / TEXT runner methods against the dll
#include <doctest.h>

#include <filesystem>

#include "engine/engine.h"
#include "engine/paths.h"
#include "formats/image.h"
#include "objects/canvasobserver.h"
#include "objects/container.h"
#include "objects/image.h"
#include "objects/misc.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/interp.h"

using namespace bloomoo;
using objects::Container;

namespace {
const char* kMapa11 = "$DANE\\GAME\\PRZYGODA\\KOLEJ\\IMGMAPA11.IMG";  // 20x15 at 0,0
const char* kMapa12 = "$DANE\\GAME\\PRZYGODA\\KOLEJ\\IMGMAPA12.IMG";  // 20x15 at 0,0
const char* kKropa = "$DANE\\GAME\\PRZYGODA\\LOTBALONEM\\KROPA.IMG";  // 13x13 at 97,56

struct Env {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    explicit Env(const std::vector<std::string>& lines) {
#ifdef BLOOMOO_GAME_DIR
        platform::vfs().mount(BLOOMOO_GAME_DIR);
#endif
        scene.setEngine(&eng);
        ctx.cont = &scene;
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
        eng.initObjects(eng.createObjects(&scene, f));
    }
    script::Value run(const std::string& s) { return script::runText(s, ctx); }
    template <class T> T* obj(const std::string& n) { return dynamic_cast<T*>(scene.getObject(n)); }
};

std::vector<std::string> image(const std::string& n, const std::string& file, bool toCanvas = false, int prio = 0) {
    return {"OBJECT=" + n, n + ":TYPE=IMAGE", n + ":FILENAME=" + file, n + ":VISIBLE=TRUE",
            n + ":TOCANVAS=" + std::string(toCanvas ? "TRUE" : "FALSE"), n + ":PRIORITY=" + std::to_string(prio)};
}

std::vector<std::string> operator+(std::vector<std::string> a, const std::vector<std::string>& b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}

std::shared_ptr<formats::Bitmap> gameBmp(const char* file) {
    auto d = platform::vfs().read(engine::resolveFile(file, ""));
    REQUIRE(d);
    auto img = formats::loadImg(*d);
    REQUIRE(img);
    return std::make_shared<formats::Bitmap>(img->bmp);
}
}

#ifdef BLOOMOO_GAME_DIR

// ---- IMAGE ----------------------------------------------------------------------

TEST_CASE("IMAGE HIDE: Visible(false), null result (hide 0x10003c38)") {
    Env e(image("K", kKropa));
    CHECK(e.run("K^ISVISIBLE()").b);
    CHECK(e.run("K^HIDE()").type == script::VType::None);
    CHECK_FALSE(e.run("K^ISVISIBLE()").b);
    CHECK_FALSE(e.obj<objects::Image>("K")->isVisible());
}

TEST_CASE("IMAGE GETPOSITIONY: GetPosition().y, file position then set (getPositionY 0x10005d71)") {
    Env e(image("K", kKropa));
    CHECK(e.run("K^GETPOSITIONY()").type == script::VType::Int);
    CHECK(e.run("K^GETPOSITIONY()").i == 56);
    e.run("K^SETPOSITION(3,-9)");
    CHECK(e.run("K^GETPOSITIONY()").i == -9);
}

TEST_CASE("IMAGE GETWIDTH / GETHEIGHT: bitmap size, 0 without a file (0x10006c6c 0x100052bd)") {
    Env e(image("K", kKropa) + image("M", kMapa11) + std::vector<std::string>{"OBJECT=N", "N:TYPE=IMAGE"});
    CHECK(e.run("K^GETWIDTH()").i == 13);
    CHECK(e.run("K^GETHEIGHT()").i == 13);
    CHECK(e.run("M^GETWIDTH()").i == 20);
    CHECK(e.run("M^GETHEIGHT()").i == 15);
    e.run("M^SETPOSITION(50,50)");  // the position does not enter the size
    CHECK(e.run("M^GETWIDTH()").i == 20);
    CHECK(e.run("N^GETWIDTH()").i == 0);
    CHECK(e.run("N^GETHEIGHT()").i == 0);
}

TEST_CASE("IMAGE GETPIXEL: bounds from the position, raw x + w*y index, signed (getPixel 0x100026f3)") {
    Env e(image("M", kMapa11));
    auto bmp = gameBmp(kMapa11);
    auto px = [&](int x, int y) { return (int)(int16_t)bmp->px[(size_t)y * bmp->w + x]; };
    CHECK(e.run("M^GETPIXEL(3,2)").i == px(3, 2));
    CHECK(e.run("M^GETPIXEL(19,14)").i == px(19, 14));
    CHECK(e.run("M^GETPIXEL(20,0)").i == 0);
    CHECK(e.run("M^GETPIXEL(0,15)").i == 0);
    CHECK(e.run("M^GETPIXEL(-1,0)").i == 0);
    e.run("M^SETPOSITION(5,5)");
    CHECK(e.run("M^GETPIXEL(0,0)").i == 0);         // now outside
    CHECK(e.run("M^GETPIXEL(6,7)").i == px(6, 7));  // not px(1, 2)
    CHECK(e.run("M^GETPIXEL(25,5)").i == 0);
}

// ---- CANVAS_OBSERVER ------------------------------------------------------------

TEST_CASE("CANVAS_OBSERVER REFRESH: Invalidate only, null result (refresh 0x10002a90)") {
    Env e(std::vector<std::string>{"OBJECT=CO", "CO:TYPE=CANVAS_OBSERVER"} + image("K", kKropa, true, 3));
    e.run("CO^SETBACKGROUND(\"" + std::string(kMapa11) + "\")");
    e.run("CO^MOVEBKG(2,1)");
    CHECK(e.run("CO^REFRESH()").type == script::VType::None);
    CHECK(e.eng.canvas().items().size() == 1);
    CHECK(e.eng.canvas().backgroundX() == 2);
    CHECK(e.eng.canvas().backgroundY() == 1);
}

TEST_CASE("CANVAS_OBSERVER GETGRAPHICSAT: filters, NULL, UNKNOWN, GETGRAPHICSAT2 searches parents") {
    Env e(std::vector<std::string>{"OBJECT=CO", "CO:TYPE=CANVAS_OBSERVER"} + image("K", kMapa11, true, 5) +
          image("L", kMapa12, true, 7));
    e.run("L^SETPOSITION(200,200)");
    CHECK(e.run("CO^GETGRAPHICSAT(5,5)").s == "K");
    CHECK(e.run("CO^GETGRAPHICSAT(100,100)").s == "NULL");
    CHECK(e.run("CO^GETGRAPHICSAT(5,5,FALSE,6,9)").s == "NULL");  // below the window
    CHECK(e.run("CO^GETGRAPHICSAT(5,5,FALSE,0,5)").s == "K");
    CHECK(e.run("CO^GETGRAPHICSAT(5,5,FALSE,6)").s == "K");  // min alone is ignored (needs 5 args)
    e.run("K^HIDE()");
    CHECK(e.run("CO^GETGRAPHICSAT(5,5)").s == "K");
    CHECK(e.run("CO^GETGRAPHICSAT(5,5,TRUE)").s == "NULL");
    CHECK(e.run("CO^GETGRAPHICSAT(205,205)").s == "L");

    // asked from a child container: case 5 stays local, case 13 walks up
    Container inner{&e.scene, "IN", objects::TGroup};
    inner.setEngine(&e.eng);
    script::Ctx ic;
    ic.cont = &inner;
    CHECK(script::runText("CO^GETGRAPHICSAT(205,205)", ic).s == "UNKNOWN");
    CHECK(script::runText("CO^GETGRAPHICSAT2(205,205)", ic).s == "L");
}

TEST_CASE("CANVAS_OBSERVER GETGRAPHICSAT: a graphic held by a class instance answers with the instance name") {
    // the paris minigame opens kretes' item popup on SCLICKSEL^KRET, kretes being a walker
    // class instance whose animation lives inside it (getGraphicsObjectName 0x10003850, 0xbbc)
    auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_clsgfx";
    std::filesystem::remove_all(dir);
    platform::vfs().mount(BLOOMOO_GAME_DIR);
    platform::vfs().setSaveDir(dir.string());
    std::string body;
    for (auto& l : image("ANNWALK", kMapa11, true, 500)) body += l + "\n";
    platform::vfs().put("common/classes/tclsgfx.class", body);
    Env e({"OBJECT=CO", "CO:TYPE=CANVAS_OBSERVER", "OBJECT=CLSW", "CLSW:TYPE=CLASS", "CLSW:DEF=TCLSGFX.CLASS",
           "CLSW:BASE="});
    e.run("CLSW^NEW(\"KRET\")");
    REQUIRE(e.scene.getObject("KRET"));
    CHECK(e.run("CO^GETGRAPHICSAT(5,5,TRUE,400,2199,FALSE)").s == "KRET");
    CHECK(e.run("CO^GETGRAPHICSAT(100,100,TRUE,400,2199,FALSE)").s == "NULL");
}

TEST_CASE("CANVAS_OBSERVER GETGRAPHICSAT: a TEXT on the canvas is found by name (0x10003850)") {
    Env e({"OBJECT=CO", "CO:TYPE=CANVAS_OBSERVER", "OBJECT=T", "T:TYPE=TEXT", "T:TOCANVAS=TRUE", "T:VISIBLE=TRUE",
           "T:RECT=0,0,100,100"});
    auto* t = e.obj<objects::Text>("T");
    REQUIRE(t);
    // no font: zero sized, nothing to hit
    CHECK(e.run("CO^GETGRAPHICSAT(50,50)").s == "NULL");
    CHECK(objects::graphicsObjectName(&e.scene, t, false) == "T");
    CHECK(objects::graphicsObject(&e.scene, "T") == t);
}

TEST_CASE("CANVAS_OBSERVER MOVEBKG: Move(x, y) on the background position (moveBkg 0x100058bc)") {
    Env e({"OBJECT=CO", "CO:TYPE=CANVAS_OBSERVER"});
    // the file position 97,56 is where the image lands in the background surface
    // (SetBackground(CGraphicsObject*) 0x1000523b), the scroll offset starts at 0
    e.run("CO^SETBACKGROUND(\"" + std::string(kKropa) + "\")");
    CHECK(e.eng.canvas().backgroundX() == 0);
    CHECK(e.eng.canvas().backgroundY() == 0);
    CHECK(e.run("CO^MOVEBKG(3,-4)").type == script::VType::None);
    e.run("CO^MOVEBKG(3,-4)");
    CHECK(e.eng.canvas().backgroundX() == 6);
    CHECK(e.eng.canvas().backgroundY() == -8);
}

TEST_CASE("CANVAS_OBSERVER PASTE: drawn into the background at x, y, position kept (paste 0x10001893)") {
    Env e(std::vector<std::string>{"OBJECT=CO", "CO:TYPE=CANVAS_OBSERVER"} + image("P", kMapa12));
    e.run("CO^SETBACKGROUND(\"" + std::string(kMapa11) + "\")");
    auto bg = gameBmp(kMapa11);
    auto src = gameBmp(kMapa12);
    CHECK(e.run("CO^PASTE(\"P\",3,2)").type == script::VType::None);
    gfx::Surface* b = e.eng.canvas().background();
    REQUIRE(b);
    for (int y = 0; y < 15; y++)
        for (int x = 0; x < 20; x++) {
            uint16_t want = (x >= 3 && y >= 2) ? src->px[(size_t)(y - 2) * 20 + (x - 3)] : bg->px[(size_t)y * 20 + x];
            CHECK(b->px[(size_t)y * 20 + x] == want);
        }
    CHECK(e.run("P^GETPOSITIONX()").i == 0);
    CHECK(e.run("P^GETPOSITIONY()").i == 0);
    e.run("CO^PASTE(\"NOPE\",0,0)");  // unknown name: nothing
}

TEST_CASE("CANVAS_OBSERVER PASTE of an anchored IMAGE: drawn at p - anchor, left the anchor off (N 0x1004cce0)") {
    // setPosition 0x10005925 -> SetPosition 0x100076f8 (minus the anchor), redraw 0x10001933,
    // setPosition 0x10005f01 of GetPosition 0x10007527's point: minus the anchor again
    Env e(std::vector<std::string>{"OBJECT=CO", "CO:TYPE=CANVAS_OBSERVER"} + image("P", kMapa12));
    e.run("CO^SETBACKGROUND(\"" + std::string(kMapa11) + "\")");
    auto bg = gameBmp(kMapa11);
    auto src = gameBmp(kMapa12);
    e.run("P^SETANCHOR(2,1)");
    e.run("CO^PASTE(\"P\",5,4)");
    gfx::Surface* b = e.eng.canvas().background();
    REQUIRE(b);
    for (int y = 0; y < 15; y++)
        for (int x = 0; x < 20; x++) {
            uint16_t want = (x >= 3 && y >= 3) ? src->px[(size_t)(y - 3) * 20 + (x - 3)] : bg->px[(size_t)y * 20 + x];
            CHECK(b->px[(size_t)y * 20 + x] == want);
        }
    CHECK(e.run("P^GETPOSITIONX()").i == -2);
    CHECK(e.run("P^GETPOSITIONY()").i == -1);
    // each PASTE moves it once more
    e.run("CO^PASTE(\"P\",5,4)");
    CHECK(e.run("P^GETPOSITIONX()").i == -4);
    CHECK(e.run("P^GETPOSITIONY()").i == -2);
}

#endif

// ---- TEXT ---------------------------------------------------------------------------

TEST_CASE("TEXT SETTEXT: &NBSP; to a space, tab to 8 spaces (setText 0x100022de, 0x10003fee)") {
    Env e({"OBJECT=T", "T:TYPE=TEXT", "T:TEXT=x\ty"});
    auto* t = e.obj<objects::Text>("T");
    REQUIRE(t);
    // the property goes through the same setText, but CMElementsLoader::getLine 0x1000554c has
    // already removed the tab from the cnv line
    CHECK(t->text == "xy");
    e.run("T^SETTEXT(\"x\ty\")");
    CHECK(t->text == "x        y");
    CHECK(e.run("T^SETTEXT(\"a&NBSP;b&NBSP;&NBSP;c\")").type == script::VType::None);
    CHECK(t->text == "a b  c");
    e.run("T^SETTEXT(\"a&nbsp;b\")");  // exact case only
    CHECK(t->text == "a&nbsp;b");
}

TEST_CASE("TEXT SETJUSTIFY: rect form, object form, exact names else CENTER (setJustify 0x10004a3e)") {
    Env e(std::vector<std::string>{"OBJECT=T", "T:TYPE=TEXT", "T:RECT=1,2,3,4"}
#ifdef BLOOMOO_GAME_DIR
          + image("K", kKropa)
#endif
    );
    auto* t = e.obj<objects::Text>("T");
    REQUIRE(t);
    // CMC_Text::CMC_Text: no HJUSTIFY / VJUSTIFY resolves "" to CENTER
    CHECK(t->hjust == objects::JCenter);
    CHECK(t->vjust == objects::JCenter);

    CHECK(e.run("T^SETJUSTIFY(10,20,110,60,\"RIGHT\",\"BOTTOM\")").type == script::VType::None);
    CHECK(t->rect.x0 == 10);
    CHECK(t->rect.y0 == 20);
    CHECK(t->rect.x1 == 110);
    CHECK(t->rect.y1 == 60);
    CHECK(t->hjust == objects::JRight);
    CHECK(t->vjust == objects::JBottom);
    CHECK(t->posX == 110);  // no font: zero sized
    CHECK(t->posY == 60);
    e.run("T^SETJUSTIFY(10,20,110,60,\"left\",\"TOP\")");
    CHECK(t->hjust == objects::JCenter);
    CHECK(t->vjust == objects::JTop);

#ifdef BLOOMOO_GAME_DIR
    e.run("T^SETJUSTIFY(\"K\",\"LEFT\",\"TOP\")");
    CHECK(t->rect.x0 == 97);
    CHECK(t->rect.y0 == 56);
    CHECK(t->rect.x1 == 110);
    CHECK(t->rect.y1 == 69);
    CHECK(t->posX == 97);
    CHECK(t->posY == 56);
#endif
    e.run("T^SETJUSTIFY(\"NOPE\",\"LEFT\",\"TOP\")");  // not found: an all zero rect
    CHECK(t->rect.x0 == 0);
    CHECK(t->rect.x1 == 0);
    CHECK(t->posX == 0);

    // CMultilineText6::setJustify 0x100066c2 arithmetic, a value of the other axis keeps the old one
    t->rect = {10, 20, 110, 60};
    t->hjust = objects::JCenter;
    t->vjust = objects::JCenter;
    t->layout(21, 9);
    CHECK(t->posX == 49);
    CHECK(t->posY == 35);
    t->hjust = objects::JTop;
    t->vjust = objects::JLeft;
    t->layout(0, 0);
    CHECK(t->posX == 49);
    CHECK(t->posY == 35);
    t->hjust = objects::JRight;
    t->vjust = objects::JBottom;
    t->layout(21, 9);
    CHECK(t->posX == 89);
    CHECK(t->posY == 51);
}

TEST_CASE("TEXT HIDE: Visible(false), null result (hide 0x1000223e)") {
    Env e({"OBJECT=T", "T:TYPE=TEXT", "T:VISIBLE=TRUE"});
    auto* t = e.obj<objects::Text>("T");
    REQUIRE(t);
    CHECK(t->isVisible());
    CHECK(e.run("T^HIDE()").type == script::VType::None);
    CHECK_FALSE(t->isVisible());
}

TEST_CASE("TEXT SETCOLOR: 565 packing with g and b masked (setColor 0x10007621)") {
    Env e({"OBJECT=T", "T:TYPE=TEXT"});
    auto* t = e.obj<objects::Text>("T");
    REQUIRE(t);
    CHECK(e.run("T^SETCOLOR(255,255,255)").type == script::VType::None);
    CHECK(t->color == 0xffff);
    e.run("T^SETCOLOR(8,4,8)");
    CHECK(t->color == 0x0821);
    e.run("T^SETCOLOR(0,256,0)");  // g >> 2 & 0x3f
    CHECK(t->color == 0);
    e.run("T^SETCOLOR(0,0,256)");  // b >> 3 & 0x1f
    CHECK(t->color == 0);
    e.run("T^SETCOLOR(512,0,0)");  // r is only cut by the short
    CHECK(t->color == 0);
    e.run("T^SETCOLOR(248,0,0)");
    CHECK(t->color == 0xf800);
}

TEST_CASE("CGraphicsObject::Copy 0x100b81d0: a clip gives its rows and is cleared, else the whole data") {
    bloomoo::formats::Bitmap s;
    s.w = 4, s.h = 3;
    for (int i = 0; i < 12; i++) s.px.push_back((uint16_t)i), s.alpha.push_back((uint8_t)(100 + i));
    bloomoo::gfx::Rect none;
    auto whole = bloomoo::objects::graphicsCopy(s, none);
    CHECK(whole.px == s.px);
    CHECK(whole.alpha == s.alpha);
    bloomoo::gfx::Rect clip{1, 1, 3, 3};
    auto c = bloomoo::objects::graphicsCopy(s, clip);
    CHECK(c.w == 2);
    CHECK(c.h == 2);
    CHECK(c.px == std::vector<uint16_t>{5, 6, 9, 10});
    CHECK(c.alpha == std::vector<uint8_t>{105, 106, 109, 110});
    CHECK(clip.x0 == 0);
    CHECK(clip.x1 == 0);
    // only x0 != x1 and y0 != y1 makes it a clip
    bloomoo::gfx::Rect flat{1, 1, 3, 1};
    CHECK(bloomoo::objects::graphicsCopy(s, flat).px == s.px);
    // past the data: the dll reads outside it, nothing here
    bloomoo::gfx::Rect past{2, 2, 4, 5};
    CHECK(bloomoo::objects::graphicsCopy(s, past).px.empty());
}

TEST_CASE("CGraphicsObject::Copy 0x100b81d0: the first index is a 32 bit product") {
    bloomoo::formats::Bitmap s;
    s.w = 65536, s.h = 1;
    for (int i = 0; i < 65536; i++) s.px.push_back((uint16_t)i);
    // 65536 * 65536 + 3 is 3 in 32 bits: the dll reads the row at 3
    bloomoo::gfx::Rect wrapped{3, 65536, 7, 65537};
    CHECK(bloomoo::objects::graphicsCopy(s, wrapped).px == std::vector<uint16_t>{3, 4, 5, 6});
    // 65536 * 32768 is negative in 32 bits: before the data
    bloomoo::gfx::Rect neg{3, 32768, 7, 32769};
    CHECK(bloomoo::objects::graphicsCopy(s, neg).px.empty());
    // 65536 * 32767 fits and is past the data
    bloomoo::gfx::Rect fits{3, 32767, 7, 32768};
    CHECK(bloomoo::objects::graphicsCopy(s, fits).px.empty());
}
