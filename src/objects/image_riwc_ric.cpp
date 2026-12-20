// CMC_Image_Runner::getSlideComps of riwc 0x1007a4d0 and ric 0x10075520 (the same code: RiWC-Patched/BlooMooDLL.dll and
// RiC-Patched/PIKLIB8.dll, read with rea ghidra, decompile and instruction listing; ric-img). rikn / rikwa's is in
// image.cpp
#include "engine/game_riwc.h"
#include "objects/behaviour.h"
#include "objects/msvcr80_sincos.h"
#include "objects/x87_math.h"
#include "crt/msvcrt_xp.h"

#ifdef __clang__
#pragma clang fp contract(off)
#endif

namespace bloomoo::engine {

// getSlideComps 0x1007a4d0 (unreachable in riwc: no IMAGE^GETSLIDECOMPS in its scripts, and its only reference is
// CMC_Image_Runner::run's case): the turns are fld [0x101170e8] 57.29577951307855 (and [0x101170e0], its negative)
// then fcos / fsin and fstp to a double (0x1007a5e7..0x1007a616), the instruction itself, not msvcr80's _CIcos /
// _CIsin. each step is (s * p + c * q) * [0x101170d8] 0.8333333333333334 and (c * p - s * q) * the same, a multiply
// where rikn / rikwa divide by 1.2, at the msvcrt default 53 bit precision (double products and sums). the point is
// _ftol 0x10100f1a (xp msvcrt: chop, the low dword) of each part plus the origin. the loop is rikn's: t += 1 first,
// the first vector turned and tested (isAt with alpha), then the second; the second's failure gives its vector; t
// below 90.0 [0x101170d0] goes on. for this argument fcos gives msvcr80's _CIcos to the bit (tests/test_riwcsweep3.cpp)
// and the multiply matched the divide on every value tried; xp's _ftol out of the int range is the visible split
void imageSlideCompsRiwc(double& a0, double& a1, int ox, int oy, bool (*at)(void* c, int x, int y), void* c) {
    const double k = 0.8333333333333334;
    const double c1 = objects::msvcr80::fstDouble(fsinFcos(57.29577951307855, true));
    const double s1 = objects::msvcr80::fstDouble(fsinFcos(57.29577951307855, false));
    const double c2 = objects::msvcr80::fstDouble(fsinFcos(-57.29577951307855, true));
    const double s2 = objects::msvcr80::fstDouble(fsinFcos(-57.29577951307855, false));
    // q = [esp+0x2c] (argument 0), p = [esp+0x24] (argument 1); the second vector s = [esp+0x44], r = [esp+0x34]
    double q = a0, p = a1, s = a0, r = a1, t = 0.0;
    while (true) {
        t += 1.0;
        const double nq = (s1 * p + c1 * q) * k;
        const double np = (c1 * p - s1 * q) * k;
        q = nq;
        p = np;
        if (!at(c, riwc::crt::ftol(q) + ox, riwc::crt::ftol(p) + oy)) break;
        const double ns = (s2 * r + c2 * s) * k;
        const double nr = (c2 * r - s2 * s) * k;
        s = ns;
        r = nr;
        if (!at(c, riwc::crt::ftol(s) + ox, riwc::crt::ftol(r) + oy)) {
            // 0x1007a721: the second vector is the one stored
            q = ns;
            p = nr;
            break;
        }
        if (!(t < 90.0)) break;
    }
    a0 = q;
    a1 = p;
}

}
