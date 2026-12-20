#include "engine/audiostate.h"

#include "audio/mixer.h"
#include "engine/engine.h"
#include "engine/music.h"
#include "engine/state/bytes.h"

#include <algorithm>
#include <cstring>
#include <map>

namespace bloomoo::engine {

namespace {

const char kMagic[4] = {'B', 'M', 'A', 'U'};

// the state's own byte form (state/bytes.h)
using Out = state::Writer;
using In = state::Reader;

// the ring's file frames as runs: (first, count), first -1 a run of silence, else frames first, first + 1, ...
void ringOut(Out& o, const std::vector<int32_t>& at) {
    std::vector<std::pair<int32_t, uint32_t>> runs;
    for (int32_t f : at) {
        if (!runs.empty()) {
            auto& r = runs.back();
            if ((r.first < 0 && f < 0) || (r.first >= 0 && f >= 0 && f == r.first + (int32_t)r.second)) {
                r.second++;
                continue;
            }
        }
        runs.push_back({f < 0 ? -1 : f, 1});
    }
    o.u32((uint32_t)at.size());
    o.u32((uint32_t)runs.size());
    for (auto& [f, n] : runs) {
        o.i32(f);
        o.u32(n);
    }
}

std::vector<int32_t> ringIn(In& in) {
    uint32_t size = in.u32(), runs = in.u32();
    std::vector<int32_t> at;
    if (in.bad || size > (64u << 20)) {
        in.bad = true;
        return at;
    }
    at.reserve(size);
    for (uint32_t i = 0; i < runs && !in.bad; i++) {
        int32_t f = in.i32();
        uint32_t n = in.u32();
        if (n > size - at.size()) {
            in.bad = true;
            break;
        }
        for (uint32_t k = 0; k < n; k++) at.push_back(f < 0 ? -1 : f + (int32_t)k);
    }
    if (at.size() != size) in.bad = true;
    return at;
}

void streamOut(Out& o, const MusicStream::State& s) {
    for (uint32_t v : {s.buf, s.write, s.progress, s.srcPos, s.bufBytes, s.start, s.nextTick, s.dataOffset}) o.u32(v);
    for (int32_t v : {s.remaining, (int32_t)s.volumeCb, (int32_t)s.panCb, (int32_t)s.freq, (int32_t)s.voice}) o.i32(v);
    for (bool v : {s.opened, s.playing, s.foundEnd, s.done, s.loop, s.reachedEnd, s.timerFlag, s.ticking, s.reentry, s.closed})
        o.u8(v ? 1 : 0);
    ringOut(o, s.ringAt);
}

MusicStream::State streamIn(In& in) {
    MusicStream::State s;
    for (uint32_t* v : {&s.buf, &s.write, &s.progress, &s.srcPos, &s.bufBytes, &s.start, &s.nextTick, &s.dataOffset}) *v = in.u32();
    s.remaining = in.i32();
    s.volumeCb = in.i32();
    s.panCb = in.i32();
    s.freq = in.i32();
    s.voice = in.i32();
    for (bool* v : {&s.opened, &s.playing, &s.foundEnd, &s.done, &s.loop, &s.reachedEnd, &s.timerFlag, &s.ticking, &s.reentry, &s.closed})
        *v = in.u8() != 0;
    s.ringAt = ringIn(in);
    return s;
}

enum : uint8_t { kSound = 0, kMusicRing = 1 };

}  // namespace

std::vector<uint8_t> AudioState::save(Engine& e) {
    Out o;
    o.raw(kMagic, 4);
    o.u32(kVersion);
    o.str(e.lastMusic);
    o.str(e.musicName_);
    MusicStream* m = e.music_.get();
    o.u8(m ? 1 : 0);
    const audio::Pcm* ring = nullptr;
    if (m) {
        // the file the stream was made with (empty: a stream with no file)
        auto src = m->ringPcm() ? m->ringPcm()->stream : nullptr;
        ring = m->ringPcm().get();
        o.str(src ? src->source : std::string());
        o.u8(src ? 1 : 0);
        streamOut(o, m->saveState());
    }
    audio::Mixer::State ms;
    if (e.mixer_) ms = e.mixer_->saveState();
    o.u8(e.mixer_ ? 1 : 0);
    o.i32(ms.next);
    o.i32(ms.grainPhase);
    o.u32((uint32_t)ms.voices.size());
    for (auto& v : ms.voices) {
        o.i32(v.id);
        bool isRing = ring && v.pcm.get() == ring;
        o.u8(isRing ? kMusicRing : kSound);
        o.str(isRing ? std::string() : v.pcm->source);
        o.u64(v.pcm->frames());
        o.i32(v.pcm->rate);
        o.i32(v.pcm->channels);
        o.f64(v.pos);
        o.f64(v.step);
        o.f64(v.grainPos);
        o.i32(v.volumeCb);
        o.i32(v.panCb);
        o.i32(v.loops);
        o.u8(v.loop ? 1 : 0);
        o.u8(v.paused ? 1 : 0);
    }
    return std::move(o.b);
}

bool AudioState::restore(Engine& e, const std::vector<uint8_t>& bytes, std::string* why, bool changedData) {
    auto fail = [&](const std::string& w) {
        if (why) *why = w;
        return false;
    };
    In in(bytes);
    if (bytes.size() < 8 || std::memcmp(bytes.data(), kMagic, 4) != 0) return fail("not an audio state");
    in.at = 4;
    uint32_t version = in.u32();
    if (version == 0 || version > kVersion) return fail("audio state form " + std::to_string(version) + " is newer than this build's " + std::to_string(kVersion));
    std::string lastMusic = in.str(), musicName = in.str();
    // everything is read and checked before anything is changed
    std::unique_ptr<MusicStream> stream;
    bool hasStream = in.u8() != 0;
    MusicStream::State ss;
    if (hasStream) {
        std::string file = in.str();
        bool hasFile = in.u8() != 0;
        ss = streamIn(in);
        if (in.bad) return fail("the audio state is cut short");
        std::shared_ptr<const audio::Pcm> src = hasFile ? e.resources_.sound(file) : nullptr;
        if (hasFile && !src && !changedData) return fail("the music " + file + " is not in the game data");
        // its state goes in last: a stream given its voice stops that voice when it is dropped
        if (!hasFile || src) stream = std::make_unique<MusicStream>(MusicStream::ForRestore{}, src, *e.clock_, e.mixer_);
    }
    bool hadMixer = in.u8() != 0;
    audio::Mixer::State ms;
    ms.next = in.i32();
    ms.grainPhase = in.i32();
    uint32_t n = in.u32();
    if (in.bad || n > (1u << 20)) return fail("the audio state is cut short");
    for (uint32_t i = 0; i < n; i++) {
        audio::Mixer::State::V v;
        v.id = in.i32();
        uint8_t kind = in.u8();
        std::string file = in.str();
        uint64_t frames = in.u64();
        int rate = in.i32(), channels = in.i32();
        v.pos = in.f64();
        v.step = in.f64();
        v.grainPos = in.f64();
        v.volumeCb = in.i32();
        v.panCb = in.i32();
        v.loops = in.i32();
        v.loop = in.u8() != 0;
        v.paused = in.u8() != 0;
        if (in.bad) return fail("the audio state is cut short");
        if (kind == kMusicRing) {
            if (!stream || !stream->ringPcm()) {
                if (changedData && hasStream) continue;
                return fail("a music voice without its stream");
            }
            v.pcm = stream->ringPcm();
        } else {
            v.pcm = e.resources_.sound(file);
            if (!v.pcm) {
                if (changedData) continue;
                return fail("the sound " + file + " is not in the game data");
            }
        }
        if (v.pcm->frames() != frames || v.pcm->rate != rate || v.pcm->channels != channels) {
            if (changedData) continue;
            return fail("the sound " + (file.empty() ? std::string("of the music") : file) + " is not the one saved");
        }
        ms.voices.push_back(std::move(v));
    }
    if (in.at != bytes.size()) return fail("the audio state has more than this form holds");
    if (stream && !stream->restoreState(ss)) {
        if (!changedData) return fail("the music does not fit its saved stream");
        // its ring's voices go with it
        auto ring = stream->ringPcm();
        ms.voices.erase(std::remove_if(ms.voices.begin(), ms.voices.end(), [&](const audio::Mixer::State::V& v) { return ring && v.pcm == ring; }),
                        ms.voices.end());
        stream.reset();
    }
    // stop everything, then the saved
    e.music_.reset();
    if (e.mixer_) {
        if (hadMixer) e.mixer_->restoreState(ms);
        else e.mixer_->restoreState({});
    }
    e.music_ = std::move(stream);
    // a state of a run that had no mixer holds no voice: the music it says is playing gets its voice here
    if (!hadMixer && e.music_) e.music_->voiceAgain();
    e.musicName_ = musicName;
    e.lastMusic = lastMusic;
    return true;
}

}
