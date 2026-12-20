// CSoundCodec_ADPCM's glue: initialize N 0x100ee790 / W 0x100ee810, done N 0x100ee8b0 / W 0x100ee930 /
// WC 0x100d9c90 (reached in every game: the load at start, the free at exit), decode N 0x100ee8d0 /
// W 0x100ee950 / WC 0x100d9cb0 (unreachable in every game: no wave of format tag 2); checked here
// against a stand-in dll
#include <doctest.h>

#include "engine/adpcmglue.h"
#include "platform/vfs.h"

#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

using namespace bloomoo::engine;

namespace {
std::vector<std::string> g_log;
SfInfo g_info;
int g_handle;

Sndfile* fakeOpen(const char* path, int mode, SfInfo* info) {
    g_log.push_back(std::string("open ") + path + " " + std::to_string(mode));
    *info = g_info;
    return reinterpret_cast<Sndfile*>(&g_handle);
}
int64_t fakeRead(Sndfile* f, short* ptr, int64_t frames) {
    CHECK(f == reinterpret_cast<Sndfile*>(&g_handle));
    g_log.push_back("read " + std::to_string(frames));
    for (int64_t i = 0; i < frames * g_info.channels; i++) ptr[i] = (short)(i + 1);
    return frames;
}
int fakeClose(Sndfile* f) {
    CHECK(f == reinterpret_cast<Sndfile*>(&g_handle));
    g_log.push_back("close");
    return 0;
}

struct FakeHost : AdpcmHost {
    bool present = true;
    int loads = 0, frees = 0;
    std::vector<std::string> trail;
    Hmodule loadLibrary(const std::string& path) override {
        loads++;
        trail.push_back("load " + path + " in " + cwd);
        return present ? this : nullptr;
    }
    void* getProcAddress(Hmodule, int ordinal) override {
        trail.push_back("proc " + std::to_string(ordinal));
        switch (ordinal) {
            case 1: return reinterpret_cast<void*>(&fakeClose);
            case 2: return reinterpret_cast<void*>(&fakeOpen);
            case 3: return reinterpret_cast<void*>(&fakeRead);
        }
        return nullptr;
    }
    int freeLibrary(Hmodule h) override {
        CHECK(h == this);
        frees++;
        return 1;
    }
};
}

TEST_CASE("adpcm glue: initialize loads from the dll path and puts the directory back") {
    FakeHost host;
    host.cwd = "C:\\saves\\";
    AdpcmGlue glue;
    glue.initializeDllPath("C:\\Gry\\Reksio\\", host);
    REQUIRE(host.trail.size() == 4);
    CHECK(host.trail[0] == "load C:\\Gry\\Reksio\\sndDLL.dll in C:\\Gry\\Reksio\\");
    // the ordinals in the order the dll asks: 2, 3, 1
    CHECK(host.trail[1] == "proc 2");
    CHECK(host.trail[2] == "proc 3");
    CHECK(host.trail[3] == "proc 1");
    CHECK(host.cwd == "C:\\saves\\");
    CHECK(glue.hModule == &host);
    CHECK(glue.sfOpen == &fakeOpen);
    CHECK(glue.sfReadfShort == &fakeRead);
    CHECK(glue.sfClose == &fakeClose);
    glue.done(host);
    CHECK(host.frees == 1);
    // done leaves the module and the pointers set
    CHECK(glue.hModule == &host);
    CHECK(glue.sfOpen == &fakeOpen);
}

TEST_CASE("adpcm glue: no dll") {
    AdpcmGlue glue;
    glue.initializeDllPath("x/", noSndDll());
    CHECK(glue.hModule == nullptr);
    CHECK(glue.sfOpen == nullptr);
    glue.done(noSndDll());
    // decode asks initialize again and goes out with no module
    AdpcmCodec c;
    int inits = 0;
    c.decode("a.wav", glue, [&] {
        inits++;
        glue.initializeDllPath("x/", noSndDll());
    });
    CHECK(inits == 1);
    CHECK(c.buffer == nullptr);
    CHECK(c.desc.formatTag == 0);
}

