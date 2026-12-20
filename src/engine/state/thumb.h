#pragma once
// a save state's thumb.webp: the picture at the save, small
#include "gfx/surface.h"

#include <string>
#include <vector>

namespace bloomoo::engine::state {

constexpr int kThumbW = 200, kThumbH = 150;
// the picture boxed down to kThumbW x kThumbH as a lossy webp; "" for no picture
std::string thumbOf(const gfx::Surface& screen);

// the cursor as the game shows it at a save (cursor.webp): rgba, lossless
std::string cursorWebp(const std::vector<uint8_t>& rgba, int w, int h);
// and back: false for bytes that are none
bool cursorPixels(const std::string& webp, std::vector<uint8_t>& rgba, int& w, int& h);

// the game's picture at a save, whole, without its cursor (screenshot.webp): rgb, lossless webp at
// method 2 (the measures: some 37% smaller than png at a sixth of a second's encode)
std::string screenshotWebp(const std::vector<uint8_t>& rgb, int w, int h);
bool screenshotPixels(const std::string& webp, std::vector<uint8_t>& rgb, int& w, int& h);

}
