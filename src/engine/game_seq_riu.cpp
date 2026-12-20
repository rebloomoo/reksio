// riu's values of the seq group's GameProfile fields
#include "engine/game_seq_riu.h"

#include "engine/game.h"
#include "engine/sound.h"
#include "objects/object.h"
#include "objects/sequence.h"
#include "objects/sound.h"

namespace bloomoo::objects {
extern const SeqOpsRiu seqOpsRiu;
extern const SoundObjOpsRiu soundObjOpsRiu;
}

namespace bloomoo::engine {

extern const SoundOpsRiu soundOpsRiu;
void soundPauseRiu(SoundPlayer& p);

void applyRiuSeq(GameProfile& g) {
    g.seqOps = &objects::seqOpsRiu;
    g.soundOps = &soundOpsRiu;
    g.soundObjOps = &objects::soundObjOpsRiu;
    // CSound4::pause 0x10091ca0: Stop
    g.soundPause = soundPauseRiu;
    // CMC_Sequence_Runner::setPanning 0x1006a7a0 and CMC_Sound_Runner::setPanning 0x1006b950: (v - 400) * 3200 / 400
    g.seqPanDivisor = 400;
    g.soundPanDivisor = 400;
    // CMC_Sound_Runner::load 0x1006b8a0 returns null (CSound4::Load's bool dropped)
    g.soundLoadNoResult = true;
    // CMultimediaSequenceCreator(window, name, resources, flag) 0x10083560: the flag goes to a stack slot, +0x10 is
    // never written (riwc's 0x100c8340 the same); unreachable in riu
    g.seqCreatorFlagUnset = true;
}

bool runnerLacksRiuSeq(int type, const std::string& m) {
    if (type == objects::TSequence) return m == "GETEVENTNAME" || m == "GETPLAYING";
    if (type == objects::TSound) return m == "ISPLAYING";
    return false;
}

}
