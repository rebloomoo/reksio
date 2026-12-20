// port wave 9e: CWaveFile's mmio functions and COgg (the ogg to wav decoder, the oggenc
// launcher), unreachable in RiKN/RiKwA, ported 1:1 behind refusing interfaces
#include <doctest.h>

#include "engine/oggglue.h"
#include "engine/wavefile.h"
#include "objects/behaviour.h"

#include <csignal>
#include <cstdio>
#include <cstring>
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

std::string id(uint32_t v) { return v ? std::string((const char*)&v, 4) : "0"; }

// an mmio file in memory: chunks written and read back the way winmm lays them out
struct MemMmio : engine::Mmio {
    std::vector<std::string> calls;
    std::vector<uint8_t> file, out;
    size_t pos = 0;
    uint8_t ioBuf[4]{};
    uint32_t failDescend = 1;
    uintptr_t open(const std::string& n, uint32_t f) override {
        calls.push_back("open " + n + " " + std::to_string(f));
        pos = 0;
        return 3;
    }
    uint32_t createChunk(uintptr_t, engine::MmChunk* ck, uint32_t f) override {
        calls.push_back("create " + id(ck->ckid) + " " + std::to_string(ck->cksize) + " " + std::to_string(f));
        return 0;
    }
    uint32_t ascend(uintptr_t, engine::MmChunk* ck, uint32_t) override {
        calls.push_back("ascend " + id(ck->ckid));
        return 0;
    }
    int32_t write(uintptr_t, const void* p, int32_t n) override {
        calls.push_back("write " + std::to_string(n));
        out.insert(out.end(), (const uint8_t*)p, (const uint8_t*)p + n);
        return n;
    }
    int32_t read(uintptr_t, void* p, int32_t n) override {
        calls.push_back("read " + std::to_string(n));
        int32_t k = (int32_t)std::min<size_t>((size_t)n, file.size() - pos);
        std::memcpy(p, file.data() + pos, (size_t)k);
        pos += (size_t)k;
        return k;
    }
    uint32_t getInfo(uintptr_t, engine::MmInfo* i) override {
        calls.push_back("getinfo");
        i->next = ioBuf;
        i->endWrite = ioBuf + sizeof ioBuf;
        return 0;
    }
    uint32_t advance(uintptr_t, engine::MmInfo*) override { return 0; }
    uint32_t setInfo(uintptr_t, engine::MmInfo* i) override {
        calls.push_back("setinfo " + std::to_string(i->next - ioBuf));
        out.insert(out.end(), ioBuf, i->next);
        return 0;
    }
    uint8_t* globalAllocLock(uint32_t, uint32_t) override { return nullptr; }
    void globalUnlockFree(uint8_t*) override {}
    // walk the chunks of `file`: RIFF at 0, sub chunks found by id
    uint32_t descend(uintptr_t, engine::MmChunk* ck, const engine::MmChunk* parent, uint32_t f) override {
        calls.push_back("descend " + id(ck->ckid) + " " + std::to_string(f));
        if (failDescend == ck->ckid) return 0x101;
        if (!parent) {
            pos = 0;
            std::memcpy(&ck->ckid, &file[0], 4);
            std::memcpy(&ck->cksize, &file[4], 4);
            std::memcpy(&ck->fccType, &file[8], 4);
            ck->dataOffset = 8;
            pos = 12;
            return 0;
        }
        size_t p = 12;
        while (p + 8 <= file.size()) {
            uint32_t cid, cs;
            std::memcpy(&cid, &file[p], 4);
            std::memcpy(&cs, &file[p + 4], 4);
            if (cid == ck->ckid) {
                ck->cksize = cs;
                ck->dataOffset = (uint32_t)p + 8;
                pos = p + 8;
                return 0;
            }
            p += 8 + cs + (cs & 1);
        }
        return 0x101;
    }
    int32_t seek(uintptr_t, int32_t off, int o) override {
        calls.push_back("seek " + std::to_string(off) + " " + std::to_string(o));
        pos = (size_t)off;
        return off;
    }
    uint32_t close(uintptr_t, uint32_t) override {
        calls.push_back("close");
        return 0;
    }
    uint32_t advanceFlags(uintptr_t, engine::MmInfo* i, uint32_t f) override {
        calls.push_back("advance " + std::to_string(f));
        out.insert(out.end(), ioBuf, i->next);
        i->next = ioBuf;
        return 0;
    }
};

