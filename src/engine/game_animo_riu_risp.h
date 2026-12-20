#pragma once
// the animo group's part of riu's GameProfile (game_animo_riu.cpp)
#include <string>

namespace bloomoo::engine {

struct GameProfile;

// riu's values of the animo group's fields
void applyRiuAnimo(GameProfile& g);
// the ANIMO method names CMC_Animo_Runner::prepareMthHashSet 0x10030900 of riu does not have (53 names, ids 1..54
// without 14; run 0x1002e940): for riu's runnerLacks (riucore's)
bool animoLacksRiu(const std::string& m);

}
