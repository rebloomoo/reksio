// the debug overlay's platformer layer in riu's platform scenes (platform/overlay_plat_riu.h): the kinds come from
// the scene's own handlers and arrays, the layer reads and never writes
#include <doctest.h>

#include "engine/game.h"
#include "engine/runtime.h"
#include "engine/statehash.h"
#include "objects/behaviour.h"
#include "objects/collections.h"
#include "objects/container.h"
#include "objects/variable.h"
#include "platform/overlay.h"
#include "platform/overlay_plat_riu.h"
#include "platform/vfs.h"
#include "script/cnv.h"

#include <algorithm>
#include <filesystem>
#include <set>

using namespace bloomoo;
using platform::PlatKind;

TEST_CASE("riu platformer: a map value's kind and a graphic's kind come from VARALPHA's, ARRAYMOVE's and VAROBJECT's") {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container scene{nullptr, "S53_0_PLAT1", objects::TScene};
    scene.setEngine(&eng);
    auto* alpha = static_cast<objects::Variable*>(scene.adopt(std::make_unique<objects::Variable>(&scene, "VARALPHA", script::VType::Int)));
    auto* object = static_cast<objects::Variable*>(scene.adopt(std::make_unique<objects::Variable>(&scene, "VAROBJECT", script::VType::Str)));
    int n = 0;
    auto handle = [&](objects::Variable* v, const std::string& signal, const char* code) {
        auto* b = static_cast<objects::Behaviour*>(scene.adopt(std::make_unique<objects::Behaviour>(&scene, "B" + std::to_string(n++), code)));
        b->init();
        v->addHandler(signal, b);
    };
    // s53_0_plat1's own lines
    handle(alpha, "ONBRUTALCHANGED^54", "{PRZYGODA^GOTO( \"S52_0_WIOSKA\" );}");
    handle(alpha, "ONBRUTALCHANGED^77", "{ANIMOPIOTRUS^PLAY(\"UGRYZIONY\");}");
    handle(object, "ONCHANGED^IMGGUPIDULA", "{ ARRAYPLATFORMOWKAPRZEDMIOTY^ADD(\"GUPIDULA\"); BEHSHOWMENU^RUNLOOPED( 0, 1 );}");
    handle(object, "ONCHANGED^ANIMOPAJAK2", "{ANIMOPIOTRUS^PLAY(\"UGRYZIONY\");}");
    handle(object, "ONBRUTALCHANGED^ANIMOKOLEC1", "{ANIMOPIOTRUS^PLAY(\"UGRYZIONY\");}");
    handle(object, "ONCHANGED", "{ UFO^RUN( VAROBJECT, \"PLAY\", \"PLAY\" );}");
    script::CnvElement e;
    e.name = "ARRAYMOVE102";
    auto* moves = static_cast<objects::Array*>(scene.adopt(std::make_unique<objects::Array>(&scene, &e)));
    e.name = "ARRAYMOVE89";
    scene.adopt(std::make_unique<objects::Array>(&scene, &e));
    // an array the scene has not filled yet: no move goes through there
    CHECK(platform::platTileKind(&scene, 102) == PlatKind::Other);
    moves->items.push_back(objects::Value::ofStr("LEWO"));
    CHECK(platform::platTileKind(&scene, 102) == PlatKind::Platform);
    CHECK(platform::platTileKind(&scene, 89) == PlatKind::Other);
    CHECK(platform::platTileKind(&scene, 0) == PlatKind::None);
    CHECK(platform::platTileKind(&scene, 77) == PlatKind::Hazard);
    CHECK(platform::platTileKind(&scene, 54) == PlatKind::Exit);
    CHECK(platform::platGraphicKind(&scene, "IMGGUPIDULA") == PlatKind::Collectible);
    CHECK(platform::platGraphicKind(&scene, "ANIMOPAJAK2") == PlatKind::Enemy);
    CHECK(platform::platGraphicKind(&scene, "ANIMOKOLEC1") == PlatKind::Enemy);
    CHECK(platform::platGraphicKind(&scene, "ANIMOZASLONA_3") == PlatKind::Other);
    // one colour a kind, none twice
    std::set<uint16_t> colours;
    for (int k = 1; k < (int)PlatKind::Kinds; k++) colours.insert(platform::platColour((PlatKind)k));
    CHECK(colours.size() == (size_t)PlatKind::Kinds - 1);
    // not a platform scene: no IMGALPHA, no ANIMOMASKA
    CHECK_FALSE(platform::platScene(&scene));
}

