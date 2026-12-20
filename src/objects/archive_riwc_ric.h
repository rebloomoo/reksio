#pragma once
// the vc6 dlls' (riwc, ric) CXArchive double conversions (archive_riwc_ric.cpp)
#include <cstdint>

namespace bloomoo::objects {

double archiveDoubleInRiwcRic(int32_t v);
int32_t archiveDoubleOutRiwcRic(double v);

}
