// the Image family's differences to the dlls ("Image family and the
// graphics core"), each fixed against its dll function
#include <doctest.h>

#include <csignal>
#include <filesystem>
#include <cstring>
#include <functional>
#include <map>
#include <sys/wait.h>
#include <unistd.h>

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/paths.h"
#include "engine/resources.h"
#include "formats/compression.h"
#include "formats/image.h"
#include "gfx/canvas.h"
#include "gfx/surface.h"
#include "objects/behaviour.h"
#include "objects/canvasobserver.h"
#include "objects/container.h"
#include "objects/image.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/interp.h"

using namespace bloomoo;

namespace {
// runs fn in a child with strict mode on; true when it aborted (strictCrash)
bool abortsInStrictMode(const std::function<void()>& fn) {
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

struct GameScope {
    explicit GameScope(const char* g) { REQUIRE(engine::setGame(g)); }
    ~GameScope() { engine::setGame("rikn"); }
};

struct Env {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container scene{nullptr, "S", objects::TScene};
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
    objects::Image* img(const std::string& n) { return dynamic_cast<objects::Image*>(scene.getObject(n)); }
};

const char* kKropa = "$DANE\\GAME\\PRZYGODA\\LOTBALONEM\\KROPA.IMG";  // 13x13 at 97,56
const char* kMapa11 = "$DANE\\GAME\\PRZYGODA\\KOLEJ\\IMGMAPA11.IMG";  // 20x15 at 0,0
const char* kMapa12 = "$DANE\\GAME\\PRZYGODA\\KOLEJ\\IMGMAPA12.IMG";  // 20x15 at 0,0
const char* kMapa21 = "$DANE\\GAME\\PRZYGODA\\KOLEJ\\IMGMAPA21.IMG";  // 20x15 at 0,0

// CMC_Image::serialize's loading order: name, (priority == -1), visible, +0x60, toRelease, +0x6a
std::string imageArchive(const std::string& name, bool offScreen, bool vis, int prio, bool rel, bool pre) {
    std::string s("\0\0\0", 3);
    uint32_t n = (uint32_t)name.size();
    s += std::string{(char)n, (char)(n >> 8), (char)(n >> 16), (char)(n >> 24)} + name;
    s += std::string{(char)offScreen, (char)vis, (char)prio, (char)(prio >> 8), (char)(prio >> 16), (char)(prio >> 24),
                     (char)rel, (char)pre};
    return s;
}

std::vector<std::string> image(const std::string& n, const std::string& file, const std::string& extra = "") {
    std::vector<std::string> l = {"OBJECT=" + n, n + ":TYPE=IMAGE", n + ":FILENAME=" + file, n + ":VISIBLE=TRUE",
                                  n + ":TOCANVAS=FALSE", n + ":PRIORITY=0"};
    if (!extra.empty()) l.push_back(n + ":" + extra);
    return l;
}

std::vector<std::string> operator+(std::vector<std::string> a, const std::vector<std::string>& b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}
}

#ifdef BLOOMOO_GAME_DIR
TEST_CASE("redraw with a clipping rect that misses the visible rect: nothing by default, strictCrash in strict") {
    // fixed; unreachable in RiKN/RiKwA: no SETCLIPPING in either game, and the only clips written back
    // are PASTE's on IMG1..IMG3 of slon.cnv, each pasted once in __INIT__ (clip = the visible rect
    // of that draw) and never shown (VISIBLE=FALSE, no SHOW, no other paste or DRAWONTO)
    Env e(image("K", kKropa));
    auto* k = e.img("K");
    REQUIRE(k);
    e.run("K^SETCLIPPING(20,20,30,30)");
    gfx::Surface s;
    s.resize(200, 200);
    s.fill(0x1234);
    k->drawAt(s, 0, 0);
    for (uint16_t p : s.px) REQUIRE(p == 0x1234);
    CHECK(abortsInStrictMode([&] {
        gfx::Surface t;
        t.resize(200, 200);
        k->drawAt(t, 0, 0);
    }));
    // a clip that overlaps draws only that part
    e.run("K^SETCLIPPING(0,0,5,5)");
    k->drawAt(s, 0, 0);
    CHECK(s.px[6] == 0x1234);
    CHECK(s.px[6 * 200] == 0x1234);
}

TEST_CASE("IMAGE LINK of another size: the other's buffers read with this size, both ways, later changes too") {
    // fixed; unreachable in RiKN/RiKwA: LINK is only called on EXTWORLD, FLTROT, FROTATE and FLTCOL.
    // link N 0x10064d30: +0x44 = the other's GetDataPtr, AlphaChannel N 0x10002f36 stores the
    // other's +0xb0 pointer, this image keeps its own size
    const char* kMapa = "$DANE\\GAME\\PRZYGODA\\KOLEJ\\IMGMAPA11.IMG";  // 20x15 at 0,0
    Env e(image("K", kKropa) + image("M", kMapa));
    e.run("K^LINK(\"M\")");
    CHECK(e.run("K^GETWIDTH()").i == 13);
    // GETPIXEL indexes with the raw arguments, so at 0,0
    e.run("K^SETPOSITION(0,0)");
    auto kp = [&](int i) { return e.run("K^GETPIXEL(" + std::to_string(i % 13) + "," + std::to_string(i / 13) + ")").i; };
    auto mp = [&](int i) { return e.run("M^GETPIXEL(" + std::to_string(i % 20) + "," + std::to_string(i / 20) + ")").i; };
    for (int i : {0, 5, 12, 13, 19, 20, 40, 168}) CHECK(kp(i) == mp(i));
    // the other changes its pixels: this image shows them
    e.run("M^FLIPV()");
    for (int i : {0, 5, 12, 13, 19, 20, 40, 168}) CHECK(kp(i) == mp(i));
    // this image changes them: the other has them
    int before12 = kp(12);
    e.run("K^FLIPV()");
    CHECK(mp(0) == before12);
    for (int i : {0, 5, 12, 13, 19, 20, 40, 168}) CHECK(kp(i) == mp(i));
}

TEST_CASE("IMAGE with PRELOAD there and not TRUE: only the file name, size 0, until LOAD") {
    // fixed; unreachable in RiKN/RiKwA: all 47 / 32 IMAGE elements have PRELOAD=TRUE. CMC_Image
    // ctor N 0x10063850 (b at 0x100639f3) and CMC_Image::load N 0x100631c0 with b false
    Env none(image("K", kKropa));
    CHECK(none.run("K^GETWIDTH()").i == 13);
    Env no(image("K", kKropa, "PRELOAD=FALSE"));
    CHECK(no.run("K^GETWIDTH()").i == 0);
    CHECK(no.run("K^GETPOSITIONX()").i == 0);
    no.run("K^SHOW()");
    CHECK(no.run("K^GETWIDTH()").i == 0);
    no.run(std::string("K^LOAD(\"") + kKropa + "\")");
    CHECK(no.run("K^GETWIDTH()").i == 13);
    CHECK(no.run("K^GETPOSITIONX()").i == 97);
    // a file the scene's resources hold already is that CImage
    Env shared(image("A", kKropa, "PRELOAD=TRUE") + image("K", kKropa, "PRELOAD=NO"));
    CHECK(shared.run("K^GETWIDTH()").i == 13);
}
#endif

TEST_CASE("copyToCanvas blends a partial alpha with RiKN's formula in both games") {
    // fixed; unreachable in RiKN/RiKwA: a destination with alpha is only an IMAGE's DRAWONTO queue
    // and neither game calls ^DRAWONTO(. copyToCanvas N 0x100b6330 and W 0x100b6d60 are the same
    // code: ((mul + d * 256) >> 8) + 1 clamped, where RiKwA's own __copy_alpha16 is the MMX loop
    for (const char* g : {"rikn", "rikwa"}) {
        GameScope scope(g);
        formats::Bitmap src;
        src.w = src.h = 1;
        src.px = {0xffff};
        src.alpha = {0x04};
        gfx::Surface dst;
        dst.resize(1, 1);
        dst.px[0] = 0x0000;
        dst.alpha = {0x10};
        gfx::blit(dst, src, 0, 0, 0xff, nullptr);
        CHECK(dst.px[0] == gfx::blendAlpha16Rikn(0x0000, 0xffff, 0x04));
        CHECK(dst.px[0] == 0x0821);  // each channel 0 + 1, where the MMX blend leaves the pixel
        CHECK(dst.alpha[0] == 0x14);
    }
}

TEST_CASE("__redraw ends with ToGrayScale when CRefreshScreen+0x160 has bit 2; pixel 0 is skipped") {
    // fixed; unreachable in RiKN/RiKwA: +0x160 is written by SetFlags(null, v) N 0x10002324 only,
    // whose dll callers N 0x100ab100 and CSpeakingAnimation::alwaysOnTop 0x100e1340 pass an object,
    // and neither nemo.exe nor Rex5.exe imports SetFlags or ToGrayScale (their own SetFlags(int)
    // copies 0x403e70 / 0x403f00 write +0x4c, not +0x160)
    gfx::Surface s;
    s.resize(2, 1);
    s.px = {0xf800, 0xf800};
    gfx::toGrayScale(s, 16);
    CHECK(s.px[0] == 0xf800);
    // (0 + 0 + 31) / 3 = 10 in all three, green from bit 6
    CHECK(s.px[1] == (10 | 10 << 6 | 10 << 11));
    s.px = {0x7c00, 0x7c00};
    gfx::toGrayScale(s, 15);
    CHECK(s.px[1] == (10 | 10 << 5 | 10 << 10));
    s.px = {0x1234, 0x1234};
    gfx::toGrayScale(s, 24);
    CHECK(s.px[1] == 0x1234);
    gfx::Canvas cv;
    cv.flags = 2;
    gfx::Surface d;
    d.resize(2, 1);
    d.px = {0x001f, 0x001f};
    cv.render(d);
    CHECK(d.px[1] == (10 | 10 << 6 | 10 << 11));
    CHECK(abortsInStrictMode([] {
        gfx::Surface one;
        one.resize(1, 1);
        gfx::toGrayScale(one, 16);
    }));
}

TEST_CASE("CImage::Load picks IMG or JPEG by name: RiKN endsWith .IMG, RiKwA contains .IMG, both case exact") {
    // fixed; unreachable in RiKN/RiKwA: every IMAGE FILENAME (47 / 32 elements) and every typed or
    // literal LOAD argument ends with ".IMG" in capitals, and the cutscene names of *SIMG^LOAD come
    // from __scena.txt through S1^UPPER() (cutscenki.cnv BEHPLAY / BEHNEXT) before SOBJNAME^SET
    {
        GameScope scope("rikn");
        const auto& g = engine::game();
        CHECK(g.imageNameIsImg("A\\B.IMG"));
        CHECK_FALSE(g.imageNameIsImg("bkg1.img"));
        CHECK_FALSE(g.imageNameIsImg("B.IMG.BAK"));
        CHECK_FALSE(g.imageNameIsImg("IMG"));
    }
    {
        GameScope scope("rikwa");
        const auto& g = engine::game();
        CHECK(g.imageNameIsImg("A\\B.IMG"));
        CHECK_FALSE(g.imageNameIsImg("bkg1.img"));
        CHECK(g.imageNameIsImg("B.IMG.BAK"));
        CHECK(g.imageNameIsImg(".IMG"));
    }
    // a name the test does not take goes to the JPEG decoder: bkg1.img is no file, the JPEG
    // object stays unset (fopen fails), strictCrash under BLOOMOO_STRICT=1
    objects::Container scene{nullptr, "S", objects::TScene};
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    scene.setEngine(&eng);
    objects::Image im(&scene, nullptr);
    CHECK(abortsInStrictMode([&] { im.load("bkg1.img"); }));
    CHECK_FALSE(abortsInStrictMode([&] { im.load("A.IMG"); }));
}

TEST_CASE("an .img of compression 5 goes to the JPEG decoder; NVI and the old header load") {
    // fixed (visible stop instead of an empty picture); unreachable in RiKN/RiKwA: every .img of both
    // game folders is PIK with compression 0 or 2. CImage::Load(CFile*)
    // N 0x100c1820: NVI -> Load3 0x10006947, another magic -> the 0xc byte header, compression 5
    // -> JPEG::decompress (test_cov_jpeg.cpp); 2 bytes are no JPEG: strictCrash in strict mode
    auto stops = [](const std::string& data) {
        std::fflush(stderr);
        pid_t pid = fork();
        if (pid == 0) {
            std::signal(SIGABRT, SIG_DFL);
            std::freopen("/dev/null", "w", stderr);  // keep the FILE alive: strictCrash still prints to it
            platform::vfs().setSaveDir((std::filesystem::temp_directory_path() / "bloomoo_test_covimage").string());
            if (!platform::vfs().put("covimg/X.IMG", data)) _exit(2);
            objects::Container scene{nullptr, "S", objects::TScene};
            engine::ManualClock clk;
            engine::Engine eng{&clk};
            scene.setEngine(&eng);
            objects::Image im(&scene, nullptr);
            im.load("covimg/X.IMG");
            _exit(0);
        }
        int st = 0;
        waitpid(pid, &st, 0);
        return WIFSIGNALED(st) && WTERMSIG(st) == SIGABRT;
    };
    auto pik = [](const char* magic, uint32_t comp) {
        std::string s(0x28, '\0');
        std::memcpy(&s[0], magic, std::strlen(magic));
        s[4] = 1;   // w
        s[8] = 1;   // h
        s[0xc] = 16;
        s[0x18] = (char)comp;
        return s + std::string(2, '\0');
    };
    CHECK_FALSE(stops(pik("NVI", 0)));
    CHECK_FALSE(stops(pik("OLD", 0)));
    CHECK_FALSE(stops(pik("PIK", 5)));
    CHECK(abortsInStrictMode([&] { formats::loadCImage(pik("PIK", 5)); }));
    CHECK_FALSE(stops(pik("PIK", 0)));
}

TEST_CASE("IMAGE SAVE: the clipping rect crops from each row's start, the alpha size stays w * h") {
    // fixed; unreachable in RiKN/RiKwA: the 15 SAVE calls are on ARRAY, DATABASE and
    // CANVASOBSERVER, none on an IMAGE. CGraphicsObject::Save(CFile*, 0) N body 0x100bc120
    formats::Bitmap b;
    b.w = 4;
    b.h = 3;
    for (int i = 0; i < 12; i++) b.px.push_back((uint16_t)(0x100 + i));
    for (int i = 0; i < 12; i++) b.alpha.push_back((uint8_t)(0x10 + i));
    auto rd = [](const std::string& s, size_t at) {
        return (uint32_t)(uint8_t)s[at] | (uint32_t)(uint8_t)s[at + 1] << 8 | (uint32_t)(uint8_t)s[at + 2] << 16 |
               (uint32_t)(uint8_t)s[at + 3] << 24;
    };
    // no clip: the whole image at its position
    std::string a = objects::graphicsSaveData(b, 7, 9, {});
    CHECK(a.size() == 0x28 + 24 + 12);
    CHECK(rd(a, 4) == 4);
    CHECK(rd(a, 8) == 3);
    CHECK(rd(a, 0x1c) == 12);
    CHECK(rd(a, 0x20) == 7);
    CHECK(rd(a, 0x24) == 9);
    // clip (1,1)-(3,3): 2x2, rows 1 and 2 from column 0, the position plus (1,1), 12 alpha bytes
    std::string c = objects::graphicsSaveData(b, 7, 9, {1, 1, 3, 3});
    CHECK(rd(c, 4) == 2);
    CHECK(rd(c, 8) == 2);
    CHECK(rd(c, 0x10) == 8);
    CHECK(rd(c, 0x1c) == 12);
    CHECK(rd(c, 0x20) == 8);
    CHECK(rd(c, 0x24) == 10);
    CHECK(c.size() == 0x28 + 8 + 12);
    CHECK((uint8_t)c[0x28] == 0x04);  // pixel 4, row 1 column 0
    CHECK((uint8_t)c[0x2a] == 0x05);
    CHECK((uint8_t)c[0x2c] == 0x08);  // row 2 column 0
    CHECK((uint8_t)c[0x30] == 0x14);  // alpha 4
    CHECK((uint8_t)c[0x33] == 0x19);
    // the alpha bytes past the cropped buffer are the heap's: strictCrash in strict mode
    CHECK(abortsInStrictMode([&] { objects::graphicsSaveData(b, 0, 0, {1, 1, 3, 3}); }));
    // a width only, equal to the image's: no crop, but the position still gets x0
    std::string d = objects::graphicsSaveData(b, 7, 9, {2, 0, 6, 0});
    CHECK(rd(d, 4) == 4);
    CHECK(rd(d, 0x20) == 9);
}

TEST_CASE("redraw with +0xb4 (setAlphaAsMask) copies each pixel whose alpha is not 0, unblended") {
    // fixed; unreachable in RiKN/RiKwA: +0xb4 is written only by the ctors (0), the copy ctor /
    // operator= and setAlphaAsMask N 0x10005466, which no dll code calls (export table 0x101d2644)
    // and neither exe imports. __copy_alpha_as_mask N 0x10006f64
    objects::Container scene{nullptr, "S", objects::TScene};
    objects::Image im(&scene, nullptr);
    auto b = std::make_shared<formats::Bitmap>();
    b->w = 3;
    b->h = 1;
    b->px = {0xffff, 0xffff, 0xffff};
    b->alpha = {0, 0x80, 0xff};
    im.setBitmapRef(b, true);
    gfx::Surface s;
    s.resize(3, 1);
    im.drawAt(s, 0, 0);
    CHECK(s.px[0] == 0);
    CHECK(s.px[1] == gfx::blendAlpha16(0, 0xffff, 0x80));
    CHECK(s.px[2] == 0xffff);
    im.alphaAsMask = true;
    im.clip = {};
    s.fill(0);
    im.drawAt(s, 0, 0);
    CHECK(s.px[0] == 0);
    CHECK(s.px[1] == 0xffff);
    CHECK(s.px[2] == 0xffff);
    // below 255 opacity the blend kernels still run
    im.opacity = 0x80;
    s.fill(0);
    im.drawAt(s, 0, 0);
    CHECK(s.px[2] == gfx::blendOpacity16(0, 0xffff, 0x80));
}

TEST_CASE("a scene's IMAGEs of one file share one CImage through the unit's resources, as cutscenki's slots do") {
    // fixed; reachable in RiKN and RiKwA: cutscenki.cnv's IMG0..IMG9 all have FILENAME=_PUSTY.IMG.
    // CMC_Image::load N 0x100631c0 (lst) with CResourcesManager get / add / remove N 0x100def50 /
    // 0x100ded30 / 0x100df0d0. the IMAGEs here stand for the slots, kKropa for _PUSTY.IMG
    auto slot = [](const std::string& n) {
        return std::vector<std::string>{"OBJECT=" + n, n + ":TYPE=IMAGE", std::string(n + ":FILENAME=") + kKropa,
                                        n + ":VISIBLE=TRUE", n + ":TOCANVAS=TRUE", n + ":PRIORITY=0",
                                        n + ":PRELOAD=TRUE"};
    };
    Env e(slot("IMG0") + slot("IMG1") + slot("IMG2"));
    auto* i0 = e.img("IMG0");
    REQUIRE(i0);
    CHECK(e.img("IMG1")->cimage() == i0);
    CHECK(e.img("IMG2")->cimage() == i0);
    // one drawable on the screen: put does nothing to one already there
    CHECK(e.eng.canvas().items().size() == 1);
    // a method of one slot is the shared CImage's
    e.run("IMG2^SETPOSITION(3,4)");
    CHECK(e.run("IMG0^GETPOSITIONX()").i == 3);
    // GETNAME stays the CMC_Image's
    CHECK(e.run("IMG2^GETNAME()").s == "IMG2");
    // a slot's load: the placeholder loses one use, the new CImage takes its priority (0)
    e.run(std::string("IMG0^LOAD(\"") + kMapa11 + "\")");
    CHECK(i0->cimage() != i0);
    CHECK(e.img("IMG1")->cimage() == i0);
    e.run("IMG0^SETPRIORITY(99)");
    CHECK(e.eng.canvas().priority(i0->cimage()) == 99);
    // the slot's RELEASE: LOAD("_PUSTY.IMG"), HIDE: back to the shared placeholder, which stays at 0
    e.run(std::string("IMG0^LOAD(\"") + kKropa + "\")");
    e.run("IMG0^HIDE()");
    CHECK(i0->cimage() == i0);
    CHECK(e.eng.canvas().priority(i0) == 0);
    CHECK_FALSE(e.run("IMG1^ISVISIBLE()").b);
    // the next load of that slot without SETPRIORITY: at the placeholder's 0, not the 99 the slot
    // had (36_do_mu's ramka.img at line 149, 0 in the dll where one CImage per IMAGE gave 99)
    e.run(std::string("IMG0^LOAD(\"") + kMapa12 + "\")");
    CHECK(e.eng.canvas().priority(i0->cimage()) == 0);
    // the last use goes: the placeholder is hidden, off the screen and deleted
    e.run(std::string("IMG1^LOAD(\"") + kMapa21 + "\")");
    CHECK(e.eng.canvas().priority(i0) == 0);
    e.run(std::string("IMG2^LOAD(\"") + kMapa21 + "\")");
    CHECK(e.img("IMG2")->cimage() == e.img("IMG1")->cimage());
    CHECK(e.eng.canvas().priority(i0) == -1);
    // outside a scene each IMAGE has its own
    objects::Container grp{&e.scene, "G", objects::TGroup};
    grp.setEngine(&e.eng);
    auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(slot("A") + slot("B")));
    e.eng.initObjects(e.eng.createObjects(&grp, f));
    auto* a = dynamic_cast<objects::Image*>(grp.getObject("A"));
    auto* b = dynamic_cast<objects::Image*>(grp.getObject("B"));
    REQUIRE(a);
    REQUIRE(b);
    CHECK(a->cimage() == a);
    CHECK(b->cimage() == b);
}

