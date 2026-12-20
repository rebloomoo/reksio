#pragma once
// rikwa's CAnimo::Load3 frame record +4 block (ann_rikwa.cpp)
#include <cstdint>
#include <vector>

namespace bloomoo::formats {

class Reader;
std::vector<uint8_t> annLoadExtraRikwa(Reader& r);

}
