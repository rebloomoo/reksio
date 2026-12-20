#pragma once
// minimal png writer for debugging and screenshots (rgba8)
#include <cstdint>
#include <string>
#include <vector>

namespace bloomoo::formats {

std::string encodePng(int w, int h, const std::vector<uint8_t>& rgba);

// rgb565 + optional alpha -> rgba8, same channel expansion the compositor uses
std::vector<uint8_t> toRgba(const std::vector<uint16_t>& px, const std::vector<uint8_t>& alpha);

}
