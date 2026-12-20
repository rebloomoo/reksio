// the save zips on the desktop (savezip.h): the web's zip byte for byte in its headers, its checks, the all data
// layout, a game's menu and the settings' data rows with the dialogs answered by a hook. SAVEZIP_CROSS=<dir>: the
// zips web/saves.js made there are read, and this side's written next to them (tests/web/savezip_cross_test.js)
#include "doctest.h"

#include "platform/datamenu.h"
#include "platform/filedialog.h"
#include "engine/state/container.h"
#include "platform/settings.h"
#include "platform/stateslots.h"
#include "platform/tilemenu.h"
#include "saveroot.h"

#include <cstdlib>
#include <unistd.h>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

using namespace bloomoo::platform;
namespace sz = bloomoo::platform::savezip;
namespace fs = std::filesystem;

namespace {

std::string tmpDir(const char* name) {
    fs::path p = fs::temp_directory_path() / ("bloomoo-savezip-" + std::string(name) + "-" + std::to_string(::getpid()));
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
uint32_t at32(const std::string& b, size_t o) { return (uint8_t)b[o] | (uint8_t)b[o + 1] << 8 | (uint8_t)b[o + 2] << 16 | (uint32_t)(uint8_t)b[o + 3] << 24; }
uint16_t at16(const std::string& b, size_t o) { return (uint16_t)((uint8_t)b[o] | (uint8_t)b[o + 1] << 8); }
std::map<std::string, std::string> names(const std::string& zip) {
    std::vector<sz::Entry> e;
    std::string why;
    REQUIRE(sz::readZip(zip, e, why));
    std::map<std::string, std::string> m;
    for (auto& x : e) m[x.name] = x.data;
    return m;
}
std::vector<std::string> built() {
    std::vector<std::string> k;
    for (const Game* g : builtGames()) k.push_back(g->key);
    return k;
}
std::string dataZip(const std::vector<std::pair<std::string, std::string>>& list) {
    std::vector<sz::Entry> e;
    for (auto& [n, d] : list) e.push_back({n, d, 0, false});
    return sz::writeZip(e);
}
const std::vector<std::pair<std::string, std::string>> kGood = {{".bloomoo-game", "all"},
    {"bloomoo-data.json", "{\"format\":\"bloomoo-data\",\"version\":1,\"games\":[\"rikn\"]}"}, {"settings.ini", "aliasing=0\n"},
    {"stats.ini", ""}, {"saves/rikn/a.dta", "\x01"}};

}

TEST_CASE("savezip: the zip round trip, stored and deflated, the web's headers") {
    std::string big(5000, 'a');
    std::vector<sz::Entry> in = {{"common/save/slot0.dta", big, 1762950000, false}, {"x.bin", "\x01\x02\x03", 0, false}, {"empty", "", 0, false}};
    std::string z = sz::writeZip(in);
    // the first local header: version 20, utf-8 names, deflated (5000 a's pack), dos time and date
    CHECK(at32(z, 0) == 0x04034b50);
    CHECK(at16(z, 4) == 20);
    CHECK(at16(z, 6) == 0x0800);
    CHECK(at16(z, 8) == 8);
    CHECK(at32(z, 14) == sz::crc32(big));
    CHECK(at32(z, 22) == 5000);
    // the end record: three entries, the directory made by unix, rw-r--r--
    size_t e = z.size() - 22;
    CHECK(at32(z, e) == 0x06054b50);
    CHECK(at16(z, e + 10) == 3);
    size_t cd = at32(z, e + 16);
    CHECK(at32(z, cd) == 0x02014b50);
    CHECK(at16(z, cd + 4) == 0x031e);
    CHECK(at32(z, cd + 38) == 0x81a40000u);
    std::vector<sz::Entry> out;
    std::string why;
    REQUIRE(sz::readZip(z, out, why));
    REQUIRE(out.size() == 3);
    CHECK(out[0].data == big);
    CHECK(out[1].data == "\x01\x02\x03");
    CHECK(out[2].data.empty());
    // all stored
    std::string s = sz::writeZip(in, false);
    CHECK(at16(s, 8) == 0);
    REQUIRE(sz::readZip(s, out, why));
    CHECK(out[0].data == big);
    CHECK(sz::crc32("123456789") == 0xcbf43926u);
}

TEST_CASE("savezip: a broken zip is refused") {
    std::string z = sz::writeZip({{"a", "hello hello hello hello", 0, false}});
    std::vector<sz::Entry> out;
    std::string why;
    CHECK_FALSE(sz::readZip(z.substr(0, z.size() - 5), out, why));
    CHECK(why.find("not a usable zip file") == 0);
    CHECK_FALSE(sz::readZip("PK", out, why));
    CHECK(why == "not a usable zip file (too short)");
    std::string bad = z;
    bad[30 + 1 + 3] ^= 0x55;  // a byte of the body: its crc no longer fits
    CHECK_FALSE(sz::readZip(bad, out, why));
    CHECK(why.find("damaged data in a") != std::string::npos);
    CHECK(out.empty());
}

TEST_CASE("savezip: paths, names, the game a zip is for") {
    CHECK(sz::safePath("common/save/slot0.dta") == "common/save/slot0.dta");
    CHECK(sz::safePath("./a//b") == "a/b");
    for (const char* p : {"../x", "a/../../x", "/etc/passwd", "C:/x", "c:x", "\\\\server\\x", "a\\..\\..\\x", ""}) CHECK(sz::safePath(p).empty());
    CHECK(sz::safePath(std::string("a/\0b", 4)).empty());
    CHECK(sz::zipGame("rikwa-save-20261029-0705.zip") == "rikwa");
    CHECK(sz::zipGame("RIKN-save-20261029-0705 (1).zip") == "rikn");
    CHECK(sz::zipGame("save.zip").empty());
    CHECK(sz::zipGame("a-b-save-1.zip").empty());
    CHECK(sz::junk("__MACOSX/x"));
    CHECK(sz::junk("a/.DS_Store"));
    CHECK(sz::junk("a/._x"));
    CHECK_FALSE(sz::junk("a/x"));
    std::time_t t = 1762950000;
    CHECK(sz::zipName(t, "rikwa").rfind("rikwa-save-2025-11-1", 0) == 0);
    CHECK(sz::dataName(t).rfind("reksio-save-2025-11-1", 0) == 0);
    CHECK(sz::dataName(t).size() == std::string("reksio-save-2025-11-12_13-40-00.zip").size());
}

TEST_CASE("savezip: a game's zip loads only into its game") {
    std::vector<sz::File> files = {{"common/save/slot1.dta", "\x01\x02", 0}, {"profile.ini", "NAME=x", 0}};
    std::string z = sz::packGame(files, "rikwa", 1762950000);
    CHECK(names(z).at(".bloomoo-game") == "rikwa");
    std::vector<sz::File> out;
    std::string why;
    REQUIRE(sz::readGame(z, "whatever.zip", "rikwa", out, why));
    REQUIRE(out.size() == 2);
    CHECK(out[0].path == "common/save/slot1.dta");
    CHECK_FALSE(sz::readGame(z, "rikwa-save-1.zip", "rikn", out, why));
    CHECK(why == "that is a save of another game.");
    CHECK(sz::shortWhy(why) == "save of another game");
    CHECK(out.empty());
    // no mark: the name says, else rikn
    std::string plain = sz::writeZip({{"a.dta", "x", 0, false}});
    CHECK(sz::readGame(plain, "rikwa-save-20261029-0705.zip", "rikwa", out, why));
    CHECK_FALSE(sz::readGame(plain, "rikwa-save-20261029-0705.zip", "rikn", out, why));
    CHECK(sz::readGame(plain, "mine.zip", "rikn", out, why));
    // the unpacked download zipped again: its folder goes
    std::string wrapped = sz::writeZip({{"rikn-save-20261029/", "", 0, true}, {"rikn-save-20261029/a.dta", "x", 0, false}});
    REQUIRE(sz::readGame(wrapped, "x.zip", "rikn", out, why));
    CHECK(out[0].path == "a.dta");
    // a state, an unsafe path, the same file twice, nothing at all
    CHECK_FALSE(sz::readGame(sz::writeZip({{"state.json", "{}", 0, false}, {"memory.bin", "x", 0, false}}), "x.zip", "rikn", out, why));
    CHECK(sz::shortWhy(why) == "a state, not a save");
    CHECK_FALSE(sz::readGame(sz::writeZip({{"../x", "x", 0, false}}), "x.zip", "rikn", out, why));
    CHECK_FALSE(sz::readGame(sz::writeZip({{"A.dta", "x", 0, false}, {"a.dta", "y", 0, false}}), "x.zip", "rikn", out, why));
    CHECK_FALSE(sz::readGame(sz::writeZip({{".bloomoo-game", "rikn", 0, false}}), "x.zip", "rikn", out, why));
    CHECK(why == "no save files in this zip");
    // an all data zip: this game's part of it, refused when it has none
    std::string all = dataZip(kGood);
    REQUIRE(sz::readGame(all, "x.zip", "rikn", out, why));
    REQUIRE(out.size() == 1);
    CHECK(out[0].path == "a.dta");
    CHECK_FALSE(sz::readGame(all, "x.zip", "rikwa", out, why));
    CHECK(sz::shortWhy(why) == "no saves of this game");
}

TEST_CASE("savezip: the all data layout") {
    std::string z = sz::packData({{"rikn", {{"common/save/slot1.dta", "\x01", 0}}}, {"rikwa", {}}}, "aliasing=1\nmix=0\n", "played.rikn=100\n", 1762950000);
    auto m = names(z);
    CHECK(m.at(".bloomoo-game") == "all");
    CHECK(m.at("bloomoo-data.json") == "{\"format\":\"bloomoo-data\",\"version\":1,\"games\":[\"rikn\",\"rikwa\"]}");
    CHECK(m.at("settings.ini") == "aliasing=1\nmix=0\n");
    CHECK(m.at("stats.ini") == "played.rikn=100\n");
    CHECK(m.at("saves/rikn/common/save/slot1.dta") == "\x01");
    CHECK(m.size() == 5);
    sz::Data d;
    std::string why;
    REQUIRE(sz::readData(z, "x.zip", {"rikn", "rikwa"}, d, why));
    CHECK(d.hasSettings);
    CHECK(d.settings == "aliasing=1\nmix=0\n");
    CHECK(d.stats == "played.rikn=100\n");
    REQUIRE(d.games.size() == 2);
    CHECK(d.games["rikn"].size() == 1);
    // rikwa listed with no saves: a load clears its folder
    CHECK(d.games["rikwa"].empty());
    // a game this build does not have is passed over
    REQUIRE(sz::readData(z, "x.zip", {"rikn"}, d, why));
    CHECK(d.games.size() == 1);
    // the settings cut in two
    std::string a, b;
    sz::splitSettings("mix=1\nplayed.rikn=5\nlastPlayed.rikn=6\naliasing=2\n", a, b);
    CHECK(a == "mix=1\naliasing=2\n");
    CHECK(b == "played.rikn=5\nlastPlayed.rikn=6\n");
}

TEST_CASE("savezip: an all data zip is checked whole before anything") {
    sz::Data d;
    std::string why;
    REQUIRE(sz::readData(dataZip(kGood), "x.zip", {"rikn"}, d, why));
    auto with = [](std::vector<std::pair<std::string, std::string>> l, const std::string& n, const std::string& v) {
        bool found = false;
        for (auto& [a, b] : l)
            if (a == n) b = v, found = true;
        if (!found) l.push_back({n, v});
        return l;
    };
    auto without = [](std::vector<std::pair<std::string, std::string>> l, const std::string& n) {
        std::erase_if(l, [&](auto& x) { return x.first == n; });
        return l;
    };
    struct Case {
        const char* what;
        std::vector<std::pair<std::string, std::string>> list;
        const char* why;
    };
    for (const Case& c : std::vector<Case>{
             {"a stray entry", with(kGood, "elsewhere/x.dta", "x"), "\"elsewhere/x.dta\" is not part of it"},
             {"saves of an unlisted game", with(kGood, "saves/riwc/x.dta", "x"), "which the manifest does not list"},
             {"a file in no game's folder", with(kGood, "saves/x.dta", "x"), "in no game's folder"},
             {"a newer version", with(kGood, "bloomoo-data.json", "{\"format\":\"bloomoo-data\",\"version\":2,\"games\":[\"rikn\"]}"), "newer version"},
             {"another format", with(kGood, "bloomoo-data.json", "{\"format\":\"x\",\"version\":1,\"games\":[]}"), "not bloomoo's"},
             {"no json", with(kGood, "bloomoo-data.json", "{\"format\":"), "no json"},
             {"no games", with(kGood, "bloomoo-data.json", "{\"format\":\"bloomoo-data\",\"version\":1}"), "lists no games"},
             {"a bad game name", with(kGood, "bloomoo-data.json", "{\"format\":\"bloomoo-data\",\"version\":1,\"games\":[\"../x\"]}"), "a game's name"},
             {"no settings", without(kGood, "settings.ini"), "no settings.ini"},
             {"no stats", without(kGood, "stats.ini"), "no stats.ini"},
             {"settings not text", with(kGood, "settings.ini", std::string("a=\0", 3)), "is not text"},
             {"a wrong mark", with(kGood, ".bloomoo-game", "rikn"), "its mark"},
             {"an unsafe path", with(kGood, "saves/rikn/../../x", "x"), "unsafe path"},
             {"a file twice", with(kGood, "saves/rikn/A.dta", "y"), "twice"},
         }) {
        CAPTURE(c.what);
        d.games["stale"] = {};
        CHECK_FALSE(sz::readData(dataZip(c.list), "x.zip", {"rikn"}, d, why));
        CHECK(why.find(c.why) != std::string::npos);
        CHECK(d.games.empty());
        CHECK_FALSE(d.hasSettings);
    }
    CHECK(sz::shortWhy("not a usable data zip (made by a newer version)") == "made by a newer version");
    CHECK(sz::shortWhy("not a usable data zip (no stats.ini)") == "not a data zip");
    // a damaged entry anywhere: nothing
    std::string z = dataZip(kGood);
    CHECK_FALSE(sz::readData(z.substr(0, z.size() - 3), "x.zip", {"rikn"}, d, why));
    // a game's own zip: that game's saves only, by its mark whatever the name; no settings, no discs
    for (const char* name : {"rikn-save-20261112-1200.zip", "reksio-save-20261112-1200.zip", "bloomoo-data-20261112-1200.zip"}) {
        CAPTURE(name);
        REQUIRE(sz::readData(sz::packGame({{"a.dta", "x", 0}}, "rikwa", 0), name, {"rikn", "rikwa"}, d, why));
        CHECK(d.only == "rikwa");
        REQUIRE(d.games.size() == 1);
        CHECK(d.games.at("rikwa").size() == 1);
        CHECK(d.games.at("rikwa")[0].path == "a.dta");
        CHECK(d.discs.empty());
        CHECK_FALSE(d.hasSettings);
    }
    // of a game this build does not have: refused, nothing
    CHECK_FALSE(sz::readData(sz::packGame({{"a.dta", "x", 0}}, "riu", 0), "x.zip", {"rikn", "rikwa"}, d, why));
    CHECK(sz::shortWhy(why) == "save of another game");
    CHECK(d.games.empty());
    // a state, a plain zip with no mark: refused by the manifest
    CHECK_FALSE(sz::readData(sz::writeZip({{"state.json", "{}", 0, false}, {"memory.bin", "x", 0, false}}), "x.zip", {"rikn"}, d, why));
    CHECK(sz::shortWhy(why) == "not an all-data save");
    CHECK_FALSE(sz::readData(sz::writeZip({{"a.dta", "x", 0, false}}), "x.zip", {"rikn"}, d, why));
    CHECK(sz::shortWhy(why) == "not an all-data save");
    // an older one by its name: its manifest decides
    CHECK(sz::readData(dataZip(kGood), "bloomoo-data-20261112-1200.zip", {"rikn"}, d, why));
}

TEST_CASE("savezip: a folder replaced, and back as it was") {
    std::string dir = tmpDir("folder");
    put(dir + "/old.dta", "o");
    std::string why;
    REQUIRE(sz::replaceFolder(dir, {{"a/b.dta", "1", 0}, {"c.dta", "2", 1762950000}}, why));
    auto f = sz::folderFiles(dir);
    REQUIRE(f.size() == 2);
    CHECK(f[0].path == "a/b.dta");
    CHECK(f[1].data == "2");
    CHECK(sz::folderFiles(dir + "/none").empty());
    fs::remove_all(dir);
}

TEST_CASE("savezip: a game's menu on the desktop, the dialogs answered by a hook") {
    const Game* g = findGame("rikn");
    if (!g) return;
    std::string root = tmpDir("menu");
    setDesktopSaveRoot(root);
    std::string saveDir = desktopSaveDir(*g);
    put(saveDir + "common/save/slot1.dta", "\x01\x02");
    std::string answer;
    int asked = 0;
    bool savedAsked = false;
    std::string defaultName;
    setDialogHook([&](bool save, const std::string& name) {
        asked++;
        savedAsked = save;
        defaultName = name;
        return answer;
    });
    {
        TileMenu m(*g);
        m.tick(1000);
        auto rows = m.rows();
        REQUIRE(rows.size() == 4);
        // download: the save dialog with the web's name, .zip put on the path's end
        answer = root + "/out";
        rows[2].act();
        m.tick(1010);
        CHECK(asked == 1);
        CHECK(savedAsked);
        CHECK(defaultName.rfind("rikn-save-", 0) == 0);
        CHECK(rows[2].value() == "downloaded");
        std::string zip = get(root + "/out.zip");
        std::vector<sz::File> files;
        std::string why;
        REQUIRE(sz::readGame(zip, "out.zip", "rikn", files, why));
        REQUIRE(files.size() == 1);
        CHECK(files[0].data == "\x01\x02");
        // a cancel says nothing
        answer = "";
        rows[2].act();
        m.tick(1020);
        CHECK(rows[2].value() == "save");
        // a load of another game's zip: refused, nothing written
        put(root + "/other.zip", sz::packGame({{"x.dta", "9", 0}}, "rikwa", 0));
        answer = root + "/other.zip";
        rows[3].act();
        m.tick(1030);
        CHECK_FALSE(savedAsked);
        CHECK(rows[3].value() == "save of another game");
        CHECK(get(saveDir + "common/save/slot1.dta") == "\x01\x02");
        // its own zip, the saves changed meanwhile: a second press first
        put(saveDir + "common/save/slot1.dta", "\x09");
        put(saveDir + "newer.dta", "n");
        answer = root + "/out.zip";
        m.tick(6000);
        rows[3].act();
        m.tick(6010);
        CHECK(rows[3].value() == "press again to replace");
        CHECK(get(saveDir + "common/save/slot1.dta") == "\x09");
        int before = asked;
        rows[3].act();
        m.tick(6020);
        CHECK(asked == before);
        CHECK(rows[3].value() == "loaded 1 file");
        CHECK(get(saveDir + "common/save/slot1.dta") == "\x01\x02");
        CHECK_FALSE(fs::exists(saveDir + "newer.dta"));
        // into an empty folder: at once
        fs::remove_all(saveDir);
        m.tick(12000);
        rows[3].act();
        m.tick(12010);
        CHECK(rows[3].value() == "loaded 1 file");
        // no saves: nothing to download, no dialog
        fs::remove_all(saveDir);
        before = asked;
        rows[2].act();
        CHECK(asked == before);
        CHECK(rows[2].value() == "no saves");
    }
    setDialogHook(nullptr);
    setDesktopSaveRoot(bloomoo::tests::testSaveRoot());
    fs::remove_all(root);
}

TEST_CASE("savezip: the settings' data rows on the desktop, save all and load all") {
    if (!findGame("rikn") || !findGame("rikwa")) return;
    std::string root = tmpDir("data");
    setDesktopSaveRoot(root);
    std::string settingsFile = root + "/settings.ini";
    const char* was = std::getenv("BLOOMOO_SETTINGS");
    std::string keepEnv = was ? was : "";
    setenv("BLOOMOO_SETTINGS", settingsFile.c_str(), 1);
    Settings keep = settings();
    settings() = Settings{};
    settings().aliasing = 1, settings().aliasingSet = true, settings().haptics = false;
    settings().play["rikn"] = {100, 1762950000};
    put(desktopSaveDir(*findGame("rikn")) + "common/save/slot1.dta", "\x01\x02");
    put(desktopSaveDir(*findGame("rikwa")) + "profile.ini", "BC");
    std::string answer;
    setDialogHook([&](bool, const std::string&) { return answer; });
    {
        DataMenu dm(builtGames());
        int loaded = 0;
        dm.onSettingsLoaded = [&] { loaded++; };
        dm.opened();
        dm.tick(1000);
        auto rows = dm.rows();
        REQUIRE(rows.size() == 2);
        CHECK(rows[0].label == "save all data");
        CHECK(rows[0].value() == "save");
        CHECK(rows[1].label == "load all data");
        CHECK(rows[1].value() == "load");
        answer = root + "/all.zip";
        rows[0].act();
        dm.tick(1010);
        CHECK(rows[0].value() == "saved");
        std::string zip = get(root + "/all.zip");
        auto m = names(zip);
        CHECK(m.at("saves/rikn/common/save/slot1.dta") == "\x01\x02");
        CHECK(m.at("saves/rikwa/profile.ini") == "BC");
        CHECK(m.at("settings.ini").find("aliasing=1\n") != std::string::npos);
        CHECK(m.at("settings.ini").find("played") == std::string::npos);
        CHECK(m.at("stats.ini") == "played.rikn=100\nlastPlayed.rikn=1762950000\n");
        // everything changes
        settings().aliasing = 3, settings().play["rikn"] = {5, 6}, settings().play["riwc"] = {9, 9};
        put(desktopSaveDir(*findGame("rikn")) + "common/save/slot1.dta", "\x09");
        put(desktopSaveDir(*findGame("rikn")) + "extra.dta", "e");
        fs::remove_all(desktopSaveDir(*findGame("rikwa")));
        auto unchanged = [&](const char* what) {
            CAPTURE(what);
            CHECK(get(desktopSaveDir(*findGame("rikn")) + "common/save/slot1.dta") == "\x09");
            CHECK(fs::exists(desktopSaveDir(*findGame("rikn")) + "extra.dta"));
            CHECK_FALSE(fs::exists(desktopSaveDir(*findGame("rikwa")) + "profile.ini"));
            CHECK(settings().aliasing == 3);
            CHECK(loaded == 0);
        };
        // a bad zip: refused when picked, nothing written
        put(root + "/stray.zip", [] {
            auto l = kGood;
            l.push_back({"elsewhere", "x"});
            return dataZip(l);
        }());
        answer = root + "/stray.zip";
        rows[1].act();
        dm.tick(2000);
        CHECK(rows[1].value() == "not a data zip");
        CHECK_FALSE(dm.loadPending());
        unchanged("a stray entry");
        put(root + "/cut.zip", zip.substr(0, zip.size() / 2));
        answer = root + "/cut.zip";
        rows[1].act();
        dm.tick(2010);
        CHECK_FALSE(dm.loadPending());
        unchanged("cut short");
        // a plain zip with no mark and nothing of rikn's (an old rikn zip loads: test_dropzip.cpp): refused, nothing
        // written
        put(root + "/rikn-save-20261112-1200.zip", sz::writeZip({{"common/other.dta", "\x2a", 0, false}}));
        answer = root + "/rikn-save-20261112-1200.zip";
        dm.tick(7000);
        rows[1].act();
        dm.tick(7010);
        CHECK(rows[1].value() == "not an all-data save");
        CHECK_FALSE(dm.loadPending());
        unchanged("a plain zip");
        // the good one: a second press before anything
        answer = root + "/all.zip";
        dm.tick(9000);
        rows[1].act();
        dm.tick(9010);
        CHECK(rows[1].value() == "press again to replace");
        unchanged("the first press");
        rows[1].act();
        dm.tick(9020);
        CHECK(rows[1].value() == "loaded 2 files");
        CHECK(loaded == 1);
        CHECK(get(desktopSaveDir(*findGame("rikn")) + "common/save/slot1.dta") == "\x01\x02");
        CHECK_FALSE(fs::exists(desktopSaveDir(*findGame("rikn")) + "extra.dta"));
        CHECK(get(desktopSaveDir(*findGame("rikwa")) + "profile.ini") == "BC");
        CHECK(settings().aliasing == 1);
        CHECK_FALSE(settings().haptics);
        CHECK(settings().play.size() == 1);
        CHECK(settings().play["rikn"] == Settings::Play{100, 1762950000});
        // kept in the file too
        CHECK(settingsFromText(get(settingsFile)).aliasing == 1);
        dm.closed();
    }
    setDialogHook(nullptr);
    setDesktopSaveRoot(bloomoo::tests::testSaveRoot());
    settings() = keep;
    if (was) setenv("BLOOMOO_SETTINGS", keepEnv.c_str(), 1);
    else unsetenv("BLOOMOO_SETTINGS");
    fs::remove_all(root);
}

// save all data is every game's saves: each game of the build with three slots and a profile, the settings and the
// play records, saved through the stubbed dialog, all cleared, loaded back; a game's own download stays that game.
// SAVEZIP_LISTING=<file>: the zip's listing written there
TEST_CASE("savezip: save all data holds every game's slots, and they all come back") {
    auto games = builtGames();
    if (games.size() < 2) return;
    std::string root = tmpDir("allgames");
    setDesktopSaveRoot(root);
    std::string settingsFile = root + "/settings.ini";
    const char* was = std::getenv("BLOOMOO_SETTINGS");
    std::string keepEnv = was ? was : "";
    setenv("BLOOMOO_SETTINGS", settingsFile.c_str(), 1);
    Settings keep = settings();
    auto savesOf = [](const std::string& g, int i) {
        return std::vector<std::pair<std::string, std::string>>{{"common/save/slot0.dta", std::string(3, (char)i)},
            {"common/save/slot1.dta", std::string(4, (char)(i + 16))}, {"common/save/slot2.dta", std::string(5, (char)(i + 32))},
            {"common/profile.ini", "NAME=" + g}};
    };
    Settings want{};
    want.aliasing = 1, want.aliasingSet = true, want.haptics = false, want.pauseUnfocused = false, want.scaling = 1;
    for (size_t i = 0; i < games.size(); i++) {
        for (auto& [p, d] : savesOf(games[i]->key, (int)i + 1)) put(desktopSaveDir(*games[i]) + p, d);
        want.play[games[i]->key] = {100 * ((int64_t)i + 1), 1762950000 + (int64_t)i};
    }
    settings() = want;
    std::string answer = root + "/all.zip", asked;
    setDialogHook([&](bool, const std::string& name) {
        asked = name;
        return answer;
    });
    {
        DataMenu dm(games);
        int loaded = 0;
        dm.onSettingsLoaded = [&] { loaded++; };
        dm.opened();
        dm.tick(1000);
        auto rows = dm.rows();
        rows[0].act();
        dm.tick(1010);
        CHECK(rows[0].value() == "saved");
        CHECK(asked.rfind("reksio-save-", 0) == 0);
        std::string zip = get(root + "/all.zip");
        auto m = names(zip);
        std::string listing;
        for (auto& [n, d] : m) listing += n + " " + std::to_string(d.size()) + "\n";
        if (const char* f = std::getenv("SAVEZIP_LISTING")) put(f, asked + "\n" + listing);
        MESSAGE("the zip:\n" << listing);
        // the four files, each game's saves and its states' folder (no slots here)
        CHECK(m.size() == 4 + games.size() * 5);
        for (auto* g : games) CHECK(m.count("saves/" + g->key + "/.bloomoo-states/"));
        for (size_t i = 0; i < games.size(); i++)
            for (auto& [p, d] : savesOf(games[i]->key, (int)i + 1)) {
                CAPTURE(games[i]->key + "/" + p);
                REQUIRE(m.count("saves/" + games[i]->key + "/" + p));
                CHECK(m.at("saves/" + games[i]->key + "/" + p) == d);
            }
        for (auto& [n, d] : m)
            CHECK((n == ".bloomoo-game" || n == "bloomoo-data.json" || n == "settings.ini" || n == "stats.ini" || n.rfind("saves/", 0) == 0));
        for (const char* k : {"aliasing=1\n", "haptics=0\n", "pauseUnfocused=0\n", "scaling=1\n"}) CHECK(m.at("settings.ini").find(k) != std::string::npos);
        for (auto& g : games) CHECK(m.at("stats.ini").find("played." + g->key + "=") != std::string::npos);
        // everything gone
        for (auto& g : games) fs::remove_all(desktopSaveDir(*g));
        settings() = Settings{};
        saveSettings();
        rows[1].act();
        dm.tick(2000);
        CHECK(rows[1].value() == "press again to replace");
        rows[1].act();
        dm.tick(2010);
        CHECK(rows[1].value() == "loaded " + std::to_string(games.size() * 4) + " files");
        CHECK(loaded == 1);
        for (size_t i = 0; i < games.size(); i++)
            for (auto& [p, d] : savesOf(games[i]->key, (int)i + 1)) {
                CAPTURE(games[i]->key + "/" + p);
                CHECK(get(desktopSaveDir(*games[i]) + p) == d);
            }
        CHECK(settings().aliasing == 1);
        CHECK_FALSE(settings().haptics);
        CHECK_FALSE(settings().pauseUnfocused);
        CHECK(settings().scaling == 1);
        CHECK(settings().play == want.play);
        CHECK(settingsFromText(get(settingsFile)).play == want.play);
        dm.closed();
    }
    // a game's own download: that game only
    {
        TileMenu tm(*games[0]);
        tm.tick(1000);
        answer = root + "/one.zip";
        tm.rows()[2].act();
        tm.tick(1010);
        CHECK(asked.rfind(games[0]->key + "-save-", 0) == 0);
        auto m = names(get(root + "/one.zip"));
        // its four files, the mark and its play record (the settings have one for every game here)
        // and its states' folder (no slots)
        CHECK(m.size() == 7);
        CHECK(m.count(".bloomoo-states/"));
        CHECK(m.at(".bloomoo-game") == games[0]->key);
        CHECK(m.at(".bloomoo-play") == "played=" + std::to_string(want.play[games[0]->key].seconds) + "\nlastPlayed=" +
                                           std::to_string(want.play[games[0]->key].last) + "\n");
        for (auto& [p, d] : savesOf(games[0]->key, 1)) CHECK(m.count(p));
        // its own load: the all data zip gives this game's part (kGameLoadTakesAllData), another game's zip nothing
        auto rows = tm.rows();
        put(desktopSaveDir(*games[0]) + "common/save/slot0.dta", "changed");
        answer = root + "/all.zip";
        tm.tick(9000);
        rows[3].act();
        tm.tick(9010);
        CHECK(rows[3].value() == "press again to replace");
        rows[3].act();
        tm.tick(9020);
        CHECK(rows[3].value() == "loaded 4 files");
        for (auto& [p, d] : savesOf(games[0]->key, 1)) CHECK(get(desktopSaveDir(*games[0]) + p) == d);
        put(root + "/other.zip", sz::packGame({{"common/save/slot0.dta", "x", 0}}, games[1]->key, 0));
        answer = root + "/other.zip";
        tm.tick(20000);
        rows[3].act();
        tm.tick(20010);
        CHECK(rows[3].value() == "save of another game");
        CHECK(get(desktopSaveDir(*games[0]) + "common/save/slot0.dta") == savesOf(games[0]->key, 1)[0].second);
    }
    setDialogHook(nullptr);
    setDesktopSaveRoot(bloomoo::tests::testSaveRoot());
    settings() = keep;
    if (was) setenv("BLOOMOO_SETTINGS", keepEnv.c_str(), 1);
    else unsetenv("BLOOMOO_SETTINGS");
    fs::remove_all(root);
}

// a disc's own save folder: save all data carries it under saves/<game>-disc-<tag>/, listed in the
// manifest's discs, and load all data puts it back (made where it is not); the game's menu has a row for it
TEST_CASE("savezip: the discs' own saves in all data and in the game's menu") {
    std::string g, t;
    CHECK(sz::discFolder("rikwa-disc-45f53c61-3d4ab6e9b1528f6a", g, t));
    CHECK(g == "rikwa");
    CHECK(t == "45f53c61-3d4ab6e9b1528f6a");
    CHECK_FALSE(sz::discFolder("rikwa", g, t));
    CHECK_FALSE(sz::discFolder("rikwa-disc-", g, t));
    CHECK_FALSE(sz::discFolder("rikwa-disc-XY", g, t));
    CHECK_FALSE(sz::discFolder("Rikwa-disc-00", g, t));
    CHECK(discLabel("45f53c61-3d4ab6e9b1528f6a") == "disc 2007-03-12 3d4a");
    {
        // the manifest's discs, a disc of a game this build lacks passed over, a name that is none refused
        const std::string T = "rikwa-disc-45f53c61-3d4ab6e9b1528f6a";
        std::string z = sz::packData({{"rikn", {}}, {"rikwa", {}}}, "", "", 1762950000, {{T, {{"common/save/slot2.dta", "\x07", 0}}}});
        auto m = names(z);
        CHECK(m.at("bloomoo-data.json") == "{\"format\":\"bloomoo-data\",\"version\":1,\"games\":[\"rikn\",\"rikwa\"],\"discs\":[\"" + T + "\"]}");
        CHECK(m.at("saves/" + T + "/common/save/slot2.dta") == "\x07");
        sz::Data d;
        std::string why;
        REQUIRE(sz::readData(z, "x.zip", {"rikn", "rikwa"}, d, why));
        REQUIRE(d.discs.count(T));
        CHECK(d.discs[T].size() == 1);
        CHECK(d.games.size() == 2);
        REQUIRE(sz::readData(z, "x.zip", {"rikn"}, d, why));
        CHECK(d.discs.empty());
        CHECK(names(sz::packData({{"rikn", {}}}, "", "", 0)).at("bloomoo-data.json").find("discs") == std::string::npos);
        std::string bad = sz::writeZip({{".bloomoo-game", "all", 0, false},
                                        {"bloomoo-data.json", "{\"format\":\"bloomoo-data\",\"version\":1,\"games\":[\"rikn\"],\"discs\":[\"rikn-disc-XY\"]}", 0, false},
                                        {"settings.ini", "", 0, false}, {"stats.ini", "", 0, false}});
        CHECK_FALSE(sz::readData(bad, "x.zip", {"rikn"}, d, why));
        CHECK(why.find("a disc's name in the manifest") != std::string::npos);
    }
    auto games = builtGames();
    if (games.empty()) return;
    const Game& game = *games[0];
    std::string root = tmpDir("discsaves");
    setDesktopSaveRoot(root);
    // the settings a load of all data writes: a file of the test's own
    const char* was = std::getenv("BLOOMOO_SETTINGS");
    std::string keepEnv = was ? was : "";
    setenv("BLOOMOO_SETTINGS", (root + "/settings.ini").c_str(), 1);
    Settings keep = settings();
    const std::string tag = "45f53c61-3d4ab6e9b1528f6a", other = "45f53c61-0000000000000001";
    put(desktopSaveDir(game) + "common/save/slot0.dta", "packed");
    put(discSaveDirOf(game, tag) + "common/save/slot0.dta", "disc");
    put(discSaveDirOf(game, tag) + "common/profile.ini", "NAME=disc");
    fs::create_directories(discSaveDirOf(game, other));
    CHECK(discSaveTags(game) == std::vector<std::string>{other, tag});
    {
        TileMenu tm(game);
        tm.tick(1000);
        auto rows = tm.rows();
        std::map<std::string, std::string> shown;
        for (auto& r : rows) shown[r.label] = r.value ? r.value() : "";
        CHECK(shown.at(discLabel(tag)) == "2 files");
        CHECK(shown.at(discLabel(other)) == "no saves");
    }
    std::string answer = root + "/all.zip";
    setDialogHook([&](bool, const std::string&) { return answer; });
    {
        DataMenu dm({&game});
        dm.opened();
        dm.tick(1000);
        auto rows = dm.rows();
        rows[0].act();
        dm.tick(1010);
        auto m = names(get(answer));
        CHECK(m.at("saves/" + game.key + "-disc-" + tag + "/common/save/slot0.dta") == "disc");
        CHECK(m.at("saves/" + game.key + "-disc-" + tag + "/common/profile.ini") == "NAME=disc");
        CHECK(m.at("saves/" + game.key + "/common/save/slot0.dta") == "packed");
        CHECK(m.at("bloomoo-data.json").find("\"discs\":[\"" + game.key + "-disc-" + other + "\",\"" + game.key + "-disc-" + tag + "\"]") != std::string::npos);
        // gone, then back from the zip: the disc's folder made again
        fs::remove_all(discSaveDirOf(game, tag));
        put(desktopSaveDir(game) + "common/save/slot0.dta", "changed");
        rows[1].act();
        dm.tick(2000);
        rows[1].act();
        dm.tick(2010);
        CHECK(rows[1].value() == "loaded 3 files");
        CHECK(get(discSaveDirOf(game, tag) + "common/save/slot0.dta") == "disc");
        CHECK(get(discSaveDirOf(game, tag) + "common/profile.ini") == "NAME=disc");
        CHECK(get(desktopSaveDir(game) + "common/save/slot0.dta") == "packed");
        dm.closed();
    }
    setDialogHook(nullptr);
    setDesktopSaveRoot(bloomoo::tests::testSaveRoot());
    settings() = keep;
    if (was) setenv("BLOOMOO_SETTINGS", keepEnv.c_str(), 1);
    else unsetenv("BLOOMOO_SETTINGS");
    fs::remove_all(root);
}

// tests/web/savezip_cross_test.js: web/saves.js made game.zip and data.zip in the folder; read here, and this
// side's own written there for the page's code to read
TEST_CASE("savezip: across, the web's zips here and this side's for the web") {
    const char* dir = std::getenv("SAVEZIP_CROSS");
    if (!dir) return;
    std::string d = dir;
    std::vector<sz::File> files;
    std::string why;
    sz::GameStates webStates;
    REQUIRE(sz::readGame(get(d + "/web-game.zip"), "web-game.zip", "rikwa", files, why, nullptr, &webStates));
    REQUIRE(files.size() == 2);
    // the page's slots
    CHECK(webStates.has);
    REQUIRE(webStates.files.size() == 1);
    CHECK(webStates.files[0].path == "2026-11-12_13-40-00.zip");
    CHECK(webStates.files[0].data == "web state");
    CHECK(files[0].path == "common/save/slot7.dta");
    CHECK(files[0].data == std::string(3000, 'q'));
    CHECK(files[1].path == "profile.ini");
    CHECK(files[1].data == "NAME=reksio");
    CHECK_FALSE(sz::readGame(get(d + "/web-game.zip"), "web-game.zip", "rikn", files, why));
    sz::Data data;
    REQUIRE(sz::readData(get(d + "/web-data.zip"), "web-data.zip", {"rikn", "rikwa", "riwc"}, data, why));
    CHECK(data.hasSettings);
    CHECK(settingsFromText(data.settings + data.stats).aliasing == 2);
    CHECK(settingsFromText(data.settings + data.stats).play["rikn"].seconds == 77);
    REQUIRE(data.games.size() == 3);
    CHECK(data.games["rikn"].size() == 1);
    CHECK(data.games["rikn"][0].data == std::string(4000, 'z'));
    CHECK(data.games["riwc"].empty());
    REQUIRE(data.discs.count("rikwa-disc-45f53c61-3d4ab6e9b1528f6a"));
    CHECK(data.discs["rikwa-disc-45f53c61-3d4ab6e9b1528f6a"][0].data == "disc");
    REQUIRE(data.states.count("rikn"));
    REQUIRE(data.states["rikn"].size() == 2);
    CHECK(data.states["rikn"][1].path == "2026-11-12_13-40-00_2.zip");
    CHECK(data.states["rikn"][1].data == "rikn state 2");
    CHECK(data.states.count("rikwa"));
    CHECK(data.states["rikwa"].empty());
    CHECK_FALSE(data.states.count("riwc"));
    // this side's, for the web
    const sz::GameStates cppStates{true, {{"2025-11-12_13-20-00.zip", "cpp state", 0}}};
    put(d + "/cpp-game.zip", sz::packGame({{"common/save/slot2.dta", std::string(3000, 'w'), 1762950000}, {"profile.ini", "NAME=kretes", 0}}, "rikwa", 1762950000,
                                          {}, &cppStates));
    std::time_t stamp = (std::time_t)std::atoll(get(d + "/stamp.txt").c_str());
    put(d + "/cpp-stored.zip", sz::writeZip({{"a.dta", "abc", stamp, false}, {"b/c.dta", "hello", stamp, false}}, false));
    put(d + "/cpp-data.zip", sz::packData({{"rikn", {{"a/b.dta", std::string(4000, 'y'), 0}}}, {"rikwa", {}}}, "aliasing=3\nhaptics=0\n",
                                          "played.rikwa=55\n", 1762950000,
                                          {{"rikn-disc-45f53c61-3d4ab6e9b1528f6a", {{"common/save/slot1.dta", "on the desktop", 0}}}},
                                          {{"rikn", {{"2025-11-12_13-20-00.zip", "cpp all state", 0}}}, {"rikwa", {}}}));
}

// a game's zip carries the game's play record: .bloomoo-play beside the mark, read back by a game's
// own load and by "load all data"; a zip without one leaves the play time as it is, and only that game's is replaced
TEST_CASE("savezip: a game's zip and its play time") {
    // the round trip
    sz::GamePlay play{true, 3725, 1762950000};
    std::string z = sz::packGame({{"common/save/slot1.dta", "a", 0}, {".bloomoo-play", "played=1\nlastPlayed=1\n", 0}}, "rikwa", 0, play);
    auto m = names(z);
    CHECK(m.at(".bloomoo-play") == "played=3725\nlastPlayed=1762950000\n");
    CHECK(m.at(".bloomoo-game") == "rikwa");
    std::vector<sz::File> files;
    std::string why;
    sz::GamePlay got;
    REQUIRE(sz::readGame(z, "x.zip", "rikwa", files, why, &got));
    CHECK(got.has);
    CHECK(got.seconds == 3725);
    CHECK(got.last == 1762950000);
    // the record is no save: not in the folder's files (a stray one an older build left there neither)
    REQUIRE(files.size() == 1);
    CHECK(files[0].path == "common/save/slot1.dta");
    // a zip of before: none, the play time stays
    REQUIRE(sz::readGame(sz::packGame({{"a.dta", "a", 0}}, "rikwa", 0), "x.zip", "rikwa", files, why, &got));
    CHECK_FALSE(got.has);
    CHECK(names(sz::packGame({{"a.dta", "a", 0}}, "rikwa", 0)).count(".bloomoo-play") == 0);
    // one that does not read: none
    std::vector<sz::Entry> e;
    for (const char* bad : {"played=x\nlastPlayed=1\n", "played=5\n", "played=-1\nlastPlayed=2\n"}) {
        REQUIRE(sz::readZip(sz::writeZip({{".bloomoo-game", "rikwa", 0, false}, {".bloomoo-play", bad, 0, false}, {"a.dta", "a", 0, false}}), e, why));
        CHECK_FALSE(sz::playOf(e).has);
    }
    // load all data with a game's zip: its play record in the data
    sz::Data d;
    REQUIRE(sz::readData(z, "x.zip", {"rikn", "rikwa"}, d, why));
    CHECK(d.only == "rikwa");
    CHECK(d.play.has);
    CHECK(d.play.seconds == 3725);

    const Game* rikn = findGame("rikn");
    const Game* rikwa = findGame("rikwa");
    if (!rikn || !rikwa || !rikn->built || !rikwa->built) return;
    std::string root = tmpDir("play");
    setDesktopSaveRoot(root);
    const char* was = std::getenv("BLOOMOO_SETTINGS");
    std::string keepEnv = was ? was : "";
    setenv("BLOOMOO_SETTINGS", (root + "/settings.ini").c_str(), 1);
    Settings keep = settings();
    settings() = Settings{};
    settings().play["rikn"] = {100, 1762900000};
    settings().play["rikwa"] = {50, 1762800000};
    saveSettings();
    put(desktopSaveDir(*rikwa) + "common/save/slot1.dta", "w");
    std::string answer;
    setDialogHook([&](bool, const std::string&) { return answer; });
    {
        // a game's menu: its download has the play record as the settings have it
        TileMenu tm(*rikwa);
        tm.tick(1000);
        auto rows = tm.rows();
        answer = root + "/rikwa-out";
        rows[2].act();
        tm.tick(1010);
        auto out = names(get(root + "/rikwa-out.zip"));
        CHECK(out.at(".bloomoo-play") == "played=50\nlastPlayed=1762800000\n");
        // its load: the zip's play time of that game, at once in the launcher; rikn's as it was
        put(root + "/in.zip", sz::packGame({{"common/save/slot2.dta", "z", 0}}, "rikwa", 0, {true, 999, 1762955555}));
        answer = root + "/in.zip";
        rows[3].act();
        tm.tick(1020);
        tm.tick(1030);
        if (tm.page().importPending) rows[3].act();
        CHECK(get(desktopSaveDir(*rikwa) + "common/save/slot2.dta") == "z");
        CHECK(settings().play["rikwa"] == Settings::Play{999, 1762955555});
        CHECK(settings().play["rikn"] == Settings::Play{100, 1762900000});
        CHECK(settingsFromText(get(root + "/settings.ini")).play["rikwa"] == Settings::Play{999, 1762955555});
        // a zip without one: the play time as it is
        put(root + "/none.zip", sz::packGame({{"common/save/slot3.dta", "n", 0}}, "rikwa", 0));
        answer = root + "/none.zip";
        rows[3].act();
        tm.tick(1040);
        if (tm.page().importPending) rows[3].act();
        CHECK(get(desktopSaveDir(*rikwa) + "common/save/slot3.dta") == "n");
        CHECK(settings().play["rikwa"] == Settings::Play{999, 1762955555});
    }
    {
        // load all data with a game's zip: that game's play time, the others' and the rest of the settings as they are
        settings().aliasing = 3, settings().aliasingSet = true;
        saveSettings();
        put(root + "/rikn.zip", sz::packGame({{"common/save/slot1.dta", "k", 0}}, "rikn", 0, {true, 4242, 1762966666}));
        answer = root + "/rikn.zip";
        DataMenu dm(builtGames());
        dm.opened();
        dm.tick(2000);
        auto rows = dm.rows();
        rows[1].act();
        dm.tick(2010);
        CHECK(rows[1].value() == "replace rikn's saves only");
        rows[1].act();
        dm.tick(2020);
        CHECK(settings().play["rikn"] == Settings::Play{4242, 1762966666});
        CHECK(settings().play["rikwa"] == Settings::Play{999, 1762955555});
        CHECK(settings().aliasing == 3);
        CHECK(settingsFromText(get(root + "/settings.ini")).play["rikn"] == Settings::Play{4242, 1762966666});
        dm.closed();
    }
    setDialogHook(nullptr);
    setDesktopSaveRoot("");
    settings() = keep;
    if (was) setenv("BLOOMOO_SETTINGS", keepEnv.c_str(), 1);
    else unsetenv("BLOOMOO_SETTINGS");
    fs::remove_all(root);
}

// a game's state slots in its zip and in all data: .bloomoo-states/<name>.zip beside the saves, the
// folder's own entry always there (a load then replaces the slots, by none too), a zip of before leaving them; the
// slots of the games the zip covers only
namespace {
std::string slotZip(const std::string& game, int64_t at, const std::string& scene) {
    bloomoo::engine::state::File f;
    f.meta.game = game;
    f.meta.release = "packed";
    f.meta.savedAt = at;
    f.meta.scene = scene;
    return bloomoo::engine::state::packZip(f);
}
}
TEST_CASE("savezip: the state slots in a game's zip and in all data") {
    namespace ss = bloomoo::platform::stateslots;
    std::string why;
    // a game's zip: the slots as they are, beside the saves, no save of the folder
    sz::GameStates st{true, {{"2025-11-12_13-20-00.zip", slotZip("rikwa", 1762950000, "A"), 0}}};
    std::string z = sz::packGame({{"common/save/slot1.dta", "a", 0}}, "rikwa", 0, {}, &st);
    auto m = names(z);
    CHECK(m.count(".bloomoo-states/"));
    CHECK(m.at(".bloomoo-states/2025-11-12_13-20-00.zip") == st.files[0].data);
    std::vector<sz::File> files;
    sz::GameStates got;
    REQUIRE(sz::readGame(z, "x.zip", "rikwa", files, why, nullptr, &got));
    REQUIRE(files.size() == 1);
    CHECK(files[0].path == "common/save/slot1.dta");
    CHECK(got.has);
    REQUIRE(got.files.size() == 1);
    CHECK(got.files[0].path == "2025-11-12_13-20-00.zip");
    // none: the folder alone, the slots emptied by its load
    sz::GameStates none{true, {}};
    REQUIRE(sz::readGame(sz::packGame({{"a.dta", "a", 0}}, "rikwa", 0, {}, &none), "x.zip", "rikwa", files, why, nullptr, &got));
    CHECK(got.has);
    CHECK(got.files.empty());
    // a zip of before: none at all, the slots stay
    REQUIRE(sz::readGame(sz::packGame({{"a.dta", "a", 0}}, "rikwa", 0), "x.zip", "rikwa", files, why, nullptr, &got));
    CHECK_FALSE(got.has);
    // a stray copy an older build left in the folder is no save and not packed again
    CHECK(names(sz::packGame({{".bloomoo-states/x.zip", "old", 0}, {"a.dta", "a", 0}}, "rikwa", 0)).count(".bloomoo-states/x.zip") == 0);
    sz::Data d;
    REQUIRE(sz::readData(z, "x.zip", {"rikwa"}, d, why));
    REQUIRE(d.states.count("rikwa"));
    CHECK(d.states.at("rikwa").size() == 1);

    // all data: each game's and disc's under its folder, the games without the folder entry left out of states
    const std::string T = "rikwa-disc-45f53c61-3d4ab6e9b1528f6a";
    std::string all = sz::packData({{"rikn", {{"a.dta", "1", 0}}}, {"rikwa", {}}}, "", "", 0, {{T, {}}},
                                   {{"rikn", {{"2025-11-12_13-20-00.zip", slotZip("rikn", 1762950000, "R"), 0}}}, {T, {}}});
    m = names(all);
    CHECK(m.count("saves/rikn/.bloomoo-states/2025-11-12_13-20-00.zip"));
    CHECK(m.count("saves/" + T + "/.bloomoo-states/"));
    CHECK(m.count("saves/rikwa/.bloomoo-states/") == 0);
    REQUIRE(sz::readData(all, "x.zip", {"rikn", "rikwa"}, d, why));
    CHECK(d.states.size() == 2);
    CHECK(d.states.at("rikn").size() == 1);
    CHECK(d.states.at(T).empty());
    CHECK(d.games.at("rikn").size() == 1);
    // an older all data zip (no states): none
    REQUIRE(sz::readData(sz::packData({{"rikn", {}}}, "", "", 0), "x.zip", {"rikn"}, d, why));
    CHECK(d.states.empty());
    // states of a folder the manifest does not list, a name that is no slot's: refused
    CHECK_FALSE(sz::readData(sz::writeZip({{".bloomoo-game", "all", 0, false},
                                           {"bloomoo-data.json", "{\"format\":\"bloomoo-data\",\"version\":1,\"games\":[\"rikn\"]}", 0, false},
                                           {"settings.ini", "", 0, false}, {"stats.ini", "", 0, false},
                                           {"saves/riwc/.bloomoo-states/x.zip", "z", 0, false}}),
                             "x.zip", {"rikn", "riwc"}, d, why));
    CHECK(why.find("does not list") != std::string::npos);
    CHECK_FALSE(sz::readData(sz::writeZip({{".bloomoo-game", "all", 0, false},
                                           {"bloomoo-data.json", "{\"format\":\"bloomoo-data\",\"version\":1,\"games\":[\"rikn\"]}", 0, false},
                                           {"settings.ini", "", 0, false}, {"stats.ini", "", 0, false},
                                           {"saves/rikn/.bloomoo-states/sub/x.zip", "z", 0, false}}),
                             "x.zip", {"rikn"}, d, why));

    // save all data and load it back: the slots with it, the games the zip covers only; and a game's menu's download
    // and load of its own
    const Game* rikn = findGame("rikn");
    const Game* rikwa = findGame("rikwa");
    if (!rikn || !rikwa || !rikn->built || !rikwa->built) return;
    std::string root = tmpDir("states");
    setDesktopSaveRoot(root);
    const char* was = std::getenv("BLOOMOO_SETTINGS");
    std::string keepEnv = was ? was : "";
    setenv("BLOOMOO_SETTINGS", (root + "/settings.ini").c_str(), 1);
    Settings keep = settings();
    put(packedSaveDir(*rikn) + "a.dta", "a");
    put(packedSaveDir(*rikwa) + "b.dta", "b");
    ss::Slot sl;
    for (int i = 0; i < 3; i++) REQUIRE(ss::put(packedStateDir(*rikn), slotZip("rikn", 1762950000 + i * 60, "R" + std::to_string(i)), sl, why));
    REQUIRE(ss::put(packedStateDir(*rikwa), slotZip("rikwa", 1762960000, "W"), sl, why));
    std::string answer;
    setDialogHook([&](bool, const std::string&) { return answer; });
    {
        DataMenu dm(builtGames());
        const std::string zip = dm.pack(1762970000);
        auto mm = names(zip);
        int rs = 0;
        for (auto& [n, x] : mm) rs += n.rfind("saves/rikn/.bloomoo-states/", 0) == 0 && n.size() > 27;
        CHECK(rs == 3);
        MESSAGE("all data with 4 states (64 x 48 thumbs none): " << zip.size() << " bytes");
        // everything changes, then the zip comes back: the slots as they were
        for (auto& s : ss::list(packedStateDir(*rikn))) ss::remove(s);
        REQUIRE(ss::put(packedStateDir(*rikn), slotZip("rikn", 1, "NEW"), sl, why));
        sz::Data data;
        REQUIRE(sz::readData(zip, "x.zip", {"rikn", "rikwa"}, data, why));
        REQUIRE(dm.apply(data, why));
        auto back = ss::list(packedStateDir(*rikn));
        REQUIRE(back.size() == 3);
        CHECK(back[0].scene == "R2");
        CHECK(back[0].name == "rikn-state-" + ss::stamp(1762950120) + ".zip");
        CHECK(ss::list(packedStateDir(*rikwa)).size() == 1);
        // an older zip (no states): the slots stay
        REQUIRE(sz::readData(sz::packData({{"rikn", {}}}, "", "", 0), "x.zip", {"rikn"}, data, why));
        REQUIRE(dm.apply(data, why));
        CHECK(ss::list(packedStateDir(*rikn)).size() == 3);
    }
    {
        // a game's menu: its download has its slots; a load of a zip of it with others replaces them, rikn's stay
        TileMenu tm(*rikwa);
        tm.tick(1000);
        auto rows = tm.rows();
        answer = root + "/w";
        rows[2].act();
        tm.tick(1010);
        auto mm = names(get(root + "/w.zip"));
        CHECK(mm.count(".bloomoo-states/rikwa-state-" + ss::stamp(1762960000) + ".zip"));
        sz::GameStates two{true, {{"2025-01-01_00-00-00.zip", slotZip("rikwa", 5, "X"), 0}, {"2025-01-01_00-00-01.zip", slotZip("rikwa", 6, "Y"), 0}}};
        put(root + "/in.zip", sz::packGame({{"b.dta", "c", 0}}, "rikwa", 0, {}, &two));
        answer = root + "/in.zip";
        rows[3].act();
        tm.tick(1020);
        if (tm.page().importPending) rows[3].act();
        auto l = ss::list(packedStateDir(*rikwa));
        REQUIRE(l.size() == 2);
        CHECK(l[0].scene == "Y");
        CHECK(ss::list(packedStateDir(*rikn)).size() == 3);
    }
    setDialogHook(nullptr);
    setDesktopSaveRoot("");
    settings() = keep;
    if (was) setenv("BLOOMOO_SETTINGS", keepEnv.c_str(), 1);
    else unsetenv("BLOOMOO_SETTINGS");
    fs::remove_all(root);
}