TEST_CASE("riu's PLAT1 in the overlay: the map, the probes and the legend, the state and the picture untouched") {
    const std::string dir = std::string(BLOOMOO_GAME_DIR) + "/../RiU-piklib71";
    if (!std::filesystem::is_directory(dir + "/DANE")) return;
    const std::string was = engine::game().key;
    REQUIRE(engine::setGame("riu"));
    struct Back {
        std::string g;
        ~Back() { engine::setGame(g); }
    } back{was};
    REQUIRE(platform::vfs().mount(dir));
    // the scene's SAVEINI writes go to a folder of the test's own
    const auto save = std::filesystem::temp_directory_path() / "bloomoo_overlay_plat";
    std::filesystem::remove_all(save);
    platform::vfs().setSaveDir(save.string());
    struct Gone {
        std::filesystem::path p;
        ~Gone() { std::filesystem::remove_all(p); }
    } gone{save};
    engine::ManualClock clock;
    engine::Runtime rt(&clock);
    rt.startScene = "S53_0_PLAT1";
    REQUIRE(rt.boot());
    for (int i = 0; i < 60; i++) {
        clock.t += 17;
        rt.frames(1, 17);
    }
    REQUIRE(rt.currentScene());
    REQUIRE(rt.currentScene()->name() == "S53_0_PLAT1");
    for (auto mode : {platform::DebugOverlay::Outlines, platform::DebugOverlay::All}) {
        platform::DebugOverlay o;
        o.mode = mode;
        const uint64_t state = engine::stateHash(rt), picture = engine::screenHash(rt.screen);
        o.compose(rt);
        const gfx::Surface& shown = o.compose(rt);
        CHECK(engine::stateHash(rt) == state);
        CHECK(engine::screenHash(rt.screen) == picture);
        const platform::PlatView* v = o.platView();
        REQUIRE(v);
        // the scene's map: 102 the floors, 77 the bite, 54 and 56 the way out
        CHECK(std::count(v->values[(int)PlatKind::Platform].begin(), v->values[(int)PlatKind::Platform].end(), 102) == 1);
        CHECK(v->values[(int)PlatKind::Hazard] == std::vector<int>{77});
        CHECK(!v->values[(int)PlatKind::Exit].empty());
        CHECK(!v->edge[(int)PlatKind::Platform].empty());
        // the spiders are enemies, the gupidula to take (unless an earlier run took it), each boxed in its colour
        int enemies = 0;
        for (auto& b : v->boxes) enemies += b.kind == PlatKind::Enemy;
        CHECK(enemies >= 5);
        for (auto& b : o.outlined())
            for (auto& pb : v->boxes)
                if (pb.d == b.d)
                    CHECK(b.colour == (pb.kind == PlatKind::Other ? platform::DebugOverlay::dimmed(platform::platColour(pb.kind))
                                                                  : platform::platColour(pb.kind)));
        // a line of at most six values and "..."
        for (auto& l : v->legend) CHECK(l.second.size() <= 60);
        CHECK(v->legend.size() >= 6);
        // the probes' yellow and the platforms' cyan edge on the picture
        size_t yellow = 0, cyan = 0;
        for (uint16_t p : shown.px) yellow += p == platform::platColour(PlatKind::Rex), cyan += p == platform::platColour(PlatKind::Platform);
        CHECK(yellow > 20);
        CHECK(cyan > 200);
    }
}
