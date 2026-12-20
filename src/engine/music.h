#pragma once
// CMusic / CSndStream: music streams through a 1.2 s ring buffer that a 50 ms timer refills
// behind the play cursor (FUN_100ecb60). the loop event comes from that refill, so it fires
// when the decoder wraps, about one buffer ahead of what is heard
#include "audio/pcm.h"

#include <cstdint>
#include <memory>
#include <string>

namespace bloomoo::audio {
class Mixer;
}

namespace bloomoo::engine {

class Clock;

class MusicStream {
public:
    // the tas tools: the play cursor from the game clock, never the mixer's voice (whose place is real time), so the
    // refills and the end come on the same pass with a sound device, without one, slow or fast
    static bool& cursorOnClock() {
        static bool on = false;
        return on;
    }
    // CSndStream(CWindow*, CXString) 0x100ed6a0 then StreamBufferSetup 0x100ed4a0: opens and
    // fills the whole buffer
    MusicStream(std::shared_ptr<const audio::Pcm> src, Clock& clock, audio::Mixer* mixer);
    // CSndStream(CWindow*) N 0x100ec700 / W 0x100ec780: no file and no buffer (+0x2c, +0x28 0),
    // the flags and counters 0, +0x24 CreatePrimarySoundBuffer (the mixer's)
    MusicStream(Clock& clock, audio::Mixer* mixer);
    // a save state's stream (engine/audiostate.cpp): the ring made for the file as the constructor above makes it,
    // nothing read and none of the constructor's calls into the game (CreatePrimarySoundBuffer, the random
    // vector's directsound check), which ran when the saved stream was made; restoreState fills it
    struct ForRestore {};
    MusicStream(ForRestore, std::shared_ptr<const audio::Pcm> src, Clock& clock, audio::Mixer* mixer);
    ~MusicStream();

    bool opened() const { return opened_; }
    // Play 0x100ed360: cursor to 0, 50 ms periodic timer, looping buffer
    void play(bool loop);
    // IsPlaying 0x100ec7c0
    bool isPlaying() const { return playing_ && !done_; }
    // runs the timer ticks that are due; returns how many loop starts they raised
    int poll();
    // one timer callback against a play cursor in frames; true when loopStarted ran
    bool tick(uint32_t cursor);

    void setVolume(int cb);
    // getVolume 0x100018d4: GetVolume on the buffer
    int volume() const { return volumeCb_; }
    // CSndStream::setPan 0x100ecaa0 / setFreq 0x100ecac0: SetPan / SetFrequency on the buffer
    // (+0x28, made with DSBCAPS_CTRLPAN | CTRLFREQUENCY | CTRLVOLUME by Open 0x100eee10), which
    // refuses a value out of its range. the caller checks that the buffer exists
    void setPan(int cb);
    void setFrequency(int hz);
    int pan() const { return panCb_; }
    // 0: the file's own rate
    int frequency() const { return freq_; }

    uint32_t bufferFrames() const { return buf_; }
    // the mixer's voice of the ring, 0 before Play or without a mixer
    int voice() const { return voice_; }
    uint32_t writeOffset() const { return write_; }
    uint32_t progress() const { return progress_; }
    bool foundEnd() const { return foundEnd_; }
    uint32_t sourcePos() const { return srcPos_; }
    // the ring as directsound would hold it, for tests
    const std::vector<int16_t>& ring() const { return ring_->samples; }

    // the CSndStream exports no engine code calls (N 0x100ec6c0 .. 0x100eca70, 0x100ed240,
    // 0x100ed430; W the same code, masked): unreachable in RiKN/RiKwA, no reference but the export
    // table. the dll counts the ring in bytes (+0x34, +0x38, +0x3c, +0x40), the port in frames of
    // channels * 2 bytes: the getters hand out bytes, the setters take bytes (a part of a frame
    // is dropped: the port's ring holds whole frames). with no file the frame is one byte
    // Initialize N 0x100ec6c0: the bytes +0x14..+0x17, +0x20, +0x1c 0 (the timer flag cleared,
    // the timer itself left running), +0x24 the primary buffer, +0x28 0 (the buffer dropped,
    // still sounding)
    void initialize();
    // Pause N 0x100ec900: +0x28 set: +0x31 1; the timer flag (+0x16): timeKillEvent,
    // timeEndPeriod(50), +0x18 0, +0x16 0; playing (+0x15): +0x15 0, Stop (vt 0x48)
    void pause();
    // SWStartRead N 0x100ec960 / SWClose N 0x100ec970 / SWRead N 0x100ec980 (n, buffer): +0x2c
    // set: CStreamedWAV::StartRead / Close (the CFile deleted) / Read (bytes read; none: 0)
    void swStartRead();
    void swClose();
    int32_t swRead(int32_t n, uint8_t* out);
    uint32_t getNextWriteOffset() const { return write_ * align(); }   // N 0x100ec9a0: +0x40
    int32_t getBytesRemaining() const { return remaining_ * (int32_t)align(); }  // N 0x100ec9b0: +0x3c
    uint32_t getBufferSize() const { return bufBytes_; }               // N 0x100ec9c0: +0x38
    uint32_t getProgress() const { return progress_ * align(); }       // N 0x100ec9d0: +0x34
    // GetBitsPerSample N 0x100ec9e0: the format's +0x52, 16 for the port's samples (no file:
    // the dll's unwritten field, 0 here)
    uint16_t getBitsPerSample() const { return src_ ? 16 : 0; }
    bool hasReachedEnd() const { return reachedEnd_; }                 // N 0x100ec9f0: +0x33
    bool donePlaying() const { return done_; }                         // N 0x100eca00: +0x31
    bool isLooped() const { return loop_; }                            // N 0x100eca10: +0x32
    // FoundEnd N 0x100eca20 is foundEnd() above (+0x30)
    void addNextWriteOffset(int32_t n) { write_ += (uint32_t)n / align(); }  // N 0x100eca30
    void setDonePlaying(bool v) { done_ = v; }                         // N 0x100eca40
    void setFoundEnd(bool v) { foundEnd_ = v; }                        // N 0x100eca50
    void setBytesRemaining(int32_t n) { remaining_ = n / (int32_t)align(); }  // N 0x100eca60
    void moveProgress(int32_t n) { progress_ += (uint32_t)n / align(); }     // N 0x100eca70
    // ResetWavePlayer N 0x100ed240: +0x28 set: StartRead, +0x30 0, +0x3c 0, FillDataBuffer, +0x31 0
    void resetWavePlayer();
    // Resume N 0x100ed430: +0x38 = the CStreamedWAV's buffer size; +0x30, +0x31, +0x33, +0x3c 0;
    // the file position (getPosition: +0x40 + the data read) less twice the buffer, 0 when not
    // past it (signed 64 bit), then setPosition, which adds +0x40 again; FillDataBuffer, Play(false).
    // no +0x2c: a read through null (strictCrash, the guard nothing)
    void resume();
    // CStreamedWAV+0x40, the data chunk's offset in its file: the port's packed sound has no
    // header, 0
    uint32_t dataOffset = 0;

