// platform/hostpath.h: sdl's utf-8 paths against the system's own, and a name found in a folder whatever its case
// (a raw game folder on a linux disk keeps the case its copy came with)
#include <doctest.h>

#include "engine/game.h"
#include "platform/games.h"
#include "platform/hostpath.h"

#include <filesystem>
#include <fstream>

using namespace bloomoo;
namespace fs = std::filesystem;

namespace {
// a fresh folder under the test's temp folder
std::string freshDir(const char* name) {
    fs::path p = fs::temp_directory_path() / ("bloomoo-hostpath-" + std::string(name));
    fs::remove_all(p);
    fs::create_directories(p);
    return p.string();
}
void touch(const fs::path& p) { std::ofstream(p, std::ios::binary) << "x"; }
}

TEST_CASE("hostpath: sdl's paths") {
    CHECK(platform::fromSdlPath(nullptr) == "");
    CHECK(platform::fromSdlPath("") == "");
#ifndef _WIN32
    // utf-8 on both sides: the bytes as they are
    const char* name = "/Users/Micha\xc5\x82/Zapisy gier/";
    CHECK(platform::fromSdlPath(name) == name);
    CHECK(platform::toSdlPath(name) == name);
#endif
    CHECK(platform::toSdlPath(platform::fromSdlPath("C:\\Gry\\Reksio\\")) == "C:\\Gry\\Reksio\\");
}

TEST_CASE("hostpath: a name in any case") {
    std::string dir = freshDir("nocase");
    touch(fs::path(dir) / "REX5.EXE");
    fs::create_directories(fs::path(dir) / "Dane");
    // as the disk spells it, the name as given first
    CHECK(platform::nameNoCase(dir, "REX5.EXE") == "REX5.EXE");
    std::string found = platform::nameNoCase(dir, "Rex5.exe");
    // a disk that does not tell the cases apart answers to the name as given
    CHECK((found == "REX5.EXE" || found == "Rex5.exe"));
    CHECK(fs::is_regular_file(fs::path(dir) / found));
    CHECK(!platform::nameNoCase(dir, "dane").empty());
    CHECK(platform::nameNoCase(dir, "rex5.ex") == "");
    CHECK(platform::nameNoCase(dir, "rex5.exe2") == "");
    CHECK(platform::nameNoCase(dir + "/none", "Rex5.exe") == "");
    fs::remove_all(dir);
}

TEST_CASE("hostpath: a raw game folder is known by its exe in any case") {
    std::string dir = freshDir("rawgame");
    CHECK(engine::gameOfData(dir) == "");
    CHECK(platform::gameOfFolder(dir) == nullptr);
    touch(fs::path(dir) / "REX5.EXE");
    CHECK(engine::gameOfData(dir) == "rikwa");
    if (const platform::Game* g = platform::findGame("rikwa"); g && g->built) {
        REQUIRE(platform::gameOfFolder(dir) != nullptr);
        CHECK(platform::gameOfFolder(dir)->key == "rikwa");
    }
    // a folder of that name is not the exe
    std::string dir2 = freshDir("rawgame2");
    fs::create_directories(fs::path(dir2) / "nemo.exe");
    CHECK(platform::gameOfFolder(dir2) == nullptr);
    fs::remove_all(dir);
    fs::remove_all(dir2);
}

TEST_CASE("hostpath: a folder of a name outside ascii, utf-8 both ways") {
    // "Gry Michała i Żółw": no code page has every letter of it but 1250, and the windows 7 build's libc++ reads a
    // narrow path in the ansi one (wine's 1252 here): hostFsPath and hostPathText keep it utf-8
    const std::string top = freshDir("utf8");
    const std::string dir = top + "/Gry Micha\xc5\x82\x61 i \xc5\xbb\xc3\xb3\xc5\x82w";
    std::error_code ec;
    CHECK(fs::create_directories(platform::hostFsPath(dir), ec));
    CHECK(platform::hostPathText(platform::hostFsPath(dir)) == dir);
    const std::string file = dir + "/save.dat";
    if (std::FILE* f = platform::openHostFile(file, "wb")) {
        std::fputs("x", f);
        std::fclose(f);
    }
    CHECK(fs::is_regular_file(platform::hostFsPath(file)));
    CHECK(platform::nameNoCase(dir, "SAVE.DAT") != "");
    std::time_t date = 0;
    CHECK(platform::hostFileDate(file, date));
    int n = 0;
    for (auto& e : fs::directory_iterator(platform::hostFsPath(top), ec)) {
        CHECK(platform::hostPathText(e.path().filename()) == dir.substr(top.size() + 1));
        CHECK(platform::hostPathGeneric(e.path().filename()) == dir.substr(top.size() + 1));
        n++;
    }
    CHECK(n == 1);
    fs::remove_all(platform::hostFsPath(top), ec);
}
