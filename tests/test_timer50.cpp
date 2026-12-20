// timer50: a TIMER of elapse 50 on the headless clock (1000, then 17, 17, 16 ms a pass; app_main.cpp endFrame), which
// is the clock patch_dll.py's virtual clock gives the original (vtick: 1000 + ceil(pass * 1000 / 60)).
// CXTimer::domodal 0x101005b0 (rikn): GetTickCount per entry, due when elapse * (count + 1) + start <= it.
// this file runs with BLOOMOO_TICKSTEP_MS=1 (CMakeLists.txt), as the wine compares do (scenediff.sh): the entry
// fires every 3 passes, as the original does on the virtual clock. on the shipped 15.625 ms step it fires a pass
// later on four ticks of five (4, 7, 10, 13, 15, 19, ...), the r4a / r4b difference of depth16/rerun
#include <doctest.h>

#include "engine/anim.h"
#include "engine/game.h"
#include "engine/timers.h"

#include <vector>

using namespace bloomoo;

namespace {

// the passes after the add on which the entry fired, the add on pass `start`
std::vector<int> firings(int start) {
    engine::ManualClock clk;
    clk.t = 1000;
    int frame = 0;
    auto step = [&] {
        frame++;
        clk.t += (frame % 3 == 0) ? 16 : 17;
    };
    for (int i = 0; i < start; i++) step();
    engine::TimerList tl(clk);
    int id = 0;
    std::vector<int> at;
    int pass = 0;
    tl.add(&id, 50, [&] { at.push_back(pass); });
    for (pass = 1; pass <= 48; pass++) {
        step();
        tl.poll();
    }
    return at;
}

// the same entry on a GetTickCount of animTickRiwcStep's step (the formula of domodal 0x101005b0)
std::vector<int> firingsAtStep(int start, double stepMs) {
    auto ms = [](int p) { return 1000u + (uint32_t)((p * 1000 + 59) / 60); };
    const uint32_t s = engine::animTickRiwcStep(ms(start), stepMs);
    std::vector<int> at;
    uint32_t count = 0;
    for (int p = start + 1; p <= start + 48; p++)
        if (50 * (count + 1) + s <= engine::animTickRiwcStep(ms(p), stepMs)) {
            count++;
            at.push_back(p - start);
        }
    return at;
}

}

TEST_CASE("timer50: an elapse of 50 fires every 3 passes on the wine compares' 1 ms GetTickCount") {
    const engine::GameProfile* was = engine::swapGame(&engine::gameRikn);
    const std::vector<int> every3{3, 6, 9, 12, 15, 18, 21, 24, 27, 30, 33, 36, 39, 42, 45, 48};
    for (int start = 0; start < 3; start++) CHECK(firings(start) == every3);
    CHECK(firingsAtStep(0, 1) == every3);
    engine::swapGame(was);
}

TEST_CASE("timer50: on the 15.625 ms GetTickCount an elapse of 50 fires a pass later on four ticks of five") {
    const std::vector<int> stepped{4, 7, 10, 13, 15, 19, 22, 25, 28, 30, 34, 37, 40, 43, 45};
    CHECK(firingsAtStep(0, 0) == stepped);
}
