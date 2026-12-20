#include "engine/timewrap_rikn_rikwa.h"

#include "objects/system.h"

namespace bloomoo::engine::timewrap {

namespace m80 = crt::msvcr80;

// push eax; call _time64 (GetSystemTimeAsFileTime inside it); add esp, 4; ret
int64_t timeInl(int64_t* t) { return m80::time64(t, m80::fileTimeOf((int64_t)objects::SystemObj::now()())); }

// push eax; call _gmtime64; add esp, 4; ret
m80::Tm80* gmtimeInl(const int64_t* t) { return m80::gmtime64(t); }

}  // namespace bloomoo::engine::timewrap
