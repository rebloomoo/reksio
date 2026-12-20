// port wave 4: dll engine functions no script of RiKN or RiKwA reaches, ported 1:1
#include <doctest.h>

#include "engine/collision.h"
#include "engine/dllmisc.h"
#include "engine/filesender.h"
#include "engine/httpheader.h"
#include "engine/perf.h"
#include "engine/soundcodec.h"
#include "engine/unittrash.h"
#include "engine/wavefile.h"
#include "formats/textcoder.h"
#include "objects/behaviour.h"
#include "script/properties.h"

#include <csignal>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <functional>
#include <string>
#include <vector>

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

struct Dot : gfx::Drawable {
    int* deleted;
    explicit Dot(int* d = nullptr) : deleted(d) {}
    ~Dot() override {
        if (deleted) ++*deleted;
    }
    bool isVisible() const override { return true; }
    void setVisible(bool) override {}
    gfx::Rect boundingBox() const override { return {0, 0, 1, 1}; }
    void draw(gfx::Surface&) override {}
    void drawAt(gfx::Surface&, int, int) override {}
};
}  // namespace

TEST_CASE("CUnitTrash N 0x10029110: the removers take off the screen, flush deletes the first list") {
    gfx::Canvas c;
    int gone = 0;
    auto* a = new Dot(&gone);
    auto* b = new Dot(&gone);
    Dot v;
    {
        engine::UnitTrash t(&c);
        c.put(a, 1);
        c.put(b, 2);
        c.put(&v, 3);
        t.array = {a, b, nullptr};
        t.vector = {&v};
        t.removeFromVector(&v);
        CHECK(t.vector.empty());
        CHECK_FALSE(c.contains(&v));
        // the first slot holding it leaves the array, the object leaves the screen (not deleted)
        t.removeFromArray(a);
        CHECK(t.array.size() == 2);
        CHECK_FALSE(c.contains(a));
        delete a;
        CHECK(c.contains(b));
    }
    // the dtor's flush: b off the screen and deleted, the null slot skipped
    CHECK(gone == 2);
    CHECK_FALSE(c.contains(b));
}

TEST_CASE("CMonitoredObject N 0x100b1240: added once") {
    engine::CollisionInspector::Monitored m;
    Dot a;
    m.addWith(&a);
    m.addWith(&a);
    CHECK(m.with.size() == 1);
}

TEST_CASE("the HTTP header reader N 0x1002b3d0 / parser N 0x100e4a60: Content-Length") {
    Guarded g;
    std::string crlf = "HTTP/1.1 200 OK\r\nContent-Length:  42 \r\nX: y\r\n";
    engine::HttpHeader h(crlf.c_str(), (int)crlf.size());
    CHECK(h.contentLength == 42);
    CHECK(h.reader->atEnd());
    // a bare "\n" line loses its last byte to Mid(pos, found - 1)
    std::string lf = "Content-Length: 427\n";
    CHECK(engine::HttpHeader(lf.c_str(), (int)lf.size()).contentLength == 42);
    // no ':': Right(0), the whole line's number, 0
    std::string bare = "Content-Length 9\r\n";
    CHECK(engine::HttpHeader(bare.c_str(), (int)bare.size()).contentLength == 0);
    // the length given, not the text's: the last line runs to it (indexOf -1), its last byte cut
    engine::HttpLineReader r("ab\r\ncd", 6);
    CHECK(r.nextLine() == "ab");
    CHECK(r.nextLine() == "c");
    CHECK(r.atEnd());
    CHECK(r.nextLine() == "");
#ifndef _WIN32
    // "\n" right at the position: Mid of a negative count
    CHECK(abortsStrict([] {
        engine::HttpLineReader x("\nA", 2);
        x.nextLine();
    }));
#endif
}

TEST_CASE("the properties reader N 0x1002b630: name=value lines, tokens of \"=\\n\"") {
    formats::TextFileReader r("A=1\nB==2\nC\n=D\nX");
    auto p = script::readProperties(r);
    REQUIRE(p.size() >= 4);
    CHECK(p[0].name == "A");
    CHECK(p[0].value == "1");
    CHECK(p[1].name == "B");
    CHECK(p[1].value == "2");
    CHECK(p[2].name == "C");
    CHECK(p[2].value == "");
    CHECK(p[3].name == "D");
    CHECK(p[3].value == "");
}