TEST_CASE("IMAGE LOAD with clones gives back clone count + 1 uses; a clone's copy is not listed") {
    // fixed; unreachable in RiKN/RiKwA: the cloned IMAGEs (slon.cnv IMG1A..C, IMGFAKE; lotbalonem.cnv
    // IMGPLAN1/2, IMGMK, IMGML) never LOAD, neither file has a `^LOAD(`. CMC_Image::clone
    // N 0x10062b30 gets the original's name (one use more), load's remove loop runs +0x44 + 1 times
    auto def = [](const std::string& n) {
        return std::vector<std::string>{"OBJECT=" + n, n + ":TYPE=IMAGE", std::string(n + ":FILENAME=") + kKropa,
                                        n + ":VISIBLE=TRUE", n + ":TOCANVAS=TRUE", n + ":PRIORITY=0"};
    };
    Env e(def("K") + def("L"));
    auto* k = e.img("K");
    e.run("K^CLONE(2)");
    REQUIRE(e.img("K_1"));
    CHECK(e.img("K_1")->cimage() == e.img("K_1"));
    // uses: K, L, two clones = 4; K's load takes 3, L still holds it
    e.run(std::string("K^LOAD(\"") + kMapa11 + "\")");
    CHECK(e.img("L")->cimage() == k);
    CHECK(e.eng.canvas().priority(k) == 0);
    // L's load takes 1 more: the last, deleted
    e.run(std::string("L^LOAD(\"") + kMapa12 + "\")");
    CHECK(e.eng.canvas().priority(k) == -1);
    // a clone's load: its copy is not listed, remove finds nothing and it stays on the screen
    auto* c = e.img("K_2");
    REQUIRE(c);
    REQUIRE(e.eng.canvas().priority(c) == 0);
    e.run(std::string("K_2^LOAD(\"") + kMapa21 + "\")");
    CHECK(c->cimage() != c);
    CHECK(e.eng.canvas().priority(c) == 0);
}

