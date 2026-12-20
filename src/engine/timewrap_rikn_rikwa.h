#pragma once
// the <time.h> inlines msvc emitted out of line into both dlls: time() over _time64 and gmtime() over _gmtime64 (crt
// header code, no reference at all: REA xrefs none in a seeded session, no stub, no data slot; unreachable in RiKN
// and RiKwA). ported 1:1. each is `PUSH EAX` (the time_t pointer comes in
// eax), `CALL dword ptr [the import]`, `ADD ESP, 4`, `RET`: the crt's result left as it is (edx:eax for time, eax for
// gmtime). N and W are the same code (REA seeded listings); riwc's, ric's and riu's dlls have
// none (no such sequence: REA search_bytes)
#include <cstdint>

#include "crt/msvcr80_time.h"

namespace bloomoo::engine::timewrap {

// time(t): N 0x100924c0, 0x1009a860, 0x100e96d0, 0x100f3500, 0x100fb4a0 / W 0x10092950, 0x1009af80, 0x100e9750,
// 0x100f3580, 0x100fbcf0 (_time64 through N 0x10540c7c / W 0x1053ec84). the clock is the one the date methods read
// (objects::SystemObj::now)
int64_t timeInl(int64_t* t);
// gmtime(t): N 0x100924b0 / W 0x10092940 (_gmtime64 through N 0x10540c78 / W 0x1053ec80)
crt::msvcr80::Tm80* gmtimeInl(const int64_t* t);

}  // namespace bloomoo::engine::timewrap
