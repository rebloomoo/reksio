#pragma once
// riwc's CAnimo::Load3 / Save3 frame record +4 block (formats/ann.cpp)
#include <cstdint>
#include <string>
#include <vector>

namespace bloomoo::formats {

class Reader;
std::vector<uint8_t> annLoadExtraRiwc(Reader& r);
void annSaveExtraRiwc(std::string& s, const std::vector<uint8_t>& extra);

}
