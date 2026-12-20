// the touch screen's key buttons per scene: what the scene's cnv names (keyuse.h), less the keys no player needs
// (GameProfile::touchKeysHidden, kTouchKeysHiddenEverywhere).
// the keyboard keeps every key. BLOOMOO_KEYLIST=1 prints
// every scene's buttons, before and after, on the games' own scripts when they are there
#include <doctest.h>

#include "engine/game.h"
#include "engine/keyuse.h"
#include "engine/engine.h"
#include "objects/collections.h"
#include "objects/container.h"
#include "objects/variable.h"
#include "script/interp.h"
#include "script/cnv.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

using namespace bloomoo;
namespace fs = std::filesystem;

// what the page is told (app_main.cpp's keyControls): the stick, space's button, the digits, the letters when the
// scene is played with keys at all
static std::string shown(engine::KeyUse k) {
    std::string s;
    if (k.arrows) s += "stick ";
    if (k.space) s += "space ";
    for (char c : k.digits) s += std::string(1, c) + " ";
    if (k.wanted())
        for (char c : k.letters) s += std::string(1, c) + " ";
    if (!s.empty()) s.pop_back();
    return s;
}

// as app_main.cpp does it: the shown entries, then the hidden ones
static engine::KeyUse after(const engine::GameProfile& g, const std::string& scene, engine::KeyUse k) {
    if (g.touchKeysShown) k.show(g.touchKeysShown(scene));
    k.hide(engine::kTouchKeysHiddenEverywhere);
    if (g.touchKeysHidden) k.hide(g.touchKeysHidden(scene));
    return k;
}

static std::string upper(std::string s) {
    for (auto& c : s) c = (char)std::toupper((unsigned char)c);
    return s;
}

// every cnv of a game folder by its file name, upper case
static std::map<std::string, engine::KeyUse> scenes(const std::string& dir) {
    std::map<std::string, engine::KeyUse> out;
    if (!fs::is_directory(dir)) return out;
    for (auto& e : fs::recursive_directory_iterator(dir)) {
        if (!e.is_regular_file() || upper(e.path().extension().string()) != ".CNV") continue;
        std::ifstream f(e.path(), std::ios::binary);
        std::stringstream ss;
        ss << f.rdbuf();
        // a scene's own file is in the folder of its name (riwc's CS_ODKRYCIELEJA/LABIRYNTY.cnv is a leftover copy)
        const std::string stem = upper(e.path().stem().string());
        const bool own = upper(e.path().parent_path().filename().string()) == stem;
        if (out.count(stem) && !own) continue;
        out[stem] = engine::keyUseOf(script::parseCnv(ss.str()));
    }
    return out;
}

static std::string gameDir(const char* folder) { return std::string(BLOOMOO_GAME_DIR) + "/../" + folder; }

TEST_CASE("the touch screen's keys: the hidden ones go, the rest stay") {
    engine::KeyUse k;
    k.arrows = true;
    k.digits = "864";
    k.letters = "SXZJMNP";
    CHECK(shown(after(engine::gameRiu, "S67_WYSCIGI", k)) == "stick");
    CHECK(shown(after(engine::gameRiu, "s67_Wyscigi", k)) == "stick");
    // another scene keeps them, less P
    CHECK(shown(after(engine::gameRiu, "S1_0_INTRO1", k)) == "stick 8 6 4 S X Z J M N");
    engine::KeyUse o;
    o.arrows = true;
    // Hills.cnv:641 KEYBOARD:ONCHAR^o, as typed
    o.letters = "o";
    CHECK(shown(after(engine::gameRic, "HILLS", o)) == "stick");
    engine::KeyUse dfr;
    dfr.space = true;
    dfr.letters = "DFR";
    CHECK(shown(after(engine::gameRikn, "KONST_ECZKA", dfr)) == "space");
    engine::KeyUse p;
    p.arrows = true;
    p.digits = "3";
    p.letters = "P";
    // P everywhere; rikwa's labirynty keeps its 3 (it is used)
    for (const engine::GameProfile* g : {&engine::gameRikn, &engine::gameRikwa, &engine::gameRiwc, &engine::gameRic,
                                         &engine::gameRiu, &engine::gameRisp})
        CHECK(shown(after(*g, "LABIRYNTY", p)) == "stick 3");
}

