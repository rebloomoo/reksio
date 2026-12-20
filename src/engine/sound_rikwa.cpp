#include "engine/sound.h"

namespace bloomoo::engine {

// CSound4::pause 0x100edbf0 (RiKWA): state 1 only; GetCurrentPosition into +0x94 only when there
// is a buffer (+0x94 kept without one), Stop (vtable 0xc8), state 2
void soundPauseRikwa(SoundPlayer& p) {
    if (p.state() != 1) return;
    if (p.hasBuffer()) p.keepPosition(true);
    p.halt();
    p.setState(2);
}

}
