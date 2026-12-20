// riu's CXString functions where PIKLIB71 differs (RiU-piklib71/PIKLIB71.dll, read with rea ghidra)
#include "engine/game.h"
#include "script/xstring.h"

namespace bloomoo::script {

// CXString::toString(double) 0x100952b0: _fcvt to two decimals; "-" when the fcomp against 0.0 sets C0 (below zero
// or a nan); no digits give "0"; a decimal point at or before the first digit gives the digits alone (no "0."),
// else Left(dec) + "." + Right(dec)
std::string doubleToStringRiu(double v) {
    int dec = 0, sign = 0;
    std::string digits = engine::game().crt->fcvt(v, 2, &dec, &sign);
    std::string out = (v < 0.0 || v != v) ? "-" : "";
    if (digits.empty()) digits = "0";
    if (dec < 1) return out + digits;
    return out + digits.substr(0, (size_t)dec) + "." + (dec <= (int)digits.size() ? digits.substr((size_t)dec) : "");
}

}