// dorozka's space only in the cheat difficulty (dorozka.cnv:451 {@IF("SGAMEDIFFICULTY","_",""CHEAT"",...)}), its
// button too (GameProfile::touchKeysIf, read as app_main.cpp does at the scene's start)
static std::string withDifficulty(const engine::GameProfile& g, const std::string& scene, engine::KeyUse k, const char* difficulty) {
    const std::string keys = engine::touchKeysIfShown(g.touchKeysIf, scene, [&](const char* name, std::string& text) {
        if (!difficulty || std::string(name) != "SGAMEDIFFICULTY") return false;
        text = difficulty;
        return true;
    });
    k.show(keys.c_str());
    return shown(after(g, scene, k));
}

TEST_CASE("the touch screen's keys: dorozka's space in the cheat difficulty only") {
    // what dorozka.cnv names: the arrows; its space handler is the cheat one, not counted (keyuse.cpp cheatOnly)
    engine::KeyUse k;
    k.arrows = true;
    CHECK(withDifficulty(engine::gameRikn, "DOROZKA", k, "CHEAT") == "stick space");
    CHECK(withDifficulty(engine::gameRikn, "Dorozka", k, "CHEAT") == "stick space");
    for (const char* d : {"NORMAL", "EASY", "cheat", ""}) CHECK_MESSAGE(withDifficulty(engine::gameRikn, "DOROZKA", k, d) == "stick", d);
    CHECK(withDifficulty(engine::gameRikn, "DOROZKA", k, nullptr) == "stick");
    // another scene, or another game, gets nothing of it
    CHECK(withDifficulty(engine::gameRikn, "TUNEL", k, "CHEAT") == "stick");
    CHECK(withDifficulty(engine::gameRikwa, "DOROZKA", k, "CHEAT") == "stick");
    // and the game's own file, when it is there
    const auto all = scenes(BLOOMOO_GAME_DIR);
    if (all.count("DOROZKA")) {
        CHECK(withDifficulty(engine::gameRikn, "DOROZKA", all.at("DOROZKA"), "CHEAT") == "stick space");
        CHECK(withDifficulty(engine::gameRikn, "DOROZKA", all.at("DOROZKA"), "NORMAL") == "stick");
        CHECK(withDifficulty(engine::gameRikn, "DOROZKA", all.at("DOROZKA"), "EASY") == "stick");
    }
}

