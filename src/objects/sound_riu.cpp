// riu's CMC_Sound (RiU-piklib71/PIKLIB71.dll), through
// GameProfile::soundObjOps (engine/game_seq_riu.cpp)
#include "objects/sound.h"

#include "engine/engine.h"
#include "objects/sequence.h"

namespace bloomoo::objects {

// done 0x1006b7a0: the CSound4 (+0x3c) deleted and +0x3c cleared, nothing else: no CMC_Object::done (no ONDONE) and
// no word to the resources, which keep the freed CSound4 listed, as does every SOUND and sequence node sharing it.
// the port drops this object's hold; a player others still hold is marked freed under BLOOMOO_STRICT
void Sound::doneRiu() {
    if (!player_) return;
    player_->removeNotifier(this);
    if (player_.use_count() > 1 && strictMode()) player_->markFreed();
    player_.reset();
}

extern const SoundObjOpsRiu soundObjOpsRiu;
const SoundObjOpsRiu soundObjOpsRiu = {&Sound::doneRiu};

}
