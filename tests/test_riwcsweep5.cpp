// riwcsweep5: riwc's CMC_CanvasObserver::getGraphicsAt 0x1005e230 names the graphic in the observer's own
// container (+0x3c), not the calling script's (N 0x1004c300 takes the runner's)
#include <doctest.h>

#include <filesystem>

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/game_riwc.h"
#include "engine/paths.h"
#include "formats/targa_riwc.h"
#include "objects/canvasobserver.h"
#include "objects/container.h"
#include "objects/image.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/interp.h"

using namespace bloomoo;
using objects::Container;

namespace {
const char* kMapa11 = "$DANE\\GAME\\PRZYGODA\\KOLEJ\\IMGMAPA11.IMG";  // 20x15 at 0,0
const char* kMapa12 = "$DANE\\GAME\\PRZYGODA\\KOLEJ\\IMGMAPA12.IMG";  // 20x15 at 0,0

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
    gfx::Drawable* gfx(const std::string& n) { return dynamic_cast<gfx::Drawable*>(scene.getObject(n)); }
};

std::vector<std::string> image(const std::string& n, const std::string& file, bool toCanvas = false, int prio = 0) {
    return {"OBJECT=" + n, n + ":TYPE=IMAGE", n + ":FILENAME=" + file, n + ":VISIBLE=TRUE",
            n + ":TOCANVAS=" + std::string(toCanvas ? "TRUE" : "FALSE"), n + ":PRIORITY=" + std::to_string(prio)};
}

std::vector<std::string> operator+(std::vector<std::string> a, const std::vector<std::string>& b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}

struct AsRiwc {
    const engine::GameProfile* prev = engine::swapGame(&engine::gameRiwc);
    ~AsRiwc() { engine::swapGame(prev); }
};

}

TEST_CASE("riwc getGraphicsAt 0x1005e230: the name in the observer's own container (+0x3c)") {
    CHECK(engine::gameRiwc.graphicsAtOwnContainer);
    CHECK_FALSE(engine::gameRikn.graphicsAtOwnContainer);
    CHECK_FALSE(engine::gameRikwa.graphicsAtOwnContainer);
    Env e(std::vector<std::string>{"OBJECT=CO", "CO:TYPE=CANVAS_OBSERVER"} + image("K", kMapa11, true, 5) +
          image("L", kMapa12, true, 7));
    e.run("L^SETPOSITION(200,200)");
    Container inner{&e.scene, "IN", objects::TGroup};
    inner.setEngine(&e.eng);
    script::Ctx ic;
    ic.cont = &inner;
    // rikn / rikwa: N 0x1004c300 names it in the container the runner was called from
    CHECK(script::runText("CO^GETGRAPHICSAT(205,205)", ic).s == "UNKNOWN");
    AsRiwc r;
    CHECK(script::runText("CO^GETGRAPHICSAT(205,205)", ic).s == "L");
    CHECK(script::runText("CO^GETGRAPHICSAT(5,5)", ic).s == "K");
    CHECK(script::runText("CO^GETGRAPHICSAT(100,100)", ic).s == "NULL");
    CHECK(e.run("CO^GETGRAPHICSAT(205,205)").s == "L");
}


TEST_CASE("riwc CXBitmap / CTarga dead members: the empty CGraphicsObject part, Load returns +8, CTarga::Save empties") {
    int window = 0;
    formats::EmptyGfxRiwc b = formats::emptyGfxRiwc(&window);
    CHECK(b.window == &window);
    CHECK(b.error == 0);
    CHECK(b.bpp == 0);
    CHECK(b.name.empty());
    b.error = 7;
    b.bpp = 24;
    // the copy ctor 0x100146b0 takes the window only
    formats::EmptyGfxRiwc c = formats::xbitmapCopyRiwc(b);
    CHECK(c.window == &window);
    CHECK(c.error == 0);
    CHECK(c.bpp == 0);
    // Load(CFile*) 0x10014700: +8
    CHECK(formats::xbitmapLoadFileRiwc(b) == 7);
    // Load(CXString) 0x10014710: the screen's depth into +0x48 (Convert of no pixels), +8
    CHECK(formats::xbitmapLoadNameRiwc(c, 16) == 0);
    CHECK(c.bpp == 16);
    CHECK(formats::xbitmapLoadNameRiwc(c, -1) == 0);
    CHECK(c.bpp == 16);
    formats::EmptyGfxRiwc none = formats::emptyGfxRiwc(nullptr);
    formats::xbitmapLoadNameRiwc(none, 16);
    CHECK(none.bpp == 0);
    // CTarga::Save(CXString) 0x100e0b90: "w+" then a Save(CFile*) that writes nothing: an empty file
    auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_riwcsweep5_tga";
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
    platform::vfs().write("old.tga", "old bytes");
    formats::EmptyGfxRiwc t = formats::emptyGfxRiwc(&window);
    t.error = 3;
    formats::targaSaveRiwc(t, "old.tga");
    auto d = platform::vfs().read("old.tga");
    REQUIRE(d);
    CHECK(d->empty());
    CHECK(t.error == 0);
}
