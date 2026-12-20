// risp-coll2: 6.1's CBigFile (engine/bigfile_risp.h), checked against PIKLib61's open 0x1000f9b0, ChDir 0x100100a0,
// FileExists 0x10010860, GetCurrentDirectoryA 0x10010210 and close 0x1000fbf0; CMC_System_Runner 0x1003e310's string
// getters and GETDAYOFWEEK, CXArchive::operator<<(CXString) 0x1000e200, CXRect::sub 0x1004b460, CXArray::insertAt
// 0x10063d60 and CResourcesManager::insertAt 0x1004da30 on risp's row
#include <doctest.h>

#include "engine/bigfile_risp.h"
#include "engine/filedead.h"
#include "engine/game.h"
#include "engine/game_coll_riu.h"
#include "engine/xvalues.h"
#include "objects/archive.h"
#include "objects/container.h"
#include "objects/system.h"
#include "script/interp.h"
#include "objects/behaviour.h"
#include "platform/vfs.h"

#include <cstdio>
#include <filesystem>
#include <cstdint>
#include <functional>
#include <string>
#ifndef _WIN32
#include <sys/wait.h>
#include <unistd.h>
#endif

using namespace bloomoo;

namespace {

struct RispGame {
    engine::GameProfile row = engine::rispRow();
    const engine::GameProfile* was = engine::swapGame(&row);
    ~RispGame() { engine::swapGame(was); }
};

// a fresh save folder for the vfs writes of a case (test_portwave2's saves)
void saves(const char* tag) {
    auto dir = std::filesystem::temp_directory_path() / tag;
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
}

void p32(std::string& s, int32_t v) {
    for (int i = 0; i < 4; i++) s.push_back((char)(((uint32_t)v >> (8 * i)) & 0xff));
}
void p64(std::string& s, int64_t v) {
    for (int i = 0; i < 8; i++) s.push_back((char)(((uint64_t)v >> (8 * i)) & 0xff));
}
void pstr(std::string& s, const std::string& t) {
    p32(s, (int32_t)t.size());
    s += t;
}

// a big file: the root "\" holds Top.TXT and the folder Dir; Dir holds Sub (empty) and In.dat
std::string bigFileBytes() {
    std::string s;
    pstr(s, "NAME");
    pstr(s, "\\");
    p32(s, 8);
    p64(s, 0);
    p64(s, 0);
    p32(s, 2);
    p32(s, 2);
    pstr(s, "\\");  // the root: name, files, folders
    p32(s, 1);
    p32(s, 1);
    pstr(s, "Dir");
    p32(s, 1);
    p32(s, 1);
    pstr(s, "Sub");
    p32(s, 0);
    p32(s, 0);
    pstr(s, "In.dat");  // Dir's file: name, offset, int64, size
    p32(s, 200);
    p64(s, 0);
    p32(s, 5);
    pstr(s, "Top.TXT");
    p32(s, 100);
    p64(s, 0);
    p32(s, 3);
    return s;
}

#ifndef _WIN32
// runs fn in a child with strict mode on; true when it aborted (strictCrash)
bool strictStops(const std::function<void()>& fn) {
    std::fflush(nullptr);
    pid_t pid = fork();
    if (pid == 0) {
        std::freopen("/dev/null", "w", stderr);
        std::freopen("/dev/null", "w", stdout);
        objects::strictMode() = true;
        fn();
        _exit(0);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return WIFSIGNALED(st);
}
#endif

}  // namespace

TEST_CASE("risp-coll2: CBigFile ctors 0x1000fc50 / 0x1000fcd0 and open 0x1000f9b0") {
    saves("bloomoo_test_risp_coll2a");
    engine::BigFileRisp none(true);
    CHECK(none.verbose);
    CHECK(none.file == nullptr);
    CHECK(none.toc == nullptr);
    CHECK(none.fileName.empty());
    // no such file: no TOC, no file, the name not kept, true
    engine::BigFileRisp miss("risp_coll2_no.bf", false);
    CHECK(miss.file == nullptr);
    CHECK(miss.toc == nullptr);
    CHECK(miss.fileName.empty());
    CHECK(miss.open("risp_coll2_no.bf"));
    platform::vfs().put("risp_coll2.bf", bigFileBytes());
    engine::BigFileRisp b("risp_coll2.bf", false);
    REQUIRE(b.toc);
    CHECK(b.fileName == "risp_coll2.bf");
    CHECK(b.toc->name == "NAME");
    CHECK(b.toc->files == 2);
    CHECK(b.cur == b.toc->root);
    REQUIRE(b.file);
    CHECK(b.Tell() == 0);  // Seek(0, 0)
    CHECK(b.GetSize("Dir\\in.dat") == 5);
    CHECK(b.SeekName("\\top.txt") == 100);
}

TEST_CASE("risp-coll2: CBigFile::ChDir 0x100100a0 walks the tokens, FileExists 0x10010860") {
    saves("bloomoo_test_risp_coll2b");
    platform::vfs().put("risp_coll2b.bf", bigFileBytes());
    engine::BigFileRisp b("risp_coll2b.bf", false);
    REQUIRE(b.toc);
    engine::BigFileEntry* root = b.toc->root;
    engine::BigFileEntry* dir = root->sub[0];
    engine::BigFileEntry* sub = dir->sub[0];
    CHECK(b.ChDir("dir\\SUB") == 0);
    CHECK(b.cur == sub);
    CHECK(b.ChDir("..\\..") == 0);
    CHECK(b.cur == root);
    // a token that fails puts the folder back
    CHECK(b.ChDir("dir\\nope") == -1);
    CHECK(b.cur == root);
    b.cur = sub;
    CHECK(b.ChDir("\\dir") == 0);  // from the root
    CHECK(b.cur == dir);
    // "\\" alone: the root, then the whole name as its token, which no folder has: -1, the folder back
    CHECK(b.ChDir("\\") == -1);
    CHECK(b.cur == dir);
    CHECK(b.ChDir("") == 0);
    CHECK(b.cur == dir);
    // FileExists: the folders walked until a token fails, that token the name; the folder restored
    b.cur = sub;
    CHECK(b.FileExists("\\top.txt"));
    CHECK(b.FileExists("\\DIR\\in.DAT"));
    CHECK_FALSE(b.FileExists("\\dir\\sub"));  // every token a folder: the whole name against Sub's files
    CHECK(b.cur == sub);
    b.cur = dir;
    CHECK(b.FileExists("in.dat"));  // no '\\': the current folder
    CHECK(b.FileExists("..\\Top.txt"));
    CHECK(b.cur == dir);
}

TEST_CASE("risp-coll2: CBigFile::GetCurrentDirectoryA 0x10010210, close 0x1000fbf0 deletes the file") {
    saves("bloomoo_test_risp_coll2c");
    platform::vfs().put("risp_coll2c.bf", bigFileBytes());
    engine::BigFileRisp b("risp_coll2c.bf", false);
    REQUIRE(b.toc);
    CHECK(b.GetCurrentDirectoryA().empty());  // the root: the TOC's folder text "\\", its last '\\' cut
    REQUIRE(b.ChDir("dir\\sub") == 0);
    CHECK(b.GetCurrentDirectoryA() == "Dir\\Sub");
    b.close();
    CHECK(b.toc == nullptr);
    CHECK(b.file == nullptr);
    engine::BigFileRisp none(false);
    CHECK(none.GetCurrentDirectoryA().empty());
#ifndef _WIN32
    CHECK(strictStops([] {
        engine::BigFileRisp x(false);
        x.GetCurrentDirectoryA();
    }));
#endif
}

TEST_CASE("risp-coll2: CMC_System_Runner 0x1003e310: GETDATESTRING, GETDAYOFWEEK, GETTIMESTRING") {
    RispGame risp;
    auto was = objects::SystemObj::now();
    objects::SystemObj::now() = [] { return (std::time_t)1794492309; };  // 2026-11-12 14:05:09 utc, a thursday
    objects::Container scene(nullptr, "S", objects::TScene);
    objects::SystemObj sys(&scene);
    script::Ctx ctx;
    ctx.cont = &scene;
    script::Args none;
    // "%d/%s/%d": mday + 2, the CXString vtable's bytes 90 70, the name pointer read as 0
    CHECK(sys.call(ctx, "GETDATESTRING", none).toStr() == "14/\x90p/0");
    CHECK(sys.call(ctx, "GETDAYOFWEEK", none).toInt() == 5);  // wday + 1
    CHECK(sys.call(ctx, "GETDAY", none).toInt() == 13);
    CHECK(sys.call(ctx, "GETTIMESTRING", none).toStr() == std::string(1, (char)14));
    CHECK(sys.call(ctx, "GETMONTHSTRING", none).toStr() == "Grudzien");  // mon + 1
    objects::SystemObj::now() = [] { return (std::time_t)1794441600; };  // 00:00
    CHECK(sys.call(ctx, "GETTIMESTRING", none).toStr().empty());
    objects::SystemObj::now() = was;
}

TEST_CASE("risp-coll2: CXArchive::operator<<(CXString) 0x1000e200 writes one length byte") {
    {
        RispGame risp;
        objects::XArchive ar;
        ar.putString("abc");
        CHECK(ar.data == std::string("\x03" "abc", 4));
        objects::XArchive big;
        big.putString(std::string(0x102, 'x'));  // 0x102 & 0xff: two bytes of it
        CHECK(big.data == std::string("\x02" "xx", 3));
    }
    objects::XArchive other;
    other.putString("abc");
    CHECK(other.data.size() == 7);  // the other games: four length bytes
}

TEST_CASE("risp-coll2: CXRect::sub 0x1004b460 is riu's, CXArray::insertAt 0x10063d60, CResourcesManager::insertAt 0x1004da30") {
    RispGame risp;
    const engine::XRect s(0, 0, 10, 10), o(2, 2, 5, 5);
    const auto got = s.sub(o);
    const auto want = engine::xrectSubRiu(s, o);
    REQUIRE(got.size() == want.size());
    for (size_t i = 0; i < got.size(); i++) {
        CHECK(got[i].l == want[i].l);
        CHECK(got[i].t == want[i].t);
        CHECK(got[i].r == want[i].r);
        CHECK(got[i].b == want[i].b);
    }
    engine::XArraySlots a(4, 0.75f);
    int x = 1, y = 2, z = 3;
    a.insertAt(0, &x);
    a.insertAt(1, &y);
    a.insertAt(-1, &z);  // getRealPosition: the count - 1
    CHECK(a.count == 3);
    CHECK(a.slots[0] == &x);
    CHECK(a.slots[1] == &z);
    CHECK(a.slots[2] == &y);
    engine::ResourcesManager m;
    int res = 0;
    CHECK(m.insertAt("", &res, 0) == nullptr);
    engine::ResourceEntry* e = m.insertAt("Dane.ABC", &res, 0);
    REQUIRE(e);
    CHECK(e->name == "dane.abc");
    CHECK(e->uses == 0);
    CHECK(m.entries.count == 1);
}
