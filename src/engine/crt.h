#pragma once
// the c runtime a game's dll links, as far as the dll's own code calls it and the engine can tell it from the
// host's: rand and srand, _fcvt, atof, _CIpow, _CIlog, atoi, _ftol, time and gmtime. the running game's row names its
// crt (game.h). rikn and rikwa ship msvcr80.dll (crt_msvcr80.cpp, crt_msvcr80_float.cpp, objects/msvcr80_powlog.h);
// riwc's dlls link windows xp's msvcrt.dll (crt/crt_msvcrt_xp.cpp, msvcrt_xp.h)
#include <cstdint>
#include <ctime>
#include <string>
#include "objects/x87_math.h"

namespace bloomoo::engine {

struct Crt {
    const char* name;
    // rand(): the next 15 bit draw of the calling thread's state
    int (*rand)();
    // srand(seed): the calling thread's state
    void (*srand)(uint32_t seed);
    // the calling thread's state as it is now (the state hash, tests)
    uint32_t (*state)();
    // _fcvt(v, ndec, &dec, &sign): the digits text, the decimal point's place and 1 for a minus
    std::string (*fcvt)(double v, int ndec, int* dec, int* sign);
    // atof(s)
    double (*atof)(const char* s);
    // _CIpow with st1 = x, st0 = y and _CIlog: what they leave in st0 (an 80 bit register, or a double from the sse2
    // path), for the mxcsr and control word in force
    objects::x87::DD (*ciPow)(double x, double y, unsigned mxcsr, unsigned cw);
    objects::x87::DD (*ciLog)(double x, unsigned mxcsr, unsigned cw);
    // atoi(s): CXString::toNumber
    int (*atoi)(const char* s);
    // _ftol of st0 as a 32 bit caller keeps it (msvcr80's _ftol2 sse2 path, xp's _ftol)
    int (*ftol)(double x);
    // time(): the crt's time_t for the host's seconds since 1970
    int64_t (*time)(int64_t unixSeconds);
    // gmtime(&t): false where the crt returns null, else the fields in out
    bool (*gmtime)(int64_t t, std::tm& out);
    // _gcvt(v, ndigits, buf): the text it writes (msvcr80 0x781520bc, xp 0x77c1c0fa)
    std::string (*gcvt)(double v, int ndigits);
};

// msvcr80.dll of RiKN-Patched and RiKwA-Patched
extern const Crt crtMsvcr80;
// windows xp's msvcrt.dll (7.0.2600.5512), which RiWC-Patched's dlls import; riwc's row names it
extern const Crt crtMsvcrtXp;

}
