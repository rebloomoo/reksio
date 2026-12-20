#pragma once
// CSound4 + CSoundManager: sound effects whose state follows the game clock (so headless
// runs and the speaker agree), with the mixer only as the audible copy
#include "audio/pcm.h"
#include "engine/state/io.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace bloomoo::audio {
class Mixer;
}

namespace bloomoo::engine {

class Clock;
class SoundManager;

class SoundPlayer {
public:
    // the sound of a sequence's speaking animation can go before it does: a scene SOUND's
    static bool alive(const SoundPlayer* p);
    SoundPlayer(Clock& clock, audio::Mixer* mixer, SoundManager* manager);
    ~SoundPlayer();

    // CSound4::Load 0x10003634: the old buffer goes, the file is loaded into a new one at
    // once (volume 0, pan 0, the file's own rate); the stored values and the state stay
    void setData(std::shared_ptr<const audio::Pcm> pcm);
    // CSound4::SetFileName 0x10001b5e: only the name, the buffer comes with the next Play
    // (a sound without PRELOAD)
    void setFile(std::shared_ptr<const audio::Pcm> pcm);
    bool hasData() const { return pcm_ != nullptr; }
    const audio::Pcm* data() const { return pcm_.get(); }
    // the directsound buffer at +0x88
    bool hasBuffer() const { return buffer_; }
    // CSound4::SetPosition(pos) N 0x100eda20 / W 0x100edaa0 (port-rikn-2; its stubs 0x10005e39 "seek" and 0x10007ac7
    // and a vtable slot): +0x88 set: the buffer's SetCurrentPosition(pos) (vt 0x34): the play cursor at that byte,
    // a playing buffer goes on from there; no buffer: nothing. unreachable in RiKN/RiKwA: none of the SOUND and
    // SEQUENCE methods reaches it
    void setPosition(uint32_t pos);
    // FLUSHAFTERPLAYED (+0x8f): OnWAVFinished releases the buffer
    void setFlushAfterPlayed(bool f) { flushAfterPlayed_ = f; }

    // CSound4::play 0x10005e2a: kept position 0, then Play
    void play();
    // CSound4::Play(bool) 0x100ee4b0 (vtable 0xc0): loaded first without a buffer; from 0,
    // DSBPLAY_LOOPING when loop, the finish signal re-armed, ONSTARTED (1). no CSoundManager::play,
    // +0x1c and +0x94 as they were. nothing in either dll calls it
    void playLooped(bool loop);
    // CSound4::Play 0x10005bf5: loaded first if there is no buffer; from the kept position,
    // active again, finish signal re-armed, ONRESUMED (4) when it was paused, else ONSTARTED (1)
    void playFromKept();
    // CSound4::stop(bool) 0x10006064: the finish signal follows on the next manager pass
    // unless notify is false
    void stop(bool notify);
    // CSound4::Stop 0x100050e7 (rikwa 0x100051af, vtable 0xc8): the buffer stops where it is,
    // state 0; the finish signal (+0x90) is left as it is
    void halt();
    // CSound4::Flush 0x10005416 (rikwa 0x100054d9): the buffer released (+0x88 null)
    void flush();
    // CSound4::load 0x10003dc3 (rikwa 0x10003deb): a fresh buffer of the file
    void load();
    // CSound4::pause 0x10005f97 (per game, soundPause) / resume 0x1000346d
    void pause();
    void resume();
    // what pause is made of: +0x1c, the buffer's GetCurrentPosition into +0x94 (a missing buffer
    // keeps 0 there), the state set
    int state() const { return state_; }
    void keepPosition(bool fromBuffer);
    uint32_t keptPosition() const { return keptPos_; }
    void setState(int s) { state_ = s; }
    // CSound4::IsPlaying 0x10007793: the buffer's status, here inside its length on the game clock
    bool isPlaying() const;
    // isPlaying for CSpeakingAnimation::playOnOf 0x100074dc of that node, which draws when it is:
    // BLOOMOO_SOUNDENDS reads the trace's finish signals and draws for it, the same answer otherwise
    bool isPlayingBeforeDraw(const std::string& node) const;
    // BLOOMOO_SOUNDENDS, for a notifier of this sound's finish: its "wavend FILE" line lies in a
    // pass without ONFINISHED^NODE (NODE: the .seq name, upper cased). false without a trace
    bool traceEndSilent(const std::string& node) const;
    // CPlayable::isPaused 0x10007a6d: bit 1 of the state
    bool isPaused() const { return (state_ >> 1) & 1; }

