// the riwc merge's own rows: CXArray::insertAt 0x100eb020 on the riwc split, the GetTickCount step, Scale's
// _ftol. the riwc row is not a game that runs yet, so it is put in place for a case (engine::swapGame) and
// checked against rikn's 0x1002c9c0
#include <doctest.h>

#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <functional>

#include "engine/game.h"
#include "engine/game_riwc.h"
#include "engine/xvalues.h"
#include "formats/image.h"
#include "objects/behaviour.h"
#include "objects/canvasobserver.h"
#include "objects/x87_math.h"
#include "crt/msvcrt_xp.h"

using namespace bloomoo;

namespace {

// runs fn in a child with strict mode on; true when it aborted (strictCrash)
bool strictStops(const std::function<void()>& fn) {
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

struct AsGame {
    const engine::GameProfile* was;
    explicit AsGame(const engine::GameProfile& g) : was(engine::swapGame(&g)) {}
    ~AsGame() { engine::swapGame(was); }
};

}

TEST_CASE("riwc CXArray::insertAt 0x100eb020: the row's own, rikn and rikwa keep the shared one") {
    CHECK(engine::gameRiwc.xarrayInsertAt == engine::xarrayInsertAtRiwc);
    CHECK(engine::gameRikn.xarrayInsertAt == nullptr);
    CHECK(engine::gameRikwa.xarrayInsertAt == nullptr);
}

TEST_CASE("riwc CXArray::insertAt 0x100eb020: the slots as rikn's, the shift's first store one past the buffer") {
    int p1, p2, p3, q, r;
    AsGame g(engine::gameRiwc);
    bool was = objects::strictMode();
    objects::strictMode() = false;
    engine::XArraySlots a(4, 0.75f);
    a.add(&p1);
    a.add(&p2);
    // 4 * 0.75 = 3, not below 3: no grow. k = 4 > 3: arr[4] = arr[3] (past the buffer, dropped), then stop
    a.insertAt(3, &p3);
    CHECK(a.capacity() == 4);
    CHECK(a.count == 3);
    CHECK(a.slots[3] == &p3);
    // arr[4] = arr[3] dropped, arr[3] = arr[2], arr[2] = arr[1], arr[1] = arr[0]: what is in the slots is
    // rikn's; p3 went to the slot past the buffer
    a.insertAt(0, &q);
    CHECK(a.count == 4);
    CHECK(a.slots[0] == &q);
    CHECK(a.slots[1] == &p1);
    CHECK(a.slots[2] == &p2);
    CHECK(a.slots[3] == nullptr);
    // 3 < 4: doubleSize to 8, then the shift from arr[8]
    a.insertAt(4, &r);
    CHECK(a.capacity() == 8);
    CHECK(a.slots[4] == &r);
    CHECK(a.count == 5);
    objects::strictMode() = was;

    // every insert below the capacity stores arr[cap]: a strict stop in riwc, none in rikn
    auto insert0 = [] {
        engine::XArraySlots z(4, 0.75f);
        int x;
        z.insertAt(0, &x);
    };
    CHECK(strictStops(insert0));
    {
        AsGame n(engine::gameRikn);
        CHECK_FALSE(strictStops(insert0));
    }
    // a capacity of 0 spins in doubleSize as in rikn
    CHECK(strictStops([] {
        engine::XArraySlots z(0, 0.75f);
        int x;
        z.insertAt(1, &x);
    }));
}

TEST_CASE("riwc CXArray::insertAt 0x100eb020: the grow loop compares the float of i") {
    // i = 16777219 is 16777220 as a float. capacity 3 times 2796203.25 = 8388609.75 < i: doubleSize to 6, whose
    // 16777219.5 is not below i (rikn stops, 0x1002c9ef compares the double) but is below the float (riwc
    // 0x100eb04a fcomp float [esp + 4]): one more doubleSize, to 12
    const float f = 2796203.25f;
    REQUIRE((double)f == 2796203.25);
    REQUIRE((float)16777219 == 16777220.0f);
    int x;
    bool was = objects::strictMode();
    objects::strictMode() = false;
    {
        AsGame g(engine::gameRiwc);
        engine::XArraySlots a(3, f);
        a.insertAt(16777219, &x);  // past the slots either way: the guard writes nothing
        CHECK(a.capacity() == 12);
        CHECK(a.count == 1);
    }
    {
        AsGame g(engine::gameRikn);
        engine::XArraySlots a(3, f);
        a.insertAt(16777219, &x);
        CHECK(a.capacity() == 6);
    }
    objects::strictMode() = was;
}

TEST_CASE("riwc GetTickCount step: 15.625 ms in the game, BLOOMOO_TICKSTEP_MS for the wine-trace compares") {
    // the setting's value: unset, empty or not a positive number keeps the game's step
    CHECK(engine::tickStepMsRiwc(nullptr) == 0);
    CHECK(engine::tickStepMsRiwc("") == 0);
    CHECK(engine::tickStepMsRiwc("0") == 0);
    CHECK(engine::tickStepMsRiwc("-1") == 0);
    CHECK(engine::tickStepMsRiwc("x") == 0);
    CHECK(engine::tickStepMsRiwc("1x") == 0);
    CHECK(engine::tickStepMsRiwc("1") == 1.0);
    CHECK(engine::tickStepMsRiwc("15.625") == 15.625);
    // the game's step: floor(n * 15.625), n = ms * 64 / 1000
    for (uint32_t ms : {0u, 1u, 15u, 16u, 31u, 32u, 46u, 47u, 1000u, 123456u})
        CHECK(engine::animTickRiwcStep(ms, 0) == (uint32_t)((uint64_t)ms * 64 / 1000 * 1000 / 64));
    CHECK(engine::animTickRiwcStep(15, 0) == 0);
    CHECK(engine::animTickRiwcStep(16, 0) == 15);
    CHECK(engine::animTickRiwcStep(47, 0) == 46);
    // 15.625 given as the setting is the same clock
    for (uint32_t ms = 0; ms < 5000; ms += 7) CHECK(engine::animTickRiwcStep(ms, 15.625) == engine::animTickRiwcStep(ms, 0));
    // 1 ms: wine's GetTickCount, every ms
    for (uint32_t ms : {0u, 1u, 15u, 16u, 47u, 123456u}) CHECK(engine::animTickRiwcStep(ms, 1.0) == ms);
    // the row's hook, with the setting unset in the tests: the game's step
    CHECK(engine::gameRiwc.animTick(47) == 46);
}

TEST_CASE("riwc CMC_CanvasObserver::getBehavioursList 0x1005da60: eight names, no ONINITIALUPDATED") {
    objects::CanvasObserver co(nullptr, "CO");
    CHECK(co.signalNames().size() == 9);
    CHECK(co.signalNames().back() == "ONINITIALUPDATED");
    AsGame g(engine::gameRiwc);
    auto n = co.signalNames();
    REQUIRE(n.size() == 8);
    CHECK(n.back() == "ONWINDOWFOCUSOFF");
    for (auto& s : n) CHECK(s != "ONINITIALUPDATED");
}

TEST_CASE("riwc CGraphicsObject::Scale 0x10030520 takes xp msvcrt's _ftol (thunk 0x10100f1a), not msvcr80's") {
    // 1 x 1 by sx = 2^32 + 3: w * sx = 4294967299 fits no int. xp's _ftol keeps the int64's low dword, 3;
    // msvcr80's _ftol2 gives 0x80000000, which would leave no picture
    const double sx = 4294967299.0;
    REQUIRE(riwc::crt::ftol(sx) == 3);
    REQUIRE(objects::x87::ftol(sx) == (int)0x80000000);
    formats::Bitmap b;
    b.w = 1;
    b.h = 1;
    b.px = {0x1234};
    gfx::scaleRiwc(b, sx, 1.0);
    CHECK(b.w == 3);
    CHECK(b.h == 1);
    REQUIRE(b.px.size() == 3);
    // ftol(x / sx) is 0 for every column
    for (uint16_t p : b.px) CHECK(p == 0x1234);
}
