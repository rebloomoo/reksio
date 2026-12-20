// the port's caches of decoded files (engine/resources.h) and a file the game writes again: the dll's
// CImage::Load reads the file at each load, so a cached picture read before the write is stale. ric: ARCADE's
// cnv names $COMMON\ZOOM.IMG (BEHGOTOMAGIC's CANVASOBSERVER^SAVE), so the scene's files read ahead held the
// last fight's picture, and MAGIC's IMGZOOM^LOAD of the new one showed the old fight's background
#include <doctest.h>

#include <filesystem>
#include <fstream>
#include <memory>

#include "engine/engine.h"
#include "engine/resources.h"
#include "gfx/canvas.h"
#include "objects/container.h"
#include "objects/image.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/interp.h"

using namespace bloomoo;

namespace {
const char* kPath = "resgen_test/zoom.img";
// as a script names it (MAGIC's "$COMMON\\ZOOM.IMG") and where that lies
const char* kName = "$COMMON\\RESGEN.IMG";
const char* kFile = "common/resgen.img";

// a save folder of the test's own (ctest runs each file alone, with none set)
void saveDir() {
    auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_resgen";
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
}

std::string picture(uint16_t color) {
    formats::Bitmap b;
    b.w = 2;
    b.h = 2;
    b.px.assign(4, color);
    return objects::graphicsSaveData(b, 0, 0, gfx::Rect{}, 0);
}

uint16_t first(const std::shared_ptr<engine::ImgData>& d) { return d && d->bmp && !d->bmp->px.empty() ? d->bmp->px[0] : 0; }
}

TEST_CASE("resources: a picture the game wrote again is read anew, whoever holds the old one") {
    saveDir();
    REQUIRE(platform::vfs().put(kPath, picture(0x1111)));
    engine::Resources r;
    auto old = r.img(kPath);
    CHECK(first(old) == 0x1111);
    // held (a scene's files read ahead): before, the cache gave this one back
    CHECK(r.img(kPath) == old);
    REQUIRE(platform::vfs().write(kPath, picture(0x2222)));
    auto now = r.img(kPath);
    CHECK(first(now) == 0x2222);
    CHECK(now != old);
    CHECK(first(old) == 0x1111);
    // the save state's lookup gives the current one only
    CHECK(r.cachedImg(kPath) == now);
    platform::vfs().remove(kPath);
}

TEST_CASE("resources: adopt drops a picture read ahead before the game wrote it again") {
    saveDir();
    REQUIRE(platform::vfs().put(kPath, picture(0x1111)));
    engine::Resources r;
    // the current scene's files, read ahead and held while it runs (Runtime::keep_)
    engine::Resources::Prepared ahead;
    ahead.imgs.push_back({kPath, engine::Resources::loadImg(kPath)});
    r.adopt(ahead);
    REQUIRE(ahead.imgs[0].second);
    // the screenshot, then the next scene's files read ahead: the new one wins over the held old one
    REQUIRE(platform::vfs().write(kPath, picture(0x2222)));
    engine::Resources::Prepared next;
    next.imgs.push_back({kPath, engine::Resources::loadImg(kPath)});
    r.adopt(next);
    CHECK(first(next.imgs[0].second) == 0x2222);
    CHECK(first(r.img(kPath)) == 0x2222);
    // one read before a write that came after it: dropped, the load reads the file then
    engine::Resources::Prepared late;
    late.imgs.push_back({kPath, engine::Resources::loadImg(kPath)});
    REQUIRE(platform::vfs().write(kPath, picture(0x3333)));
    r.adopt(late);
    CHECK(!late.imgs[0].second);
    CHECK(first(r.img(kPath)) == 0x3333);
    platform::vfs().remove(kPath);
}