std::vector<uint8_t> wav(uint16_t tag, const std::vector<uint8_t>& data, uint16_t cb = 0) {
    std::string fmt(16, '\0');
    std::memcpy(&fmt[0], &tag, 2);
    fmt[2] = 1;
    if (tag != 1) fmt += std::string((const char*)&cb, 2) + std::string(cb, 'x');
    auto le = [](uint32_t v) { return std::string((const char*)&v, 4); };
    std::string body = "WAVE" + std::string("fmt ") + le((uint32_t)fmt.size()) + fmt;
    if (fmt.size() & 1) body += '\0';
    body += "data" + le((uint32_t)data.size()) + std::string(data.begin(), data.end());
    std::string all = "RIFF" + le((uint32_t)body.size()) + body;
    return std::vector<uint8_t>(all.begin(), all.end());
}
}  // namespace

TEST_CASE("CWaveFile Open (read) N 0x100e92f0: ReadMMIO 0x100e8ab0, ResetFile 0x100e8ca0, +0x30 the data size") {
    Guarded g;
    MemMmio io;
    io.file = wav(1, {1, 2, 3, 4, 5, 6});
    engine::WaveFile w;
    CHECK(w.open(nullptr, nullptr, 1, io) == 0x80070057);
    CHECK(w.open("a.wav", nullptr, 1, io) == 0);
    CHECK(w.flags == 1);
    CHECK(w.wfx.size() == 0x12);
    CHECK(w.wfx[0x10] == 0);
    CHECK(w.size == 6);
    CHECK(w.ck.cksize == 6);
    std::vector<std::string> want{"open a.wav 65536", "descend 0 0", "descend fmt  16", "read 16", "ascend fmt ",
                                  "seek 12 0", "descend data 16"};
    CHECK(io.calls == want);
    // a format other than PCM: cbSize and the extra bytes read
    MemMmio io2;
    io2.file = wav(2, {9}, 3);
    engine::WaveFile w2;
    CHECK(w2.open("b.wav", nullptr, 1, io2) == 0);
    CHECK(w2.wfx.size() == 0x15);
    CHECK(w2.wfx[0x10] == 3);
    CHECK(w2.wfx[0x12] == 'x');
    // not WAVE: E_FAIL and mmioClose
    MemMmio io3;
    io3.file = wav(1, {});
    std::memcpy(&io3.file[8], "AVI ", 4);
    engine::WaveFile w3;
    CHECK(w3.open("c.wav", nullptr, 1, io3) == 0x80004005);
    CHECK(io3.calls.back() == "close");
    // no data chunk: ResetFile fails, E_FAIL without a close
    MemMmio io4;
    io4.file = wav(1, {1});
    io4.failDescend = 0x61746164;
    engine::WaveFile w4;
    CHECK(w4.open("d.wav", nullptr, 1, io4) == 0x80004005);
    CHECK(io4.calls.back() == "descend data 16");
    // the read close: mmioClose, +4 cleared
    CHECK(w.close(io) == 0);
    CHECK(w.hmmio == 0);
}

