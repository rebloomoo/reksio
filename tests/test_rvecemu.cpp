// rvecemu: CXRandom::random_vector writes slot k at its static buffer + 4 k. past the buffer (N / W 1200, WC / ric 1000
// ints) the slots land on the statics after it; engine/rvecstatics.h keeps them and the port's readers of the statics
// it models read them from there. a band per game: inside the buffer, each modelled static, the rest of the block, and
// the fault (riwc .reloc 1400, ric .rsrc 1750; N / W have none below 10000)
#include <doctest.h>

#include "audio/pcm.h"
#include "engine/game.h"
#include "engine/music.h"
#include "engine/paths.h"
#include "engine/random.h"
#include "engine/rvecstatics.h"
#include "engine/sound.h"
#include "engine/timers.h"
#include "gfx/ilu.h"
#include "objects/behaviour.h"

#include <cstdio>
#include <functional>
#include <memory>
#include <sys/wait.h>
#include <unistd.h>

using namespace bloomoo;
namespace rvec = engine::rvec;

namespace {
struct GameScope {
    const engine::GameProfile* was;
    explicit GameScope(const engine::GameProfile& g) : was(engine::swapGame(&g)) { rvec::reset(); }
    ~GameScope() {
        rvec::reset();
        engine::swapGame(was);
    }
};

bool strictStops(const engine::GameProfile& g, const std::function<void()>& fn) {
    std::fflush(nullptr);
    pid_t pid = fork();
    if (pid == 0) {
        std::freopen("/dev/null", "w", stderr);
        std::freopen("/dev/null", "w", stdout);
        engine::swapGame(&g);
        rvec::reset();
        objects::strictMode() = true;
        fn();
        _exit(0);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return !(WIFEXITED(st) && WEXITSTATUS(st) == 0);
}

// a span of 1 from min: every slot gets min ((rand() + counter) % 1 == 0)
std::vector<int> fill(int count, int value) { return engine::randomVector(value, 1, count, false); }

// rate 1000 mono
std::shared_ptr<audio::Pcm> rampPcm(int frames) {
    auto p = std::make_shared<audio::Pcm>();
    p->rate = 1000;
    for (int i = 0; i < frames; i++) p->samples.push_back((int16_t)i);
    return p;
}

formats::Bitmap bmp2x2() {
    formats::Bitmap b;
    b.w = b.h = 2;
    b.px = {0x0001, 0x0841, 0xf800, 0x07e0};
    return b;
}

void loadSound() {
    engine::ManualClock c;
    engine::SoundPlayer p(c, nullptr, nullptr);
    p.setData(rampPcm(100));
}

void scaleSmooth() { (void)gfx::ilu::smoothScale(bmp2x2(), 3, 3, 1); }
}

// ---- ric --------------------------------------------------------------------------------------------------------

TEST_CASE("rvecemu ric: below 1000 the buffer only") {
    GameScope ric(engine::gameRic);
    auto v = fill(1000, 7);
    CHECK(v.size() == 1000);
    CHECK(!rvec::written(1000));
    CHECK(!rvec::timerBusy());
    CHECK(!rvec::directSoundCall("x"));
    CHECK(!strictStops(engine::gameRic, [] { (void)fill(1000, 7); }));
}

TEST_CASE("rvecemu ric: slot 1000, the TimeFunc busy byte 0x10321448") {
    GameScope ric(engine::gameRic);
    auto v = fill(1001, 0x1207);
    CHECK(v[1000] == 0x1207);
    CHECK(rvec::written(1000));
    CHECK(!rvec::written(1001));
    CHECK(rvec::timerBusy());
    CHECK(rvec::value(1000) == 0x1200);
    CHECK(!rvec::timerBusy());
    fill(1001, 0x300);
    CHECK(!rvec::timerBusy());
    // the music stream: the first 50 ms period after the write does nothing, the next one goes on
    rvec::reset();
    engine::ManualClock clk;
    engine::MusicStream m(rampPcm(3000), clk, nullptr);
    REQUIRE(m.opened());
    m.play(true);
    fill(1001, 1);
    clk.t += 50;
    m.poll();
    CHECK(m.progress() == 0);
    clk.t += 50;
    m.poll();
    CHECK(m.progress() == 100);
    CHECK(!strictStops(engine::gameRic, [] { (void)fill(1001, 1); }));
}

TEST_CASE("rvecemu ric: slot 1001, CSound4::m_pDirectSound 0x1032144c") {
    GameScope ric(engine::gameRic);
    fill(1002, 0);
    engine::ManualClock clk;
    engine::SoundPlayer s(clk, nullptr, nullptr);
    s.setData(rampPcm(100));
    CHECK(!s.hasBuffer());
    engine::MusicStream m(rampPcm(3000), clk, nullptr);
    CHECK(!m.opened());
    CHECK(strictStops(engine::gameRic, [] {
        (void)fill(1002, 0);
        loadSound();
    }));
    CHECK(strictStops(engine::gameRic, [] {
        (void)fill(1002, 0);
        engine::ManualClock c;
        engine::MusicStream ms(rampPcm(3000), c, nullptr);
    }));
    // a file that is not RIFF / WAVE leaves before the call
    CHECK(!strictStops(engine::gameRic, [] {
        (void)fill(1002, 0);
        engine::ManualClock c;
        auto p = rampPcm(100);
        p->loads = false;
        engine::SoundPlayer sp(c, nullptr, nullptr);
        sp.setData(p);
    }));
    CHECK(!strictStops(engine::gameRic, [] { (void)fill(1002, 0); }));
}

TEST_CASE("rvecemu ric: slot 1003 m_bSoundBufferCreated, 1020..1023 CWindow::exePath, 1026 CWindow::paused") {
    GameScope ric(engine::gameRic);
    // a 0 byte and m_pDirectSound 0x100: every CSound4 / CSndStream ctor calls through it
    CHECK(strictStops(engine::gameRic, [] {
        (void)fill(1004, 0x100);
        engine::ManualClock c;
        engine::SoundPlayer p(c, nullptr, nullptr);
    }));
    CHECK(strictStops(engine::gameRic, [] {
        (void)fill(1004, 0x100);
        engine::ManualClock c;
        engine::MusicStream ms(c, nullptr);
    }));
    CHECK(!strictStops(engine::gameRic, [] {
        (void)fill(1004, 1);
        engine::ManualClock c;
        engine::SoundPlayer p(c, nullptr, nullptr);
    }));
    // exePath's length 0: getEXEPath copies "", getLocalPath's name then opens in the current folder
    fill(1022, 0);
    CHECK(engine::localPath("x/Dane/a.img", "scene") == "scene/dane/a.img");
    rvec::reset();
    CHECK(engine::localPath("x/Dane/a.img", "scene") == "dane/a.img");
    // a length of 1 or more reads the written buffer: strict stops at the copy
    CHECK(strictStops(engine::gameRic, [] {
        (void)fill(1024, 5);
        (void)engine::localPath("x/Dane/a.img", "scene");
    }));
    // the guard keeps the path
    fill(1024, 5);
    CHECK(engine::localPath("x/Dane/a.img", "scene") == "dane/a.img");
    // CWindow::paused: the byte random_vector wrote, until pause / resume write it again
    fill(1027, 0x101);
    CHECK(rvec::windowPaused(false));
    fill(1027, 0x100);
    CHECK(!rvec::windowPaused(true));
    rvec::windowPauseWritten();
    CHECK(rvec::windowPaused(true));
    CHECK(!strictStops(engine::gameRic, [] { (void)fill(1750, 1); }));
}

TEST_CASE("rvecemu ric: slot 1750 on, the read-only .rsrc 0x10322000") {
    GameScope ric(engine::gameRic);
    CHECK(strictStops(engine::gameRic, [] { (void)fill(1751, 1); }));
    CHECK(strictStops(engine::gameRic, [] { (void)fill(20000, 1); }));
    auto v = fill(5000, 3);
    CHECK(v.size() == 1750);
    CHECK(rvec::written(1749));
    CHECK(!rvec::written(1750));
    CHECK(engine::randomVector(0, 0, 5000, false).empty());
}

// ---- rikn / rikwa --------------------------------------------------------------------------------------------------

TEST_CASE("rvecemu rikn / rikwa: below 1200 the buffer, the 10000 test as it was") {
    for (const engine::GameProfile* g : {&engine::gameRikn, &engine::gameRikwa}) {
        GameScope s(*g);
        CHECK(fill(1200, 4).size() == 1200);
        CHECK(!rvec::written(1199));
        CHECK(!rvec::written(1200));
        // more than 10000: "Arguments error", the buffer as it was, past 1200 the block's values
        CHECK(fill(20000, 5).size() == 10000);
        CHECK(fill(10000, 6).size() == 10000);
        CHECK(rvec::written(9999));
        CHECK(!strictStops(*g, [] { (void)fill(10000, 1); }));
        loadSound();
    }
}

TEST_CASE("rvecemu rikn / rikwa: slot 1200 the main CWindow, 1201 CWindow::paused") {
    for (const engine::GameProfile* g : {&engine::gameRikn, &engine::gameRikwa}) {
        GameScope s(*g);
        // 0x10468fe0 / 0x10466fe8: read only by the CWindow ctor and CreateSurface, before any script
        fill(1201, 9);
        CHECK(rvec::written(1200));
        CHECK(!rvec::windowPaused(false));
        fill(1202, 1);
        CHECK(rvec::windowPaused(false));
        rvec::windowPauseWritten();
        CHECK(!rvec::windowPaused(false));
    }
}

TEST_CASE("rvecemu rikn / rikwa: the path CXStrings (rootPath 1206, dllPath 1210, cd path 1214 / 1218)") {
    for (const engine::GameProfile* g : {&engine::gameRikn, &engine::gameRikwa}) {
        GameScope s(*g);
        // rootPath's length 0: getLocalPath's name opens in the current folder
        fill(1208, 0);
        CHECK(engine::localPath("x/Dane/a.img", "scene") == "scene/dane/a.img");
        // a length of 1 or more: strict stops at the copy, the guard keeps the path
        fill(1208, 3);
        CHECK(engine::localPath("x/Dane/a.img", "scene") == "dane/a.img");
        CHECK(strictStops(*g, [] {
            (void)fill(1208, 3);
            (void)engine::localPath("x/Dane/a.img", "scene");
        }));
        // a capacity over _HEAP_MAXREQ: no block, the copy writes through null
        rvec::reset();
        engine::randomVector(-8, 1, 1209, false);
        CHECK(rvec::value(1208) == -8);
        CHECK(strictStops(*g, [] {
            (void)engine::randomVector(-8, 1, 1209, false);
            (void)engine::localPath("x/Dane/a.img", "scene");
        }));
        // the cd path: "$" names
        const int cd = g == &engine::gameRikn ? 1214 : 1218;
        rvec::reset();
        fill(cd + 2, 0);
        CHECK(engine::resolveName("$a.cnv", "scene") == "scene/a.cnv");
        CHECK(strictStops(*g, [cd] {
            (void)fill(cd + 2, 2);
            (void)engine::resolveName("$a.cnv", "scene");
        }));
        // the vtable alone: only the atexit dtors read it
        rvec::reset();
        fill(1207, 7);
        CHECK(engine::localPath("x/Dane/a.img", "scene") == "dane/a.img");
    }
}

TEST_CASE("rvecemu rikn / rikwa: devil's image stack under SMOOTH (N 1223.., W 1228..)") {
    for (const engine::GameProfile* g : {&engine::gameRikn, &engine::gameRikwa}) {
        GameScope s(*g);
        const int b = g == &engine::gameRikn ? 1223 : 1228;
        // ilInit's stack, then the free list's quirk: from the second scale on each takes a new name too
        auto st = rvec::devilState();
        CHECK(st.lastUsed == 2);
        CHECK(st.stackSize == 0x400);
        scaleSmooth();
        CHECK(rvec::devilState().lastUsed == 3);
        CHECK(rvec::devilState().freeCount == 1);
        scaleSmooth();
        CHECK(rvec::devilState().lastUsed == 4);
        CHECK(rvec::devilState().freeCount == 1);
        // StackSize and LastUsed written in range: the names go on from there, nothing faults
        rvec::devilReset();
        engine::randomVector(0x300, 1, b + 2, false);
        scaleSmooth();
        // StackSize <= LastUsed: grown from the written size, 0x300 * 4 + 0x1000 bytes, 0x300 entries copied
        CHECK(rvec::devilState().stackSize == 0x700);
        CHECK(rvec::devilState().entries == 0x700);
        CHECK(rvec::devilState().lastUsed == 0x301);
        CHECK(!strictStops(*g, [b] {
            (void)engine::randomVector(0x300, 1, b + 2, false);
            scaleSmooth();
        }));
        // LastUsed past the block: the entry write leaves the heap block
        CHECK(strictStops(*g, [b] {
            (void)engine::randomVector(0x1000, 1, b + 2, false);
            scaleSmooth();
        }));
        // StackSize past the block it grows from: its memcpy of 0x500 * 4 bytes reads past the old 0x1000
        CHECK(strictStops(*g, [b] {
            (void)engine::randomVector(0x500, 1, b + 2, false);
            scaleSmooth();
        }));
        // ImageStack 0: grown anew from StackSize (here 0, a block of 0x1000 bytes), the names go on
        rvec::devilReset();
        fill(b + 4, 0);
        scaleSmooth();
        CHECK(rvec::devilState().stackValid);
        CHECK(rvec::devilState().stackSize == 0x400);
        // a written ImageStack pointer: the first entry read faults
        CHECK(strictStops(*g, [b] {
            (void)fill(b + 4, 5);
            scaleSmooth();
        }));
        // ialloc written: the first allocation calls through it
        CHECK(strictStops(*g, [b] {
            (void)fill(b + 8, 0);
            scaleSmooth();
        }));
        // the guard: the scale as before, the stack as before the call
        rvec::devilReset();
        fill(b + 10, 0);
        auto r = gfx::ilu::smoothScale(bmp2x2(), 3, 3, 1);
        CHECK(r.w == 3);
        CHECK(rvec::devilState().lastUsed == 2);
        // nothing past ifree written: no fault
        rvec::reset();
        CHECK(!strictStops(*g, [] { scaleSmooth(); }));
    }
}

TEST_CASE("rvecemu rikwa: slot 1214 gameProductPath, GETROOTPATH's copy") {
    GameScope s(engine::gameRikwa);
    fill(1216, 0);
    CHECK(rvec::cxCopy(1214, "x") == rvec::Cx::Empty);
    CHECK(strictStops(engine::gameRikwa, [] {
        (void)fill(1216, 4);
        (void)rvec::cxCopy(1214, "x");
    }));
}

// ---- riwc ----------------------------------------------------------------------------------------------------------

TEST_CASE("rvecemu riwc: the bands of 0x10330a20 (1000 ints), .reloc at 1400") {
    GameScope s(engine::gameRiwc);
    CHECK(fill(1000, 2).size() == 1000);
    CHECK(!rvec::written(1000));
    // 1000: the TimeFunc busy byte 0x103319c0 (0x100d6dd0)
    fill(1001, 1);
    CHECK(rvec::timerBusy());
    CHECK(!rvec::timerBusy());
    // 1008 m_pDirectSound, 1010 m_bSoundBufferCreated
    rvec::reset();
    fill(1009, 0);
    CHECK(rvec::directSoundCall("x"));
    CHECK(strictStops(engine::gameRiwc, [] {
        (void)fill(1009, 0);
        loadSound();
    }));
    CHECK(strictStops(engine::gameRiwc, [] {
        (void)fill(1011, 0x100);
        engine::ManualClock c;
        engine::SoundPlayer p(c, nullptr, nullptr);
    }));
    // 1013 CSoundCodec::codecs: getCodec reads through it before the buffer
    rvec::reset();
    fill(1014, 0);
    CHECK(rvec::codecTableRead("x"));
    // 1014 hModule: 0 runs initialize again, else the function pointers are called
    rvec::reset();
    fill(1015, 0);
    CHECK(rvec::adpcmModule() == rvec::AdpcmModule::Zero);
    fill(1015, 3);
    CHECK(rvec::adpcmModule() == rvec::AdpcmModule::Garbage);
    CHECK(strictStops(engine::gameRiwc, [] {
        (void)fill(1016, 3);
        rvec::adpcmCall("x");
    }));
    // 1034 rootPath, 1038 cd path, 1044 paused
    rvec::reset();
    fill(1036, 0);
    CHECK(engine::localPath("x/Dane/a.img", "scene") == "scene/dane/a.img");
    fill(1045, 1);
    CHECK(rvec::windowPaused(false));
    // the fault
    CHECK(fill(1400, 2).size() == 1400);
    CHECK(fill(5000, 2).size() == 1400);
    CHECK(fill(20000, 2).size() == 10000);
    CHECK(strictStops(engine::gameRiwc, [] { (void)fill(1401, 1); }));
    CHECK(!strictStops(engine::gameRiwc, [] { (void)fill(1400, 1); }));
    CHECK(!strictStops(engine::gameRiwc, [] { (void)fill(20000, 1); }));
}
