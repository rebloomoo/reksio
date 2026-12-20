#include <doctest.h>

#include "engine/game.h"
#include "engine/paths.h"
#include "objects/archive.h"
#include "platform/vfs.h"

#include <filesystem>

using namespace bloomoo;

TEST_CASE("names fold case as NTFS does on a cp1250 system, not only A-Z") {
    // "\xa3" is the capital L with stroke, "\xb3" its small letter; "\xa5" / "\xb9" the A with ogonek
    CHECK(platform::Vfs::normalize("ZAPIS_\xa3\xa5.DTA") == "zapis_\xb3\xb9.dta");
    CHECK(platform::Vfs::normalize("\x8c\x8f\xaf\xc6\xca\xd1\xd3") == "\x9c\x9f\xbf\xe6\xea\xf1\xf3");
    // the multiplication sign and sharp s have no other case
    CHECK(platform::Vfs::normalize("\xd7\xdf") == "\xd7\xdf");
}

TEST_CASE("CFile::getPath: N takes a ':' at [1] for a full name, W a ':' anywhere; the first try that opens") {
    // CFile::getPath N 0x100f61c0 / W 0x100f64a0
    auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_getpath";
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
    REQUIRE(platform::vfs().put("dane/s/a.jpg", "j"));
    REQUIRE(platform::vfs().put("dane/s/xy:dane/b.jpg", "k"));
    REQUIRE(platform::vfs().put("dane/b.jpg", "root"));
    CHECK(engine::getPath("A.JPG", "dane/s") == "dane/s/a.jpg");
    CHECK(engine::getPath("NONE.JPG", "dane/s") == "");
    CHECK(engine::getPath("C:\\GRA\\A.JPG", "dane/s") == "");
    // N: a ':' further on is a relative name
    CHECK(engine::getPath("xy:Dane\\b.jpg", "dane/s") == "dane/s/xy:dane/b.jpg");
    REQUIRE(engine::setGame("rikwa"));
    // W: the name is full, getLocalPath finds "Dane" in it: the root's
    CHECK(engine::getPath("xy:Dane\\b.jpg", "dane/s") == "dane/b.jpg");
    CHECK(engine::getPath("A.JPG", "dane/s") == "dane/s/a.jpg");
    engine::setGame("rikn");
}

TEST_CASE("CXArchive::CopyFileA: the whole file into the archive's file, nothing when it does not open") {
    // N 0x100f0830 (stub 0x10006389)
    auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_xarchive";
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
    REQUIRE(platform::vfs().put("dane/f.bin", std::string("ab\0c", 4)));
    objects::XArchive a;
    a.putInt(1);
    a.copyFile("F.BIN", "dane");
    CHECK(a.data == std::string("\x01\0\0\0ab\0c", 8));
    a.copyFile("NONE.BIN", "dane");
    CHECK(a.data.size() == 8);
}

TEST_CASE("path resolution rules") {
    CHECK(engine::containerDir("GAME\\PRZYGODA\\START") == "dane/game/przygoda/start");
    CHECK(engine::resolveFile("$COMMON\\HELP_KEYB_MOUSE.ANN", "dane/game/przygoda") == "common/help_keyb_mouse.ann");
    CHECK(engine::resolveFile("$\\COMMON\\PIXEL.ANN", "x") == "common/pixel.ann");
    CHECK(engine::resolveFile("G_FADE.ANN", "dane/game/przygoda") == "dane/game/przygoda/g_fade.ann");
    CHECK(engine::resolveFile("WYSPA\\POD3.ANN", "dane/game/przygoda/arcade") == "dane/game/przygoda/arcade/wyspa/pod3.ann");
}

TEST_CASE("W CFile::Open: a name still starting with ~ after resolveFileName, cut, on a fixed drive or through getLocalPath") {
    // CFile::Open W 0x100f68f0, CPath::resolveFileName W 0x100fb5f0, CFile::getLocalPath W 0x100f5410
    REQUIRE(engine::setGame("rikwa"));
    const std::string d = "dane/game/s";
    CHECK(engine::resolveFile("~X.DTA", d) == "dane/game/s/x.dta");
    // "~$..." is no "$" name for resolveFileName; getLocalPath finds COMMON in it: the root's
    CHECK(engine::resolveFile("~$COMMON\\SAVE\\A.DTA", d) == "common/save/a.dta");
    // no folder name in it: the current folder, "$" and all
    CHECK(engine::resolveFile("~$SAVE\\A.DTA", d) == "dane/game/s/$save/a.dta");
    CHECK(engine::resolveFile("~Dane\\GAME\\X", d) == "dane/game/x");
    // "Dane" is looked for as written, WAVS upper cased
    CHECK(engine::resolveFile("~xDANE\\Q", d) == "dane/game/s/xdane/q");
    CHECK(engine::resolveFile("~sfx\\wavs\\Q", d) == "wavs/q");
    // a name whose first letter is the fixed drive's (isHdd): taken as it is
    CHECK(engine::resolveFile("~COMMON\\X", d) == "dane/game/s/common/x");
    // with "?" resolveFileName builds the full path first: the ~ stays in it
    CHECK(engine::resolveFile("~a?b", d) == "dane/game/s/~a/b");
    engine::setGame("rikn");
    // N has no ~ branch
    CHECK(engine::resolveFile("~X.DTA", d) == "dane/game/s/~x.dta");
    CHECK(engine::resolveFile("~$COMMON\\A", d) == "dane/game/s/~$common/a");
}

#ifdef BLOOMOO_GAME_DIR
TEST_CASE("vfs scans a raw game folder") {
    platform::Vfs v;
    REQUIRE(v.mount(BLOOMOO_GAME_DIR));
    CHECK(v.exists("DANE\\GAME\\GAME.CNV"));
    CHECK(v.exists("common/cursor.ann"));
    CHECK(!v.exists("nope.txt"));
    auto d = v.read("dane/application.def");
    REQUIRE(d.has_value());
    CHECK(d->size() > 100);
    auto l = v.list("common/classes");
    CHECK(l.size() == 10);
}
#endif
