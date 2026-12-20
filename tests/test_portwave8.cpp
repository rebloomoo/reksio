// port wave 8: the dead dll rows waves 5 and 6 left (CFolder, the compressors, the resources
// manager's insertAt, CXRect::sub, net's socket, peer, client and file receiver rows); no script of
// RiKN or RiKwA reaches any of them. each case from the listings
#include <doctest.h>

#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <functional>
#include <map>
#include <set>

#include "engine/filereceiver.h"
#include "engine/folder.h"
#include "engine/xvalues.h"
#include "formats/compression.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "objects/internet.h"
#include "objects/net.h"
#include "objects/xsocket.h"

using namespace bloomoo;

namespace {

// runs fn in a child with strict mode on; true when it aborted (strictCrash)
[[maybe_unused]] bool strictStops(const std::function<void()>& fn) {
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

}  // namespace

TEST_CASE("CXRect::sub N 0x100fbf00 and addRect N 0x100fbe80") {
    using engine::XRect;
    // apart: Common is empty
    CHECK(XRect(0, 0, 10, 10).sub(XRect(20, 20, 30, 30)).empty());
    // o inside: the c2a6 case, four pieces, the left strip below the top-left one is not among them
    auto in = XRect(0, 0, 10, 10).sub(XRect(2, 2, 5, 5));
    REQUIRE(in.size() == 4);
    CHECK(in[0] == XRect(0, 0, 2, 2));
    CHECK(in[1] == XRect(2, 0, 10, 2));
    CHECK(in[2] == XRect(2, 5, 10, 10));
    CHECK(in[3] == XRect(5, 2, 10, 5));
    // o over the left half: the c395 case
    auto left = XRect(0, 0, 10, 10).sub(XRect(-5, -5, 5, 15));
    REQUIRE(left.size() == 1);
    CHECK(left[0] == XRect(5, 0, 10, 10));
    // o over the top-left corner: the c045 case
    auto corner = XRect(2, 2, 10, 10).sub(XRect(0, 0, 5, 5));
    REQUIRE(corner.size() == 2);
    CHECK(corner[0] == XRect(2, 5, 10, 10));
    CHECK(corner[1] == XRect(5, 2, 10, 5));
    // addRect skips an empty or inverted rect
    std::vector<XRect> a;
    engine::addRect(a, 0, 0, 0, 5);
    engine::addRect(a, 0, 5, 3, 5);
    engine::addRect(a, 0, 0, 3, 5);
    REQUIRE(a.size() == 1);
    CHECK(a[0] == XRect(0, 0, 3, 5));
}

TEST_CASE("CXArray::insertAt N 0x1002c9c0 and CResourcesManager::insertAt N 0x100dee10") {
    int p1, p2, p3, q, r;
    engine::XArraySlots a(4, 0.75f);
    a.add(&p1);
    a.add(&p2);
    CHECK(a.capacity() == 4);
    a.insertAt(3, &p3);  // 4 * 0.75 = 3, not below 3: no grow
    CHECK(a.capacity() == 4);
    CHECK(a.count == 3);
    // the whole buffer moves: the pointer in the last slot is lost
    a.insertAt(0, &q);
    CHECK(a.count == 4);
    CHECK(a.slots[0] == &q);
    CHECK(a.slots[1] == &p1);
    CHECK(a.slots[2] == &p2);
    CHECK(a.slots[3] == nullptr);
    // 3 < 4: doubleSize, then slot 4
    a.insertAt(4, &r);
    CHECK(a.capacity() == 8);
    CHECK(a.slots[4] == &r);
    CHECK(a.count == 5);
    // add grows once the count passes capacity * factor
    engine::XArraySlots b(2, 0.75f);
    b.add(&p1);
    CHECK(b.capacity() == 2);
    b.add(&p2);
    CHECK(b.capacity() == 4);
    // a capacity of 0 never grows: the dll spins
    CHECK(strictStops([] {
        engine::XArraySlots z(0, 0.75f);
        int x;
        z.insertAt(1, &x);
    }));
    CHECK(strictStops([] {
        engine::XArraySlots z(4, 0.75f);
        int x;
        z.insertAt(-1, &x);
    }));

    engine::ResourcesManager m;
    int res;
    engine::ResourceEntry* e = m.insertAt("A.ANN", &res, 5);
    CHECK(e->name == "A.ANN");
    CHECK(e->resolver == &res);
    CHECK(e->uses == 1);
    CHECK(m.entries.capacity() == 0x65);
    CHECK(m.entries.count == 1);
    CHECK(m.entries.slots[5] == e);
    CHECK(m.entries.slots[0] == nullptr);
}

namespace {
// a folder world for the tests: the calls are recorded, nothing reaches the OS
struct FakeFolderOs : engine::FolderOs {
    std::string cwd = "C:\\GAME";
    std::vector<std::string> chdirs, masks;
    std::vector<engine::FindData> entries;
    size_t next = 0;
    int chdir(const std::string& d) override {
        chdirs.push_back(d);
        return 0;
    }
    std::optional<std::string> getCurrentDirectoryA(uint32_t n) override {
        if (cwd.size() + 1 > n) return std::nullopt;
        return cwd;
    }
    intptr_t findFirst(const std::string& m, engine::FindData& d) override {
        masks.push_back(m);
        next = 0;
        if (entries.empty()) return -1;
        d = entries[next++];
        return 7;
    }
    int findNext(intptr_t h, engine::FindData& d) override {
        // a handle that is no open search, 0 among them: -1
        if (h != 7 || next >= entries.size()) return -1;
        d = entries[next++];
        return 0;
    }
};
}  // namespace

TEST_CASE("CFolder N 0x100f6c70..0x100f7de0 with CFile chDir, getCurrentDirectory, findFirst") {
    FakeFolderOs os;
    // no window: GetCurrentDirectoryA as it is; a window: CFile::getCurrentDirectory adds the '\'
    engine::Folder f0(nullptr, os);
    CHECK(f0.getPath() == "C:\\GAME");
    int w;
    engine::Folder f(&w, os);
    CHECK(f.getPath() == "C:\\GAME\\");
    os.cwd = "C:\\";
    CHECK(engine::fileGetCurrentDirectory(os) == "C:\\");
    // a folder longer than 255 bytes leaves the stack buffer
    os.cwd = std::string(300, 'a');
    CHECK(strictStops([&] { engine::fileGetCurrentDirectory(os); }));
    CHECK(engine::fileGetCurrentDirectory(os) == "\\");

    // back: +0x54 is empty, no chdir
    f.back();
    CHECK(os.chdirs.empty());
    f.GoStart();
    CHECK(f.current == "C:\\GAME\\");
    CHECK(os.chdirs.back() == "C:\\GAME\\");
    // GoUp: chdir(".."), +0x24 cut at its last '\', the type of what is left
    f.current = "C:\\A.B\\C";
    script::XStr t = f.GoUp();
    CHECK(os.chdirs.back() == "..");
    CHECK(f.current == "C:\\A.B");
    CHECK(t.text == "B");
    CHECK(t.len == 1);
    f.current = "NOSLASH";
    CHECK(strictStops([&] { f.GoUp(); }));

    // GetFolderType: '+' takes the rest after it, a '.' last gives the NUL, one long
    using engine::Folder;
    CHECK(Folder::GetFolderType(script::xOf("x.+yz")).text == "yz");
    CHECK(Folder::GetFolderType(script::xOf("x.+")).text == "");
    CHECK(Folder::GetFolderType(script::xOf("x.+")).len == 0);
    script::XStr nul = Folder::GetFolderType(script::xOf("abc."));
    CHECK(nul.text == "");
    CHECK(nul.len == 1);
    CHECK(Folder::GetFolderType(script::xOf("abc")).len == 0);

    // GetFolderName: +0x44, folders asked: a file first is walked past (findnext's 0 handle)
    os.entries = {{engine::kFindArch, "a.txt", 5}, {engine::kFindDir, "SUB", 0}};
    CHECK(f.GetFolderName("*.*") == "SUB");
    CHECK(f.mask == "*.*");
    CHECK(f.handle == 0);
    // GetFileName: attrib 0, the first entry; GetNextFileName: findnext's 0 handle, then -1
    os.entries = {{engine::kFindArch, "a.txt", 5}, {engine::kFindDir, "SUB", 0}, {engine::kFindArch, "c", 0}};
    CHECK(f.GetFileName("*.*") == "a.txt");
    CHECK(f.handle == 7);
    CHECK(f.GetNextFileName() == "SUB");
    CHECK(f.handle == 0);
    CHECK(f.GetNextFileName() == "");
    CHECK(f.handle == -1);
    // GoTo: the mask's first byte is malloc's (strict stop); the guard asks "" and finds nothing
    CHECK(strictStops([&] { f.GoTo(2); }));
    os.entries.clear();
    f.current = "C:\\GAME";
    script::XStr g = f.GoTo(2);
    CHECK(os.masks.back() == "");
    CHECK(f.current == "C:\\GAME\\");
    CHECK(f.last == "");
    CHECK(os.chdirs.back() == "");
    CHECK(g.len == 0);
    CHECK(f.handle == -1);

    // GetSize: the attrib asked for is the stack's (strict stop); the guard asks 0
    CHECK(strictStops([&] { f.GetSize("x"); }));
    os.entries = {{engine::kFindArch, "a.txt", 1234}};
    CHECK(f.GetSize("a.txt") == 1234);
    os.entries.clear();
    CHECK(f.GetSize("a.txt") == 0);

    auto* list = new std::vector<std::string*>{new std::string("a"), nullptr};
    Folder::releaseFilesList(list);
    Folder::releaseFilesList(nullptr);

    // the port's own calls refuse
    CHECK(strictStops([] { engine::Folder r(nullptr); }));
    CHECK(strictStops([] { engine::fileChDir("x"); }));
    engine::FindData d;
    CHECK(engine::fileFindFirst("*", d) == -1);
}

namespace {
// text-like data: words from a small set, so both compressors find matches
std::vector<uint8_t> sample(size_t n, uint32_t seed) {
    static const char* words[] = {"anim", "seq ", "OBJECT=", "TYPE=", "\r\n", "zz", "0123", "BEHAVIOUR", "x", "q7"};
    std::vector<uint8_t> v;
    uint32_t s = seed;
    while (v.size() < n) {
        s = s * 1103515245u + 12345u;
        const char* w = words[(s >> 16) % 10];
        for (const char* p = w; *p && v.size() < n; p++) v.push_back((uint8_t)*p);
        if (((s >> 8) & 7) == 0 && v.size() < n) v.push_back((uint8_t)(s >> 24));
    }
    return v;
}
}  // namespace

TEST_CASE("CLZWCompression::compress N 0x100fa290 / __compress N 0x100f9a90: lzwDecompress gives the input back") {
    for (size_t n : {2u, 13u, 100u, 5000u, 70000u, 300000u}) {
        auto in = sample(n, (uint32_t)n);
        formats::Compressed c = formats::lzwCompress(in.data(), (uint32_t)in.size());
        CHECK(c.bytes.size() >= 12);
        auto back = formats::lzwDecompress(c.bytes.data(), c.bytes.size());
        CHECK(back == in);
    }
    // random bytes: past width 12 the ratio test clears the tables
    std::vector<uint8_t> rnd(200000);
    uint32_t s = 7;
    for (auto& b : rnd) {
        s = s * 1664525u + 1013904223u;
        b = (uint8_t)(s >> 24);
    }
    formats::Compressed c = formats::lzwCompress(rnd.data(), (uint32_t)rnd.size());
    CHECK(c.overrun);  // random data grows: past new[](size)
    CHECK(formats::lzwDecompress(c.bytes.data(), c.bytes.size()) == rnd);
    // a short input: the 12 byte header alone is past new[](size)
    uint8_t two[2] = {'a', 'b'};
    CHECK(strictStops([&] { formats::lzwCompress(two, 2); }));
    formats::Compressed t = formats::lzwCompress(two, 2);
    CHECK(t.overrun);
    // the last byte's bits above the last code are malloc's
    CHECK(t.heapBits);
    CHECK(strictStops([] { formats::lzwCompress(nullptr, 0); }));
}

TEST_CASE("CLZWCompression2::compress N 0x100fa380 / lzo1x compress N 0x1012ea30: lzoBlockDecompress gives the input back") {
    for (size_t n : {1u, 3u, 13u, 14u, 40u, 1000u, 70000u, 300000u}) {
        auto in = sample(n, (uint32_t)n + 1);
        formats::Compressed c = formats::lzoCompress(in.data(), (uint32_t)in.size());
        auto back = formats::lzoBlockDecompress(c.bytes.data(), c.bytes.size());
        CHECK(back == in);
    }
    // a short input: one literal run and the end marker, past new[](size * 2)
    uint8_t one[1] = {'z'};
    std::vector<uint8_t> o;
    CHECK(formats::lzo1xCompress(one, 1, o) == 5);
    CHECK(o == std::vector<uint8_t>{0x12, 'z', 0x11, 0, 0});
    CHECK(formats::lzoCompress(one, 1).overrun);
    CHECK(strictStops([&] { formats::lzoCompress(one, 1); }));
    // a run: the literal start and a long M3 match
    std::vector<uint8_t> run(500, 'a');
    formats::lzo1xCompress(run.data(), (uint32_t)run.size(), o);
    CHECK(o.size() < 20);
    CHECK(formats::lzoBlockDecompress(formats::lzoCompress(run.data(), 500).bytes.data(), 8 + o.size()) == run);
}

namespace {
struct FakeSocketOs : objects::SocketOs {
    std::vector<std::string> sent;
    int32_t answer = -2;  // -2: the whole buffer
    int wsaStartup(uint16_t) override { return 0; }
    std::optional<std::string> gethostname(int32_t) override { return std::string("HOST"); }
    const void* gethostbyname(const std::string&) override { return this; }
    int32_t send(intptr_t, const std::string& b) override {
        sent.push_back(b);
        return answer == -2 ? (int32_t)b.size() : answer;
    }
};
struct FakeFileSocket : engine::FileSenderSocket {
    std::vector<std::string> sent;
    void send(const std::string& b) override { sent.push_back(b); }
};
struct Listener : engine::FileReceiverListener {
    bool answer = false;
    int calls = 0;
    bool done(engine::FileReceiverEntry*) override {
        calls++;
        return answer;
    }
};
struct FakeReceiverOs : engine::FileReceiverOs {
    std::vector<std::string> log;
    std::set<std::string> have{"IN"};
    std::map<std::string, std::vector<uint8_t>> files;
    int chdir(const std::string& d) override {
        log.push_back("cd " + d);
        return have.count(d) ? 0 : -1;
    }
    int mkdir(const std::string& d) override {
        log.push_back("md " + d);
        have.insert(d);
        return 0;
    }
    bool writeFile(const std::string& n, const std::vector<uint8_t>& d) override {
        files[n] = d;
        return true;
    }
};
}  // namespace

TEST_CASE("CXSocket getWindow / getHandle / initialize / send, CNetworkPeer notifiers and send, CNetworkClient(CXString, bool)") {
    FakeSocketOs os;
    objects::XSocket s;
    int w;
    s.window = &w;
    s.handle = 33;
    CHECK(s.getWindow() == &w);
    CHECK(s.getHandle() == 33);
    CHECK(s.send("abcd", os));
    os.answer = 2;
    CHECK_FALSE(s.send("abcd", os));
    objects::XSocket::initialize(os);
    CHECK(objects::XSocket::hostname() == "HOST");
    CHECK(objects::XSocket::hostInfo() == &os);
    CHECK(strictStops([] { objects::XSocket::initialize(); }));

    objects::NetClient c("ignored", true);
    CHECK(objects::NetClient::getInstance() == &c);
    CHECK_FALSE(c.isQueneActive());
    CHECK_FALSE(c.isConnected());
    CHECK(c.host.empty());
    int n1, n2;
    c.getNotifiers()->add(&n1);
    c.getNotifiers()->add(&n2);
    c.removeNotifier(&n1);
    CHECK(c.getNotifiers()->count == 1);
    CHECK(c.getNotifiers()->slots[0] == &n2);
    c.removeNotifier(&n1);
    CHECK(c.getNotifiers()->count == 1);
    // +0x14 null until a socket exists: a call through null
    CHECK_FALSE(c.peerSend("x", os));
    CHECK(strictStops([&] { c.peerSend("x", os); }));
    c.socket14 = &s;
    os.answer = -2;
    CHECK(c.peerSend("hello", os));
    CHECK(os.sent.back() == "hello");
    c.socket14 = nullptr;
}

TEST_CASE("CFileReceiver_Manager add_file / received / closure, CFileReceiver_Entry received and save_file") {
    FakeFileSocket sock;
    Listener l;
    engine::FileReceiverManager m(&l);
    engine::FileReceiverManager::uniqueId() = 0;
    int32_t id = m.addFile(&sock, "IN", "SUB", "f.bin");
    CHECK(id == 1);
    REQUIRE(sock.sent.size() == 1);
    CHECK(sock.sent[0] == objects::net::fileRequestMessage(1, "IN", "SUB", "f.bin"));
    CHECK(sock.sent[0].size() == 2 + 3 + 5 + 0x13);
    CHECK(objects::net::type(sock.sent[0]) == 8);
    REQUIRE(m.table.count(1));
    CHECK(m.table[1]->x18 == -1);

    FakeReceiverOs os;
    // the response: +0x24 the id (dword 8), +0x28 the sender's id, +0x30 the size
    m.received(objects::net::fileResponseMessage(1, 77, 6, 6), os);
    CHECK(m.table[1]->x18 == 77);
    CHECK(m.table[1]->size == 6);
    m.received(objects::net::fileDataMessage(1, 77, 0, 0, 4, "abcd"), os);
    CHECK(m.table[1]->got == 4);
    CHECK(l.calls == 0);
    // the last part: received false, the listener asked, false: save_file, then removed
    m.received(objects::net::fileDataMessage(1, 77, 0, 4, 2, "ef"), os);
    CHECK(l.calls == 1);
    CHECK(m.table.empty());
    CHECK(os.log == std::vector<std::string>{"cd IN", "cd SUB", "md SUB", "cd SUB"});
    CHECK(os.files["f.bin"] == std::vector<uint8_t>{'a', 'b', 'c', 'd', 'e', 'f'});
    // the listener's true keeps the file unsaved; an unknown id does nothing
    l.answer = true;
    id = m.addFile(&sock, "", "", "g.bin");
    CHECK(id == 2);
    m.received(objects::net::fileResponseMessage(9, 1, 0, 0), os);
    m.received(objects::net::fileResponseMessage(2, 1, 0, 0), os);
    m.received(objects::net::fileDataMessage(2, 1, 0, 0, 0, ""), os);
    CHECK(m.table.empty());
    CHECK(!os.files.count("g.bin"));
    // data before a response copies into null; the default-ctor closure's listener is null
    engine::FileReceiverManager d;
    CHECK(d.listener == nullptr);
    d.addFile(&sock, "", "", "h");
    int32_t hid = engine::FileReceiverManager::uniqueId();
    CHECK(strictStops([&] { d.received(objects::net::fileDataMessage(hid, 1, 0, 0, 1, "z"), os); }));
    d.received(objects::net::fileResponseMessage(hid, 1, 1, 1), os);
    CHECK(strictStops([&] { d.received(objects::net::fileDataMessage(hid, 1, 0, 0, 1, "z"), os); }));
    // a null socket in add_file
    CHECK(strictStops([&] { d.addFile(nullptr, "", "", "x"); }));
    // the port's own calls refuse; the guard's virtual folders make SUB and go into it
    engine::RefusedFileReceiverOs r;
    engine::FileReceiverEntry e;
    e.a = "SUB";
    e.c = "x";
    CHECK(strictStops([&] { e.saveFile(r); }));
    e.saveFile(r);
    CHECK(r.cwd == "SUB");
    CHECK(r.folders.count("SUB"));
}

TEST_CASE("CInternet::onError N 0x100e4f90 and onDownloadFinish N 0x100e5050 clear +0x24, the thread handle GET tests") {
    objects::Container scene{nullptr, "S", objects::TScene};
    objects::Internet in(&scene, nullptr);
    // as after a GET whose thread still runs: +0x24 set
    in.running_ = true;
    in.onError("Error while creating worker thread.");
    CHECK_FALSE(in.running_);
    CHECK_FALSE(in.isSuccess());
    in.running_ = true;
    in.onFinish();
    CHECK_FALSE(in.running_);
    CHECK(in.isSuccess());
}
