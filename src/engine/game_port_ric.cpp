// ric's GameProfile values of the port-ric wave: the ledger's open
// rows of PIKLIB8.dll (RiC-Patched) read with rea ghidra against rikn's (N) and rikwa's (W) bodies. makeRic calls
// applyRicPort on the ric row
#include "engine/game.h"
#include "crt/msvcrt_xp.h"
#include "engine/runners_riwc_ric.h"
#include "gfx/surface.h"

#include <cmath>

namespace bloomoo::engine {

formats::Bitmap grayScaleFilterRic(const formats::Bitmap& src, int bpp);

namespace {
// fsqrt: a step's 24 bits (a sqrt rounded to 53 first, then to 24, is the one rounded to 24 at once), else the double
double fsqrtRic(double v) {
    const double r = std::sqrt(v);
    if (r != r && v == v) {
        // a negative operand: the indefinite
        const uint64_t q = 0xfff8000000000000ull;
        double d;
        __builtin_memcpy(&d, &q, 8);
        return d;
    }
    return objects::x87::inStep && r == r ? objects::x87::round24({r, 0.0}) : r;
}
}

void applyRicPort(GameProfile& g) {
    // STATICFILTER (objects/misc.cpp): the settings' keys, ROTATE (gfx/rotate_riwc_ric.cpp), WAVES and the
    // removeRecord 0x100a1050 / frame change 0x100a1380 stops are riwc's code (the same listings); SCALE has no
    // BYCENTER and GRAYSCALE is ric's own (objects/staticfilter_ric.cpp)
    g.staticScaleNoByCenter = true;
    g.staticFilterKeysRiwcRic = true;
    g.staticRotate = gfx::rotateFilterRiwcRic;
    g.staticWavesFsin = true;
    g.staticGrayScale = grayScaleFilterRic;
    g.staticFilterNoBackupTest = true;
    // FILTER (objects/filter.cpp): msvcrt's _ftol (the jump 0x100f7d9a to the import), the x87's fsin / fcos, the
    // fades' nan compares: riwc's code
    g.filterFtol = riwc::crt::ftol;
    g.filterSinCos = fsinFcos;
    g.dynFilterRiwcRic = true;
    // the dummy runner (script/interp.cpp): no @FOR (prepareMthHashSet 0x10062bd0 = riwc 0x10067d90), riwc's
    // @LOOP put-back of an old _I_, and @LOOP's step read after every run. @RETURN 0x10064ab0 (= riwc 0x10069d30) is
    // N's: getParameterString (vt 0x40), always a STRING
    g.builtinNoFor = true;
    g.loopPutBackRiwcRic = true;
    g.loopStepReread = true;
    g.textSetRectForward = true;
    // the VIRTUALGRAPHICSOBJECT testHit 0x100dffd0: riwc's 0x100e8b30 (objects/vgo.cpp)
    g.vgoTestHitRiwcRic = true;
    // CSwitchButton's copy ctor 0x100161b0 / operator= 0x100162a0 share the +0x2c rect pointer (riu copies its inline
    // CXRect)
    g.switchButtonSharesRect = true;
    // CMC_Vector len / normalize (objects/vector.cpp)
    g.vectorFsqrt = fsqrtRic;
    // FIFO / LIFO POP (objects/queue.cpp)
    g.queuePopAfterEmpty = true;
}

}
