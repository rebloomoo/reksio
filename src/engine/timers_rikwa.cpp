#include "engine/timers.h"

namespace bloomoo::engine {

// CXTimer::pause 0x10100f60 (RiKWA): how far into the count it was
void timerPauseRikwa(TimerEntry& e, uint32_t now) { e.paused = now - e.count * e.elapse - e.start; }

// CXTimer::resume 0x10100fb0 (RiKWA): keeps what was left of the period
void timerResumeRikwa(TimerEntry& e, uint32_t now) {
    e.count = 0;
    e.start = now - e.paused;
}

}