TEST_CASE("an IMAGE clone has no file name: +0x14 and the CPlayable's are \"\", its CMC_Image fields start at 0") {
    // fixed; unreachable in RiKN/RiKwA: the clones of slon.cnv and lotbalonem.cnv are never cloned
    // again, never SAVE or STOREBINARY, no RESETPOSITION, SETASBUTTON or ASBUTTON. CImage(CImage&)
    // N 0x100c1640 sets +0x14 = "" after the CGraphicsObject copy, with a fresh CPlayable;
    // CMC_Image(container, CImage*) N 0x10062350 clears +0x58..+0x66, +0x67 = 1
    auto def = [](const std::string& n, const std::string& file) {
        return std::vector<std::string>{"OBJECT=" + n,         n + ":TYPE=IMAGE",    n + ":FILENAME=" + file,
                                        n + ":VISIBLE=TRUE",   n + ":TOCANVAS=TRUE", n + ":PRIORITY=7",
                                        n + ":ASBUTTON=TRUE"};
    };
    Env e(def("K", kKropa) + def("E", ""));
    e.run("K^SETRESETPOSITION(5,6)");
    e.run("K^CLONE(1)");
    auto* c = e.img("K_1");
    REQUIRE(c);
    CHECK(c->priority == 0);
    CHECK_FALSE(c->asButton);
    CHECK(c->activeCursor);
    e.run("K_1^RESETPOSITION()");
    CHECK(e.run("K_1^GETPOSITIONX()").i == 0);
    objects::XArchive ar;
    c->serialize(ar);
    CHECK(ar.data.substr(3, 4) == std::string(4, '\0'));
    // the clone's own clone gets "" from the list: E (no file name) is listed under it and gets a
    // use more, so E's LOAD gives back one of two and its first CImage stays on the screen
    e.run("K_1^CLONE(1)");
    auto* eimg = e.img("E");
    REQUIRE(e.eng.canvas().priority(eimg) == 7);
    e.run(std::string("E^LOAD(\"") + kMapa11 + "\")");
    CHECK(eimg->cimage() != eimg);
    CHECK(e.eng.canvas().priority(eimg) == 7);
    // without that use it goes
    Env f(def("E", ""));
    auto* fe = f.img("E");
    f.run(std::string("E^LOAD(\"") + kMapa11 + "\")");
    CHECK(fe->cimage() == fe);
    CHECK(f.eng.canvas().priority(fe) == 7);
    CHECK(f.eng.canvas().items().size() == 1);
}

