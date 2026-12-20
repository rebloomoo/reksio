// the crt hook's row for windows xp's msvcrt.dll (engine/crt.h), what riwc's BlooMooDLL.dll gets for the imports the
// engine can tell apart.
#include "engine/crt.h"
#include "engine/crt_msvcr80.h"
#include "crt/msvcrt_xp.h"
#include "crt/msvcrt_xp_pow.h"

namespace bloomoo::engine {

// rand 0x77c371d3, srand 0x77c371bc: msvcr80's code (_holdrand * 0x343fd + 0x269ec3, the 15 bits at 16), the state
// at _tiddata+0x14 of the calling thread, 1 from 0x77c39f08 (the per thread data's setup). the same state as
// msvcr80's row: one game runs at a time
static int randXp() { return crtMsvcr80.rand(); }
static void srandXp(uint32_t seed) { crtMsvcr80.srand(seed); }
static uint32_t stateXp() { return crtMsvcr80.state(); }

// atof 0x77c1cf90: isspace, then 0x77c4c507 (___strgtold12 0x77c4b5b8, __ld12cvt 0x77c4bc7c with the double's
// format at 0x77c60104). the states, the 25 digits, the 24th digit's rounding, the 0x1451 exponent hold, ___mtold12,
// the tables and _RoundMan are msvcr80's, so it is msvcr80's atof
static double atofXp(const char* s) { return msvcr80::atof(s); }

// riwc's dlls import no _CIlog: LOG has no crt call to make
static objects::x87::DD ciLogXp(double, unsigned, unsigned) {
    objects::msvcr80::powlog::notReached("_CIlog under xp msvcrt: riwc's dlls do not import it");
}

static int atoiXp(const char* s) { return riwc::crt::atoi(s); }
static int ftolXp(double x) { return riwc::crt::ftol(x); }
static int64_t timeXp(int64_t unixSeconds) { return riwc::crt::time32(unixSeconds); }
static bool gmtimeXp(int64_t t, std::tm& out) { return riwc::crt::gmtime32((int32_t)t, out); }

const Crt crtMsvcrtXp = {"msvcrt-xp", randXp, srandXp, stateXp, riwc::crt::fcvt, atofXp,
                         riwc::crt::powlog::ciPowXp, ciLogXp, atoiXp, ftolXp, timeXp, gmtimeXp,
                         riwc::crt::gcvt};

}  // namespace bloomoo::engine
