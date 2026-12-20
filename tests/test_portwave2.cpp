// port wave 2: dll engine functions no script of RiKN or RiKwA reaches, ported 1:1
#include <doctest.h>

#include "engine/bigfile.h"
#include "engine/filesender.h"
#include "engine/memstorage.h"
#include "gfx/bicubic.h"
#include "objects/behaviour.h"
#include "objects/image.h"
#include "objects/sequence.h"
#include "platform/vfs.h"
#include "script/cnv.h"

#include <csignal>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <functional>
#include <string>

#ifndef _WIN32
#include <sys/wait.h>
#include <unistd.h>
#endif

using namespace bloomoo;

namespace {
#ifndef _WIN32
bool abortsStrict(const std::function<void()>& fn) {
    std::fflush(stdout);
    std::fflush(stderr);
    pid_t pid = fork();
    if (pid == 0) {
        std::signal(SIGABRT, SIG_DFL);
        std::freopen("/dev/null", "w", stderr);
        std::freopen("/dev/null", "w", stdout);
        objects::strictMode() = true;
        fn();
        _exit(0);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return WIFSIGNALED(st) && WTERMSIG(st) == SIGABRT;
}
#endif

struct Guarded {
    bool was = objects::strictMode();
    Guarded() { objects::strictMode() = false; }
    ~Guarded() { objects::strictMode() = was; }
};

void saves(const char* tag) {
    auto dir = std::filesystem::temp_directory_path() / tag;
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
    platform::vfs().putDir("t");
}

void p32(std::string& s, uint32_t v) {
    for (int i = 0; i < 4; i++) s += (char)((v >> (8 * i)) & 0xff);
}
void p64(std::string& s, uint64_t v) {
    p32(s, (uint32_t)v);
    p32(s, (uint32_t)(v >> 32));
}
void pstr(std::string& s, const std::string& t) {
    p32(s, (uint32_t)t.size());
    s += t;
}
}  // namespace

TEST_CASE("CBigFile::Create N 0x100f2470: the TOC from prepareTOC / fillTOC, save_entry, save_entry_contents") {
    Guarded g;
    saves("bloomoo_test_pw2_bigfile");
    platform::vfs().put("bf/a.txt", "abc");
    platform::vfs().put("bf/s/b.txt", "12345");
    engine::BigFile b(false);
    REQUIRE(b.create("bf", "NAME", "t\\out.bf"));
    REQUIRE(b.toc);
    // the counts: two files, one folder, 8 bytes; the TOC size: 2 + 0xc, 0x24, 5 + 0x14, 1 + 0xc,
    // 5 + 0x14, then the name's 4 + 1
    CHECK(b.toc->files == 2);
    CHECK(b.toc->dirs == 1);
    CHECK(b.toc->totalSize == 8);
    CHECK(b.tocSize == 14 + 0x24 + 25 + 13 + 25 + 5);
    CHECK(b.toc->folder == "\\");
    CHECK(engine::BigFile::getFullPath2(b.toc->root->sub[0]) == "bf\\s\\");
    std::string want;
    pstr(want, "NAME");
    pstr(want, "\\");
    p32(want, 8);
    p64(want, 0);
    p64(want, 0);
    p32(want, 2);
    p32(want, 1);
    // the root, its folder first (save_entry recurses before the files), offsets from the TOC size
    pstr(want, "bf");
    p32(want, 1);
    p32(want, 1);
    pstr(want, "s");
    p32(want, 1);
    p32(want, 0);
    pstr(want, "b.txt");
    p32(want, 118);
    p64(want, 0);
    p32(want, 5);
    pstr(want, "a.txt");
    p32(want, 123);
    p64(want, 0);
    p32(want, 3);
    want += "12345abc";
    auto got = platform::vfs().readPlain("t/out.bf");
    REQUIRE(got);
    CHECK(*got == want);
    // a name longer than the file's name: the guard keeps the whole text
    engine::BigFile c(false);
    REQUIRE(c.create("bf", "LONGERNAME", "t\\o"));
    CHECK(c.toc->name == "LONGERNAME");
}

#ifndef _WIN32
TEST_CASE("CBigFile::Create N 0x100f2470: the TOC name overrun stops under strict") {
    saves("bloomoo_test_pw2_bigfile2");
    platform::vfs().put("bf/a.txt", "abc");
    CHECK(abortsStrict([] {
        engine::BigFile b(false);
        b.create("bf", "LONGERNAME", "t\\o");
    }));
    CHECK_FALSE(abortsStrict([] {
        engine::BigFile b(false);
        b.create("bf", "N", "t\\o");
    }));
}
#endif

namespace {
struct Leaf : objects::SeqNode {
    int type() const override { return 6; }
    void play() override {}
    void stop(bool) override {}
};
#ifndef _WIN32
// strict: the child still runs after a while (the dll's endless loop)
bool hangsStrict(const std::function<void()>& fn) {
    std::fflush(stdout);
    std::fflush(stderr);
    pid_t pid = fork();
    if (pid == 0) {
        std::freopen("/dev/null", "w", stderr);
        objects::strictMode() = true;
        fn();
        _exit(0);
    }
    int st = 0;
    for (int i = 0; i < 30; i++) {
        if (waitpid(pid, &st, WNOHANG) == pid) return false;
        usleep(10000);
    }
    kill(pid, SIGKILL);
    waitpid(pid, &st, 0);
    return true;
}
#endif
}  // namespace

TEST_CASE("CSequencedPlayable::get N 0x100dfcf0: the path walk, its hang and the index before the array") {
    Guarded gd;
    objects::SeqGroup root(nullptr), g(nullptr), z(nullptr);
    Leaf a, l2;
    root.mode = 3;
    root.children = {&a, &g};
    g.mode = 1;
    g.children = {&l2};
    z.mode = 2;
    root.events = {{"e", "2"}, {"F", "21"}, {"Z", "0"}, {"N", "9"}, {"C", ":"}, {"H", "\x80"}};
    // '2' is child 1, the path then empty: the group itself
    CHECK(root.get("E") == &g);
    // '2' then '1' in a mode 1 group: its first child whatever the path says
    CHECK(root.get("f") == &l2);
    // no such event: the path is empty, this playable
    CHECK(root.get("X") == &root);
    // the guards: '0' (index -1), 0x80 (signed, -0xb1), ':' (2, past the two children), '9' (8)
    CHECK(root.get("Z") == &root);
    CHECK(root.get("H") == &root);
    CHECK(root.get("C") == &root);
    CHECK(root.get("N") == &root);
    // mode 2 with no child, mode 0
    z.events = {{"E", "1"}};
    CHECK(z.get("E") == &z);
    z.mode = 0;
    CHECK(z.get("E") == &z);
#ifndef _WIN32
    CHECK(abortsStrict([&] { root.get("Z"); }));
    CHECK(abortsStrict([&] { root.get("H"); }));
    CHECK(hangsStrict([&] { root.get("C"); }));
    CHECK(hangsStrict([&] { root.get("N"); }));
    CHECK(hangsStrict([&] { z.get("E"); }));
    z.mode = 2;
    CHECK(abortsStrict([&] { z.get("E"); }));
    CHECK_FALSE(hangsStrict([&] { root.get("f"); }));
#endif
}

TEST_CASE("CMemStorage N 0x100d6690: put fills the last block, a new block when it is full, copy") {
    Guarded gd;
    engine::MemStorage m(4);
    CHECK(m.count == 1);
    CHECK(m.getDataSize(0) == 0);
    int32_t* slot = m.put("ab", 2);
    CHECK(*slot == 2);
    m.put("cd", 2);
    CHECK(m.count == 1);
    // 4 + 1 is above 4: a second block
    slot = m.put("e", 1);
    CHECK(m.count == 2);
    CHECK(*slot == 1);
    CHECK(m.getTotalSize() == 5);
    CHECK(std::memcmp(m.getBuffer(0), "abcd", 4) == 0);
    uint8_t out[8] = {};
    m.copy(out);
    CHECK(std::memcmp(out, "abcde", 5) == 0);
    // a put larger than a block: a third block, the copy runs past it (the guard grows it)
    m.put("0123456789", 10);
    CHECK(m.count == 3);
    CHECK(m.getDataSize(2) == 10);
    CHECK(std::memcmp(m.getBuffer(2), "0123456789", 10) == 0);
    CHECK(m.getBuffer(3) == nullptr);
    CHECK(m.getDataSize(-1) == 0);
    engine::MemStorage d;
    CHECK(d.blockSize == 0x19000);
#ifndef _WIN32
    CHECK(abortsStrict([] {
        engine::MemStorage s(4);
        s.put("0123456789", 10);
    }));
    CHECK_FALSE(abortsStrict([] {
        engine::MemStorage s(4);
        s.put("0123", 4);
        s.put("4567", 4);
    }));
#endif
}

TEST_CASE("CSequencedPlayable::getAllAnimations N 0x100df9a0, getPosition N 0x100e0020, getBoundingBox N 0x100dff00") {
    Guarded gd;
    objects::SeqGroup root(nullptr), g(nullptr);
    // no animation: (0, 0) and the zero rect
    CHECK(root.getPosition(1) == std::pair<int, int>{0, 0});
    CHECK(root.getPosition(0) == std::pair<int, int>{0, 0});
    gfx::Rect z = root.getBoundingBox(1);
    CHECK((z.x0 == 0 && z.y0 == 0 && z.x1 == 0 && z.y1 == 0));
    // animo event nodes with no animation: null once in the list
    objects::SeqAnimoEvent e1(nullptr, 0), e2(nullptr, 1);
    g.children = {&e2};
    root.children = {&e1, &g};
    auto all = root.getAllAnimations();
    REQUIRE(all.size() == 1);
    CHECK(all[0] == nullptr);
    // a null animation's vtable: the guard gives (0, 0), strict stops
    CHECK(root.getPosition(1) == std::pair<int, int>{0, 0});
    CHECK(root.getPosition(2) == std::pair<int, int>{0, 0});
#ifndef _WIN32
    CHECK(abortsStrict([&] { root.getPosition(1); }));
    CHECK(abortsStrict([&] { root.getBoundingBox(0); }));
#endif
    root.children.clear();
    g.children.clear();
}

TEST_CASE("CFileSender_Manager::add_file N 0x100e45d0: the entry under the next id") {
    saves("bloomoo_test_pw2_sender");
    platform::vfs().put("t/f.bin", "xyz");
    engine::FileSenderManager m;
    int32_t before = engine::FileSenderManager::uniqueId();
    struct Sock : engine::FileSenderSocket {
        void send(const std::string&) override {}
    } sock;
    m.addFile(&sock, 7, "A", "B", "t\\f.bin");
    m.addFile(&sock, 8, "A2", "B2", "t\\none");
    REQUIRE(m.table.size() == 2);
    auto& e = *m.table.at(before + 1);
    CHECK(e.socket == &sock);
    CHECK(e.flags == 7);
    CHECK(e.id == before + 1);
    CHECK((e.a == "A" && e.b == "B" && e.c == "t\\f.bin"));
    REQUIRE(e.file);
    CHECK(*e.file == "xyz");
    CHECK_FALSE(m.table.at(before + 2)->file);
    CHECK(engine::FileSenderManager::uniqueId() == before + 2);
}

TEST_CASE("CMElementCreator::createObject N 0x100da410: a bare CImage for TYPE IMAGE with a FILENAME") {
    script::CnvElement e;
    e.name = "X";
    e.props = {{"TYPE", "IMAGE"}, {"FILENAME", "a.img"}, {"VISIBLE", "FALSE"}};
    auto img = objects::Image::createObject(nullptr, e);
    REQUIRE(img);
    CHECK_FALSE(img->visible);
    e.props = {{"TYPE", "IMAGE"}, {"FILENAME", "a.img"}, {"VISIBLE", "TRUE"}};
    img = objects::Image::createObject(nullptr, e);
    REQUIRE(img);
    CHECK(img->visible);
    e.props = {{"TYPE", "image"}, {"FILENAME", "a.img"}};
    CHECK_FALSE(objects::Image::createObject(nullptr, e));
    e.props = {{"TYPE", "IMAGE"}, {"FILENAME", ""}};
    CHECK_FALSE(objects::Image::createObject(nullptr, e));
}

TEST_CASE("the 565 bicubic helper N 0x100c0100: the t = 0 pass gives the pixels back, _ftol2 truncates") {
    float w[4];
    gfx::bicubicWeights(0.0f, w);
    CHECK(w[0] == 0.0f);
    CHECK(w[1] == 1.0f);
    CHECK(w[2] == 0.0f);
    CHECK(w[3] == 0.0f);
    // 3 x 2 pixels: a field / 31.0 as a float, times 31.0, can land below the integer
    std::vector<uint16_t> px, out;
    std::vector<uint8_t> al, outA;
    for (int i = 0; i < 6; i++) {
        px.push_back((uint16_t)((i * 5) << 11 | (i * 11) << 5 | (i * 6)));
        al.push_back((uint8_t)(i * 50));
    }
    gfx::bicubic565(3, 2, px.data(), al.data(), out, outA);
    REQUIRE(out.size() == 6);
    REQUIRE(outA.size() == 6);
    auto f = [](int v, double d) { return (int)(int64_t)((double)(float)((double)v / d) * d); };
    for (int i = 0; i < 6; i++) {
        uint16_t p = px[i];
        int want = ((f(p >> 11, 31.0) << 6 | f((p >> 5) & 0x3f, 63.0)) << 5 | f(p & 0x1f, 31.0)) & 0xffff;
        CHECK(out[i] == want);
        CHECK(outA[i] == (uint8_t)(int32_t)((double)(float)((double)al[i] / 255.0) * 255.0));
    }
    // no alpha: the alpha out untouched
    std::vector<uint8_t> keep = {9};
    gfx::bicubic565(3, 2, px.data(), nullptr, out, keep);
    CHECK(keep.size() == 1);
}
