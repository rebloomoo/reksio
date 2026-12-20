#include "engine/timers.h"

namespace bloomoo::engine {

// CXTimer::pause 0x10003aa8 (RiKN)
void timerPauseRikn(TimerEntry& e, uint32_t now) { e.paused = now - (e.count + 1) * e.elapse; }

// CXTimer::resume 0x10004359 (RiKN): what was left of the period is lost
void timerResumeRikn(TimerEntry& e, uint32_t now) {
    e.count = 0;
    e.start = now + (e.elapse - e.paused);
}

}
