// port-ric: ric's CSwitchButton copy ctor 0x100161b0 and operator= 0x100162a0 (RiC-Patched/PIKLIB8.dll): every member
// copied, the rect and hotspot pointers too, so two buttons share them and each dtor 0x100d7a50 deletes them
#include <doctest.h>

#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <functional>

#include "engine/engine.h"
#include "objects/object.h"
#include "engine/game.h"
#include "objects/switchbutton_ric_riu_risp.h"

using namespace bloomoo;

namespace {
bool strictStops(const std::function<void()>& fn) {
    std::fflush(nullptr);
    pid_t pid = fork();
    if (pid == 0) {
        std::freopen("/dev/null", "w", stderr);
        std::freopen("/dev/null", "w", stdout);
        objects::strictMode() = true;
        engine::swapGame(&engine::ricRow());
        fn();
        _exit(0);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return WIFSIGNALED(st);
}
// ric's row for the case (the shared rect is ric's: switchButtonSharesRect)
struct RicScope {
    const engine::GameProfile* old = engine::swapGame(&engine::ricRow());
    ~RicScope() { engine::swapGame(old); }
};
}  // namespace

TEST_CASE("port-ric CSwitchButton copy 0x100161b0: the copy shares the rect and the hotspot") {
    RicScope ric;
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::SwitchButtonRicRiuRisp a(&eng.input(), &eng.canvas(), {1, 2, 30, 40}, 7, 0);
    a.lock(true);
    {
        objects::SwitchButtonRicRiuRisp b(a);
        CHECK(b.hs == a.hs);
        CHECK(&b.rect() == &a.rect());
        CHECK(b.isLocked());
        b.setID(9);
        CHECK(a.getID() == 9);
        // the copy's dtor deletes the shared rect and hotspot; the first button's would delete them again
    }
    CHECK(strictStops([] {
        engine::ManualClock c;
        engine::Engine e{&c};
        objects::SwitchButtonRicRiuRisp x(&e.input(), &e.canvas(), {0, 0, 5, 5}, 1, 0);
        { objects::SwitchButtonRicRiuRisp y(x); }
    }));
}

TEST_CASE("port-ric CSwitchButton operator= 0x100162a0: the target takes the source's rect and hotspot") {
    RicScope ric;
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::SwitchButtonRicRiuRisp a(&eng.input(), &eng.canvas(), {1, 2, 30, 40}, 7, 0);
    objects::SwitchButtonRicRiuRisp* b = new objects::SwitchButtonRicRiuRisp(&eng.input(), &eng.canvas(), {0, 0, 5, 5}, 3, 0);
    *b = a;
    CHECK(b->hs == a.hs);
    CHECK(b->getID() == 7);
    CHECK(b->rect().x1 == 30);
    // deleting b frees a's rect and hotspot: a's own dtor then deletes them again (a strict stop, here the guard)
    if (!objects::strictMode()) delete b;
}