    // CSound4::setVolume 0x10004755 / setPanning 0x100059f2 / setFrequency 0x1000232e: to the
    // buffer when there is one, stored either way
    void setVolume(int cb);
    void setPan(int cb);
    void setFrequency(int hz);
    // the stored values (+0x6c / +0x70 / +0x74)
    int volume() const { return volumeCb_; }
    int pan() const { return panCb_; }
    int frequency() const { return freq_; }
    // what the buffer holds (IDirectSoundBuffer GetVolume / GetPan / GetFrequency)
    int bufferVolume() const { return bufVol_; }
    int bufferPan() const { return bufPan_; }
    int bufferFrequency() const;

    // 1 started, 3 finished, 4 resumed. CPlayable::notify 0x100050a6: by default every
    // notifier of addNotifier, in the order added, over a copy of the list
    std::function<void(int)> notify;
    // CPlayable::addNotifier 0x100053f8 (once per observer) / removeNotifier 0x10003bb1: a
    // shared CSound4 (CResourcesManager) tells every CMC_Sound / sequence node that listens
    void addNotifier(const void* key, std::function<void(int)> fn);
    // CPlayable::setNotifier 0x100ddcc0 (vtable 0x2c): every notifier removed, then this one added
    void setNotifier(const void* key, std::function<void(int)> fn);
    void removeNotifier(const void* key);
    bool hasNotifier(const void* key) const;

    // CSoundManager node flags
    bool active = false;  // +4
    // CSound4::OnWAVFinished 0x100064f1
    void onFinished();

    // riu (PIKLIB71, engine/sound_riu_risp.cpp, through GameProfile::soundOps): CSound4::play / resume 0x10091cb0 (the
    // same body) is Play 0x10091ab0
    void playRiu();

    // trace diffs only (BLOOMOO_SOUNDENDS): the SOUND object's name, whose ends are taken
    // from the original's trace (see soundEndsFor)
    std::string traceName;
    // CSound4's name (CFileResolver, getFileName vt 8): the path its ctor got, what Load set
    std::string fileName;

    // strict mode only: CMC_Sound::~CMC_Sound 0x1008a9e0 deleted this CSound4 while others still
    // hold it. it leaves the manager as the dll's dtor does, and any later use crashes
    void markFreed();

