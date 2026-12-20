#include "audio/mixer.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace bloomoo::audio {

float cbToGain(int cb) {
    if (cb <= -10000) return 0;
    if (cb >= 0) return 1;
    return std::pow(10.0f, (float)cb / 2000.0f);
}

Mixer::Mixer() { lock_ = SDL_CreateMutex(); }

Mixer::~Mixer() {
    close();
    if (lock_) SDL_DestroyMutex(lock_);
}

// the device a closed mixer kept for the next one (close(true))
static SDL_AudioStream* gKept = nullptr;

void Mixer::close(bool keep) {
    if (stream_ && keep && !gKept) {
        // nothing pulls from this mixer any more: the device plays silence until the next one takes it
        SDL_SetAudioStreamGetCallback(stream_, nullptr, nullptr);
        SDL_ClearAudioStream(stream_);
        gKept = stream_;
    } else if (stream_) {
        SDL_DestroyAudioStream(stream_);
    }
    stream_ = nullptr;
}

static void SDLCALL feed(void* user, SDL_AudioStream* s, int additional, int) {
    auto* m = static_cast<Mixer*>(user);
    int frames = additional / 4;
    if (frames <= 0) return;
    std::vector<int16_t> buf((size_t)frames * 2);
    m->mix(buf.data(), frames);
    SDL_PutAudioStreamData(s, buf.data(), (int)buf.size() * 2);
}

bool Mixer::open() {
#ifdef __EMSCRIPTEN__
    // the page plays what the main loop mixes ahead (app_main.cpp's webAudio, web/audioout.js)
    external_ = true;
    return true;
#endif
    if (gKept) {
        stream_ = gKept;
        gKept = nullptr;
        SDL_SetAudioStreamGetCallback(stream_, feed, this);
        return true;
    }
    if (!SDL_WasInit(SDL_INIT_AUDIO) && !SDL_InitSubSystem(SDL_INIT_AUDIO)) return false;
    SDL_AudioSpec spec{SDL_AUDIO_S16, 2, outRate_};
    stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, feed, this);
    if (!stream_) return false;
    SDL_ResumeAudioStreamDevice(stream_);
    return true;
}

void Mixer::gains(Voice& v) {
    float g = cbToGain(v.volumeCb);
    float l = v.panCb > 0 ? cbToGain(-v.panCb) : 1.0f;
    float r = v.panCb < 0 ? cbToGain(v.panCb) : 1.0f;
    v.gl = g * l;
    v.gr = g * r;
}

int Mixer::play(std::shared_ptr<const Pcm> pcm, int volumeCb, int panCb, bool loop, uint32_t startMs) {
    if (!pcm || pcm->frames() == 0) return 0;
    double pos = (double)startMs * pcm->rate / 1000.0;
    return start(std::move(pcm), volumeCb, panCb, loop, pos);
}

int Mixer::playFrame(std::shared_ptr<const Pcm> pcm, int volumeCb, int panCb, bool loop, uint64_t frame) {
    if (!pcm || pcm->frames() == 0) return 0;
    return start(std::move(pcm), volumeCb, panCb, loop, (double)frame);
}

int Mixer::start(std::shared_ptr<const Pcm> pcm, int volumeCb, int panCb, bool loop, double pos) {
    Voice v;
    v.pcm = std::move(pcm);
    v.step = (double)v.pcm->rate / outRate_;
    v.volumeCb = volumeCb;
    v.panCb = panCb;
    v.loop = loop;
    v.pos = pos;
    gains(v);
    SDL_LockMutex(lock_);
    int id = next_++;
    voices_[id] = std::move(v);
    SDL_UnlockMutex(lock_);
    changed();
    return id;
}

template <class F>
static void with(SDL_Mutex* m, F f) {
    SDL_LockMutex(m);
    f();
    SDL_UnlockMutex(m);
}

