// a zip dropped on the window (dropzip.h): what it is by its content alone, the decision in the launcher and over a
// game, the pane's rows, the game box's pane and what its "load" does; and "load all data" taking a game's own zip,
// that game's saves only
#include "doctest.h"

#include "engine/state/container.h"
#include "platform/datamenu.h"
#include "platform/dropzip.h"
#include "platform/filedialog.h"
#include "platform/gamebox.h"
#include "platform/pointerback.h"
#include "platform/settings.h"
#include "platform/tilemenu.h"
#include "saveroot.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <unistd.h>

using namespace bloomoo;
using namespace bloomoo::platform;
namespace sz = bloomoo::platform::savezip;
namespace dz = bloomoo::platform::dropzip;
namespace fs = std::filesystem;

namespace {

std::string tmpDir(const char* name) {
    fs::path p = fs::temp_directory_path() / ("bloomoo-dropzip-" + std::string(name) + "-" + std::to_string(::getpid()));
    fs::remove_all(p);
    fs::create_directories(p);
    return p.string();
}
void put(const std::string& path, const std::string& data) {
    fs::create_directories(fs::path(path).parent_path());
    std::ofstream(path, std::ios::binary) << data;
}
std::string get(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), {});
}
std::string stateZip(const std::string& game, const std::string& release, int64_t at = 1762950000) {
    engine::state::File f;
    f.meta.game = game;
    f.meta.release = release;
    f.meta.savedAt = at;
    f.meta.scene = "S01_START";
    return engine::state::packZip(f);
}
std::string imageZip() { return sz::writeZip({{"state.json", "{\"game\":\"rikn\"}", 0, false}, {"memory.bin", "x", 0, false}}); }
std::string allZip() {
    return sz::packData({{"rikn", {{"a.dta", "1", 0}}}, {"rikwa", {{"b.dta", "2", 0}, {"c.dta", "3", 0}}}}, "aliasing=2\n", "played.rikn=7\n", 0);
}
dz::Where launcher() {
    dz::Where w;
    w.release = "packed";
    w.built = {"rikn", "rikwa"};
    return w;
}
dz::Where inGame(const std::string& g, const std::string& release = "packed") {
    dz::Where w = launcher();
    w.inGame = true;
    w.game = g;
    w.release = release;
    return w;
}
std::string line(const dz::Ask& a, const std::string& label) {
    for (auto& [l, v] : a.lines)
        if (l == label) return v;
    return "<none>";
}

LauncherLook look() {
    LauncherLook l;
    std::ifstream in(std::filesystem::path(BLOOMOO_SOURCE_DIR) / "third_party/launcher-font/lato16.fnt", std::ios::binary);
    std::string d((std::istreambuf_iterator<char>(in)), {});
    l.font = formats::loadFnt(d);
    for (auto& h : l.hand) {
        h.w = h.h = 4;
        h.px.assign(16, 0xffff);
    }
    return l;
}

}

TEST_CASE("dropzip: a zip's kind by its content, never its name") {
    const std::vector<std::string> known{"rikn", "rikwa"};
    CHECK(dz::looksLikeZip(sz::writeZip({})));
    CHECK(dz::looksLikeZip(allZip()));
    CHECK_FALSE(dz::looksLikeZip(std::string("CD001\0\0\0", 8)));
    CHECK_FALSE(dz::looksLikeZip("PK"));

    dz::Found f = dz::classify(sz::packGame({{"common/save/slot1.dta", "x", 0}}, "rikwa", 0), known);
    CHECK(f.kind == dz::Kind::GameSaves);
    CHECK(f.game == "rikwa");
    CHECK(f.files.size() == 1);

    f = dz::classify(allZip(), known);
    CHECK(f.kind == dz::Kind::AllData);
    CHECK(f.why.empty());
    CHECK(f.data.games.size() == 2);
    CHECK(f.data.hasSettings);

    f = dz::classify(stateZip("rikwa", "packed"), known);
    CHECK(f.kind == dz::Kind::State);
    CHECK(f.game == "rikwa");
    CHECK(f.scene == "S01_START");
    CHECK(f.release == "packed");
    CHECK_FALSE(f.zip.empty());

    f = dz::classify(imageZip(), known);
    CHECK(f.kind == dz::Kind::OldImage);
    CHECK(f.why == "this state is from an older build and cannot be loaded");

    // no mark: no save of ours (an older rikn zip loads by the game's own "load save" only)
    for (const std::string& z : {sz::writeZip({{"a.dta", "x", 0, false}}), sz::writeZip({}), std::string("not a zip at all"), std::string()}) {
        f = dz::classify(z, known);
        CHECK(f.kind == dz::Kind::NotOurs);
        CHECK(f.why == "not a bloomoo save or state zip");
    }
    // an all data zip that does not read: its own words
    std::string bad = sz::writeZip({{"bloomoo-data.json", "{", 0, false}});
    f = dz::classify(bad, known);
    CHECK(f.kind == dz::Kind::AllData);
    CHECK(f.why.find("its manifest is no json") != std::string::npos);
}