TEST_CASE("IMAGE FLUSHAFTERPLAYED: the CImage's release flag (+0x16d), a LOAD's new CImage starts without it") {
    // fixed; the flag has no effect but serialize: CImage::hide N 0x100c21e0 reads it only on the
    // way out (CResourcesManager::remove N 0x100df0d0, right before the delete). no IMAGE of
    // RiKN/RiKwA sets FLUSHAFTERPLAYED. CMC_Image ctor N 0x10063850: toRelease (CPlayable vt 0x10,
    // CFileResolver N 0x100126b0) after the load
    Env e(image("I", kKropa, "FLUSHAFTERPLAYED=TRUE") + image("J", kMapa11));
    REQUIRE(e.img("I"));
    CHECK(e.img("I")->releaseAfterUse);
    CHECK_FALSE(e.img("J")->releaseAfterUse);
    e.run(std::string("I^LOAD(\"") + kKropa + "\")");
    CHECK_FALSE(e.img("I")->releaseAfterUse);
    // two IMAGEs of one file in a scene hold one CImage: the second ctor's toRelease is the one
    Env s(image("I", kKropa, "FLUSHAFTERPLAYED=TRUE") + image("J", kKropa));
    REQUIRE(s.img("J")->cimage() == s.img("I"));
    CHECK_FALSE(s.img("I")->releaseAfterUse);
}