    // a save state's part of the stream (engine/audiostate.h): the ring's counters and flags, the 50 ms timer (its
    // start and next tick on the game clock), volume, pan and rate, the mixer's voice, and which file frame each ring
    // frame holds (-1 silence). the ring's samples are the file's at those frames, so restore writes them again from
    // the file the stream was made with; nothing of the file goes into the state
    struct State {
        uint32_t buf = 0, write = 0, progress = 0, srcPos = 0, bufBytes = 0, start = 0, nextTick = 0;
        int32_t remaining = 0;
        int volumeCb = 0, panCb = 0, freq = 0, voice = 0;
        bool opened = false, playing = false, foundEnd = false, done = false, loop = false, reachedEnd = false,
             timerFlag = false, ticking = false, reentry = false, closed = false;
        uint32_t dataOffset = 0;
        std::vector<int32_t> ringAt;
    };
    State saveState() const;
    // false when the state does not fit this stream's file (another ring size or a frame past its end)
    bool restoreState(const State& s);
    // a state saved by a run with no mixer (a headless one) put back in a run that has one: the stream plays with no
    // voice. the next poll (the first pass after the load, the game clock the state's by then) gives the ring its
    // voice again, at the play cursor of the game clock (cursorAt), where Play's voice would be by now
    void voiceAgain() { wantVoice_ = true; }
    // the ring the mixer's voice plays
    std::shared_ptr<const audio::Pcm> ringPcm() const { return ring_; }

private:
    uint32_t cursorAt(uint32_t t) const;
    // the tas tools (cursorOnClock): the refills follow the game clock, but a shown run's voice is moved by the sound
    // card in real time. the two part: a turn that runs passes back to back puts the clock ahead of what the card
    // has mixed (a scene's or a relaunch's first passes, catching up), a stall the host does not catch up puts it
    // behind. a voice behind the refilled cursor plays the next lap's 50 ms segments between this lap's, a voice a
    // ring ahead the last lap's: a crackle at 20 Hz while it lasts.
    // before each refill a voice outside the bounds is put kVoiceLeadMs ahead of the cursor again. a
    // headless run's voice moves with the passes (tasAudioPass), on the cursor: never moved
    void keepVoiceOnClock(uint32_t t);
    static constexpr uint32_t kVoiceLeadMs = 100, kVoiceSlackMs = 150;
    // CStreamedWAV::Read: up to n frames from the data chunk
    uint32_t read(uint32_t at, uint32_t n);
    void silence(uint32_t at, uint32_t n);
    void fillDataBuffer();
    uint32_t align() const { return src_ ? (uint32_t)src_->channels * 2 : 1; }

    std::shared_ptr<const audio::Pcm> src_;
    std::shared_ptr<audio::Pcm> ring_;
    Clock& clock_;
    audio::Mixer* mixer_;
    int voice_ = 0;
    bool opened_ = false;
    uint32_t buf_ = 0;       // +0x38 in frames
    uint32_t write_ = 0;     // +0x40
    uint32_t progress_ = 0;  // +0x34
    int32_t remaining_ = 0;  // +0x3c bytes still to drain after the end, in frames
    uint32_t srcPos_ = 0;    // CStreamedWAV read position
    bool playing_ = false;   // +0x15
    bool foundEnd_ = false;  // +0x30
    bool done_ = false;      // +0x31
    bool loop_ = false;      // +0x32
    bool reachedEnd_ = false;  // +0x33, written 0 only
    bool timerFlag_ = false;   // +0x16, the timer set
    bool ticking_ = false;     // the timer itself runs (Initialize clears +0x16 only)
    bool reentry_ = false;     // +0x17
    bool closed_ = false;      // SWClose deleted the CStreamedWAV's CFile
    bool wantVoice_ = false;   // voiceAgain: the host's, no part of a state
    uint32_t bufBytes_ = 0;    // +0x38 in bytes
    int volumeCb_ = 0;
    int panCb_ = 0;
    int freq_ = 0;
    uint32_t start_ = 0, nextTick_ = 0;
    int rate() const { return freq_ ? freq_ : src_->rate; }
};

}