// an old rikn zip as the web's first save box wrote it (b17d0c14: the save folder zipped whole, no mark): rikn's own
// files, made up here (no file of the game's)
std::string oldRikn(const std::string& top = "") {
    return sz::writeZip({{top + "nemo.ini", "[MAIN]\r\n", 0, false}, {top + "common/save/global_info.dta", "g", 0, false},
                         {top + "common/save/slot1FREE.dta", "s", 0, false}});
}

TEST_CASE("dropzip: an old rikn zip with no mark, by rikn's own files") {
    const std::vector<std::string> known{"rikn", "rikwa"};
    std::vector<sz::Entry> e;
    std::string why;
    for (const std::string& z : {oldRikn(), oldRikn("rikn-save-20261029-1200/"),
                                 sz::writeZip({{"common/save/slot2.dta", "x", 0, false}}), sz::writeZip({{"NEMO.INI", "x", 0, false}}),
                                 sz::writeZip({{"common/save/global_info.dta", "x", 0, false}, {"dane/mapa1.arr", "y", 0, false}})}) {
        REQUIRE(sz::readZip(z, e, why));
        CHECK(sz::isOldRiknZip(e));
        CHECK(sz::isGameZip(e));
        CHECK(sz::markedGame(e) == "rikn");
        dz::Found f = dz::classify(z, known);
        CHECK(f.kind == dz::Kind::GameSaves);
        CHECK(f.game == "rikn");
        CHECK(f.oldRikn);
    }
    // not rikn's: no file of rikn's, another game's own file with them, a mark, a state
    for (const std::string& z : {sz::writeZip({{"a.dta", "x", 0, false}}), sz::writeZip({{"common/save/other.dta", "x", 0, false}}),
                                 sz::writeZip({{"common/save/slot0.dta", "x", 0, false}, {"rex5.ini", "x", 0, false}}),
                                 sz::writeZip({{"common/save/slot0.dta", "x", 0, false}, {"common/save_bd/bd_clev0.fld", "x", 0, false}}),
                                 sz::writeZip({{"common/save/slot.dta", "x", 0, false}}),
                                 sz::writeZip({{"state.json", "{}", 0, false}, {"memory.bin", "x", 0, false}, {"nemo.ini", "x", 0, false}})}) {
        REQUIRE(sz::readZip(z, e, why));
        CHECK_FALSE(sz::isOldRiknZip(e));
    }
    CHECK(dz::classify(sz::writeZip({{"common/save/slot0.dta", "x", 0, false}, {"rex5.ini", "x", 0, false}}), known).kind == dz::Kind::NotOurs);
    // a marked zip is its mark's, whatever its files
    REQUIRE(sz::readZip(sz::packGame({{"nemo.ini", "x", 0}}, "rikwa", 0), e, why));
    CHECK_FALSE(sz::isOldRiknZip(e));
    CHECK(sz::markedGame(e) == "rikwa");

    // the pane: "RiKN saves", RiKN's saves only; over another game the refusal
    dz::Ask a = dz::decide(dz::classify(oldRikn(), known), launcher());
    CHECK(a.act == dz::Act::ReplaceGame);
    CHECK(a.game == "rikn");
    CHECK(a.title == "replace RiKN's saves?");
    CHECK(line(a, "kind") == "RiKN saves");
    CHECK(line(a, "files") == "3 saves");
    CHECK(line(a, "replaces") == "replace RiKN's saves only");
    CHECK(dz::decide(dz::classify(oldRikn(), known), inGame("rikn")).act == dz::Act::ReplaceGame);
    a = dz::decide(dz::classify(oldRikn(), known), inGame("rikwa"));
    CHECK(a.act == dz::Act::None);
    CHECK(a.note == "that is a save of another game.");
    // load all data takes it as rikn's
    sz::Data d;
    REQUIRE(sz::readData(oldRikn(), "x.zip", known, d, why));
    CHECK(d.only == "rikn");
    CHECK(d.oldRikn);
    CHECK(d.games.at("rikn").size() == 3);
    CHECK_FALSE(d.hasSettings);
}

