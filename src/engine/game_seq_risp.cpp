// risp-seq's fields of risp's row: what PIKLib61.dll (RiSP-piklib61) does in the files risp-seq owns, read with rea
// ghidra against the twins. risp-core left this file empty for
// risp-seq to fill
#include "engine/game.h"

#include "engine/sound.h"
#include "objects/playlist_risp.h"
#include "objects/sequence.h"
#include "objects/sound.h"

namespace bloomoo::objects {
extern const SeqOpsRiu seqOpsRisp;
extern const SoundObjOpsRiu soundObjOpsRisp;
SeqNode* seqGetRisp(SeqGroup& g, const std::string& n);
std::unique_ptr<PlaylistRisp> makePlaylistRisp(engine::Engine& eng, PlaylistUnitRisp* unit, const std::string& dir);
}

namespace bloomoo::engine {

extern const SoundOpsRiu soundOpsRiu;
void soundPauseRiu(SoundPlayer& p);

void applyRispSeq(GameProfile& g) {
    // PIKLIB71's sequence model (riu's tables, objects/sequence_riu_risp.cpp) with risp's CMC_Sequence
    // (objects/sequence_risp.cpp): a group hears none of its children (0x1003b6f0 -> 0x10047c00: return false), no
    // play notifies 1, CPlayable::play(CXString) 0x10047a60 sets +0x2c to 1 with no stop first
    g.seqOps = &objects::seqOpsRisp;
    // CSound4 Play 0x10051fb0 (load, SetPosition(0), CSoundManager::play, the buffer's Play(0, 0, 0), notify 1),
    // play / resume one body 0x10052100 (vt 0xa0: Play), stop(bool) 0x10052110 and pause 0x10052120 Stop (vt 0xa4)
    g.soundOps = &soundOpsRiu;
    g.soundPause = soundPauseRiu;
    // CMC_Sound: riu's constructor and behaviour list, CMC_Object::done, the runner 0x1003c880 by name
    g.soundObjOps = &objects::soundObjOpsRisp;
    g.seqLoaderRisp = true;
    g.seqNoAccure = true;
    g.seqEventClears = true;
    g.musicNoLoopSignal = true;
    g.seqTalkLowerCase = true;
    // risp-seq2: CPlaylist (objects/playlist_risp.cpp) for core's CUnit6::loadDefaultPlaylist 0x1005dd60
    g.playlistMake = objects::makePlaylistRisp;
    // CSequencedPlayable::get 0x1004e9b0 through CXArray::at (objects/sequence_risp.cpp)
    g.seqGet = objects::seqGetRisp;
    // CMultimediaSequenceCreator(CWindow*, CXString, CResourcesManager*, bool) 0x10045b60: CXObject, the vtable, load
    // into +0x18; the bool is never stored, so ~CMultimediaSequenceCreator 0x10045bf0 reads +0x1c as the heap left
    // it (read as 0: the tree deleted), as riu's 0x10083560
    g.seqCreatorFlagUnset = true;
}

}