TEST_CASE("adpcm glue: decode") {
    FakeHost host;
    AdpcmGlue glue;
    AdpcmCodec c;
    g_log.clear();
    g_info = SfInfo{};
    g_info.frames = 5;
    g_info.samplerate = 22050;
    g_info.channels = 2;
    int inits = 0;
    // without a module the game's initialize runs first
    c.decode("dane\\a.wav", glue, [&] {
        inits++;
        glue.initializeDllPath("", host);
    });
    CHECK(inits == 1);
    CHECK(g_log == std::vector<std::string>{"open dane\\a.wav 16", "read 5", "close"});
    CHECK(c.desc.formatTag == 1);
    CHECK(c.desc.channels == 2);
    CHECK(c.desc.samplesPerSec == 22050);
    CHECK(c.desc.blockAlign == 4);
    CHECK(c.desc.avgBytesPerSec == 88200);
    CHECK(c.desc.bitsPerSample == 16);
    CHECK(c.desc.cbSize == 0);
    REQUIRE(c.buffer);
    CHECK(c.buffer->count == 20);
    CHECK(c.buffer->size == 1);
    short first;
    std::memcpy(&first, c.buffer->data.data(), 2);
    CHECK(first == 1);

    // with a module: no initialize; mono, and the block align is a short
    g_log.clear();
    g_info.channels = 1;
    g_info.samplerate = 11025;
    g_info.frames = 3;
    c.decode("b.wav", glue, [&] { inits++; });
    CHECK(inits == 1);
    CHECK(c.desc.blockAlign == 2);
    CHECK(c.desc.avgBytesPerSec == 22050);
    CHECK(c.buffer->count == 6);
}

TEST_CASE("adpcm glue: the decode header from a channel count past a short") {
    FakeHost host;
    AdpcmGlue glue;
    glue.initializeDllPath("", host);
    AdpcmCodec c;
    g_info = SfInfo{};
    g_info.frames = 0;
    g_info.samplerate = 2;
    g_info.channels = 0x18000;  // the short is -0x8000, times 2 is 0 as a short
    c.decode("c.wav", glue, [] {});
    CHECK(c.desc.channels == 0x8000);
    CHECK(c.desc.blockAlign == 0);
    CHECK(c.desc.avgBytesPerSec == 0);
}

TEST_CASE("adpcm glue: the stand-in loader finds the dll in the game data") {
    auto& vfs = bloomoo::platform::vfs();
    auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_adpcmglue";
    std::filesystem::remove_all(dir);
    vfs.setSaveDir(dir.string());
    AdpcmGlue missing;
    missing.initializeDllPath("", sndDllStandIn());
    CHECK(missing.hModule == nullptr);
    CHECK(missing.sfOpen == nullptr);
    missing.done(sndDllStandIn());

    vfs.put("sndDLL.dll", "MZ");
    AdpcmGlue glue;
    glue.initializeDllPath("", sndDllStandIn());
    CHECK(glue.hModule != nullptr);
    CHECK(glue.sfOpen == &refusedSfOpen);
    CHECK(glue.sfReadfShort == &refusedSfReadfShort);
    CHECK(glue.sfClose == &refusedSfClose);
    CHECK(sndDllStandIn().getProcAddress(glue.hModule, 4) == nullptr);
    glue.done(sndDllStandIn());
    // a free past the last load fails
    CHECK(sndDllStandIn().freeLibrary(glue.hModule) == 0);
    vfs.remove("sndDLL.dll");

    // the stubs, not under BLOOMOO_STRICT: the failure values
    SfInfo info;
    CHECK(refusedSfOpen("a.wav", 0x10, &info) == nullptr);
    CHECK(refusedSfReadfShort(nullptr, nullptr, 4) == 0);
    CHECK(refusedSfClose(nullptr) == 0);
}
