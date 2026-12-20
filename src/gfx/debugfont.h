#pragma once
// built-in 5x7 font and outlines for the debug overlay (never touches game state)
#include "gfx/surface.h"

#include <string>

namespace bloomoo::gfx {

// returns the width drawn; 6 px per character, a one pixel shadow below right
int drawDebugText(Surface& s, int x, int y, const std::string& text, uint16_t color, uint16_t shadow = 0);
void drawDebugRect(Surface& s, const Rect& r, uint16_t color);
void fillDebugRect(Surface& s, const Rect& r, uint16_t color);

}
