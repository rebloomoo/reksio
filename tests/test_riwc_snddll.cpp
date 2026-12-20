// riwc's sndDLL.dll: the crt start (entry 0x10024599, crt init 0x100244ee, dll main 0x1002463c)
// and riwc's CSoundCodec_ADPCM::initialize 0x100d9c10 with the shared done 0x100d9c90 and decode 0x100d9cb0
#include <doctest.h>

#include "snddll/snddll.h"

#include <string>
#include <vector>

using namespace bloomoo::riwc::snddll;
namespace engine = bloomoo::engine;

namespace {
struct CountingHost : CrtHost {
    int fdiv = 7;
    bool failMalloc = false;
    int mallocs = 0, frees = 0;
    std::vector<std::pair<Pvfv*, Pvfv*>> initterms;
    int adjustFdiv() override { return fdiv; }
    void* malloc(size_t n) override {
        mallocs++;
        if (failMalloc) return nullptr;
        CHECK(n == 0x80);
        return CrtHost::malloc(n);
    }
    void free(void* p) override {
        frees++;
        CrtHost::free(p);
    }
    void initterm(Pvfv* b, Pvfv* e) override {
        initterms.push_back({b, e});
        CrtHost::initterm(b, e);
    }
};

std::vector<int> g_calls;
void atexitA() { g_calls.push_back(1); }
void atexitB() { g_calls.push_back(2); }

int g_rawResult = 1;
std::vector<int> g_rawReasons;
int rawMain(Hmodule, int reason, void*) {
    g_rawReasons.push_back(reason);
    return g_rawResult;
}
}

TEST_CASE("riwc snddll: crt init attach and detach") {
    CountingHost host;
    Module m;
    m.host = &host;
    CHECK(crtInit(m, &m, kProcessAttach) == 1);
    CHECK(m.adjustFdiv == 7);
    CHECK(m.attachCount == 1);
    REQUIRE(m.atexitBegin);
    CHECK(m.atexitEnd == m.atexitBegin);
    CHECK(*m.atexitBegin == nullptr);
    // the one-entry initializer table 0x10026000..0x10026004
    REQUIRE(host.initterms.size() == 1);
    CHECK(host.initterms[0].first == m.initTable);
    CHECK(host.initterms[0].second == m.initTable + 1);

    CHECK(crtInit(m, &m, kProcessDetach) == 1);
    CHECK(m.attachCount == 0);
    CHECK(m.atexitBegin == nullptr);
    CHECK(host.frees == 1);
    // a second detach has no attach left
    CHECK(crtInit(m, &m, kProcessDetach) == 0);
    CHECK(host.frees == 1);
}

TEST_CASE("riwc snddll: crt init detach runs the atexit table backwards") {
    CountingHost host;
    Module m;
    m.host = &host;
    REQUIRE(crtInit(m, &m, kProcessAttach) == 1);
    // nothing in the dll adds to the table; filled here to check the walk
    m.atexitBegin[0] = &atexitA;
    m.atexitBegin[1] = nullptr;
    m.atexitBegin[2] = &atexitB;
    m.atexitEnd = m.atexitBegin + 3;
    g_calls.clear();
    CHECK(crtInit(m, &m, kProcessDetach) == 1);
    CHECK(g_calls == std::vector<int>{2, 1});
    CHECK(m.atexitBegin == nullptr);
    // the end pointer is left as it was
    CHECK(m.atexitEnd != nullptr);
}

TEST_CASE("riwc snddll: crt init with a failing malloc and the thread reasons") {
    CountingHost host;
    host.failMalloc = true;
    Module m;
    m.host = &host;
    CHECK(crtInit(m, &m, kProcessAttach) == 0);
    CHECK(m.attachCount == 0);
    CHECK(host.initterms.empty());
    // thread attach and detach only copy _adjust_fdiv
    host.fdiv = 3;
    CHECK(crtInit(m, &m, kThreadAttach) == 1);
    CHECK(m.adjustFdiv == 3);
    CHECK(crtInit(m, &m, kThreadDetach) == 1);
    CHECK(m.attachCount == 0);
}

TEST_CASE("riwc snddll: dll main") {
    CountingHost host;
    Module m;
    m.host = &host;
    CHECK(dllMain(m, &m, kThreadAttach) == 1);
    CHECK_FALSE(host.threadCallsOff);
    CHECK(dllMain(m, &m, kProcessAttach) == 1);
    CHECK(host.threadCallsOff);
    CountingHost host2;
    m.host = &host2;
    m.rawDllMain = &rawMain;
    CHECK(dllMain(m, &m, kProcessAttach) == 1);
    CHECK_FALSE(host2.threadCallsOff);
}