TEST_CASE("dropzip: the decision in the launcher") {
    const std::vector<std::string> known{"rikn", "rikwa"};
    dz::Ask a = dz::decide(dz::classify(stateZip("rikwa", "packed"), known), launcher());
    CHECK(a.act == dz::Act::StartState);
    CHECK(a.game == "rikwa");
    CHECK(a.yes == "load");
    CHECK(a.note.empty());
    CHECK(line(a, "kind") == "save state");
    CHECK(line(a, "game") == "rikwa");
    CHECK(line(a, "release") == "packed game");
    CHECK(line(a, "saved") == dz::dateOf(1762950000));
    CHECK(line(a, "scene") == "S01_START");
    CHECK(line(a, "replaces") == "starts rikwa from it");
    // a state of before (no release) loads anywhere
    CHECK(dz::decide(dz::classify(stateZip("rikwa", ""), known), launcher()).act == dz::Act::StartState);
    // another release, a game this build does not have: the refusal, no load
    a = dz::decide(dz::classify(stateZip("rikwa", "disc-45f53c61-3d4ab6e9b1528f6a"), known), launcher());
    CHECK(a.act == dz::Act::None);
    CHECK(a.yes.empty());
    CHECK(a.note == "this state is from another disc or data release and cannot be loaded");
    CHECK(line(a, "release") == "disc 2007-03-12 3d4a");
    a = dz::decide(dz::classify(stateZip("riu", "packed"), known), launcher());
    CHECK(a.act == dz::Act::None);
    CHECK(a.note == "this build has no game riu");

    // a game's saves: any game of the build, that game's saves only
    a = dz::decide(dz::classify(sz::packGame({{"a.dta", "x", 0}, {"b.dta", "y", 0}}, "rikwa", 0), known), launcher());
    CHECK(a.act == dz::Act::ReplaceGame);
    CHECK(a.game == "rikwa");
    CHECK(a.yes == "import");
    CHECK(a.title == "replace rikwa's saves?");
    CHECK(line(a, "kind") == "game saves");
    CHECK(line(a, "files") == "2 saves");
    CHECK(line(a, "replaces") == "replace rikwa's saves only");
    a = dz::decide(dz::classify(sz::packGame({{"a.dta", "x", 0}}, "riu", 0), known), launcher());
    CHECK(a.act == dz::Act::None);
    CHECK(a.note == "that is a save of a game this build does not have.");

    a = dz::decide(dz::classify(allZip(), known), launcher());
    CHECK(a.act == dz::Act::LoadAll);
    CHECK(a.title == "load all data?");
    // each game's saves, no states said for a zip with none; no discs line
    CHECK(line(a, "rikn") == "1 save");
    CHECK(line(a, "rikwa") == "2 saves");
    // the per-game rows in the launcher's order, not by name
    {
        const std::vector<std::string> all{"rikn", "rikwa", "riwc", "ric", "riu", "risp"};
        dz::Ask b = dz::decide(dz::classify(sz::packData({{"rikn", {}}, {"rikwa", {}}, {"riwc", {}}, {"ric", {}}, {"riu", {}},
                                                          {"risp", {}}}, "", "", 0, {}, {}), all), launcher());
        std::vector<std::string> keys;
        for (auto& [l, v] : b.lines)
            if (std::find(all.begin(), all.end(), l) != all.end()) keys.push_back(l);
        CHECK(keys == std::vector<std::string>{"risp", "riu", "ric", "riwc", "rikn", "rikwa"});
        CHECK(b.lines.front().first == "kind");
        CHECK(dz::gameRank("zzz") == 6);
    }
    CHECK(line(a, "discs") == "<none>");
    CHECK(line(a, "saves") == "<none>");
    // with states: their number beside the saves, per game
    a = dz::decide(dz::classify(sz::packData({{"rikn", {{"a.dta", "1", 0}}}, {"rikwa", {}}}, "", "", 0, {},
                                             {{"rikn", {{"x.zip", "s", 0}, {"y.zip", "t", 0}}}, {"rikwa", {}}}), known), launcher());
    CHECK(line(a, "rikn") == "1 save, 2 states");
    CHECK(line(a, "rikwa") == "0 saves, 0 states");
    sz::GameStates three{true, {{"a.zip", "1", 0}, {"b.zip", "2", 0}, {"c.zip", "3", 0}}};
    a = dz::decide(dz::classify(sz::packGame({{"a.dta", "x", 0}}, "rikwa", 0, {}, &three), known), launcher());
    CHECK(line(a, "files") == "1 save, 3 states");

    a = dz::decide(dz::classify(imageZip(), known), launcher());
    CHECK(a.act == dz::Act::None);
    CHECK(a.note == "this state is from an older build and cannot be loaded");
    a = dz::decide(dz::classify("junk", known), launcher());
    CHECK(a.act == dz::Act::None);
    CHECK(a.note == "not a bloomoo save or state zip");
}

