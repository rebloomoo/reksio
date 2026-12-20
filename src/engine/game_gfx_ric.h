#pragma once
// the gfx group's part of ric's GameProfile (game_gfx_ric.cpp)
#include <string>

namespace bloomoo::engine {

struct GameProfile;

// ric's values of the gfx fields
void applyRicGfx(GameProfile& g);
// the ANIMO method names CMC_Animo_Runner::prepareMthHashSet 0x1003a0e0 of ric does not have: riwc's five (GETENDX,
// GETENDY, GETEVENTNUMBER, GETFPS, REPLACECOLOR), ROTATERZ, and GETANCHOR (no case 0x42 in run 0x10036d40). for
// ric's runnerLacks (riccore's)
bool animoLacksRic(const std::string& m);

}