namespace {
struct FakeMmio : engine::Mmio {
    std::vector<std::string> calls;
    std::vector<uint8_t> written, src{1, 2, 3, 4, 5, 6};
    uint32_t failAscend = 0;
    int32_t shortWrite = -2;
    const uint8_t* bufs[2]{};
    size_t bufLen = 2, advances = 0;
    uintptr_t open(const std::string& n, uint32_t f) override {
        calls.push_back("open " + n + " " + std::to_string(f));
        return 7;
    }
    uint32_t createChunk(uintptr_t, engine::MmChunk* ck, uint32_t f) override {
        calls.push_back("create " + std::to_string(ck->ckid) + " " + std::to_string(ck->fccType) + " " + std::to_string(f));
        return 0;
    }
    uint32_t ascend(uintptr_t, engine::MmChunk*, uint32_t) override {
        calls.push_back("ascend");
        return failAscend;
    }
    int32_t write(uintptr_t, const void* p, int32_t n) override {
        calls.push_back("write " + std::to_string(n));
        written.insert(written.end(), (const uint8_t*)p, (const uint8_t*)p + n);
        return shortWrite == -2 ? n : shortWrite;
    }
    int32_t read(uintptr_t, void* p, int32_t n) override {
        calls.push_back("read " + std::to_string(n));
        std::memcpy(p, src.data(), (size_t)n);
        return n;
    }
    uint32_t getInfo(uintptr_t, engine::MmInfo* i) override {
        i->endRead = src.data();
        i->next = src.data();
        return 0;
    }
    uint32_t advance(uintptr_t, engine::MmInfo* i) override {
        size_t at = advances++ * bufLen;
        i->next = src.data() + at;
        i->endRead = src.data() + std::min(at + bufLen, src.size());
        return 0;
    }
    uint32_t setInfo(uintptr_t, engine::MmInfo*) override { return 0; }
    std::vector<uint8_t> block;
    uint8_t* globalAllocLock(uint32_t f, uint32_t n) override {
        calls.push_back("alloc " + std::to_string(f) + " " + std::to_string(n));
        block.assign(n, 0);
        return block.data();
    }
    void globalUnlockFree(uint8_t*) override { calls.push_back("free"); }
};
}  // namespace

TEST_CASE("CWaveFile::Read N 0x100e8d70: memory mode, file mode, the error codes") {
    Guarded g;
    engine::WaveFile w;
    uint8_t buf[8]{};
    uint32_t got = 99;
    CHECK(w.read(buf, 4, &got) == 0x800401f0);
    w.memoryMode = true;
    CHECK(w.read(buf, 4, &got) == 0x800401f0);
    w.memory = {10, 11, 12, 13, 14};
    w.current = 3;
    CHECK(w.read(buf, 4, &got) == 0);
    CHECK(got == 2);
    CHECK(buf[0] == 13);
    CHECK(buf[1] == 14);
    CHECK(w.current == 3);
    // file mode
    engine::WaveFile f;
    f.hmmio = 7;
    CHECK(f.read(nullptr, 1, &got) == 0x80070057);
    CHECK(f.read(buf, 1, nullptr) == 0x80070057);
    FakeMmio io;
    f.ck.cksize = 5;
    CHECK(f.read(buf, 8, &got, io) == 0);
    CHECK(got == 5);
    CHECK(f.ck.cksize == 0);
    CHECK(std::memcmp(buf, "\1\2\3\4\5", 5) == 0);
    CHECK(io.advances == 3);
    // the refused mmio: the guard takes mmioGetInfo's failure
    f.ck.cksize = 5;
    CHECK(f.read(buf, 1, &got) == 0x80004005);
    CHECK(got == 0);
#ifndef _WIN32
    CHECK(abortsStrict([] {
        engine::WaveFile x;
        x.hmmio = 1;
        uint8_t b[1];
        uint32_t n;
        x.read(b, 1, &n);
    }));
#endif
}

