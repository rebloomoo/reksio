// rispspeed: 14PERLY's reksio speed. his walk is reksio:onFrameChanged=ruchreksia (reksio^Move(movex, movey), 4 px a
// frame), his fps 16 raised by one on every tick of timergazu (elapse 100) while the mouse is down, up to 50.
// CAnimationManager::domodal 0x10001140 steps an animo when 1000 / fps <= GetTickCount - its last tick (vt 0x64
// 0x10003660, CAnimo +0x274); CXTimer::domodal 0x1005b9b0 fires when start + elapse <= GetTickCount. both read
// GetTickCount, 15.625 ms steps (animTickRiwc)
#include <doctest.h>

#include "engine/anim.h"
#include "engine/game.h"
#include "engine/game_core_risp.h"
#include "engine/timers.h"

#include <vector>

using namespace bloomoo;

namespace {

struct RispScope {
    const engine::GameProfile* was;
    RispScope() : was(engine::swapGame(&engine::rispRow())) {}
    ~RispScope() { engine::swapGame(was); }
};

struct FpsPlayable : engine::Playable {
    int fps = 16;
    int steps = 0;
    bool isPlaying() const override { return true; }
    int playableFps() const override { return fps; }
    void step() override { steps++; }
    void pausePlayable() override {}
    void resumePlayable() override {}
    bool isPausedPlayable() const override { return false; }
};

// the frames one second of 4 ms passes gives at an fps
int framesPerSecond(int fps) {
    engine::ManualClock clk;
    clk.t = 0;
    engine::AnimationManager am(clk);
    FpsPlayable p;
    p.fps = fps;
    am.add(&p);
    for (int i = 0; i < 250; i++) {
        clk.t += 4;
        am.domodal();
    }
    am.remove(&p);
    return p.steps;
}

}

TEST_CASE("rispspeed: 14PERLY's reksio steps 16 frames a second at fps 16 and 32 at fps 32..50") {
    RispScope risp;
    CHECK(framesPerSecond(16) == 16);
    // 1000 / 31 = 32 ms: GetTickCount's steps are 15 or 16 ms apart, two of them are 31 or 32
    CHECK(framesPerSecond(31) == 24);
    CHECK(framesPerSecond(32) == 32);
    CHECK(framesPerSecond(50) == 32);
    // 4 px a frame: 64 px/s at rest, 128 px/s at full speed
    CHECK(framesPerSecond(16) * 4 == 64);
    CHECK(framesPerSecond(50) * 4 == 128);
}

TEST_CASE("rispspeed: CXTimer reads GetTickCount's 15.625 ms steps, an elapse of 100 fires every 109.375 ms") {
    RispScope risp;
    engine::ManualClock clk;
    clk.t = 0;
    engine::TimerList tl(clk);
    int id = 0, ticks = 0;
    std::vector<uint32_t> at;
    tl.add(&id, 100, [&] {
        ticks++;
        at.push_back(clk.t);
    });
    for (int i = 0; i < 250; i++) {
        clk.t += 4;
        tl.poll();
    }
    // GetTickCount 109 (7 steps) after its start: 112, 220, 328, ... on the 4 ms grid
    REQUIRE(at.size() >= 2);
    CHECK(at[0] == 112);
    CHECK(at[1] == 220);
    CHECK(ticks == 9);
}