TEST_CASE("IMAGE serialize: the dll's byte order, and loading puts on the screen what was off it") {
    // fixed (the port had no serialize); unreachable in RiKN/RiKwA: no `^STOREBINARY(` in either
    // game. CMC_Image::serialize N 0x10063570 = W 0x100639f0 (lst)
    Env e(std::vector<std::string>{"OBJECT=I", "I:TYPE=IMAGE", std::string("I:FILENAME=") + kKropa, "I:VISIBLE=TRUE",
                                   "I:TOCANVAS=TRUE", "I:PRIORITY=5", "I:FLUSHAFTERPLAYED=TRUE"} +
          image("J", kMapa11) + image("K", kMapa12));
    objects::Image* i = e.img("I");
    REQUIRE(i);
    REQUIRE(e.eng.canvas().priority(i) == 5);
    objects::XArchive ar;
    i->serialize(ar);
    std::string name = kKropa;
    std::string want = std::string("\0\0\0", 3);
    uint32_t n = (uint32_t)name.size();
    want += std::string{(char)n, (char)(n >> 8), (char)(n >> 16), (char)(n >> 24)} + name;
    want += std::string("\0\1\5\0\0\0\1\0", 8);  // on screen, visible, 5, releaseAfterUse, preload
    CHECK(ar.data == want);
    // J is off the screen: its archive puts the loading image on it at +0x60
    objects::XArchive bj;
    e.img("J")->serialize(bj);
    CHECK(bj.data[3 + 4 + std::strlen(kMapa11)] == 1);
    // (archives of files no other IMAGE here holds: a listed one would be shared)
    objects::XArchive in;
    in.storing = false;
    in.data = imageArchive(kMapa21, true, true, 0, false, true);
    e.img("K")->serialize(in);
    CHECK(e.img("K")->bitmap());
    CHECK(e.eng.canvas().priority(e.img("K")) == 0);
    // into I, which is on the screen: load keeps its place (5) and put finds it there
    in.data = imageArchive(kMapa12, true, true, 0, false, true);
    in.pos = 0;
    i->serialize(in);
    CHECK(e.eng.canvas().priority(i) == 5);
    CHECK_FALSE(i->releaseAfterUse);
    // I's own archive says on screen: loaded into J, J stays off it
    in.data = ar.data;
    in.pos = 0;
    e.img("J")->serialize(in);
    CHECK(e.eng.canvas().priority(e.img("J")) == -1);
    CHECK(e.img("J")->releaseAfterUse);
    CHECK(e.img("J")->priority == 5);
}

TEST_CASE("GetBoundingBox of an IMAGE without pixels: the position with size 0, left and top floored at 0") {
    // fixed (the port gave 0, 0, 0, 0). every consumer the games reach (getGraphicsAt, the mouse,
    // the collision inspector) takes a point or an area inside it, and a box of no width holds
    // none: no difference shows in RiKN/RiKwA. CGraphicsObject::GetBoundingBox N 0x100b8d80 (lst)
    objects::Container scene{nullptr, "S", objects::TScene};
    objects::Image im(&scene, nullptr);
    im.x = 10;
    im.y = 20;
    gfx::Rect r = im.boundingBox();
    CHECK((r.x0 == 10 && r.y0 == 20 && r.x1 == 10 && r.y1 == 20));
    im.x = -5;
    im.y = -7;
    r = im.boundingBox();
    CHECK((r.x0 == 0 && r.y0 == 0 && r.x1 == -5 && r.y1 == -7));
}