TEST_CASE("CWaveFile Open (write) N 0x100e92f0, WriteMMIO 0x100e9090, Write 0x100e91f0, Close 0x100e8f30") {
    Guarded g;
    MemMmio io;
    io.file = wav(1, {});
    uint8_t fmt[18]{1, 0, 1, 0};
    engine::WaveFile w;
    CHECK(w.open("o.wav", fmt, 2, io) == 0);
    std::vector<std::string> want{"open o.wav 69634", "create 0 0 32", "create fmt  16 0", "write 16",
                                  "ascend fmt ", "create fact 0 0", "write 4", "ascend fact", "create data 0 0",
                                  "getinfo"};
    CHECK(io.calls == want);
    uint32_t wrote = 9;
    const uint8_t data[6]{1, 2, 3, 4, 5, 6};
    CHECK(w.write(6, nullptr, &wrote, io) == 0x80070057);
    CHECK(w.write(6, data, &wrote, io) == 0);
    CHECK(wrote == 6);
    io.calls.clear();
    CHECK(w.close(io) == 0);
    CHECK((w.infoOut.flags & 0x10000000) != 0);
    std::vector<std::string> want2{"setinfo 2", "ascend data", "ascend 0", "seek 0 0", "descend 0 0",
                                   "descend fact 16", "ascend RIFF", "close"};
    CHECK(io.calls == want2);
    // 16 format bytes, -1, then the six data bytes through the I/O buffer of 4
    REQUIRE(io.out.size() == 16 + 4 + 6);
    CHECK(std::memcmp(io.out.data() + 20, data, 6) == 0);
    // memory mode: Write is E_NOTIMPL, ResetFile rewinds
    engine::WaveFile m;
    m.memoryMode = true;
    CHECK(m.write(1, data, &wrote, io) == 0x80004001);
    m.current = 5;
    CHECK(m.resetFile(io) == 0);
    CHECK(m.current == 0);
    // no handle
    engine::WaveFile z;
    CHECK(z.write(1, data, &wrote, io) == 0x800401f0);
    CHECK(z.resetFile(io) == 0x800401f0);
    z.flags = 2;
    CHECK(z.close(io) == 0x800401f0);
    // the dtor's body keeps a memory file's format
    m.wfx = {1};
    m.flags = 1;
    m.destroy(io);
    CHECK(m.wfx.size() == 1);
    // the port's own mmio refuses: the guard takes mmioOpenA's null
    engine::WaveFile r;
    CHECK(r.open("x.wav", fmt, 2) == 0x80004005);
#ifndef _WIN32
    CHECK(abortsStrict([] {
        engine::WaveFile x;
        uint8_t f[18]{1};
        x.open("x.wav", f, 2);
    }));
#endif
}

namespace {
struct FakeOgg : engine::OggIo {
    std::vector<std::string> log;
    int fin = 0, fout = 0, back = 0, opens = 0, reads = 0;
    int ovOpenResult = 0;
    std::vector<uint8_t> dst;
    engine::VorbisInfoView vi{2, 22050};
    const char* comments[3]{"ARTIST=x", "TITLE=y", nullptr};
    engine::VorbisCommentView vc{comments, "Xiph"};
    void* fopen(const std::string& n, const char* m) override {
        log.push_back("fopen " + n + " " + m);
        int* r[3]{&fin, &fout, &back};
        return r[opens++];
    }
    size_t fread(void* p, size_t size, size_t n, void*) override {
        log.push_back("fread " + std::to_string(size) + " " + std::to_string(n));
        std::memcpy(p, dst.data(), dst.size());
        return n;
    }
    size_t fwrite(const void* p, size_t size, size_t n, void*) override {
        dst.insert(dst.end(), (const uint8_t*)p, (const uint8_t*)p + size * n);
        return n;
    }
    int fseek(void*, long off, int w) override {
        log.push_back("fseek " + std::to_string(off) + " " + std::to_string(w));
        return 0;
    }
    long ftell(void*) override { return (long)dst.size(); }
    int fclose(void* f) override {
        log.push_back(f == &fin ? "fclose in" : f == &fout ? "fclose out" : "fclose back");
        return 0;
    }
    void eprint(const std::string& t) override { log.push_back("stderr " + t); }
    void print(const std::string& t) override { log.push_back("stdout " + t); }
    int ovOpen(void*) override { return ovOpenResult; }
    const engine::VorbisCommentView* ovComment() override { return &vc; }
    const engine::VorbisInfoView* ovInfo() override { return &vi; }
    int64_t ovPcmTotal() override { return 0x100000007LL; }
    long ovRead(uint8_t* buf, int len, int be, int word, int sg, int*) override {
        if (reads == 0) log.push_back("ov_read " + std::to_string(len) + " " + std::to_string(be) + " " +
                                      std::to_string(word) + " " + std::to_string(sg));
        static const long r[4]{3, -1, 2, 0};
        long n = r[reads++];
        for (long i = 0; i < n; i++) buf[i] = (uint8_t)(10 + reads);
        return n;
    }
    int ovClear() override {
        log.push_back("ov_clear");
        return 0;
    }
    std::string spawnPath, spawnArg;
    uint32_t moduleFileName(char* buf, uint32_t) override {
        std::strcpy(buf, "C:\\game\\Rex5.exe");
        return 16;
    }
    intptr_t spawnl(int mode, const std::string& p, const std::string& a) override {
        log.push_back("spawn " + std::to_string(mode));
        spawnPath = p;
        spawnArg = a;
        return 0;
    }
};
}  // namespace