TEST_CASE("dropzip: the decision over a running game") {
    const std::vector<std::string> known{"rikn", "rikwa"};
    dz::Ask a = dz::decide(dz::classify(stateZip("rikwa", "packed"), known), inGame("rikwa"));
    CHECK(a.act == dz::Act::LoadState);
    CHECK(a.title == "load this state?");
    CHECK(line(a, "replaces") == "the running game");
    // another game, another release: the save box's refusals
    a = dz::decide(dz::classify(stateZip("rikn", "packed"), known), inGame("rikwa"));
    CHECK(a.act == dz::Act::None);
    CHECK(a.note == "this is a state of another game (rikn)");
    a = dz::decide(dz::classify(stateZip("rikwa", "packed"), known), inGame("rikwa", "disc-45f53c61-3d4ab6e9b1528f6a"));
    CHECK(a.act == dz::Act::None);
    CHECK(a.note == "this state is from another disc or data release and cannot be loaded");

    a = dz::decide(dz::classify(sz::packGame({{"a.dta", "x", 0}}, "rikwa", 0), known), inGame("rikwa"));
    CHECK(a.act == dz::Act::ReplaceGame);
    CHECK(line(a, "then") == "the game starts again");
    a = dz::decide(dz::classify(sz::packGame({{"a.dta", "x", 0}}, "rikn", 0), known), inGame("rikwa"));
    CHECK(a.act == dz::Act::None);
    CHECK(a.note == "that is a save of another game.");
    a = dz::decide(dz::classify(allZip(), known), inGame("rikwa"));
    CHECK(a.act == dz::Act::LoadAll);
    CHECK(line(a, "then") == "the game starts again");
}

TEST_CASE("dropzip: the pane's rows, the refusal cut into lines") {
    dz::Ask a = dz::decide(dz::classify(stateZip("rikwa", "packed"), {"rikwa"}), launcher());
    int yes = -2, said = 0, cancelled = 0;
    auto rows = dz::askRows(a, [&] { said++; }, [&] { cancelled++; }, &yes);
    REQUIRE(yes >= 0);
    CHECK(rows[(size_t)yes].label == "load");
    CHECK(rows[(size_t)yes].act);
    CHECK(rows.back().label == "cancel");
    for (size_t i = 0; i < (size_t)yes; i++) CHECK_FALSE(rows[i].act);
    rows[(size_t)yes].act();
    rows.back().act();
    CHECK(said == 1);
    CHECK(cancelled == 1);
    a = dz::decide(dz::classify(stateZip("rikwa", "disc-45f53c61-3d4ab6e9b1528f6a"), {"rikwa"}), launcher());
    rows = dz::askRows(a, nullptr, [] {}, &yes);
    CHECK(yes == -1);
    CHECK(rows.back().label == "close");
    std::string joined;
    for (auto& r : rows)
        if (r.color) joined += (joined.empty() ? "" : " ") + r.value();
    CHECK(joined == a.note);
    for (auto& l : dz::wrap(a.note, 46)) CHECK(l.size() <= 46);
}