TEST_CASE("isAt with alpha goes through GetPixel(-1): no plane gives false, its pixel 0 the null read") {
    // fixed (the port took a missing plane as true); unreachable in RiKN/RiKwA: no `^ISAT(` and
    // no GETSLIDECOMPS, the two callers. CGraphicsObject::isAt N 0x100bcbb0, GetPixel(_channel,
    // CXPoint) 0x100020cc
    objects::Container scene{nullptr, "S", objects::TScene};
    objects::Image im(&scene, nullptr);
    auto b = std::make_shared<formats::Bitmap>();
    b->w = 2;
    b->h = 2;
    b->px.assign(4, 0);
    im.setBitmapRef(b, true);
    CHECK(im.isAt(1, 1, false));
    CHECK_FALSE(im.isAt(1, 0, true));  // i = 1 > +0xa0 = 0
    CHECK_FALSE(im.isAt(0, 0, true));  // i = 0: through null, false by default
    CHECK(abortsInStrictMode([&] { im.isAt(0, 0, true); }));
    CHECK_FALSE(abortsInStrictMode([&] { im.isAt(1, 1, true); }));
    b->alpha = {0, 1, 1, 1};
    CHECK_FALSE(im.isAt(0, 0, true));
    CHECK(im.isAt(1, 1, true));
}

namespace {
// a PIK file: the 0x28 byte header CImage::Load(CFile*) N 0x100c1820 reads, then data and alpha
std::string pikFile(int w, int h, int bpp, int comp, const std::string& data, const std::string& alpha = "",
                    int x = 0, int y = 0, uint32_t jpegSize = 0) {
    std::string s(0x28, '\0');
    auto put = [&](int at, uint32_t v) {
        for (int i = 0; i < 4; i++) s[(size_t)at + (size_t)i] = (char)((v >> (8 * i)) & 0xff);
    };
    std::memcpy(&s[0], "PIK", 3);
    put(4, (uint32_t)w);
    put(8, (uint32_t)h);
    put(0xc, (uint32_t)bpp);
    put(0x10, jpegSize);
    put(0x18, (uint32_t)comp);
    put(0x1c, (uint32_t)alpha.size());
    put(0x20, (uint32_t)x);
    put(0x24, (uint32_t)y);
    return s + data + alpha;
}
}

TEST_CASE("Convert(16) of a 32 bit picture: _convert32to16 reads 3 bytes a pixel into a new 565 buffer") {
    // fixed (the port left 32 bit data as it was); unreachable in RiKN/RiKwA: every .img is 15 or 16
    // bit. CGraphicsObject::Convert N 0x100b8ad0, __convert_bpp
    // N 0x100b4270, _convert32to16 0x100079aa
    // 2 x 2 at 32 bit: 16 bytes, the size the header asks, so no lzo
    std::string d = {'\xf8', '\xfc', '\xf8', '\x08', '\x04', '\x08', '\x80', '\x00', '\x00', '\x00', '\x00', '\x10',
                     'x', 'x', 'x', 'x'};
    auto f = formats::loadImg(pikFile(2, 2, 32, 0, d));
    REQUIRE(f);
    REQUIRE(f->bmp.px.size() == 4);
    CHECK(f->bmp.px[0] == 0xffff);
    CHECK(f->bmp.px[1] == (0x0800 | (0x04 << 3) | 1));
    CHECK(f->bmp.px[2] == 0x8000);
    CHECK(f->bmp.px[3] == 2);
    // 24 bit has no conversion code: the bytes are read as 16 bit pixels
    auto g = formats::loadImg(pikFile(2, 2, 8, 0, std::string("\1\0\2\0\3\0\4\0\5\0\6\0", 12)));
    REQUIRE(g);
    CHECK(g->bmp.px[0] == 1);
    CHECK(g->bmp.px[3] == 4);
}

TEST_CASE("an RLE .img stays packed: no DeCompressRLE2 on a CImage's load, GetPixel decodes the alpha for the read") {
    // fixed (the port decoded the RLE stage at load); unreachable in RiKN/RiKwA: every .img is
    // compression 0 or 2 (imgmagic). CImage::Load(CFile*) N 0x100c1820 -> DeCompress N 0x100bae80
    // (3 -> 4), CGraphicsObject::Load(CXString) 0x10007a31 Convert only; vt 0x44 DeCompressRLE2 is
    // reached through unpack (vt 0x2c) and FlipH only. GetPixel(_channel) 0x100020cc with +0xc4 4
    platform::vfs().setSaveDir((std::filesystem::temp_directory_path() / "bloomoo_test_covimage_rle").string());
    std::string data = {'\x01', '\x02', '\x03', '\x04', '\x05', '\x06'};
    std::string alpha = {'\x83', '\0', '\x01', '\x07'};  // 3 x 0, then 1 literal 7
    REQUIRE(platform::vfs().put("covimg/R.IMG", pikFile(2, 2, 4, 4, data, alpha)));
    auto f = formats::loadImg(*platform::vfs().read("covimg/R.IMG"));
    REQUIRE(f);
    CHECK(f->compression == 4);
    CHECK(f->bmp.px[0] == 0x0201);
    CHECK(f->bmp.px[2] == 0x0605);
    CHECK(f->bmp.px[3] == 0);
    CHECK(f->bmp.alpha[0] == 0x83);
    objects::Container scene{nullptr, "S", objects::TScene};
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    scene.setEngine(&eng);
    objects::Image im(&scene, nullptr);
    im.load("covimg/R.IMG");
    REQUIRE(im.bitmap());
    CHECK(im.bitmap()->alpha[0] == 0x83);  // the plane itself stays packed
    CHECK_FALSE(im.isAt(0, 0, true));      // decoded: 0
    CHECK(im.isAt(1, 1, true));            // decoded: 7
    // FlipH N 0x100bdd00 unpacks first (DeCompressRLE2), then swaps the rows
    im.flipRows();
    REQUIRE(im.bitmap()->alpha.size() == 4);
    CHECK(im.bitmap()->alpha[1] == 7);
    CHECK(im.bitmap()->alpha[3] == 0);
}

