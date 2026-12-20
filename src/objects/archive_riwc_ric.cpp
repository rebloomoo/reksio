// the vc6 dlls' CXArchive operator>>(double*) and operator<<(double) (RiWC-Patched/BlooMooDLL.dll, listings read with
// rea ghidra; ric's PIKLIB8.dll 0x10010e30 / 0x10010fc0 the same: fild * 0.001, fmul 1000.0 [0x10108ae0] and _ftol).
// rikn / rikwa keep 4 decimals (10000.0, archive.cpp); riwc and ric keep 3. both reached in riwc through
// CMC_Double::store 0x10067cd0 / restore 0x10067d00 / serialize 0x10067d10 and 0x100bc8c0 (xrefs 0x10067ced, 0x10067d08, 0x10067d2e..0x10067d58, 0x100bc8f7, 0x100bc939); no shipped riwc script saves a
// DOUBLE (the saved arrays and databases hold integers and strings only), so no shipped run sees them
#include "objects/archive_riwc_ric.h"

#include "objects/x87_math.h"
#include "crt/msvcrt_xp.h"

namespace bloomoo::objects {

// operator>>(double*) 0x100111e0: fread(tmp, 1, 4), fild, fmul by the double 0.001 (0x10113b40), fstp. a multiply by
// 0.001, not a divide by 1000, so the last bit can differ from v / 1000
double archiveDoubleInRiwcRic(int32_t v) { return x87::fmul((double)v, 0.001); }

// operator<<(double) 0x10011370: fld, fmul by 1000.0 (0x10113b48), _ftol (msvcrt's, thunk 0x10100f1a), the four
// bytes
int32_t archiveDoubleOutRiwcRic(double v) { return riwc::crt::ftol(x87::fmul(v, 1000.0)); }

}