    // CRandomizedSound (ctor N 0x100ec150, W 0x100ec1d0): a CSound4 made with the CWindow ctor
    // 0x10005a15 (no buffer, not in the CSoundManager) holding a CSound4 per ';' token (+0x98).
    // its vtable overrides Play 0xc4 (0x100ec4b0) and Play(bool) 0xc0 (0x100ec500): rand() % the
    // count picks the child that plays (+0x9c); Stop 0xc8 (0x100ec550) stops that child;
    // setVolume / setPanning / setFrequency 0xb4 / 0xb8 / 0xbc (0x100ec5a0 / 0x100ec5f0 /
    // 0x100ec640) go to every child; the dtor 0x100ec3e0 deletes them. the rest is CSound4's on
    // the empty parent: isPlaying is false, pause and resume do nothing, the children are the
    // ones in the manager
    void makeRandomized(std::vector<std::unique_ptr<SoundPlayer>> children);
    bool randomized() const { return randomized_; }
    const std::vector<std::unique_ptr<SoundPlayer>>& randomChildren() const { return randomChildren_; }
    const SoundPlayer* randomCurrent() const { return randomCurrent_; }

private:
    template <class T>
    friend struct state::StateIo;
    // a use of a CSound4 that ~CMC_Sound deleted
    void checkFreed() const;
    bool freed_ = false;
    bool playing(const std::string* node) const;
    void releaseBuffer();
    void stopVoice();
    uint32_t elapsed() const;
    Clock& clock_;
    audio::Mixer* mixer_;
    SoundManager* manager_;
    std::shared_ptr<const audio::Pcm> pcm_;
    bool buffer_ = false;
    bool bufPlaying_ = false;  // DSBSTATUS_PLAYING
    bool bufLooping_ = false;  // DSBSTATUS_LOOPING
    bool traceEnded_ = false;  // BLOOMOO_SOUNDENDS: this play's end was taken
    int bufVol_ = 0, bufPan_ = 0, bufFreq_ = 0;
    int state_ = 0;  // +0x1c: 0 stopped, 1 playing, 2 paused
    // the buffer's play cursor: the frame it started from (SetCurrentPosition) and when
    uint32_t start_ = 0;
    uint64_t startFrame_ = 0;
    // +0x94: GetCurrentPosition's play cursor in bytes, kept by pause for resume's
    // SetCurrentPosition
    uint32_t keptPos_ = 0;
    // the play cursor in frames: startFrame_ + elapsed * rate / 1000, a looping buffer's within
    // its length, a stopped one's at most its end
    uint64_t cursorFrames() const;
    // nBlockAlign of the buffer: a frame of the 16 bit samples (the bytes go back to the same
    // frame, whatever the file's sample width)
    uint32_t blockAlign() const;
    int voice_ = 0;
    int volumeCb_ = 0, panCb_ = 0, freq_ = 0;
    bool notifyStop_ = true;  // +0x90
    bool flushAfterPlayed_ = false;
    std::vector<std::pair<const void*, std::function<void(int)>>> notifiers_;
    bool randomized_ = false;
    std::vector<std::unique_ptr<SoundPlayer>> randomChildren_;  // +0x98
    SoundPlayer* randomCurrent_ = nullptr;                        // +0x9c
    // rand() % the count, the pick kept in +0x9c; null without children
    SoundPlayer* pickRandom();
};

// BLOOMOO_SOUNDENDS=FILE (trace diffs against the original under wine, never the game): FILE
// is the original's trace (run_wine.sh). every "sig NAME ONFINISHED" line in it, counted by
// its "tick" lines, is the pass that SOUND's k-th finish came on there, where DirectSound
// plays in real time. a SOUND player named NAME then plays until the pass of its next listed
// finish instead of its length on the game clock, and a finish of it here takes that entry.
// a trace with "wavend FILE" lines (patch_dll.py, CSound4::OnWAVFinished 0x100064f1) lists
// every CSound4's finish by file, SEQUENCE WAV and SPEAKING nodes and frame sounds too: a
// player of that file (upper cased name, no folder) then plays until its next one. without
// them, music and streamed frame sounds (CSndStream) keep their own length. the line is what
// CSoundManager::domodal 0x10003f08 saw, so a sound with its end on this pass still reads as
// playing until that call, except to a playOnOf the trace shows finding it over (TraceEnd)
// and a speaking node with no ONFINISHED on that pass is stopped silently (traceEndSilent).
// the pass is Runtime::passCount, set by setTracePass
void setTracePass(uint64_t pass);
// a save state of such a run (sound_state.cpp): how many of each list's ends were taken, by its key; take puts
// every list back at that many from its start, false for a count the trace does not have
std::vector<std::pair<std::string, uint32_t>> traceEndsTaken();
bool traceEndsTake(const std::vector<std::pair<std::string, uint32_t>>& taken);
// the music's loop events: with "sig SCENE ONMUSICLOOPED" lines in the trace, as many as it
// lists up to this pass instead of the stream's own (own), which plays on as it is
int traceMusicLoops(int own);

// PIKLIB71's CSound4 (riu): what the shared SoundPlayer hands over when GameProfile::soundOps is set
struct SoundOpsRiu {
    void (SoundPlayer::*play)();
    void (SoundPlayer::*resume)();
};

class SoundManager {
public:
    // CSoundManager::add 0x100063f7 (body N 0x100eeae0, W 0x100eeb60): a node {sound, active 0,
    // removed 0, owned at +5} appended. the only call in either dll is the CSound4 ctor's
    // (N 0x100ee059), with owned false; the exes import no CSoundManager::add
    void add(SoundPlayer* p, bool owned) {
        list_.push_back(p);
        owned_.push_back(owned);
    }
    // CSoundManager::remove 0x10004f6b: the node is marked and freed by the next domodal
    void remove(SoundPlayer* p);
    // the node list +0x18, appended by add 0x100eeae0; walked by pause 0x100057c7 / resume 0x100014e7
    const std::vector<SoundPlayer*>& list() const { return list_; }
    // CSoundManager::domodal 0x10003f08: active, not paused, not playing -> finished
    void domodal();
    // CSoundManager::pause 0x100057c7 / resume 0x100014e7: every playing (paused) sound
    void pause();
    void resume();
    // CSoundManager::Flush N 0x100eed30 / W 0x100eedb0 (the dtor's, 0x100eeda0): domodal, then the
    // sound of every owned node deleted, the list emptied
    void flush();

private:
    template <class T>
    friend struct state::StateIo;
    std::vector<SoundPlayer*> list_;
    std::vector<bool> owned_;  // +5 of each node
};

}
