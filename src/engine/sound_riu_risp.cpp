// riu's CSound4 (RiU-piklib71/PIKLIB71.dll), through
// GameProfile::soundOps and soundPause (engine/game_seq_riu.cpp). PIKLIB71's CSound4 keeps no state (+0x1c) and no
// play position: play and resume are both Play, pause is Stop, and nothing notifies 4 (ONRESUMED)
#include "engine/sound.h"

#include "audio/mixer.h"
#include "engine/game.h"
#include "engine/timers.h"

namespace bloomoo::engine {

// Play 0x10091ab0: no buffer: load (from the name, +4); still none: nothing. SetPosition(0), CSoundManager::play
// (the node active), the buffer's Play(0, 0, 0), notify 1. the finish flag (+0x91) is left as it is: stop(false) keeps
// the next finish silent until OnWAVFinished sets it again
void SoundPlayer::playRiu() {
    checkFreed();
    if (randomized_) {
        if (SoundPlayer* c = pickRandom()) c->playRiu();
        return;
    }
    if (!buffer_) load();
    if (!buffer_) return;
    stopVoice();
    active = true;
    start_ = clock_.now();
    startFrame_ = 0;
    keptPos_ = 0;
    bufPlaying_ = true;
    bufLooping_ = false;
    traceEnded_ = false;
    if (mixer_) {
        voice_ = mixer_->playFrame(pcm_, bufVol_, bufPan_, false, 0);
        if (voice_ && bufFreq_ > 0) mixer_->setRate(voice_, bufFreq_);
    }
    if (notify) notify(1);
}

// CSound4::pause 0x10091ca0: Stop (vt 0xb0), the buffer stops where it is. the manager's next pass then finds it
// active and not playing: OnWAVFinished (ONFINISHED while the flag is set)
void soundPauseRiu(SoundPlayer& p) { p.halt(); }

extern const SoundOpsRiu soundOpsRiu;
const SoundOpsRiu soundOpsRiu = {&SoundPlayer::playRiu, &SoundPlayer::playRiu};

}