TEST_CASE("dropzip: the game box's pane, cancel and import, a refusal") {
    GameBox::forgetKept();
    const Game* g = findGame("rikn");
    if (!g || !findGame("rikwa")) return;
    std::string root = tmpDir("box");
    put(root + "/save/common/save/slot1.dta", "old");
    GameBox b(*g, look(), 800, 600);
    REQUIRE(b.ready());
    b.setSaveDir(root + "/save/");
    dz::Where w = inGame("rikn");
    // cancel: nothing written, the game goes on
    b.dropped(sz::packGame({{"common/save/slot1.dta", "new", 0}}, "rikn", 0), w, 1000, 10, 10);
    REQUIRE(b.isOpen());
    REQUIRE(b.dropPane());
    CHECK(b.dropPane()->title() == "replace rikn's saves?");
    // the yes button hovered: enter loads; escape cancels
    b.key(SDLK_ESCAPE);
    CHECK_FALSE(b.isOpen());
    CHECK(get(root + "/save/common/save/slot1.dta") == "old");
    CHECK_FALSE(b.endGame());
    // import: written, the game is to start again with them
    b.dropped(sz::packGame({{"common/save/slot1.dta", "new", 0}}, "rikn", 0), w, 2000, 10, 10);
    b.tick(2000);
    b.key(SDLK_RETURN);
    CHECK(get(root + "/save/common/save/slot1.dta") == "new");
    // the pane after it: "saves replaced", what went in, no close row; the game ends as it goes,
    // by itself at kReplacedMs
    REQUIRE(b.dropPane());
    CHECK(b.dropPane()->title() == "saves replaced");
    REQUIRE(b.dropPane()->rows().size() == 1);
    CHECK(b.dropPane()->rows()[0].value() == "loaded 1 file");
    CHECK_FALSE(b.dropPane()->rows()[0].act);
    CHECK_FALSE(b.endGame());
    b.tick(2000 + dz::kReplacedMs - 1);
    CHECK_FALSE(b.endGame());
    b.tick(2000 + dz::kReplacedMs);
    CHECK_FALSE(b.isOpen());
    CHECK(b.endGame());
    CHECK(b.takeEndGame());
    CHECK_FALSE(b.takeEndGame());
    REQUIRE(b.replaced().size() == 1);
    CHECK(b.replaced()[0].data == "new");
    b.close();

    // another game's saves, an old image state: only a close, nothing written
    GameBox c(*g, look(), 800, 600);
    c.setSaveDir(root + "/save/");
    c.dropped(sz::packGame({{"common/save/slot1.dta", "other", 0}}, "rikwa", 0), w, 3000, 10, 10);
    REQUIRE(c.dropPane());
    CHECK(c.dropPane()->rows().back().label == "close");
    c.key(SDLK_RETURN);
    CHECK_FALSE(c.isOpen());
    CHECK(get(root + "/save/common/save/slot1.dta") == "new");
    CHECK_FALSE(c.endGame());
    // a state of this game: "load" hands it to the game, which checks it
    c.dropped(stateZip("rikn", "packed"), w, 4000, 10, 10);
    CHECK(c.dropPane()->title() == "load this state?");
    std::string zip;
    CHECK_FALSE(c.takeState(zip));
    c.key(SDLK_RETURN);
    CHECK(c.takeState(zip));
    CHECK(zip == stateZip("rikn", "packed"));
    CHECK_FALSE(c.takeState(zip));
    c.refuse("load this state?", "the game data changed: x");
    CHECK(c.dropPane()->rows()[0].value() == "the game data changed: x");
    fs::remove_all(root);
}

// "load all data" takes a game's own zip: "replace <game>'s saves only" at the first press, and the
// second replaces that game's saves alone: the other games', the discs', the settings and the play records stay
TEST_CASE("dropzip: load all data with a game's own zip replaces that game's saves only") {
    const Game* rikn = findGame("rikn");
    const Game* rikwa = findGame("rikwa");
    if (!rikn || !rikwa || !rikn->built || !rikwa->built) return;
    std::string root = tmpDir("only");
    setDesktopSaveRoot(root);
    const char* was = std::getenv("BLOOMOO_SETTINGS");
    std::string keepEnv = was ? was : "";
    setenv("BLOOMOO_SETTINGS", (root + "/settings.ini").c_str(), 1);
    Settings keep = settings();
    settings() = Settings{};
    settings().aliasing = 1, settings().aliasingSet = true;
    settings().play["rikn"] = {100, 1762950000};
    saveSettings();
    const std::string tag = "45f53c61-3d4ab6e9b1528f6a";
    put(desktopSaveDir(*rikn) + "common/save/slot1.dta", "rikn");
    put(desktopSaveDir(*rikwa) + "profile.ini", "old");
    put(desktopSaveDir(*rikwa) + "gone.dta", "x");
    put(discSaveDirOf(*rikwa, tag) + "common/save/slot0.dta", "disc");
    const std::string settingsBefore = get(root + "/settings.ini");
    put(root + "/rikwa.zip", sz::packGame({{"profile.ini", "new", 0}}, "rikwa", 0));
    std::string answer = root + "/rikwa.zip";
    setDialogHook([&](bool, const std::string&) { return answer; });
    {
        DataMenu dm(builtGames());
        int loaded = 0;
        dm.onSettingsLoaded = [&] { loaded++; };
        dm.opened();
        dm.tick(1000);
        auto rows = dm.rows();
        rows[1].act();
        dm.tick(1010);
        CHECK(dm.loadPending());
        CHECK(rows[1].value() == "replace rikwa's saves only");
        CHECK(get(desktopSaveDir(*rikwa) + "profile.ini") == "old");
        rows[1].act();
        dm.tick(1020);
        CHECK(rows[1].value() == "loaded 1 file");
        CHECK(loaded == 0);
        CHECK(get(desktopSaveDir(*rikwa) + "profile.ini") == "new");
        CHECK_FALSE(fs::exists(desktopSaveDir(*rikwa) + "gone.dta"));
        CHECK(get(desktopSaveDir(*rikn) + "common/save/slot1.dta") == "rikn");
        CHECK(get(discSaveDirOf(*rikwa, tag) + "common/save/slot0.dta") == "disc");
        CHECK(get(root + "/settings.ini") == settingsBefore);
        CHECK(settings().aliasing == 1);
        CHECK(settings().play["rikn"] == Settings::Play{100, 1762950000});
        // an old rikn zip with no mark: rikn's saves only
        put(root + "/old.zip", oldRikn());
        answer = root + "/old.zip";
        dm.tick(5000);
        rows[1].act();
        dm.tick(5010);
        CHECK(rows[1].value() == "replace RiKN's saves only");
        rows[1].act();
        dm.tick(5020);
        CHECK(rows[1].value() == "loaded 3 files");
        CHECK(get(desktopSaveDir(*rikn) + "common/save/slot1FREE.dta") == "s");
        CHECK_FALSE(fs::exists(desktopSaveDir(*rikn) + "common/save/slot1.dta"));
        CHECK(get(desktopSaveDir(*rikwa) + "profile.ini") == "new");
        CHECK(get(discSaveDirOf(*rikwa, tag) + "common/save/slot0.dta") == "disc");
        CHECK(get(root + "/settings.ini") == settingsBefore);
        dm.closed();
    }
    setDialogHook(nullptr);
    setDesktopSaveRoot(bloomoo::tests::testSaveRoot());
    settings() = keep;
    if (was) setenv("BLOOMOO_SETTINGS", keepEnv.c_str(), 1);
    else unsetenv("BLOOMOO_SETTINGS");
    fs::remove_all(root);
}

