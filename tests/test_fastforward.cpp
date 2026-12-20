// F7: twenty passes per presented frame must leave the game exactly where twenty frames would
#include <doctest.h>

#include "engine/runtime.h"
#include "engine/scene.h"
#include "platform/vfs.h"

#include <algorithm>
#include <filesystem>

using namespace bloomoo;

#ifdef BLOOMOO_GAME_DIR
namespace {
struct Run {
    engine::ManualClock clk;
    engine::Runtime rt{&clk};
    explicit Run(const char* save) {
        auto dir = std::filesystem::temp_directory_path() / save;
        std::filesystem::remove_all(dir);
        platform::vfs().setSaveDir(dir.string());
        REQUIRE(rt.boot());
    }
};
}

TEST_CASE("fast forward: 20 passes per frame give the same state as 20 normal frames") {
    REQUIRE(platform::vfs().mount(BLOOMOO_GAME_DIR));
    Run a("bloomoo_ff_a");
    for (int i = 0; i < 400; i++) {
        a.clk.t += 17;
        REQUIRE(a.rt.frame());
    }
    Run b("bloomoo_ff_b");
    for (int i = 0; i < 20; i++) {
        b.clk.t += 17;  // the real frame, then nineteen more passes 17 ms of game time apart
        REQUIRE(b.rt.frames(20, 17));
    }
    CHECK(a.rt.clock().now() == b.rt.clock().now());
    REQUIRE(a.rt.currentScene());
    REQUIRE(b.rt.currentScene());
    CHECK(a.rt.currentScene()->name() == b.rt.currentScene()->name());
    CHECK(a.rt.screen.px == b.rt.screen.px);
}
#endif

#ifdef BLOOMOO_GAME_DIR
// a 60, 120 or 240 hz screen: the main loop runs passes on a fixed grid of game time
// (engine::PassPacer), so what happens does not depend on how often the screen refreshes
namespace {
struct HzRun : Run {
    using Run::Run;
    engine::PassPacer pacer;
    // until `ms` of game time has been run in passes
    void play(int hz, int ms) {
        double t = 0;
        uint32_t shown = 0;
        int left = ms / 4;
        while (left > 0) {
            t += 1000.0 / hz;
            uint32_t now = (uint32_t)t;
            uint32_t step = now - shown;
            shown = now;
            int n = std::min(left, pacer.take(step, 1, 4, rt.held()));
            if (n == 0) continue;
            left -= n;
            clk.t += 4;
            REQUIRE(rt.frames(n, 4));
        }
    }
};
}

TEST_CASE("refresh rate: 60, 120 and 240 hz run the same passes at the same game times") {
    REQUIRE(platform::vfs().mount(BLOOMOO_GAME_DIR));
    std::string scene[3];
    uint32_t now[3];
    int hz[3] = {60, 120, 240};
    for (int i = 0; i < 3; i++) {
        HzRun r(("bloomoo_hz_" + std::to_string(hz[i])).c_str());
        r.play(hz[i], 12000);
        now[i] = r.rt.clock().now();
        REQUIRE(r.rt.currentScene());
        scene[i] = r.rt.currentScene()->name();
    }
    CHECK(now[0] == now[1]);
    CHECK(now[1] == now[2]);
    CHECK(scene[0] == scene[1]);
    CHECK(scene[1] == scene[2]);
    // (the pictures are not compared: animation frames decode on worker threads, so the
    // exact frame a pass finds ready depends on the machine, not on the refresh rate)
}

TEST_CASE("PassPacer: a hidden page owes nothing, and the time away is not caught up") {
    engine::PassPacer p;
    // visible: real time is owed and run
    uint32_t s = p.realStep(17, false, 50);
    CHECK(s == 17);
    CHECK(p.take(s, 1, 4, false) == 4);
    // five seconds hidden, in throttled background ticks: nothing owed, nothing run
    int passes = 0;
    for (int i = 0; i < 5; i++) {
        s = p.realStep(1000, true, 150);
        CHECK(s == 0);
        passes += p.take(s, 1, 4, false);
    }
    CHECK(passes == 0);
    // back: the first frame skips the gap since the last background tick
    s = p.realStep(900, false, 50);
    CHECK(s == 0);
    CHECK(p.take(s, 1, 4, false) == 0);
    // then on as normal, and F7 as well
    CHECK(p.realStep(17, false, 50) == 17);
    CHECK(p.take(17, 20, 17, false) == 20);
}

TEST_CASE("PassPacer: grid steps of the owed time, nothing while held, F7 owes twenty times") {
    engine::PassPacer p;
    CHECK(p.take(17, 1, 4, false) == 4);  // 16 run, 1 owed
    CHECK(p.take(3, 1, 4, false) == 1);   // 1 + 3
    CHECK(p.take(8, 1, 4, true) == 0);    // a hold owes nothing
    CHECK(p.take(17, 20, 17, false) == 20);
    // a long stall: a second at most is owed, and it is run a few passes per frame
    engine::PassPacer q;
    CHECK(q.take(100000, 1, 4, false, 8) == 8);
    CHECK(q.take(0, 1, 4, false, 8) == 8);
}
#endif

// a clock moved by passes never saw the real time of a wait: taking it back ran the clock backwards,
// and Inertia's TICK (uint32 difference, float remainder) then never came back from RTYPE's pass
TEST_CASE("a wait does not run a pass driven clock backwards") {
    engine::ManualClock clk;
    clk.t = 5000;
    engine::Runtime rt(&clk);
    rt.manualTime = true;
    uint32_t before = rt.clock().now();
    rt.takeBackWait(100);
    CHECK(rt.clock().now() == before);
    rt.manualTime = false;
    rt.takeBackWait(100);
    CHECK(rt.clock().now() == before - 100);
}