TEST_CASE("COgg N 0x100e9a60: the prints, ov_read skipping holes, the wav made through CWaveFile, the double fclose") {
    Guarded g;
    FakeOgg io;
    MemMmio mm;
    mm.file = wav(1, {});
    CHECK(engine::oggDecodeToWav("in.ogg", "out.wav", io, mm));
    std::vector<std::string> want{"fopen in.ogg rb",
                                  "fopen out.wav wb",
                                  "stderr ARTIST=x\n",
                                  "stderr TITLE=y\n",
                                  "stdout in.ogg\n",
                                  "stderr \nBitstream is 2 channel, 22050Hz\n",
                                  "stderr \nDecoded length: 7 samples\n",
                                  "stderr Encoded by: Xiph\n\n",
                                  "ov_read 4096 0 2 1",
                                  "fclose out",
                                  "fopen out.wav rb",
                                  "fseek 0 2",
                                  "fseek 0 0",
                                  "fread 5 1",
                                  "fclose back",
                                  "ov_clear",
                                  "fclose in",
                                  "fclose back"};
    CHECK(io.log == want);
    CHECK(io.dst == std::vector<uint8_t>{11, 11, 11, 13, 13});
    // the format CWaveFile wrote: tag 1, 2 channels, 22050, 88200, align 4, 16 bits
    REQUIRE(mm.out.size() >= 16);
    uint16_t ch, align, bits;
    uint32_t rate, avg;
    std::memcpy(&ch, &mm.out[2], 2);
    std::memcpy(&rate, &mm.out[4], 4);
    std::memcpy(&avg, &mm.out[8], 4);
    std::memcpy(&align, &mm.out[12], 2);
    std::memcpy(&bits, &mm.out[14], 2);
    CHECK(ch == 2);
    CHECK(rate == 22050);
    CHECK(avg == 88200);
    CHECK(align == 4);
    CHECK(bits == 16);
    // not ogg: the message, neither FILE closed, false
    FakeOgg io2;
    io2.ovOpenResult = -132;
    CHECK_FALSE(engine::oggDecodeToWav("in.ogg", "out.wav", io2, mm));
    CHECK(io2.log.back() == "stderr Input does not appear to be an Ogg bitstream.\n");
    // the port's own refuses everything
    CHECK_FALSE(engine::oggDecodeToWav("in.ogg", "out.wav"));
#ifndef _WIN32
    CHECK(abortsStrict([] { engine::oggDecodeToWav("in.ogg", "out.wav"); }));
#endif
}

TEST_CASE("the oggenc launcher N 0x100e9810: oggenc.exe next to the module, the quoted names") {
    Guarded g;
    FakeOgg io;
    engine::oggEncodeLaunch("a b.wav", "c.ogg", io);
    CHECK(io.spawnPath == "C:\\game\\oggenc.exe");
    CHECK(io.spawnArg == " \"a b.wav\" -o \"c.ogg\"");
    CHECK(io.log == std::vector<std::string>{"spawn 0"});
    // the refused module name has no backslash: the dll writes through null
    engine::oggEncodeLaunch("a", "b");
#ifndef _WIN32
    CHECK(abortsStrict([] { engine::oggEncodeLaunch("a", "b"); }));
#endif
}