// a zip of a game's data (dropzip.h isGameData): the names of tests/data/gamezip_names.tsv, which web/disc.js's
// isGameData is checked against too (tests/web/disc_test.js)
TEST_CASE("dropzip: a game's data by its names, the marks of ours first") {
    std::ifstream in(std::filesystem::path(BLOOMOO_SOURCE_DIR) / "tests/data/gamezip_names.tsv");
    REQUIRE(in);
    int cases = 0;
    for (std::string l; std::getline(in, l);) {
        if (l.empty() || l[0] == '#') continue;
        const size_t tab = l.find('\t');
        REQUIRE(tab != std::string::npos);
        std::vector<std::string> names;
        for (size_t i = tab + 1;;) {
            const size_t j = l.find('|', i);
            names.push_back(l.substr(i, j == std::string::npos ? std::string::npos : j - i));
            if (j == std::string::npos) break;
            i = j + 1;
        }
        CAPTURE(l);
        CHECK(dz::isGameData(names) == (l.substr(0, tab) == "game"));
        cases++;
    }
    CHECK(cases >= 20);
}

TEST_CASE("dropzip: a game's data zip, in the launcher and over a game; the saves and states keep their kinds") {
    const std::vector<std::string> known{"rikn", "rikwa"};
    const std::string game = sz::writeZip({{"RiKN/dane/Application.def", "MAIN:TYPE=SCENE\r\n", 0, false},
                                           {"RiKN/bloomoodll.dll", "MZ", 0, false},
                                           {"RiKN/dane/Main/x.ann", "NVP", 0, false}});
    dz::Found f = dz::classify(game, known);
    CHECK(f.kind == dz::Kind::GameData);
    dz::Ask a = dz::decide(f, launcher());
    CHECK(a.act == dz::Act::OpenDisc);
    CHECK(a.title == "game data");
    a = dz::decide(f, inGame("rikwa"));
    CHECK(a.act == dz::Act::None);
    CHECK(a.yes.empty());
    CHECK(a.note == "a game's data opens in the launcher: leave the game, then drop the zip there.");
    // the same names in a saves zip, a state and all data: theirs, never a game's data
    CHECK(dz::classify(sz::packGame({{"dane/application.def", "x", 0}, {"x.ann", "y", 0}}, "rikwa", 0), known).kind == dz::Kind::GameSaves);
    CHECK(dz::classify(stateZip("rikwa", "packed"), known).kind == dz::Kind::State);
    CHECK(dz::classify(allZip(), known).kind == dz::Kind::AllData);
    CHECK(dz::classify(imageZip(), known).kind == dz::Kind::OldImage);

    // a file dropped: its names read in place
    const std::string d = tmpDir("gamedata");
    put(d + "/game.zip", game);
    put(d + "/saves.zip", sz::packGame({{"common/save/a.dta", "x", 0}}, "rikwa", 0));
    put(d + "/state.zip", stateZip("rikwa", "packed"));
    put(d + "/all.zip", allZip());
    put(d + "/plain.zip", sz::writeZip({{"readme.txt", "x", 0, false}}));
    put(d + "/disc.iso", std::string(40 * 2048, 'x'));
    CHECK(dz::isGameDataFile(d + "/game.zip"));
    for (const char* n : {"saves.zip", "state.zip", "all.zip", "plain.zip", "disc.iso", "none.zip"}) {
        CAPTURE(n);
        CHECK_FALSE(dz::isGameDataFile(d + "/" + n));
    }
    fs::remove_all(d);
}