TEST_CASE("the WAVE writer's open N 0x100ef8f0 and the chunk copy N 0x100efc40") {
    Guarded g;
    uintptr_t h = 0;
    engine::MmChunk fmt, riff;
    uint8_t pcm[0x14]{1, 0};
    CHECK(engine::waveWriterOpen("x.wav", &h, pcm, &fmt, &riff) == 0xe104);
    CHECK(h == 0);
    FakeMmio io;
    CHECK(engine::waveWriterOpen("x.wav", &h, pcm, &fmt, &riff, io) == 0);
    CHECK(h == 7);
    CHECK(riff.fccType == 0x45564157);
    CHECK(fmt.ckid == 0x20746d66);
    CHECK(fmt.cksize == 0x10);
    std::vector<std::string> want{"open x.wav 69634", "create 0 1163280727 32", "create 544501094 0 0", "write 16",
                                  "ascend", "create 1952670054 0 0", "write 4", "ascend"};
    CHECK(io.calls == want);
    CHECK(std::vector<uint8_t>(io.written.end() - 4, io.written.end()) == std::vector<uint8_t>{0xff, 0xff, 0xff, 0xff});
    // another tag: 0x12 + cbSize; the fact chunk's ascend failing is 0xe104
    FakeMmio io2;
    uint8_t adpcm[0x40]{2, 0};
    adpcm[0x10] = 0x20;
    io2.failAscend = 0;
    CHECK(engine::waveWriterOpen("y", &h, adpcm, &fmt, &riff, io2) == 0);
    CHECK(io2.calls[3] == "write 50");
    FakeMmio io3;
    io3.failAscend = 0x105;
    CHECK(engine::waveWriterOpen("y", &h, pcm, &fmt, &riff, io3) == 0x105);
    FakeMmio io4;
    io4.shortWrite = 3;
    CHECK(engine::waveWriterOpen("y", &h, pcm, &fmt, &riff, io4) == 0xe104);
    // the chunk copy
    engine::MmChunk ck;
    ck.ckid = 0x61746164;
    ck.cksize = 6;
    FakeMmio io5;
    CHECK(engine::chunkCopy(1, 2, &ck, io5) == 1);
    CHECK(io5.calls == std::vector<std::string>{"alloc 66 6", "create 1635017060 0 0", "read 6", "write 6", "ascend", "free"});
    FakeMmio io6;
    io6.failAscend = 1;
    CHECK(engine::chunkCopy(1, 2, &ck, io6) == 0);
    CHECK(io6.calls.back() == "free");
    CHECK(engine::chunkCopy(1, 2, &ck) == 0);
#ifndef _WIN32
    CHECK(abortsStrict([] {
        uintptr_t hh;
        engine::MmChunk a, b;
        uint8_t f[0x14]{1};
        engine::waveWriterOpen("z", &hh, f, &a, &b);
    }));
#endif
}

TEST_CASE("the cycle timer N 0x100924d0: fn(arg) between the two counts") {
    int n = 0;
    int64_t d = engine::cyclesOf([](void* p) { ++*(int*)p; }, &n);
    CHECK(n == 1);
    CHECK(d >= 0);
}

TEST_CASE("CStreamedWAV::Flush N 0x100ef140: the file unless +0x3c, the interface released") {
    struct Com : engine::ComObject {
        int* n;
        explicit Com(int* p) : n(p) {}
        void release() override { ++*n; }
    };
    int released = 0;
    Com c(&released);
    engine::StreamedWav w;
    w.file = std::make_unique<std::vector<uint8_t>>(3);
    w.keepFile = true;
    w.com = &c;
    w.flush();
    CHECK(w.file);
    CHECK(released == 1);
    CHECK(w.com == nullptr);
    w.keepFile = false;
    w.flush();
    CHECK_FALSE(w.file);
    CHECK(released == 1);
    engine::SoundCodec k;
    k.buffer = std::make_unique<std::vector<uint8_t>>(2);
    CHECK(k.getBufferIfc() == k.buffer.get());
    k.flush();
    CHECK(k.getBufferIfc() == nullptr);
}