TEST_CASE("the games' scenes: the buttons the touch screen shows") {
    struct G {
        const char* name;
        const engine::GameProfile& g;
        std::string dir;
    };
    const G games[] = {{"rikn", engine::gameRikn, BLOOMOO_GAME_DIR},     {"rikwa", engine::gameRikwa, gameDir("RiKwA-Patched")},
                       {"riwc", engine::gameRiwc, gameDir("RiWC-Patched")}, {"ric", engine::gameRic, gameDir("RiC-Patched")},
                       {"riu", engine::gameRiu, gameDir("RiU-piklib71")},   {"risp", engine::gameRisp, gameDir("RiSP-piklib61")}};
    const bool list = std::getenv("BLOOMOO_KEYLIST") != nullptr;
    for (auto& g : games) {
        auto all = scenes(g.dir);
        for (auto& [scene, k] : all) {
            std::string b = shown(k), a = shown(after(g.g, scene, k));
            // every scene that names a key: the names, then what the page shows, before -> after
            if (list && (k.wanted() || !k.letters.empty() || !a.empty())) {
                std::string line = std::string(g.name) + " " + scene + " [names: " + (k.arrows ? "arrows " : "") +
                                   (k.space ? "space " : "") + k.digits + (k.digits.empty() ? "" : " ") + k.letters +
                                   "] shows: " + (b.empty() ? std::string("none") : b);
                if (a != b) line += " -> " + (a.empty() ? std::string("none") : a);
                MESSAGE(line);
            }
            // no button for P anywhere (" P" or "p" as a key; "space" has a p of its own)
            CHECK(after(g.g, scene, k).letters.find_first_of("Pp") == std::string::npos);
        }
        // every live scene
        // that reads a key has exactly its buttons, every other live scene none.
        // a file not in the table that would show something is one no scene loads (the census' leftovers)
        static const std::map<std::string, std::map<std::string, std::string>> want = {
            {"rikn", {{"BDUSA", "stick space"}, {"DOROZKA", "stick"}, {"DZUNGLA", "stick"}, {"EIFELTOWER", "stick space"},
                      {"LOTBALONEM", "stick space"}, {"ONORIENTEXPRESS", "stick"}, {"SLON", "space"}, {"TARGOWISKO", "stick"},
                      {"TUNEL", "stick"}, {"WEGORZE", "stick space"}, {"WYKOPALISKA", "stick space"}}},
            {"rikwa", {{"BDASH", "stick space"}, {"LABIRYNTY", "stick 1 2 3"}, {"MIOTLY", "stick space"}, {"PIRACI", "stick space"},
                       {"RTYPE", "stick X Z"}}},
            {"riwc", {{"LABIRYNTY", "stick 1 2"}, {"LAS", "stick space"}, {"NUREK", "stick space"}, {"PIESZO", "stick"},
                      {"SAMOCHODZIK", "stick"}, {"SAMOLOCIK", "stick"}, {"SCIGACZ", "stick space"}, {"TUNEL", "stick"},
                      {"TURNIEJ", "stick space"}}},
            {"ric", {{"DRAGON", "space"}, {"FRED", "stick"}, {"LABIRYNT", "stick 1 2 3 4 5 6 7 8 9"}, {"MIOTLY", "stick"}}},
            {"riu", {{"S33_METEORY", "stick"}, {"S44_511_PODKOP", "stick space"}, {"S53_0_PLAT1", "stick"}, {"S55_0_PLAT2", "stick"},
                     {"S57_0_PLAT3", "stick"}, {"S59_0_PLAT4", "stick"}, {"S62_PAKMAN", "stick 1 2"}, {"S67_WYSCIGI", "stick"},
                     {"S71_DROGA", "stick"}, {"S85_SLONCE", "stick space"}, {"S86_JAJO", "stick space"}}},
            {"risp", {}}};
        // files no scene loads (the census' leftovers) and riwc's Wynurzenie.cnv, which NUREK loads (its keys are NUREK's)
        static const std::map<std::string, std::string> notScenes = {
            {"riwc", " BAK HERB_OLD LABIRYNTYCOPY LABIRYNTYOLD LABIRYNTYOLDER LABIRYNTYOOO LASOLD SCIGACZOLD TUNELOLD TUNELSTARY "
                     "TURNIEJOLD TURNIEJSTARY WYNURZENIE "},
            {"ric", " MAGIC2 TEST WYBOR "}};
        if (!all.empty()) {
            const auto& w = want.at(g.name);
            for (auto& [scene, buttons] : w) {
                REQUIRE_MESSAGE(all.count(scene), g.name << " " << scene);
                CHECK_MESSAGE(shown(after(g.g, scene, all[scene])) == buttons, g.name << " " << scene);
            }
            const std::string skip = notScenes.count(g.name) ? notScenes.at(g.name) : "";
            for (auto& [scene, k] : all)
                if (!w.count(scene) && skip.find(" " + scene + " ") == std::string::npos)
                    CHECK_MESSAGE(shown(after(g.g, scene, k)).empty(), g.name << " " << scene << " shows " << shown(after(g.g, scene, k)));
        }
        // some scenes by name, when the folder is there
        if (all.count("S67_WYSCIGI")) {
            auto w = after(g.g, "S67_WYSCIGI", all["S67_WYSCIGI"]);
            CHECK(w.letters.find_first_of("SXZJMNsxzjmn") == std::string::npos);
            CHECK(w.digits.find_first_of("864") == std::string::npos);
        }
        if (std::string(g.name) == "ric" && all.count("HILLS")) CHECK(after(g.g, "HILLS", all["HILLS"]).letters.find_first_of("Oo") == std::string::npos);
        if (all.count("KONST_ECZKA")) {
            CHECK(after(g.g, "KONST_ECZKA", all["KONST_ECZKA"]).letters.find_first_of("DFRdfr") == std::string::npos);
        }
        if (std::string(g.name) == "rikwa" && all.count("LABIRYNTY")) CHECK(shown(after(g.g, "LABIRYNTY", all["LABIRYNTY"])).find('3') != std::string::npos);
    }
}

