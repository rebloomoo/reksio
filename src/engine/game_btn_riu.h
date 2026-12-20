#pragma once
// riu's btn group: its GameProfile values
#include <string>

namespace bloomoo::engine {

struct GameProfile;

// game_btn_riu.cpp: the btn group's fields of the riu row
void applyRiuBtn(GameProfile& g);
// the method names the port's BUTTON, MOUSE, KEYBOARD, IMAGE, CANVAS_OBSERVER, NETCLIENT and NETSERVER tables have
// and PIKLIB71's do not (riu-core asks it with the other groups' for the row's runnerLacks)
bool runnerLacksRiuBtn(int type, const std::string& m);

}
