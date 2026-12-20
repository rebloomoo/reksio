// the img group of ric's port (RiC-Patched/PIKLIB8.dll): each ported
// function under a ric row (riwc's with the img group's fields applied: the whole ric row is made at integration),
// and the other games' paths unchanged
#include <doctest.h>

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/game_img_ric.h"
#include "engine/game_riwc.h"
#include "formats/compression.h"
#include "formats/image.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "objects/database.h"
#include "objects/image.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/interp.h"

#include <csignal>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <functional>
#include <sys/wait.h>
#include <unistd.h>

using namespace bloomoo;

namespace {
const engine::GameProfile& ricRow() {
    static const engine::GameProfile g = [] {
        engine::GameProfile p = engine::gameRiwc;
        p.key = "ric";
        engine::applyRicImg(p);
        return p;
    }();
    return g;
}

struct RowScope {
    const engine::GameProfile* was;
    explicit RowScope(const engine::GameProfile* g) : was(engine::swapGame(g)) {}
    ~RowScope() { engine::swapGame(was); }
};

bool abortsInStrictMode(const std::function<void()>& fn) {
    std::fflush(stdout);
    std::fflush(stderr);
    pid_t pid = fork();
    if (pid == 0) {
        std::signal(SIGABRT, SIG_DFL);
        std::freopen("/dev/null", "w", stderr);
        objects::strictMode() = true;
        fn();
        _exit(0);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return WIFSIGNALED(st) && WTERMSIG(st) == SIGABRT;
}

// the 0x28 byte PIK header, then data and alpha
std::string pikFile(int w, int h, int bpp, int comp, const std::string& data, const std::string& alpha = "",
                    uint32_t jpegSize = 0) {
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
    return s + data + alpha;
}

void useSaveDir() {
    platform::vfs().setSaveDir((std::filesystem::temp_directory_path() / "bloomoo_test_ric_img").string());
}

struct Rig {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    Rig() {
        scene.setEngine(&eng);
        ctx.cont = &scene;
    }
    script::Value call(objects::Image& im, const std::string& m, script::Args a) {
        return im.call(ctx, m, a);
    }
};
}

TEST_CASE("ric CImage::Load(CFile*) 0x1002f870: the header's compression and jpeg size are not read") {
    // 2 x 2 at 16 bit: 8 bytes, the data size, with compression 4 (lzo + rle) in the header
    std::string d = {'\1', '\0', '\2', '\0', '\3', '\0', '\4', '\0'};
    {
        RowScope r(&ricRow());
        auto f = formats::loadImg(pikFile(2, 2, 4, 4, d));
        REQUIRE(f);
        CHECK(f->packed.compression == 0);
        CHECK(f->compression == 0);
        CHECK(f->bmp.px[0] == 1);
        CHECK(f->bmp.px[3] == 4);
        // a jpeg header (5) is a plain picture: +0xbc stays 0
        auto j = formats::loadImg(pikFile(2, 2, 4, 5, d, "", 99));
        REQUIRE(j);
        CHECK(j->packed.compression == 0);
        CHECK(j->jpegSize == 0);
    }
    {
        // riwc (and rikn / rikwa): +0x18 is +0xc4
        RowScope r(&engine::gameRiwc);
        auto f = formats::loadImg(pikFile(2, 2, 4, 4, d));
        REQUIRE(f);
        CHECK(f->packed.compression == 4);
    }
}

TEST_CASE("ric CMC_Image_Runner::setAnchor 0x10074e40: CENTER and the corners, no LEFT / RIGHT / TOP / BOTTOM") {
    useSaveDir();
    std::string d(2 * 4 * 6, '\0');
    REQUIRE(platform::vfs().put("ricimg/A.IMG", pikFile(4, 6, 4, 0, d)));
    for (const engine::GameProfile* g : {&ricRow(), &engine::gameRiwc}) {
        RowScope r(g);
        const bool ric = g == &ricRow();
        Rig e;
        objects::Image k(&e.scene, nullptr);
        k.load("ricimg/A.IMG");
        REQUIRE(k.bitmap());
        REQUIRE(k.bitmap()->w == 4);
        auto anchor = [&](const char* n) { e.call(k, "SETANCHOR", {script::Value::ofStr(n)}); };
        anchor("RIGHTLOWER");
        CHECK(k.anchorX == 4);
        CHECK(k.anchorY == 6);
        anchor("CENTER");
        CHECK(k.anchorX == 2);
        CHECK(k.anchorY == 3);
        anchor("LEFT");
        CHECK(k.anchorX == 0);
        CHECK(k.anchorY == (ric ? 0 : 3));
        anchor("BOTTOM");
        CHECK(k.anchorX == (ric ? 0 : 2));
        CHECK(k.anchorY == (ric ? 0 : 6));
    }
}

TEST_CASE("ric CImage::Load(CXString, bool) 0x1002fb10: a file that does not open is QuitOnError's message box") {
    useSaveDir();
    std::string d(2 * 2 * 2, '\0');
    REQUIRE(platform::vfs().put("ricimg/B.IMG", pikFile(2, 2, 4, 0, d)));
    auto loads = [](const engine::GameProfile* g, const char* f) {
        return [g, f] {
            RowScope r(g);
            Rig e;
            objects::Image k(&e.scene, nullptr);
            k.load(f);
        };
    };
    // ric: QuitOnError's box goes to stderr and the load goes on, in strict mode too (the dll does not crash)
    CHECK_FALSE(abortsInStrictMode(loads(&ricRow(), "ricimg/NONE.IMG")));
    loads(&ricRow(), "ricimg/NONE.IMG")();
    // a file that opens is no box
    CHECK_FALSE(abortsInStrictMode(loads(&ricRow(), "ricimg/B.IMG")));
    // riwc 0x10034830 has no QuitOnError
    CHECK_FALSE(abortsInStrictMode(loads(&engine::gameRiwc, "ricimg/NONE.IMG")));
}

TEST_CASE("ric CMC_Image::done 0x10073020: the IMAGE loses its CImage; other games keep the shared done") {
    useSaveDir();
    std::string d(2 * 2 * 2, '\0');
    REQUIRE(platform::vfs().put("ricimg/C.IMG", pikFile(2, 2, 4, 0, d)));
    for (const engine::GameProfile* g : {&ricRow(), &engine::gameRiwc}) {
        RowScope r(g);
        Rig e;
        objects::Image k(&e.scene, nullptr);
        k.load("ricimg/C.IMG");
        REQUIRE(k.bitmap());
        k.done();
        CHECK_FALSE(k.isVisible());
    }
    CHECK(engine::gameRiwc.imageDone == nullptr);
    CHECK(engine::gameRikn.imageDone == nullptr);
    CHECK(engine::gameRikwa.imageDone == nullptr);
}

TEST_CASE("ric img fields: riwc's hooks where ric decompiles as riwc, rikn's DATABASE ADD name, the others unchanged") {
    const auto& g = ricRow();
    CHECK(g.canvasSaveScaleDbl == engine::gameRiwc.canvasSaveScaleDbl);
    CHECK(g.observerSaveScaleDbl == engine::gameRiwc.observerSaveScaleDbl);
    CHECK(g.imageSlideComps == engine::gameRiwc.imageSlideComps);
    CHECK(g.databaseAddName == objects::parameterStringName);
    CHECK(g.databaseAddName != nullptr);
    CHECK(g.imageNameIsImg == engine::imageNameIsImgRikn);
    CHECK(g.noInitialUpdated);
    CHECK(g.imageFileTgaBmp);
    CHECK(g.isNearNanTrue);
    CHECK(g.patternAddNoNullCheck);
    CHECK(g.graphicsAtOwnContainer);
    CHECK(g.scrollInvalidateAppends);
    CHECK(g.imgHeaderNoCompression);
    CHECK(g.imageAnchorCornersOnly);
    CHECK(g.imageFileMissing != nullptr);
    for (const engine::GameProfile* o : {&engine::gameRikn, &engine::gameRikwa, &engine::gameRiwc}) {
        CHECK_FALSE(o->imgHeaderNoCompression);
        CHECK_FALSE(o->imageAnchorCornersOnly);
        CHECK(o->imageFileMissing == nullptr);
        CHECK(o->imageDone == nullptr);
    }
}