void Mixer::stop(int id) {
    changed();
    with(lock_, [&] { voices_.erase(id); });
}
void Mixer::pause(int id) {
    changed();
    with(lock_, [&] {
        if (auto it = voices_.find(id); it != voices_.end()) it->second.paused = true;
    });
}
void Mixer::resume(int id) {
    changed();
    with(lock_, [&] {
        if (auto it = voices_.find(id); it != voices_.end()) it->second.paused = false;
    });
}
void Mixer::setVolume(int id, int cb) {
    changed();
    with(lock_, [&] {
        if (auto it = voices_.find(id); it != voices_.end()) {
            it->second.volumeCb = cb;
            gains(it->second);
        }
    });
}
void Mixer::setPan(int id, int cb) {
    changed();
    with(lock_, [&] {
        if (auto it = voices_.find(id); it != voices_.end()) {
            it->second.panCb = cb;
            gains(it->second);
        }
    });
}
void Mixer::setRate(int id, int rate) {
    changed();
    with(lock_, [&] {
        if (auto it = voices_.find(id); it != voices_.end() && rate > 0) it->second.step = (double)rate / outRate_;
    });
}
void Mixer::setPosition(int id, double frame) {
    changed();
    with(lock_, [&] {
        if (auto it = voices_.find(id); it != voices_.end()) {
            it->second.pos = frame;
            it->second.grainPos = -1;
        }
    });
}
int Mixer::loops(int id) {
    int n = 0;
    with(lock_, [&] {
        if (auto it = voices_.find(id); it != voices_.end()) n = it->second.loops;
    });
    return n;
}

uint32_t Mixer::position(int id) {
    uint32_t n = 0;
    with(lock_, [&] {
        if (auto it = voices_.find(id); it != voices_.end()) n = (uint32_t)it->second.pos;
    });
    return n;
}

void Mixer::lock() { SDL_LockMutex(lock_); }
void Mixer::unlock() {
    SDL_UnlockMutex(lock_);
    changed();
}

Mixer::State Mixer::saveState() {
    State s;
    SDL_LockMutex(lock_);
    s.next = next_;
    s.grainPhase = grainPhase_;
    for (auto& [id, v] : voices_)
        s.voices.push_back({id, v.pcm, v.pos, v.step, v.grainPos, v.volumeCb, v.panCb, v.loops, v.loop, v.paused});
    SDL_UnlockMutex(lock_);
    return s;
}

void Mixer::restoreState(const State& s) {
    SDL_LockMutex(lock_);
    voices_.clear();
    for (auto& r : s.voices) {
        Voice v;
        v.pcm = r.pcm;
        v.pos = r.pos;
        v.step = r.step;
        v.grainPos = r.grainPos;
        v.volumeCb = r.volumeCb;
        v.panCb = r.panCb;
        v.loops = r.loops;
        v.loop = r.loop;
        v.paused = r.paused;
        gains(v);
        voices_[r.id] = std::move(v);
    }
    next_ = s.next;
    grainPhase_ = s.grainPhase;
    SDL_UnlockMutex(lock_);
    changed();
}

void Mixer::mix(int16_t* out, int frames) {
    if (held_ || manual_) {
        std::fill_n(out, (size_t)frames * 2, (int16_t)0);
        return;
    }
    render(out, frames);
}

void Mixer::advance(int frames, std::vector<int16_t>* out) {
    if (out) out->clear();
    if (frames <= 0) return;
    std::vector<int16_t> scratch;
    std::vector<int16_t>& buf = out ? *out : scratch;
    buf.resize((size_t)frames * 2);
    render(buf.data(), frames);
}

std::string Mixer::describe() {
    std::string t;
    char b[160];
    SDL_LockMutex(lock_);
    std::snprintf(b, sizeof b, "next %d mixed %llu held %d manual %d\n", next_, (unsigned long long)mixed_.load(),
                  (int)held_.load(), (int)manual_.load());
    t += b;
    for (auto& [id, v] : voices_) {
        std::snprintf(b, sizeof b, "voice %d pos %.17g step %.17g vol %d pan %d loops %d loop %d paused %d frames %zu\n", id,
                      v.pos, v.step, v.volumeCb, v.panCb, v.loops, (int)v.loop, (int)v.paused,
                      v.pcm ? v.pcm->frames() : (size_t)0);
        t += b;
    }
    SDL_UnlockMutex(lock_);
    return t;
}

