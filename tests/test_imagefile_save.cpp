// CImageFile::Save N 0x100c2a70 / W 0x100c2af0 (objects/imagefile.cpp) with the bridge from an ANIMO to the
// save model (objects/animo_save.cpp). unreachable in RiKN/RiKwA: driven directly
#include <doctest.h>

#include <filesystem>

#include "engine/engine.h"
#include "engine/paths.h"
#include "formats/ann.h"
#include "objects/animo.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "objects/image.h"
#include "objects/imagefile.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/interp.h"

using namespace bloomoo;
using objects::Container;

namespace {
const char* kMapa11 = "$DANE\\GAME\\PRZYGODA\\KOLEJ\\IMGMAPA11.IMG";  // 20x15 at 0,0
const char* kDym = "$DANE\\GAME\\PRZYGODA\\KOLEJ\\DYM.ANN";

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

void saveDir(const char* name) {
    auto dir = std::filesystem::temp_directory_path() / name;
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
}
}

TEST_CASE("CImageFile::Save 0x100c2a70: img makes a CImage and saves it, ann the object's own save, else 0") {
    saveDir("bloomoo_test_imagefile_save_img");
    Env e(image("K", kMapa11, true, 5));
    auto* k = dynamic_cast<objects::Image*>(e.scene.getObject("K"));
    REQUIRE(k);
    objects::ImageFile f(&e.scene);
    const std::string img = engine::resolveFile("OUT.IMG", e.scene.fileDir());
    CHECK(f.Save(k, "out.Img", 4) == 1);
    REQUIRE(f.made.size() == 1);
    CHECK(f.object == f.made[0].get());
    CHECK(f.object != k);
    auto d = platform::vfs().read(img);
    REQUIRE(d);
    REQUIRE(k->bitmap());
    CHECK(*d == objects::graphicsSaveData(*k->bitmap(), k->x, k->y, k->clip, 4));
    // a second img save: a new CImage into +0x14, the first kept (leaked in the dll)
    CHECK(f.Save(k, "OUT.IMG", 0) == 1);
    CHECK(f.made.size() == 2);
    CHECK(f.object == f.made[1].get());
    // ann with an IMAGE: its own vt 0xbc, CGraphicsObject::Save, the PIK data under that name
    const std::string ann = engine::resolveFile("OUT.ANN", e.scene.fileDir());
    CHECK(f.Save(k, "OUT.ANN", 0) == 5);
    CHECK(f.object == k);
    auto a = platform::vfs().read(ann);
    REQUIRE(a);
    CHECK(*a == objects::graphicsSaveData(*k->bitmap(), k->x, k->y, k->clip, 0));
    // no jpg or psd branch: 0, +0x14 kept
    CHECK(f.Save(k, "OUT.JPG", 0) == 0);
    CHECK(f.Save(k, "OUT", 0) == 0);
    CHECK(f.object == k);
    // guards: img of nothing writes nothing and keeps +0x14
    const bool strictWas = objects::strictMode();
    objects::strictMode() = false;
    CHECK(f.Save(nullptr, "NONE.IMG", 0) == 0);
    CHECK_FALSE(platform::vfs().read(engine::resolveFile("NONE.IMG", e.scene.fileDir())));
    CHECK(f.object == k);
    objects::strictMode() = strictWas;
}

TEST_CASE("CImageFile::Save ann with an ANIMO: CAnimo::Save 0x100acd30 over the bridge, the frames as loaded") {
    saveDir("bloomoo_test_imagefile_save_ann");
    Env e({"OBJECT=AN", "AN:TYPE=ANIMO", std::string("AN:FILENAME=") + kDym, "AN:VISIBLE=TRUE"});
    auto* an = dynamic_cast<objects::Animo*>(e.scene.getObject("AN"));
    REQUIRE(an);
    REQUIRE(an->loaded());
    auto orig = platform::vfs().read(engine::resolveFile(kDym, ""));
    REQUIRE(orig);
    auto of = formats::loadAnn(*orig);
    REQUIRE(of);
    formats::AnnSaveAnimo m = an->saveModel();
    CHECK(m.frames.size() == of->images.size());
    CHECK(m.events.size() == of->events.size());
    CHECK(m.bpp == of->bpp);
    CHECK(m.word248 == of->word248);
    objects::ImageFile f(&e.scene);
    CHECK(f.Save(an, "SAVED.ANN", 0) == 5);
    CHECK(f.object == an);
    auto s = platform::vfs().read(engine::resolveFile("SAVED.ANN", e.scene.fileDir()));
    REQUIRE(s);
    CHECK(s->substr(0, 3) == "NVP");
    // every frame of DYM.ANN is NVP depth 16, compression 0 or 4: Save3 at compression 0 writes the
    // loaded bytes as they are, so the pixel part is the file's
    const size_t tail = orig->size() - of->pixelStart;
    REQUIRE(s->size() >= tail);
    CHECK(s->substr(s->size() - tail) == orig->substr(of->pixelStart));
    auto sf = formats::loadAnn(*s);
    REQUIRE(sf);
    CHECK(sf->images.size() == of->images.size());
    CHECK(sf->events.size() == of->events.size());
    CHECK(sf->fps == (uint32_t)an->fps);
}
