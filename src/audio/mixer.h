#pragma once
// software mixer on one sdl audio stream; directsound style volume / pan in centibels
#include "audio/pcm.h"

#include <atomic>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

struct SDL_AudioStream;
struct SDL_Mutex;

namespace bloomoo::audio {

class Mixer {
public:
    Mixer();
    ~Mixer();
    // false when no audio device could be opened (headless keeps working silently)
    bool open();
    bool active() const { return stream_ != nullptr || external_; }
    // a mixer nothing pulls from, moved by advance() alone, that counts as one that plays (--pass-step: the music
    // gets its voice as on the page)
    void setDeviceless() { external_ = true; }
    // before SDL_Quit. keep: the device stays open, silent, for the next mixer's open() to take (a game that starts
    // again in the window, app_main.cpp gRestartGame: closing and opening the device waited for sdl's audio thread,
    // some 50 ms of a state's load, statefast 2026-11-17)
    void close(bool keep = false);

    // returns a voice id, 0 when nothing plays
    int play(std::shared_ptr<const Pcm> pcm, int volumeCb, int panCb, bool loop, uint32_t startMs = 0);
    // the same from a frame of the data (a buffer's SetCurrentPosition)
    int playFrame(std::shared_ptr<const Pcm> pcm, int volumeCb, int panCb, bool loop, uint64_t frame);
    void stop(int id);
    void pause(int id);
    void resume(int id);
    void setVolume(int id, int cb);
    void setPan(int id, int cb);
    void setRate(int id, int rate);
    // a voice's place in source frames (the tas tools' music ring kept on the game clock, engine/music.cpp)
    void setPosition(int id, double frame);
    // times a looping voice wrapped since it started
    int loops(int id);
    // play position in source frames, wrapped by the loops (a directsound play cursor)
    uint32_t position(int id);
    // held while a stream writes into a buffer a voice is playing
    void lock();
    void unlock();

    // every voice plays this many times faster (F7 fast forward keeps sound with the game clock)
    void setSpeed(float s) {
        if (speed_ != s) changed();
        speed_ = s;
    }
    // the game's secondary buffers are made without DSBCAPS_GLOBALFOCUS (0xe0 / 0x100e0 at
    // 0x100eef69 / 0x100ede57), so directsound silences them while another window has the
    // focus; they still play on
    void setMuted(bool m) {
        if (muted_ != m) changed();
        muted_ = m;
    }
    bool muted() const { return muted_; }
    // web: a hidden page; the device gets silence and no voice moves on, so nothing plays in
    // the background and the sound picks up where it was
    void setHeld(bool h) {
        if (held_ != h) changed();
        held_ = h;
    }
    bool held() const { return held_; }
    // frames the voices have been moved on by, for tests
    uint64_t mixedFrames() const { return mixed_; }
    // stepped runs (state checks): the device gets silence and moves nothing, the voices go
    // on only through advance(), by as many frames as the caller says
    void setManual(bool m) {
        if (manual_ != m) changed();
        manual_ = m;
    }
    bool manual() const { return manual_; }
    // out: what those frames sound like (the state round trip compares it)
    void advance(int frames, std::vector<int16_t>* out = nullptr);
    // the voices and where they are, for the state checks
    uint64_t fingerprint();
    std::string describe();

    void mix(int16_t* out, int frames);  // the device callback, public for tests

    // what the voices are now, to mix ahead of time without moving them (the web's output, which plays on while the
    // page is busy); generation() changes with anything that changes what is heard
    struct Voice;
    struct Snapshot;
    std::shared_ptr<Snapshot> snapshot();
    static void renderSnapshot(Snapshot& s, int16_t* out, int frames);
    uint64_t generation() const { return gen_; }

    struct Voice {
        std::shared_ptr<const Pcm> pcm;
        double pos = 0;  // frames
        double step = 1;
        float gl = 1, gr = 1;
        int volumeCb = 0, panCb = 0;
        bool loop = false, paused = false;
        int loops = 0;
        double grainPos = -1;  // what is heard sped up, frames
    };
    struct Snapshot {
        std::map<int, Voice> voices;
        int grainPhase = 0;
        double speed = 1;
        float gain = 1;
        bool silent = false;  // held or stepped: silence and nothing moves
    };

    // a save state's part of the mixer (engine/audiostate.h): every voice with its id, sound, place, step, loop,
    // pause, wraps, volume, pan and its place sped up, the next id and the grain phase. restore stops what plays and
    // puts these back as they were, the gains worked out again from volume and pan
    struct State {
        struct V {
            int id = 0;
            std::shared_ptr<const Pcm> pcm;
            double pos = 0, step = 1, grainPos = -1;
            int volumeCb = 0, panCb = 0, loops = 0;
            bool loop = false, paused = false;
        };
        std::vector<V> voices;
        int next = 1, grainPhase = 0;
    };
    State saveState();
    void restoreState(const State& s);

private:
    int start(std::shared_ptr<const Pcm> pcm, int volumeCb, int panCb, bool loop, double pos);
    static constexpr int kGrainFrames = 2048, kGrainFade = 128;
    int grainPhase_ = 0;
    bool external_ = false;
    std::atomic<uint64_t> gen_{0};
    void changed() { gen_++; }
    void gains(Voice& v);
    void render(int16_t* out, int frames);
    static void mixVoices(std::map<int, Voice>& voices, int& grainPhase, double speed, float gain, int16_t* out, int frames);
    SDL_AudioStream* stream_ = nullptr;
    SDL_Mutex* lock_ = nullptr;
    std::map<int, Voice> voices_;
    int next_ = 1;
    int outRate_ = 44100;
    std::atomic<float> speed_{1.0f};
    std::atomic<bool> muted_{false};
    std::atomic<bool> held_{false};
    std::atomic<bool> manual_{false};
    std::atomic<uint64_t> mixed_{0};
};

// directsound volume scale: hundredths of a decibel, -10000 is silence
float cbToGain(int cb);

// what IDirectSoundBuffer::SetVolume / SetPan / SetFrequency take; anything else fails with
// DSERR_INVALIDPARAM and the buffer keeps its old value. frequency 0 is the file's own rate
// (DSBFREQUENCY_ORIGINAL), 100..200000 for a dsound 8 buffer
inline bool dsVolumeOk(int cb) { return cb >= -10000 && cb <= 0; }
inline bool dsPanOk(int cb) { return cb >= -10000 && cb <= 10000; }
inline bool dsFrequencyOk(int hz) { return hz == 0 || (hz >= 100 && hz <= 200000); }

}
