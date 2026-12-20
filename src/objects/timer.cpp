#include "objects/timer.h"

#include "engine/engine.h"
#include "engine/game.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "script/cnv.h"
#include "script/xstring.h"

namespace bloomoo::objects {

// CMC_Timer ctor 0x100014c9
Timer::Timer(Container* c, std::string name, engine::Engine& eng, const script::CnvElement* e)
    : Object(c, std::move(name), TTimer), eng_(eng) {
    if (e) {
        std::string en = e->get("ENABLED");
        elapse = e->get("ELAPSE");
        if (!elapse.empty()) eng_.timers().add(this, (uint32_t)script::toNumber(elapse), [this] { onTimer(); });
        tickLimit = e->getInt("TICKS");
        // riu's ctor 0x10076900 sets +0x40 to 1 and reads no ENABLED
        if (!engine::game().timerNoEnabledProp && !en.empty() && !script::equalsIgnoreCase(en, "true")) enabled = false;
        initHandlers(c, e);
    }
}

// ~CMC_Timer N 0x10098d50: CXTimer::remove(this) always, which flags the first entry of the id
// only; another one (serialize's) stays with a notificator that is gone
Timer::~Timer() {
    eng_.timers().remove(this);
    eng_.timers().orphan(this);
}

// CMC_Timer::serialize N 0x10098fe0 / W 0x10099700: CMC_Object::serialize 0x100016bd first (not
// written here, as for CMC_Array, CMC_EditBox and CMC_Image). storing: ELAPSE (+0x5c, the CXString
// operator<< 0x10001c76) and TICKS (+0x58, operator<<(int) 0x100047c3). loading: both read back
// (0x100031e8, 0x10007243), then CXTimer::add(this, toNumber(ELAPSE), +0x48) again: a second entry
// next to the ctor's, both firing onTimer
void Timer::serialize(XArchive& ar) {
    if (ar.storing) {
        ar.putString(elapse);
        ar.putInt(tickLimit);
        return;
    }
    ar.getString(elapse);
    int32_t t = tickLimit;
    ar.getInt(t);
    tickLimit = t;
    eng_.timers().add(this, (uint32_t)script::toNumber(elapse), [this] { onTimer(); });
}

void Timer::init() {
    // CMC_Object::init: the +0x34 flag [0]
    if (signalFlag("ONINIT")) onSignal("ONINIT");
}

// CMC_Timer::onTimer 0x10002685
void Timer::onTimer() {
    if (!enabled) return;
    ticks++;
    if (tickLimit > 0 && ticks == tickLimit) enabled = false;
    // the +0x34 flag [3] ONTICK
    if (!signalFlag("ONTICK")) return;
    if (!onSignal("ONTICK^" + std::to_string(ticks))) onSignal("ONTICK");
}

// CMC_Timer::enable 0x10002720
void Timer::enable() {
    // riu's 0x10076f20 tests nothing: an enabled timer starts its count and its entry again
    if (enabled && !engine::game().timerEnableAlways) return;
    ticks = 0;
    enabled = true;
    eng_.timers().reset(this);
}

void Timer::pause() {
    enabled = false;
    eng_.timers().pauseAll();
}

void Timer::resume() {
    if (enabled) return;
    enabled = true;
    eng_.timers().resumeAll();
}

void Timer::reset() {
    eng_.timers().reset(this);
    ticks = 0;
}

// CMC_Timer_Runner::run 0x10099440
Value Timer::call(script::Ctx& ctx, const std::string& m, script::Args& a) {
    // risp's runner by name (GameProfile::runnerOverrideColl, game_coll_risp.cpp); null or false for the others
    if (auto own = engine::game().runnerOverrideColl)
        if (Value r; own(*this, ctx, m, a, r)) return r;
    if (m == "ENABLE") { enable(); return {}; }
    if (m == "DISABLE") { disable(); return {}; }
    if (m == "PAUSE") { pause(); return {}; }
    if (m == "RESUME") { resume(); return {}; }
    if (m == "GETTICKS") return Value::ofInt(ticks);
    if (m == "RESET") { reset(); return {}; }
    // set 0x1000709a / setElapse 0x1000149c take an integer; CMC_Runner::getParameter
    // 0x1000605f reads a missing one past the vector
    if (m == "SET") {
        if (a.empty() && strictMode()) strictCrash("CMC_Timer_Runner::run 0x10099440 SET (missing argument)");
        eng_.timers().reset(this);
        // riwc 0x100b54a0 / ric 0x100acda0 / riu 0x10076f70: the argument into the tick counter, the limit kept
        if (engine::game().timerSetWritesTicks) {
            ticks = a.empty() ? 0 : a[0].toInt();
            return {};
        }
        tickLimit = a.empty() ? 0 : a[0].toInt();
        if (engine::game().timerSetClearsTicks) ticks = 0;
        return {};
    }
    if (m == "SETELAPSE") {
        if (a.empty() && strictMode()) strictCrash("CMC_Timer_Runner::run 0x10099440 SETELAPSE (missing argument)");
        if (auto* t = eng_.timers().find(this)) t->elapse = (uint32_t)(a.empty() ? 0 : a[0].toInt());
        return {};
    }
    return Object::call(ctx, m, a);
}

}
