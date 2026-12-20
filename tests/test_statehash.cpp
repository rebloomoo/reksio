// the state checks' pieces (the state hash the overlay and sekai checks compare, the state text the web checks
// read, tests/web/launcher_e2e.js and semstate_e2e.js): the state hash,
// the mixer's stepped mode, the job queue's idle answer
#include <doctest.h>

#include "audio/mixer.h"
#include "audio/pcm.h"
#include "engine/random.h"
#include "engine/runtime.h"
#include "engine/statehash.h"
#include "objects/sequence.h"
#include "platform/jobs.h"
#include "platform/vfs.h"
#include "script/interp.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <thread>

using namespace bloomoo;

TEST_CASE("mixer manual: the device gets silence and moves nothing, advance moves the voices") {
    audio::Mixer m;
    auto p = std::make_shared<audio::Pcm>();
    p->rate = 44100;
    p->samples.assign(1000, 500);
    int id = m.play(p, 0, 0, false);
    m.setManual(true);
    uint64_t f0 = m.fingerprint();
    int16_t out[64];
    m.mix(out, 32);
    CHECK(std::all_of(out, out + 64, [](int16_t v) { return v == 0; }));
    CHECK(m.position(id) == 0);
    CHECK(m.fingerprint() == f0);
    m.advance(176);
    CHECK(m.position(id) == 176);
    CHECK(m.fingerprint() != f0);
    // advance goes on while the page holds the sound too: the passes own the time
    m.setHeld(true);
    m.advance(10);
    CHECK(m.position(id) == 186);
}

TEST_CASE("mixer fingerprint: the same voices at the same places give the same print") {
    auto p = std::make_shared<audio::Pcm>();
    p->rate = 22050;
    p->samples.assign(500, 1);
    audio::Mixer a, b;
    a.play(p, -100, 0, true);
    b.play(p, -100, 0, true);
    a.advance(300);
    b.advance(100);
    b.advance(200);
    CHECK(a.fingerprint() == b.fingerprint());
    b.setVolume(1, -200);
    CHECK(a.fingerprint() != b.fingerprint());
}

TEST_CASE("jobs idle: false while a job is queued or runs, true once the workers wait again") {
    platform::startJobs();
    auto idleSoon = [] {
        for (int i = 0; i < 400; i++) {
            if (platform::jobsIdle()) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        return false;
    };
    REQUIRE(idleSoon());
    std::atomic<bool> go{false}, ran{false};
    platform::runInBackground([&] {
        while (!go) std::this_thread::yield();
        ran = true;
    });
    CHECK_FALSE(platform::jobsIdle());
    go = true;
    CHECK(idleSoon());
    CHECK(ran);
}

#ifdef BLOOMOO_GAME_DIR
namespace {
struct HashRun {
    engine::ManualClock clk;
    engine::Runtime rt{&clk};
    explicit HashRun(const char* save) {
        // both generators and the temp behaviour counter are process wide: each run starts from the same seeds
        engine::seedRandom(12345);
        objects::seedCrtRand(1);
        script::resetTempIds();
        auto dir = std::filesystem::temp_directory_path() / save;
        std::filesystem::remove_all(dir);
        platform::vfs().setSaveDir(dir.string());
        REQUIRE(rt.boot());
    }
    void run(int n) {
        for (int i = 0; i < n; i++) {
            clk.t += 17;
            REQUIRE(rt.frame());
        }
    }
};
}

TEST_CASE("state hash: two runs with the same passes match, a moved mouse or one more pass does not") {
    REQUIRE(platform::vfs().mount(BLOOMOO_GAME_DIR));
    HashRun a("bloomoo_sh_a");
    a.run(300);
    HashRun b("bloomoo_sh_b");
    b.run(300);
    CHECK(engine::stateText(a.rt) == engine::stateText(b.rt));
    CHECK(engine::screenHash(a.rt.screen) == engine::screenHash(b.rt.screen));
    uint64_t at = engine::stateHash(a.rt);
    CHECK(engine::stateHash(a.rt) == at);  // reading it changes nothing
    a.rt.input().mouseMoved(123, 321);
    CHECK(engine::stateHash(a.rt) != at);
    b.run(1);
    CHECK(engine::stateHash(b.rt) != at);
    CHECK(b.rt.passCount == a.rt.passCount + 1);
}
#endif