TEST_CASE("an .img of the old 0xc byte header: CImage::Load(CFile*) reads it at 0x50, the pixels from 0x5c") {
    // fixed (the port stopped the run, 039c06f); unreachable in RiKN/RiKwA: every .img of both
    // folders is PIK (imgmagic). CImage::Load(CFile*) N 0x100c1820 (lst; W 0x100c18a0 the same but
    // the Load3 slot)
    std::string f(0x50, 'Z');                      // no PIK, no NVI
    std::string hdr(0xc, '\0');
    hdr[0] = 2;                                    // i16 width
    hdr[2] = 1;                                    // i16 height
    hdr[0xa] = (char)0xf4;                         // depth code: low nibble 4 -> 16
    f += hdr;
    f += std::string("\x11\x22\x33\x44", 4);
    // data size = file length - 0x28 = 0x38, not 2 * 1 * 2: compression 2 (lzo), of these bytes
    auto img = formats::loadCImage(f);
    REQUIRE(img);
    CHECK(img->packed.w == 2);
    CHECK(img->packed.h == 1);
    CHECK(img->packed.bpp == 16);
    CHECK(img->packed.compression == 2);
    CHECK(img->x == 0);
    CHECK(img->bmp.alpha.empty());
    // a file whose length matches: 26 x 1 at code 4 needs 52 = length - 0x28 bytes, so the file
    // ends at 0x5c, right after the header: the read from 0x5c finds nothing and leaves zeros
    std::string g(0x50, 'Z');
    std::string h2(0xc, '\0');
    h2[0] = 26;
    h2[2] = 1;
    h2[0xa] = 4;
    g += h2;
    auto im2 = formats::loadCImage(g);
    REQUIRE(im2);
    CHECK(im2->packed.compression == 0);
    CHECK(im2->bmp.px.size() == 26);
    CHECK(im2->bmp.px[0] == 0);
    // a file that ends inside the 0xc byte header: the rest of it is the stack's
    CHECK(abortsInStrictMode([&] { formats::loadCImage(std::string(0x40, 'Z')); }));
}

namespace {
// an LZW stream as CLZWCompression::__decompress N 0x100fa0c0 reads it: u32 out size, u32, u32
// code count, then codes low bit first. it starts with a clear (0x100): the literal after a clear
// adds no entry, so from there entry 0x101 + j - 1 is made when code j is read, and code j (from
// the literal, j = 0) is read with the least width w >= 9 with 0x100 + j < 2^w. greedy longest
// match
std::string lzwStream(const std::string& in) {
    const bool clearFirst = true;
    std::map<std::string, uint32_t> dict;
    std::vector<uint32_t> codes;
    if (clearFirst) codes.push_back(0x100);
    uint32_t next = 0x101;
    std::string w;
    for (char c : in) {
        std::string wc = w + c;
        if (wc.size() == 1 || dict.count(wc)) {
            w = wc;
            continue;
        }
        codes.push_back(w.size() == 1 ? (uint8_t)w[0] : dict[w]);
        dict[wc] = next++;
        w = std::string(1, c);
    }
    if (!w.empty()) codes.push_back(w.size() == 1 ? (uint8_t)w[0] : dict[w]);
    std::string bits;
    uint64_t acc = 0;
    int n = 0;
    // after a leading clear the codes are numbered from its literal again
    size_t base = clearFirst ? 1 : 0;
    for (size_t k = 0; k < codes.size(); k++) {
        int width = 9;
        if (k >= base) {
            size_t j = k - base;
            while (0x100 + j >= (1u << width)) width++;
        }
        acc |= (uint64_t)codes[k] << n;
        n += width;
        while (n >= 8) {
            bits.push_back((char)(acc & 0xff));
            acc >>= 8;
            n -= 8;
        }
    }
    if (n) bits.push_back((char)acc);
    std::string s(12, '\0');
    auto put = [&](int at, uint32_t v) {
        for (int i = 0; i < 4; i++) s[(size_t)at + (size_t)i] = (char)(v >> (8 * i));
    };
    put(0, (uint32_t)in.size());
    put(8, (uint32_t)codes.size());
    return s + bits;
}
}

TEST_CASE("CLZWCompression: literals, known strings, a code past the table's end, a clear") {
    // fixed with NVI below; CLZWCompression::decompress N 0x100fa300 / __decompress N 0x100fa0c0
    for (std::string in : {std::string("A"), std::string("ABABABA"), std::string("BAAAAAAAAAAAA"),
                           std::string("TOBEORNOTTOBEORTOBEORNOT")}) {
        std::string s = lzwStream(in);
        auto out = formats::lzwDecompress((const uint8_t*)s.data(), s.size());
        CHECK(std::string(out.begin(), out.end()) == in);
    }
    // without a clear first the first literal makes entry 0x101 = (0 << 16) | 'A' (the start jumps
    // into the loop, and a literal ends at the entry add): code 0x101 then gives "\0A"
    {
        std::string s(12, '\0');
        s[0] = 3;
        s[8] = 2;
        uint32_t v = 'A' | (0x101u << 9);
        for (int i = 0; i < 3; i++) s.push_back((char)(v >> (8 * i)));
        auto out = formats::lzwDecompress((const uint8_t*)s.data(), s.size());
        CHECK(std::string(out.begin(), out.end()) == std::string("A\0A", 3));
    }
    // the code past the table's end right after a clear takes the byte of entry 0x100, which no
    // literal after a clear makes: 0, not 'A'
    {
        std::string s(12, '\0');
        s[0] = 3;
        s[8] = 3;
        uint32_t v = 0x100 | ('A' << 9) | (0x101u << 18);
        for (int i = 0; i < 4; i++) s.push_back((char)(v >> (8 * i)));
        auto out = formats::lzwDecompress((const uint8_t*)s.data(), s.size());
        CHECK(std::string(out.begin(), out.end()) == std::string("AA\0", 3));
    }
    // codes past 0x200 need the 10 bit width
    std::string big;
    for (int i = 0; i < 3000; i++) big.push_back((char)('a' + (i * 7 + i / 13) % 26));
    std::string s = lzwStream(big);
    auto out = formats::lzwDecompress((const uint8_t*)s.data(), s.size());
    CHECK(std::string(out.begin(), out.end()) == big);
    // the out size is the stream's, the count the stream's: a short out size drops the rest
    std::string t = lzwStream("ABCDEF");
    t[0] = 3;
    CHECK(abortsInStrictMode([&] { formats::lzwDecompress((const uint8_t*)t.data(), t.size()); }));
    auto o3 = formats::lzwDecompress((const uint8_t*)t.data(), t.size());
    CHECK(std::string(o3.begin(), o3.end()) == "ABC");
}