// ("there are 1-9 buttons while only 1-2 are used in this labirynt"): the digit keys whose handler does
// nothing with the scene as it is now (GameProfile::touchDigitsIdle, read each frame): ric's LABIRYNT picks player
// n - 1 only below ARRAYPLAYERS^GETSIZE() (Labirynt.cnv:1272), riwc's LABIRYNTY the second only while VARLEVEL < 4
// (LABIRYNTY.cnv:1151), rikwa's LABIRYNTY's 3 only while IPC is 3 (Labirynty.cnv:999)
namespace {
struct DigitScene {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container scene;
    script::Ctx ctx;
    DigitScene(const char* name, std::vector<std::string> lines) : scene(nullptr, name, objects::TScene) {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
        eng.initObjects(eng.createObjects(&scene, f));
    }
    void run(const std::string& s) { script::runText(s, ctx); }
    std::string digits(const engine::GameProfile& g, std::string have = "123456789") {
        engine::KeyUse k;
        k.digits = have;
        if (g.touchDigitsIdle) k.hide(g.touchDigitsIdle(scene));
        return k.digits;
    }
};
}

TEST_CASE("the touch screen's keys: a labyrinth's player keys past its players") {
    {
        DigitScene d("LABIRYNT", {"OBJECT=ARRAYPLAYERS", "ARRAYPLAYERS:TYPE=ARRAY"});
        CHECK(d.digits(engine::gameRic) == "");
        d.run("ARRAYPLAYERS^ADD(\"ANNPLAYER0\")");
        d.run("ARRAYPLAYERS^ADD(\"ANNPLAYER1\")");
        CHECK(d.digits(engine::gameRic) == "12");
        d.run("ARRAYPLAYERS^ADD(\"ANNPLAYER2\")");
        CHECK(d.digits(engine::gameRic) == "123");
        // another game's profile, or another scene, leaves them
        CHECK(d.digits(engine::gameRikn) == "123456789");
    }
    {
        DigitScene d("MAGIC", {"OBJECT=ARRAYPLAYERS", "ARRAYPLAYERS:TYPE=ARRAY"});
        CHECK(d.digits(engine::gameRic) == "123456789");
    }
    {
        DigitScene d("LABIRYNTY", {"OBJECT=VARLEVEL", "VARLEVEL:TYPE=INTEGER", "VARLEVEL:VALUE=3"});
        CHECK(d.digits(engine::gameRiwc, "12") == "12");
        d.run("VARLEVEL^SET(4)");
        CHECK(d.digits(engine::gameRiwc, "12") == "1");
    }
    {
        DigitScene d("LABIRYNTY", {"OBJECT=IPC", "IPC:TYPE=INTEGER"});
        CHECK(d.digits(engine::gameRikwa, "123") == "12");
        d.run("IPC^SET(3)");
        CHECK(d.digits(engine::gameRikwa, "123") == "123");
    }
}