// a button's picked file shows the drop's own pane: the same rows, words and buttons, the same
// refusals; a game's "load save" takes that game's saves (and its part of all data) only, "load all data" no state
TEST_CASE("dropzip: a button's file, the drop's pane") {
    const std::vector<std::string> known{"rikn", "rikwa"};
    auto rowsOf = [](const dz::Ask& a) {
        std::string t = a.title + "|" + a.yes + "|" + a.note;
        for (auto& [l, v] : a.lines) t += "|" + l + "=" + v;
        return t;
    };
    sz::GameStates two{true, {{"a.zip", "1", 0}, {"b.zip", "2", 0}}};
    const std::string own = sz::packGame({{"a.dta", "x", 0}}, "rikwa", 0, {}, &two);
    dz::Where game = launcher();
    game.mode = dz::Where::GameLoad;
    game.forGame = "rikwa";
    dz::Where data = launcher();
    data.mode = dz::Where::DataLoad;
    // the same pane for a game's own zip, by the drop, its "load save" and "load all data"
    const dz::Ask byDrop = dz::decide(dz::classify(own, known), launcher());
    CHECK(rowsOf(dz::decide(dz::forButton(dz::classify(own, known), game), game)) == rowsOf(byDrop));
    CHECK(rowsOf(dz::decide(dz::forButton(dz::classify(own, known), data), data)) == rowsOf(byDrop));
    CHECK(line(byDrop, "files") == "1 save, 2 states");
    // all data: the drop's pane by "load all data"; a game's "load save" takes its part, the game's pane
    const std::string all = sz::packData({{"rikn", {{"r.dta", "1", 0}}}, {"rikwa", {{"w.dta", "2", 0}}}}, "", "", 0, {},
                                         {{"rikwa", {{"s.zip", "s", 0}}}});
    CHECK(rowsOf(dz::decide(dz::forButton(dz::classify(all, known), data), data)) == rowsOf(dz::decide(dz::classify(all, known), launcher())));
    dz::Found part = dz::forButton(dz::classify(all, known), game);
    CHECK(part.kind == dz::Kind::GameSaves);
    REQUIRE(part.files.size() == 1);
    CHECK(part.files[0].path == "w.dta");
    CHECK(part.states.has);
    dz::Ask pa = dz::decide(part, game);
    CHECK(pa.act == dz::Act::ReplaceGame);
    CHECK(line(pa, "files") == "1 save, 1 state");
    dz::Where riwcGame = game;
    riwcGame.forGame = "riwc";
    CHECK(dz::decide(dz::forButton(dz::classify(all, known), riwcGame), riwcGame).note == "that zip has no saves of this game.");
    // the refusals in the buttons' own words
    game.forGame = "rikn";
    CHECK(dz::decide(dz::forButton(dz::classify(own, known), game), game).note == "that is a save of another game.");
    CHECK(dz::decide(dz::classify(stateZip("rikn", "packed"), known), game).note == "that is a state: hold \"Load state\" to load it.");
    CHECK(dz::decide(dz::classify(stateZip("rikn", "packed"), known), data).note == "that is not an all-data save: its manifest is missing.");
    CHECK(dz::decide(dz::classify("junk", known), data).note == "that is not an all-data save: its manifest is missing.");
    // the replaced pane's words
    CHECK(std::string(dz::kReplacedTitle) == "saves replaced");
    CHECK(dz::loadedText(4, 3) == "loaded 4 files, 3 states");
    CHECK(dz::loadedText(1, -1) == "loaded 1 file");
    CHECK(dz::replacedRows([] { return std::string("x"); }).size() == 1);
}

