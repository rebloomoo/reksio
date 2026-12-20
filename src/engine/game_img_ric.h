#pragma once
// the img group's part of ric's GameProfile (game_img_ric.cpp)

namespace bloomoo::engine {

struct GameProfile;

// ric's values of the img fields: IMAGE, CANVAS, CANVAS_OBSERVER, PATTERN, VIRTUALGRAPHICSOBJECT, SCROLL and the
// DATABASE runner
void applyRicImg(GameProfile& g);

}