TEST_CASE("an NVI .img: CImage::Load3 with the 0x25 byte header and CLZWCompression") {
    // fixed (the port stopped the run, 039c06f); unreachable in RiKN/RiKwA: every .img of both
    // folders is PIK (imgmagic). CImage::Load3 N 0x100c1e70 = W 0x100c1ef0 (lst)
    auto nvi = [](int w, int h, int bpp, uint32_t comp, const std::string& data, const std::string& alpha, int x, int y) {
        std::string s(0x25, '\0');
        auto put = [&](int at, uint32_t v, int n) {
            for (int i = 0; i < n; i++) s[(size_t)at + (size_t)i] = (char)(v >> (8 * i));
        };
        std::memcpy(&s[0], "NVI", 3);
        put(4, (uint32_t)w, 2);
        put(6, (uint32_t)h, 2);
        put(8, (uint32_t)bpp, 1);
        put(9, (uint32_t)data.size(), 4);
        put(0xd, (uint32_t)alpha.size(), 4);
        put(0x11, (uint32_t)x, 2);
        put(0x13, (uint32_t)y, 2);
        put(0x15, comp, 4);
        return s + data + alpha;
    };
    // uncompressed, 16 bit, at (-3, 5); the depth byte is taken as it is
    auto a = formats::loadCImage(nvi(2, 1, 16, 0, std::string("\x01\x02\x03\x04", 4), "", -3, 5));
    REQUIRE(a);
    CHECK(a->x == -3);
    CHECK(a->y == 5);
    CHECK(a->bmp.px[0] == 0x0201);
    CHECK(a->bmp.px[1] == 0x0403);
    // compression 2: both buffers through CLZWCompression, the alpha size then w * h
    std::string px = std::string("\x10\x20\x10\x20\x10\x20\x10\x20", 8), al = std::string("\0\xff\0\xff", 4);
    auto b = formats::loadCImage(nvi(2, 2, 16, 2, lzwStream(px), lzwStream(al), 0, 0));
    REQUIRE(b);
    CHECK(b->compression == 0);
    CHECK(b->alphaSize == 4);
    CHECK(b->bmp.px[3] == 0x2010);
    REQUIRE(b->bmp.alpha.size() == 4);
    CHECK(b->bmp.alpha[1] == 0xff);
    // 15 bit goes through Convert(16) as for PIK
    auto c = formats::loadCImage(nvi(2, 2, 15, 0, std::string("\x1f\x00\xe0\x03\x00\x7c\x00\x00", 8), "", 0, 0));
    REQUIRE(c);
    CHECK(c->bmp.px[1] == 0x0780);  // the dll's mask drops bit 5 of each pixel
    // any other compression stays: no DeCompress on this path
    auto d = formats::loadCImage(nvi(1, 1, 16, 3, std::string("\x05\x06", 2), "", 0, 0));
    REQUIRE(d);
    CHECK(d->compression == 3);
    CHECK(d->bmp.px[0] == 0x0605);
    // more packed bytes than the data size run over the new[]
    CHECK(abortsInStrictMode([&] { formats::loadCImage(nvi(1, 1, 16, 0, std::string("\1\2\3\4", 4), "", 0, 0)); }));
}

TEST_CASE("a background file goes through CImageFile::Load: the extension first, then CImage's name test") {
    // fixed (the scene's BACKGROUND read every name as IMG, SETBACKGROUND's img / jpg skipped the
    // name test); unreachable in RiKN/RiKwA: every scene BACKGROUND and every literal or built
    // SETBACKGROUND file name ends with ".IMG" in capitals, the cutscene ones upper cased by
    // S1^UPPER(). CRefreshScreen::SetBackground(CXString)
    // 0x1000299b, CImageFile::Load N 0x100c27a0, CImage(CWindow*, CXString) N 0x100c22d0
    Env e({});
    auto& scene = e.scene;
    auto& eng = e.eng;
    std::string path = engine::resolveFile(kKropa, "");
    objects::setBackgroundFile(eng.canvas(), &scene, kKropa, path);
    REQUIRE(eng.canvas().background());
    CHECK(eng.canvas().background()->w == 13);
    // another extension: no object, SetBackground reads +8 through null
    CHECK(abortsInStrictMode([&] { objects::setBackgroundFile(eng.canvas(), &scene, "A.BMP", path); }));
    // "kropa.img" is an img by extension, but not ".IMG" for CImage::Load: the JPEG decoder, on a
    // PIK file: no SOI, error_exit (strictCrash in strict mode); its CImage returns 0 and becomes
    // the background, here of size 0
    auto jpeg = [&](const char* game, const char* name) {
        return abortsInStrictMode([&] {
            engine::setGame(game);
            objects::setBackgroundFile(eng.canvas(), &scene, name, path);
        });
    };
    CHECK(jpeg("rikn", "kropa.img"));
    CHECK(jpeg("rikwa", "kropa.img"));
    CHECK(jpeg("rikn", "KROPA.IMG.JPG"));
    CHECK_FALSE(jpeg("rikwa", "KROPA.IMG.JPG"));
    objects::setBackgroundFile(eng.canvas(), &scene, "kropa.img", path);
    REQUIRE(eng.canvas().background());
    CHECK(eng.canvas().background()->w == 0);
}

// more cases above this line

TEST_CASE("riu CRefreshScreen::getGraphicsAt 0x1008c640: an IMAGE's alpha by GetPixel(-1) 0x10024d70 as it indexes") {
    // ClientCoords 0x10024ae0 (vt 0x8c of CImage's vtable 0x100b4c38), then width * y + x with no column or row
    // bound: the inclusive right edge (IsInRect 0x10089ae0) reads the next row's first byte, past the size 0
    objects::Container scene{nullptr, "S", objects::TScene};
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    scene.setEngine(&eng);
    objects::Image im(&scene, nullptr);
    auto b = std::make_shared<formats::Bitmap>();
    b->w = 2;
    b->h = 2;
    b->px.assign(4, 1);
    b->alpha = {0, 0, 7, 0};
    im.setBitmapRef(b, false);
    im.x = 10;
    im.y = 20;
    im.setVisible(true);
    gfx::Canvas cv;
    cv.put(&im, 1);
    const engine::GameProfile* was = engine::swapGame(&engine::gameRiu);
    CHECK(cv.graphicsAt(12, 20, true, -1, -1, false) == &im);   // (2, 0): index 2, the next row's 7
    CHECK(cv.graphicsAt(11, 20, true, -1, -1, false) == nullptr);  // (1, 0): 0
    CHECK(cv.graphicsAt(10, 21, true, -1, -1, false) == &im);   // (0, 1): 7
    CHECK(cv.graphicsAt(11, 22, true, -1, -1, false) == nullptr);  // (1, 2): index 5 past the size 4: 0
    engine::swapGame(was);
}