// the game box's "load save" (desktop): its picked file in the drop's own pane, the replaced pane after it closed by a
// key or a click as by its time
TEST_CASE("dropzip: the game box's load save, the drop's pane and the replaced one") {
    const Game* g = findGame("rikwa");
    if (!g || !findGame("rikn")) return;
    std::string root = tmpDir("boxload");
    put(root + "/save/old.dta", "old");
    sz::GameStates one{true, {{"2025-01-01_00-00-00.zip", "s", 0}}};
    put(root + "/in.zip", sz::packGame({{"new.dta", "new", 0}}, "rikwa", 0, {}, &one));
    std::string picked;
    setDialogHook([&](bool, const std::string&) { return picked; });
    for (int how = 0; how < 3; how++) {
        CAPTURE(how);
        put(root + "/save/old.dta", "old");
        GameBox b(*g, look(), 800, 600);
        b.setSaveDir(root + "/save/");
        b.tick(1000);
        b.open(1000, 10, 10);
        // the box's "load save" row: the dialog answers, the pane is the drop's
        picked = root + "/in.zip";
        const ModalRow* load = nullptr;
        for (auto& r : b.modal()->rows())
            if (r.label == "load save") load = &r;
        REQUIRE(load);
        load->act();
        b.tick(1010);
        REQUIRE(b.dropPane());
        CHECK(b.dropPane()->title() == "replace rikwa's saves?");
        std::string shown;
        for (auto& r : b.dropPane()->rows()) shown += r.label + "=" + (r.value ? r.value() : "") + ";";
        CHECK(shown == "kind=game saves;game=rikwa;files=1 save, 1 state;replaces=replace rikwa's saves only;then=the game starts again;import=import;cancel=cancel;");
        CHECK(get(root + "/save/old.dta") == "old");
        b.key(SDLK_RETURN);
        CHECK_FALSE(fs::exists(root + "/save/old.dta"));
        REQUIRE(b.dropPane());
        CHECK(b.dropPane()->title() == "saves replaced");
        CHECK(b.dropPane()->rows()[0].value() == "loaded 1 file, 1 state");
        CHECK(b.statesAfter().has);
        if (how == 0) b.key(SDLK_ESCAPE);
        else if (how == 1) b.pointer(2, 400, 300);
        else b.tick(1010 + dz::kReplacedMs);
        CHECK_FALSE(b.isOpen());
        CHECK(b.endGame());
    }
    setDialogHook(nullptr);
    fs::remove_all(root);
}

// the replaced pane gone by itself, by its x, by a key or a click: the real pointer goes in sdl's queue as one move for
// the game that starts again (pointerback.h)
TEST_CASE("dropzip: the replaced pane gone, one move at the pointer") {
    const Game* g = findGame("rikwa");
    if (!g || !findGame("rikn")) return;
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    REQUIRE(SDL_Init(SDL_INIT_VIDEO));
    std::string root = tmpDir("boxgone");
    sz::GameStates none;
    put(root + "/in.zip", sz::packGame({{"new.dta", "new", 0}}, "rikwa", 0, {}, &none));
    setDialogHook([&](bool, const std::string&) { return root + "/in.zip"; });
    const float px = 123, py = 456;
    setPointerQuery([&](float& x, float& y) { return x = px, y = py, true; });
    for (int how = 0; how < 4; how++) {
        CAPTURE(how);
        put(root + "/save/old.dta", "old");
        GameBox b(*g, look(), 800, 600);
        b.setSaveDir(root + "/save/");
        b.tick(1000);
        b.open(1000, 10, 10);
        const ModalRow* load = nullptr;
        for (auto& r : b.modal()->rows())
            if (r.label == "load save") load = &r;
        REQUIRE(load);
        load->act();
        b.tick(1010);
        b.key(SDLK_RETURN);
        REQUIRE(b.dropPane());
        REQUIRE(b.dropPane()->title() == "saves replaced");
        // what the dialog's answer pushed is the confirm pane's
        SDL_PumpEvents();
        SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
        const int before = lastPointerBack().count;
        if (how == 0) b.tick(1010 + dz::kReplacedMs);
        else if (how == 1) {
            // its x: pressed and let go on it
            const auto& x = b.dropPane()->layout().close;
            b.pointer(1, x.x + x.w / 2, x.y + x.h / 2);
            b.pointer(2, x.x + x.w / 2, x.y + x.h / 2);
        } else if (how == 2) b.key(SDLK_ESCAPE);
        else b.pointer(2, 400, 300);
        CHECK_FALSE(b.isOpen());
        CHECK(b.endGame());
        CHECK(lastPointerBack().count == before + 1);
        SDL_Event e;
        int moves = 0;
        while (SDL_PollEvent(&e))
            if (e.type == SDL_EVENT_MOUSE_MOTION) {
                moves++;
                CHECK(e.motion.x == px);
                CHECK(e.motion.y == py);
                CHECK(e.motion.xrel == 0);
            }
        CHECK(moves == 1);
    }
    setDialogHook(nullptr);
    setPointerQuery({});
    fs::remove_all(root);
    SDL_Quit();
    SDL_ResetHint(SDL_HINT_VIDEO_DRIVER);
}
