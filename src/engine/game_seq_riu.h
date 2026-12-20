#pragma once
// riu's seq group (RiU-piklib71/PIKLIB71.dll): the sequence and sound
// family's values of the riu row
#include <string>

namespace bloomoo::engine {

struct GameProfile;

// game_seq_riu.cpp: seqOps, soundOps, soundObjOps, soundPause and the pan divisors / SOUND^LOAD of riu (riucore calls
// it for the riu row)
void applyRiuSeq(GameProfile& g);
// game_seq_riu.cpp: the names the seq group's runner tables lack in riu (prepareMthHashSet): SEQUENCE GETEVENTNAME /
// GETPLAYING (0x1006a860), SOUND ISPLAYING (0x1006bb20). for riucore's runnerLacks
bool runnerLacksRiuSeq(int type, const std::string& m);

}