TEST_CASE("the dll's small exports: fnBlooMooDLL, CError, ?set / ?OnWindowCommand") {
    Guarded g;
    CHECK(engine::fnBlooMooDLL() == 0x2a);
    engine::DllError e;
    CHECK(e.lastError() == 0);
    CHECK(e.getType() == 1);
    e.put(5);
    CHECK(e.put("x") == 0);
    CHECK(e.lastError() == 5);
    struct W : engine::DllWindow {
        std::vector<std::string> calls;
        void invalidate() override { calls.push_back("invalidate"); }
        void redraw(bool f) override { calls.push_back(f ? "redraw 1" : "redraw 0"); }
    } w;
    int inst = 0;
    engine::onWindowCommand(0x9c44);
    engine::dllSet(&w, &inst);
    CHECK(engine::dllInstance() == &inst);
    engine::onWindowCommand(0x9c41);
    engine::onWindowCommand(0x9c43);
    engine::onWindowCommand(0x9c44);
    CHECK(w.calls == std::vector<std::string>{"invalidate", "redraw 0"});
    engine::dllSet(nullptr, nullptr);
#ifndef _WIN32
    CHECK(abortsStrict([] { engine::onWindowCommand(0x9c41); }));
#endif
}

TEST_CASE("operator==(CColor&, CColor&) N 0x100b2290: b converted to a's model") {
    engine::DllColor a, b;
    // the bytes +0x11, +0x12, +0x13: 0xff, 0x80, 0x10
    b.pixel = 0x1080ff00;
    b.model = 4;
    a.model = 7;
    a.pixel = (uint32_t)(int32_t)(int16_t)(uint16_t)((31 << 6 | 0x20) << 5) | 2;
    CHECK(b.convert(7) == a.pixel);
    CHECK(engine::colorEqual(a, b));
    CHECK_FALSE(engine::colorNotEqual(a, b));
    a.model = 6;
    a.pixel = (uint32_t)(int32_t)(int16_t)(uint16_t)((31 << 5 | 0x10) << 5) | 2;
    CHECK(engine::colorEqual(a, b));
    // another source model: the pixel unconverted
    b.model = 3;
    CHECK(b.convert(6) == 0x1080ff00);
    a.pixel = 0x1080ff00;
    CHECK(engine::colorEqual(a, b));
}

TEST_CASE("CMemStream N 0x100d69d0: bits MSB first, the aligned reads skip a started byte") {
    Guarded g;
    engine::MemStream m({0xb4, 0x12, 0x34, 0x56, 0x78, 0x9a, 0xff, 0x01});
    CHECK(m.length == 8);
    CHECK(m.getBit() == 1);
    CHECK(m.getBits(3) == 3);
    CHECK(m.getSignedBits(4) == 4);
    engine::MemStream n({0xc0});
    CHECK(n.getSignedBits(3) == 0xfffffffeu);
    CHECK(m.getPtr() == 1);
    CHECK(m.getBits(0) == 0);
    CHECK(m.getBit() == 0);
    CHECK(m.getChar() == 0x34);
    CHECK(m.getShortint() == 0x7856);
    m.move(-5);
    CHECK(m.getPtr() == 0);
    CHECK(m.getInt() == 0x563412b4u);
    uint8_t b[2];
    m.getBytes(b, 2);
    CHECK(b[0] == 0x78);
    CHECK(b[1] == 0x9a);
    CHECK(m.getChar() == 0xff);
    CHECK(m.getSignedBits(1) == 0);
    CHECK(m.getChar() == 0);
#ifndef _WIN32
    CHECK(abortsStrict([] {
        engine::MemStream x({1});
        x.getInt();
    }));
#endif
}

TEST_CASE("CFileSender_Manager::remove_file N 0x100e47c0") {
    engine::FileSenderManager f;
    f.table[3] = std::make_unique<engine::FileSenderEntry>();
    f.table[4] = std::make_unique<engine::FileSenderEntry>();
    f.removeFile(3);
    f.removeFile(9);
    CHECK(f.table.size() == 1);
    CHECK(f.table.count(4) == 1);
}