uint64_t Mixer::fingerprint() {
    std::string t = describe();
    uint64_t h = 1469598103934665603ull;
    for (unsigned char c : t) h = (h ^ c) * 1099511628211ull;
    return h;
}

void Mixer::render(int16_t* out, int frames) {
    mixed_ += (uint64_t)frames;
    SDL_LockMutex(lock_);
    mixVoices(voices_, grainPhase_, speed_, muted_ ? 0.0f : 1.0f, out, frames);
    SDL_UnlockMutex(lock_);
}

std::shared_ptr<Mixer::Snapshot> Mixer::snapshot() {
    auto s = std::make_shared<Snapshot>();
    SDL_LockMutex(lock_);
    s->voices = voices_;
    s->grainPhase = grainPhase_;
    SDL_UnlockMutex(lock_);
    s->speed = speed_;
    s->gain = muted_ ? 0.0f : 1.0f;
    s->silent = held_ || manual_;
    return s;
}

void Mixer::renderSnapshot(Snapshot& s, int16_t* out, int frames) {
    if (s.silent) {
        std::fill_n(out, (size_t)frames * 2, (int16_t)0);
        return;
    }
    mixVoices(s.voices, s.grainPhase, s.speed, s.gain, out, frames);
}

void Mixer::mixVoices(std::map<int, Voice>& voices_, int& grainPhase_, double speed_, float gain, int16_t* out, int frames) {
    std::vector<float> acc((size_t)frames * 2, 0.0f);
    const double speed = speed_;
    // sped up the voices still run at their speed (a sound ends when the game counts on it), but what is heard
    // is short pieces of them at their own pitch, each fading in and out
    const bool grains = speed > 1.0;
    const int grainStart = grainPhase_;
    for (auto it = voices_.begin(); it != voices_.end();) {
        Voice& v = it->second;
        const Pcm& p = *v.pcm;
        size_t n = p.frames();
        size_t ready = p.readyFrames();
        bool done = false;
        if (!v.paused) {
            int phase = grainStart;
            for (int f = 0; f < frames; f++) {
                float env = 1.0f;
                if (grains) {
                    if (phase == 0 || v.grainPos < 0) v.grainPos = v.pos;
                    env = std::min(1.0f, std::min(phase, kGrainFrames - 1 - phase) / (float)kGrainFade);
                    if (++phase == kGrainFrames) phase = 0;
                }
                size_t i = (size_t)v.pos;
                if (i >= n) {
                    if (!v.loop) {
                        done = true;
                        break;
                    }
                    v.pos -= (double)n;
                    v.loops++;
                    i = (size_t)v.pos;
                    if (i >= n) i = 0;
                }
                if (grains) {
                    i = (size_t)v.grainPos;
                    if (i >= n) {
                        if (v.loop) {
                            v.grainPos -= (double)n;
                            i = (size_t)v.grainPos;
                            if (i >= n) i = 0;
                        } else {
                            env = 0;
                            i = 0;
                        }
                    }
                    v.grainPos += v.step;
                }
                float l, r;
                if (i >= ready) l = r = 0;  // still decoding
                else if (p.channels == 1) l = r = p.samples[i];
                else {
                    l = p.samples[i * p.channels];
                    r = p.samples[i * p.channels + 1];
                }
                acc[f * 2] += l * v.gl * env;
                acc[f * 2 + 1] += r * v.gr * env;
                v.pos += v.step * speed;
            }
        }
        if (done) it = voices_.erase(it);
        else ++it;
    }
    grainPhase_ = grains ? (grainStart + frames) % kGrainFrames : 0;
    // the voices keep moving while the output is muted, as directsound buffers do
    for (size_t i = 0; i < acc.size(); i++) out[i] = (int16_t)std::clamp(acc[i] * gain, -32768.0f, 32767.0f);
}

}