TEST_CASE("resources: the pictures of the game before stand for the files' reads during one load") {
    // game data of the test's own (a kept picture is one of the data, never of the save folder)
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "bloomoo_test_resgen_data";
    fs::remove_all(root);
    fs::create_directories(root / "dane" / "kp");
    for (auto [name, color] : {std::pair{"a.img", 0x1111}, {"b.img", 0x4444}, {"gone.img", 0x5555}, {"late.img", 0x1234}})
        std::ofstream(root / "dane" / "kp" / name, std::ios::binary) << picture((uint16_t)color);
    saveDir();
    REQUIRE(platform::vfs().mount(root.string()));
    const char* pa = "dane/kp/a.img";
    const char* pb = "dane/kp/b.img";
    const char* saved = "dane/kp/saved.img";
    REQUIRE(platform::vfs().put(saved, picture(0x2222)));
    {
        // the game going away: three pictures held (one of the save folder), one let go
        auto before = std::make_unique<engine::Resources>();
        auto a = before->img(pa);
        auto b = before->img(pb);
        auto s = before->img(saved);
        REQUIRE((a && b && s));
        CHECK(first(a) == 0x1111);
        const formats::Bitmap copy = *a->bmp;
        before->img("dane/kp/gone.img");
        auto kept = before->liveImgs();
        // the save folder's is not handed on
        REQUIRE(kept.size() == 2);
        const engine::ImgData* keptA = a.get();
        a.reset(), b.reset(), s.reset();
        before.reset();
        // the game ending wrote one again (its ONDONE): that one is stale
        REQUIRE(platform::vfs().write(pb, picture(0x6666)));

        engine::Resources now;
        now.keepImgs(std::move(kept));
        // a kept picture is no cached one until the load asks for the file
        CHECK(!now.cachedImg(pa));
        now.holdImgs(true);
        auto a2 = now.img(pa);
        CHECK(a2.get() == keptA);
        CHECK(a2->bmp->px == copy.px);
        CHECK(a2->bmp->alpha == copy.alpha);
        CHECK(now.cachedImg(pa) == a2);
        CHECK(now.img(pa) == a2);
        // the one written again is read from the file
        CHECK(first(now.img(pb)) == 0x6666);
        CHECK(first(now.img(saved)) == 0x2222);
        // written during the load: the kept one is stale from then on
        a2.reset();
        REQUIRE(platform::vfs().write(pa, picture(0x7777)));
        CHECK(first(now.img(pa)) == 0x7777);
        now.holdImgs(false);
    }
    {
        // the load over: what it did not take is let go
        engine::Resources from, to;
        auto l = from.img("dane/kp/late.img");
        REQUIRE(l);
        std::weak_ptr<engine::ImgData> w = l;
        to.keepImgs(from.liveImgs());
        l.reset();
        CHECK(!w.expired());
        to.holdImgs(true);
        to.holdImgs(false);
        CHECK(w.expired());
    }
    {
        // a background's surface: moved out of the canvas that drops it while its pixels are a file's, given once to
        // the canvas that draws that file next, and only for the file as it is now
        gfx::Canvas cv;
        gfx::KeptBackground kept;
        formats::Bitmap b;
        b.w = 2, b.h = 2;
        b.px.assign(4, 0x1234);
        cv.setBackground(b, 0, 0);
        const std::string key = platform::Vfs::normalize("dane/kp/late.img");
        cv.bkgPixelsOf = key, cv.bkgPixelsGen = platform::vfs().generation(key);
        cv.keepBkg = &kept;
        cv.clearBackground();
        REQUIRE(kept);
        CHECK(kept.px == b.px);
        CHECK(!cv.keepBkg);
        // one written into (PASTE, GRBUFFER clear the mark) is not kept
        gfx::KeptBackground none;
        cv.setBackground(b, 0, 0);
        cv.keepBkg = &none;
        cv.clearBackground();
        CHECK(!none);
        engine::Resources r;
        gfx::KeptBackground again = kept;
        r.keepBackground(std::move(kept));
        CHECK(!r.takeBackground("dane/kp/a.img"));
        gfx::KeptBackground got = r.takeBackground(key);
        CHECK(got.px == b.px);
        CHECK(!r.takeBackground(key));
        // dropped with the load's end
        r.keepBackground(gfx::KeptBackground(again));
        r.holdImgs(true);
        r.holdImgs(false);
        CHECK(!r.takeBackground(key));
        // the file written again since: not the file's picture any more
        r.keepBackground(std::move(again));
        REQUIRE(platform::vfs().write("dane/kp/late.img", picture(0x4321)));
        CHECK(!r.takeBackground(key));
        platform::vfs().remove("dane/kp/late.img");
    }
    for (const char* p : {pa, pb, saved}) platform::vfs().remove(p);
    fs::remove_all(root);
#ifdef BLOOMOO_GAME_DIR
    platform::vfs().mount(BLOOMOO_GAME_DIR);
#endif
}

TEST_CASE("image LOAD after the file was written again shows the new picture (ric MAGIC's IMGZOOM)") {
    saveDir();
    REQUIRE(platform::vfs().put(kFile, picture(0x1111)));
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container scene{nullptr, "MAGIC", objects::TScene};
    scene.setEngine(&eng);
    script::Ctx ctx;
    ctx.cont = &scene;
    // the old picture held past its scene (ARCADE's files read ahead)
    auto held = eng.resources().img(kFile);
    REQUIRE(first(held) == 0x1111);
    REQUIRE(platform::vfs().write(kFile, picture(0x2222)));
    std::vector<std::string> lines = {"OBJECT=IMGZOOM", "IMGZOOM:TYPE=IMAGE", "IMGZOOM:FILENAME=" + std::string(kName),
                                      "IMGZOOM:VISIBLE=TRUE", "IMGZOOM:TOCANVAS=FALSE"};
    auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
    eng.initObjects(eng.createObjects(&scene, f));
    auto* im = dynamic_cast<objects::Image*>(scene.getObject("IMGZOOM"));
    REQUIRE(im);
    REQUIRE(im->bitmap());
    REQUIRE(!im->bitmap()->px.empty());
    CHECK(im->bitmap()->px[0] == 0x2222);
    // a LOAD of it after another write: the newest again
    REQUIRE(platform::vfs().write(kFile, picture(0x3333)));
    script::runText(std::string("IMGZOOM^LOAD(\"") + kName + "\")", ctx);
    REQUIRE(im->bitmap());
    REQUIRE(!im->bitmap()->px.empty());
    CHECK(im->bitmap()->px[0] == 0x3333);
}