TEST_CASE("riwc snddll: entry") {
    CountingHost host;
    Module m;
    m.host = &host;
    // a detach before any attach fails at once
    CHECK(entry(m, &m, kProcessDetach, nullptr) == 0);
    CHECK(host.mallocs == 0);
    CHECK(entry(m, &m, kProcessAttach, nullptr) == 1);
    CHECK(m.attachCount == 1);
    CHECK(host.threadCallsOff);
    CHECK(entry(m, &m, kThreadAttach, nullptr) == 1);
    CHECK(entry(m, &m, kThreadDetach, nullptr) == 1);
    CHECK(m.attachCount == 1);
    CHECK(entry(m, &m, kProcessDetach, nullptr) == 1);
    CHECK(m.attachCount == 0);
    CHECK(host.frees == 1);
    // an unknown reason only runs dll main
    CHECK(entry(m, &m, 5, nullptr) == 1);

    // a failing crt init fails the attach
    CountingHost bad;
    bad.failMalloc = true;
    Module m2;
    m2.host = &bad;
    CHECK(entry(m2, &m2, kProcessAttach, nullptr) == 0);
    CHECK_FALSE(bad.threadCallsOff);
}

TEST_CASE("riwc snddll: entry with a raw dll main hook") {
    CountingHost host;
    Module m;
    m.host = &host;
    m.rawDllMain = &rawMain;
    g_rawReasons.clear();
    g_rawResult = 0;
    CHECK(entry(m, &m, kProcessAttach, nullptr) == 0);
    CHECK(g_rawReasons == std::vector<int>{kProcessAttach});
    CHECK(host.mallocs == 0);
    g_rawResult = 1;
    g_rawReasons.clear();
    CHECK(entry(m, &m, kProcessAttach, nullptr) == 1);
    CHECK(g_rawReasons == std::vector<int>{kProcessAttach});
    g_rawResult = 9;
    g_rawReasons.clear();
    // the detach ends in the hook, whose result is returned
    CHECK(entry(m, &m, kProcessDetach, nullptr) == 9);
    CHECK(g_rawReasons == std::vector<int>{kProcessDetach});
}

TEST_CASE("riwc snddll: the glue loads at start and frees at exit") {
    std::vector<std::string> asked;
    CountingHost host;
    SndDllLoader loader([&](const std::string& p) { asked.push_back(p); return true; }, &host);
    engine::AdpcmGlue glue;
    initialize(glue, "C:\\Gry\\Wehikul\\", loader);
    REQUIRE(asked.size() == 1);
    CHECK(asked[0] == "C:\\Gry\\Wehikul\\sndDLL.dll");
    CHECK(glue.hModule == &loader.module);
    CHECK(loader.module.attachCount == 1);
    CHECK(host.threadCallsOff);
    CHECK(glue.sfOpen == &engine::refusedSfOpen);
    CHECK(glue.sfReadfShort == &engine::refusedSfReadfShort);
    CHECK(glue.sfClose == &engine::refusedSfClose);
    CHECK(loader.getProcAddress(glue.hModule, 4) == nullptr);
    CHECK(loader.getProcAddress(glue.hModule, 0) == nullptr);

    glue.done(loader);
    CHECK(loader.refs == 0);
    CHECK(loader.module.attachCount == 0);
    CHECK(host.frees == 1);
    // done leaves the handle and the pointers as they were
    CHECK(glue.hModule == &loader.module);
    CHECK(glue.sfOpen == &engine::refusedSfOpen);
}

TEST_CASE("riwc snddll: the glue without the dll") {
    SndDllLoader loader([](const std::string&) { return false; });
    engine::AdpcmGlue glue;
    initialize(glue, "x/", loader);
    CHECK(glue.hModule == nullptr);
    CHECK(glue.sfOpen == nullptr);
    CHECK(loader.module.attachCount == 0);
    glue.done(loader);
    CHECK(loader.refs == 0);
}

TEST_CASE("riwc snddll: a second load only counts") {
    CountingHost host;
    SndDllLoader loader([](const std::string&) { return true; }, &host);
    engine::AdpcmGlue a, b;
    initialize(a, "", loader);
    initialize(b, "", loader);
    CHECK(loader.refs == 2);
    CHECK(host.mallocs == 1);
    a.done(loader);
    CHECK(loader.module.attachCount == 1);
    b.done(loader);
    CHECK(loader.module.attachCount == 0);
    CHECK(loader.freeLibrary(&loader.module) == 0);
}

TEST_CASE("riwc snddll: a failed attach fails the load") {
    CountingHost host;
    host.failMalloc = true;
    SndDllLoader loader([](const std::string&) { return true; }, &host);
    engine::AdpcmGlue glue;
    initialize(glue, "", loader);
    CHECK(glue.hModule == nullptr);
    CHECK(loader.refs == 0);
}

TEST_CASE("riwc snddll: decode (shared, unreachable in riwc) through riwc's initialize and the stubs") {
    // not under BLOOMOO_STRICT: the stubs return the failure values, sf_open's info stays zero
    CountingHost host;
    SndDllLoader loader([](const std::string&) { return true; }, &host);
    engine::AdpcmGlue glue;
    engine::AdpcmCodec codec;
    int inits = 0;
    codec.decode("dane\\a.wav", glue, [&] {
        inits++;
        initialize(glue, "", loader);
    });
    CHECK(inits == 1);
    CHECK(glue.hModule == &loader.module);
    CHECK(codec.desc.formatTag == 1);
    CHECK(codec.desc.bitsPerSample == 16);
    CHECK(codec.desc.channels == 0);
    REQUIRE(codec.buffer);
    CHECK(codec.buffer->count == 0);
    glue.done(loader);
    CHECK(loader.refs == 0);
}
