#include "engine/music.h"

#include "audio/mixer.h"
#include "engine/game.h"
#include "engine/rvecstatics.h"
#include "engine/timers.h"
#include "objects/behaviour.h"
#include "platform/jobs.h"

#include <algorithm>
#include <cstring>
#include <thread>

namespace bloomoo::engine {

namespace {
// CStreamedWAV::Open(CFile*) 0x100eee10: buffer = nAvgBytesPerSec * 1200 / 1000 bytes
uint32_t bufferBytesFor(const audio::Pcm& p) {
    uint32_t align = (uint32_t)p.channels * 2;
    uint32_t avg = (uint32_t)p.rate * align;
    return (uint32_t)((uint64_t)avg * 1200 / 1000);
}
uint32_t bufferFor(const audio::Pcm& p) { return bufferBytesFor(p) / ((uint32_t)p.channels * 2); }

void refuse(const char* what) {
    if (objects::strictMode()) objects::strictCrash(what);
}
}

// CSndStream::CSndStream 0x100cf0c0 / 0x100cf160: CSound4::CreatePrimarySoundBuffer (rvecstatics.h)
MusicStream::MusicStream(Clock& clock, audio::Mixer* mixer) : clock_(clock), mixer_(mixer) { rvec::createPrimarySoundBuffer(); }

MusicStream::MusicStream(std::shared_ptr<const audio::Pcm> src, Clock& clock, audio::Mixer* mixer)
    : src_(std::move(src)), clock_(clock), mixer_(mixer) {
    rvec::createPrimarySoundBuffer();
    // CStreamedWAV::Open(CFile*) ric 0x100d21a0: past the RIFF / WAVE, fmt and data chunks, CreateSoundBuffer through
    // m_pDirectSound; failed, +0x28 stays null as for a file that does not open
    if (src_ && src_->loads && rvec::directSoundCall("CStreamedWAV::Open 0x100d21a0 (IDirectSound vt 0xc through "
                                                     "m_pDirectSound 0x1032144c, written by CXRandom::random_vector)"))
        return;
    if (!src_ || src_->frames() == 0 || src_->channels <= 0) return;
    buf_ = bufferFor(*src_);
    if (buf_ == 0) return;
    bufBytes_ = bufferBytesFor(*src_);
    ring_ = std::make_shared<audio::Pcm>();
    ring_->rate = src_->rate;
    ring_->channels = src_->channels;
    ring_->samples.assign((size_t)buf_ * src_->channels, 0);
    ring_->stream = src_;
    ring_->streamAt.assign(buf_, -1);
    // the buffer (+0x28) exists from here on
    opened_ = true;
    fillDataBuffer();
}

MusicStream::MusicStream(ForRestore, std::shared_ptr<const audio::Pcm> src, Clock& clock, audio::Mixer* mixer)
    : src_(std::move(src)), clock_(clock), mixer_(mixer) {
    if (!src_ || src_->frames() == 0 || src_->channels <= 0) return;
    buf_ = bufferFor(*src_);
    if (buf_ == 0) return;
    bufBytes_ = bufferBytesFor(*src_);
    ring_ = std::make_shared<audio::Pcm>();
    ring_->rate = src_->rate;
    ring_->channels = src_->channels;
    ring_->samples.assign((size_t)buf_ * src_->channels, 0);
    ring_->stream = src_;
    ring_->streamAt.assign(buf_, -1);
    opened_ = true;
}

// FillDataBuffer N 0x100ed0c0 / W 0x100ed140: the buffer set: silence (0x80 for 8 bits, else 0)
// over the whole buffer, then the whole buffer from the file. a file shorter than the buffer
// never gets out of the refill loop there (it rereads the same remainder and compares with the
// whole size); the guard wraps the file without a loop event. +0x40 and +0x34 0
void MusicStream::fillDataBuffer() {
    if (!opened_) return;
    silence(0, buf_);
    uint32_t at = 0;
    if (objects::strictMode()) {
        uint32_t got = read(0, buf_);
        const uint32_t from = got, left = buf_ - got;
        while (got < buf_) {
            srcPos_ = 0;  // StartRead
            got = read(from, left);
        }
        at = buf_;
    }
    while (at < buf_) {
        uint32_t got = read(at, buf_ - at);
        at += got;
        if (at < buf_) srcPos_ = 0;
    }
    write_ = 0;
    progress_ = 0;
}

MusicStream::State MusicStream::saveState() const {
    State s;
    s.buf = buf_;
    s.write = write_;
    s.progress = progress_;
    s.srcPos = srcPos_;
    s.bufBytes = bufBytes_;
    s.start = start_;
    s.nextTick = nextTick_;
    s.remaining = remaining_;
    s.volumeCb = volumeCb_;
    s.panCb = panCb_;
    s.freq = freq_;
    s.voice = voice_;
    s.opened = opened_;
    s.playing = playing_;
    s.foundEnd = foundEnd_;
    s.done = done_;
    s.loop = loop_;
    s.reachedEnd = reachedEnd_;
    s.timerFlag = timerFlag_;
    s.ticking = ticking_;
    s.reentry = reentry_;
    s.closed = closed_;
    s.dataOffset = dataOffset;
    if (ring_) s.ringAt = ring_->streamAt;
    return s;
}

bool MusicStream::restoreState(const State& s) {
    // a stream that did not open (CreateSoundBuffer refused) has no ring
    if (!s.opened && opened_) {
        ring_.reset();
        buf_ = 0;
        opened_ = false;
    }
    if (s.opened != opened_ || s.buf != buf_ || s.ringAt.size() != (ring_ ? ring_->streamAt.size() : 0)) return false;
    if (ring_) {
        uint32_t total = (uint32_t)src_->frames();
        for (int32_t f : s.ringAt)
            if (f >= (int32_t)total) return false;
        size_t ch = (size_t)src_->channels;
        // the ring again from the file: each frame what it held
        for (uint32_t i = 0; i < buf_; i++) {
            int32_t f = s.ringAt[i];
            if (f < 0) {
                std::fill_n(ring_->samples.begin() + (ptrdiff_t)(i * ch), ch, (int16_t)0);
            } else {
                while (src_->readyFrames() <= (size_t)f)
                    if (!platform::runOneJob()) std::this_thread::yield();
                std::memcpy(&ring_->samples[i * ch], &src_->samples[(size_t)f * ch], ch * sizeof(int16_t));
            }
        }
        ring_->streamAt = s.ringAt;
        ring_->streamLoop = s.loop;
    }
    write_ = s.write;
    progress_ = s.progress;
    srcPos_ = s.srcPos;
    bufBytes_ = s.bufBytes;
    start_ = s.start;
    nextTick_ = s.nextTick;
    remaining_ = s.remaining;
    volumeCb_ = s.volumeCb;
    panCb_ = s.panCb;
    freq_ = s.freq;
    voice_ = s.voice;
    playing_ = s.playing;
    foundEnd_ = s.foundEnd;
    done_ = s.done;
    loop_ = s.loop;
    reachedEnd_ = s.reachedEnd;
    timerFlag_ = s.timerFlag;
    ticking_ = s.ticking;
    reentry_ = s.reentry;
    closed_ = s.closed;
    dataOffset = s.dataOffset;
    return true;
}

MusicStream::~MusicStream() {
    if (mixer_ && voice_) mixer_->stop(voice_);
}

void MusicStream::play(bool loop) {
    if (!opened_) return;
    start_ = clock_.now();
    nextTick_ = start_ + 50;
    ticking_ = true;
    timerFlag_ = true;
    playing_ = true;
    loop_ = loop;
    ring_->streamLoop = loop;
    if (mixer_ && mixer_->active()) {
        voice_ = mixer_->play(ring_, volumeCb_, panCb_, true);
        if (voice_ && freq_) mixer_->setRate(voice_, freq_);
    }
}

void MusicStream::setPan(int cb) {
    if (!audio::dsPanOk(cb)) return;
    panCb_ = cb;
    if (mixer_ && voice_) mixer_->setPan(voice_, cb);
}

void MusicStream::setFrequency(int hz) {
    if (!audio::dsFrequencyOk(hz)) return;
    // the cursor moves at the new rate from where it is
    if (playing_) {
        uint64_t f = (uint64_t)(clock_.now() - start_) * (uint32_t)rate() / 1000;
        freq_ = hz;
        start_ = clock_.now() - (uint32_t)(f * 1000 / (uint32_t)rate());
    } else {
        freq_ = hz;
    }
    if (mixer_ && voice_) mixer_->setRate(voice_, rate());
}

// CSndStream::setVolume 0x10002211: SetVolume on the buffer when it was created, which
// refuses anything outside -10000..0
void MusicStream::setVolume(int cb) {
    if (!opened_ || !audio::dsVolumeOk(cb)) return;
    volumeCb_ = cb;
    if (mixer_ && voice_) mixer_->setVolume(voice_, cb);
}

uint32_t MusicStream::cursorAt(uint32_t t) const {
    if (mixer_ && voice_ && !cursorOnClock()) return mixer_->position(voice_) % buf_;
    uint64_t f = (uint64_t)(t - start_) * (uint32_t)rate() / 1000;
    return (uint32_t)(f % buf_);
}

uint32_t MusicStream::read(uint32_t at, uint32_t n) {
    if (closed_) {
        // SWClose deleted the CFile (+0x10): CStreamedWAV::Read through null
        refuse("CStreamedWAV::Read 0x100ef090 (the file closed by SWClose)");
        return 0;
    }
    uint32_t total = (uint32_t)src_->frames();
    uint32_t got = srcPos_ < total ? std::min(n, total - srcPos_) : 0;
    size_t ch = (size_t)src_->channels;
    // the stream reads ahead of the mixer; a worker still decoding is never far behind
    while (got && src_->readyFrames() < srcPos_ + got)
        if (!platform::runOneJob()) std::this_thread::yield();
    if (got) std::memcpy(&ring_->samples[at * ch], &src_->samples[srcPos_ * ch], got * ch * sizeof(int16_t));
    for (uint32_t k = 0; k < got; k++) ring_->streamAt[at + k] = (int32_t)(srcPos_ + k);
    srcPos_ += got;
    return got;
}

void MusicStream::silence(uint32_t at, uint32_t n) {
    size_t ch = (size_t)src_->channels;
    std::fill_n(ring_->samples.begin() + (ptrdiff_t)(at * ch), n * ch, (int16_t)0);
    std::fill_n(ring_->streamAt.begin() + (ptrdiff_t)at, n, -1);
}

int MusicStream::poll() {
    if (wantVoice_) {
        wantVoice_ = false;
        if (mixer_ && mixer_->active() && !voice_ && opened_ && playing_) {
            voice_ = mixer_->playFrame(ring_, volumeCb_, panCb_, true, cursorAt(clock_.now()));
            if (voice_ && freq_) mixer_->setRate(voice_, freq_);
        }
    }
    if (!ticking_) return 0;
    if (!opened_) {
        // ric's TimeFunc 0x100ce950 reads its busy byte before anything of the stream
        if (rvec::timerBusy()) return 0;
        // Initialize dropped +0x28 with the timer still set: the callback's GetStatus (vt 0x24)
        // goes through null
        refuse("CSndStream timer callback 0x100ecb60 (+0x28 null after Initialize)");
        return 0;
    }
    int loops = 0;
    uint32_t now = clock_.now();
    // a stalled frame catches up on its missed timer periods
    while ((int32_t)(now - nextTick_) >= 0) {
        uint32_t t = nextTick_;
        nextTick_ += 50;
        // ric's TimeFunc 0x100ce950: a busy byte left by random_vector skips this pass and is cleared
        if (rvec::timerBusy()) continue;
        if (mixer_ && voice_) {
            if (cursorOnClock()) keepVoiceOnClock(t);
            mixer_->lock();
            loops += tick(cursorAt(t));
            mixer_->unlock();
        } else {
            loops += tick(cursorAt(t));
        }
    }
    return loops;
}

void MusicStream::keepVoiceOnClock(uint32_t t) {
    // the voice's place ahead of the clock's cursor, in ring frames ([0, buf_): a voice behind the cursor reads as a
    // lead of nearly a whole ring)
    const uint32_t c = cursorAt(t);
    const uint32_t lead = (mixer_->position(voice_) % buf_ + buf_ - c) % buf_;
    const uint32_t perMs = std::max<uint32_t>((uint32_t)rate() / 1000, 1);
    // the refill about to run writes the next lap over everything behind the cursor, and before the next one the
    // voice moves on by 50 ms and a device chunk: inside these bounds every frame it reads is the one it should
    if (lead <= buf_ - std::min(buf_, kVoiceSlackMs * perMs)) return;
    mixer_->setPosition(voice_, (double)((c + kVoiceLeadMs * perMs) % buf_));
}

// the timer callback FUN_100ecb60
bool MusicStream::tick(uint32_t c) {
    uint32_t w = write_;
    if (c == w) return false;
    if (foundEnd_ && remaining_ == 0) {
        done_ = true;
        return false;
    }
    uint32_t n = c < w ? buf_ - w + c : c - w;
    progress_ += n;
    if (foundEnd_ && remaining_ > 0) {
        remaining_ = (uint32_t)remaining_ < n ? 0 : remaining_ - (int32_t)n;
        uint32_t first = std::min(n, buf_ - w);
        silence(w, first);
        if (n > first) silence(0, n - first);
        write_ = w + n >= buf_ ? w + n - buf_ : w + n;
        return false;
    }
    // the lock splits at the end of the ring
    uint32_t s1 = std::min(n, buf_ - w), s2 = n - s1;
    bool looped = false;
    if (s1) {
        if (!done_) {
            uint32_t got = read(w, s1);
            if (got < s1) {
                if (!loop_) {
                    silence(w + got, s1 - got);
                    foundEnd_ = true;
                    remaining_ = (int32_t)(w < c ? buf_ - c + w : w - c);
                } else {
                    // restarts filling at the front of the segment: the file's last `got`
                    // frames are written over and never heard
                    uint32_t at = w, left = s1;
                    got = 0;
                    do {
                        at += got;
                        left -= got;
                        srcPos_ = 0;  // StartRead
                        got = read(at, left);
                    } while (got < left);
                    looped = true;
                }
            }
        } else {
            silence(w, s1);
        }
    }
    if (s2) {
        if (!done_) {
            uint32_t got = read(0, s2);
            // a looping stream does not wrap here: the rest of the segment keeps what the
            // ring held, and the decoder stays at the end until the next tick
            if (got < s2 && !loop_) {
                silence(got, s2 - got);
                foundEnd_ = true;
                remaining_ = (int32_t)(w - c);
            }
        } else {
            silence(0, s2);
        }
    }
    write_ = w + n >= buf_ ? w + n - buf_ : w + n;
    // risp's callback 0x100506a0 rewinds the same way (0x10050aa8: StartRead, SWRead until the segment is full) and
    // calls nothing after it
    if (game().musicNoLoopSignal) return false;
    return looped;
}

}

namespace bloomoo::engine {

// ---- the CSndStream exports no engine code calls ---------------------------

void MusicStream::initialize() {
    reentry_ = false;
    playing_ = false;
    timerFlag_ = false;
    // +0x14, +0x20 (the timer id), +0x1c 0; +0x24 CreatePrimarySoundBuffer: the mixer's
    opened_ = false;
}

void MusicStream::pause() {
    if (!opened_) return;
    done_ = true;
    if (timerFlag_) {
        // timeKillEvent(+0x20), timeEndPeriod(50), +0x18 0
        ticking_ = false;
        timerFlag_ = false;
    }
    if (playing_) {
        playing_ = false;
        // Stop (vt 0x48)
        if (mixer_ && voice_) mixer_->stop(voice_);
        voice_ = 0;
    }
}

void MusicStream::swStartRead() {
    if (!src_) return;
    if (closed_) return refuse("CStreamedWAV::StartRead 0x100ef030 (the file closed by SWClose)");
    srcPos_ = 0;
}

void MusicStream::swClose() {
    if (!src_) return;
    closed_ = true;
}

int32_t MusicStream::swRead(int32_t n, uint8_t* out) {
    if (!src_) return 0;
    if (closed_) {
        refuse("CStreamedWAV::Read 0x100ef090 (the file closed by SWClose)");
        return 0;
    }
    uint32_t a = align();
    uint32_t total = (uint32_t)src_->frames();
    uint32_t want = (uint32_t)n / a;
    uint32_t got = srcPos_ < total ? std::min(want, total - srcPos_) : 0;
    while (got && src_->readyFrames() < srcPos_ + got)
        if (!platform::runOneJob()) std::this_thread::yield();
    if (got) std::memcpy(out, &src_->samples[(size_t)srcPos_ * src_->channels], (size_t)got * a);
    srcPos_ += got;
    return (int32_t)(got * a);
}

void MusicStream::resetWavePlayer() {
    if (!opened_) return;
    swStartRead();
    foundEnd_ = false;
    remaining_ = 0;
    fillDataBuffer();
    done_ = false;
}

void MusicStream::resume() {
    if (!src_ || closed_) return refuse("CSndStream::Resume 0x100ed430 (CStreamedWAV::getPosition through null)");
    uint32_t a = align();
    int64_t pos = (int64_t)dataOffset + (int64_t)srcPos_ * a;
    int32_t size = (int32_t)bufferBytesFor(*src_);
    bufBytes_ = (uint32_t)size;
    foundEnd_ = false;
    done_ = false;
    reachedEnd_ = false;
    remaining_ = 0;
    if ((int64_t)size * 2 < pos) pos -= (int64_t)size * 2;
    else pos = 0;
    // setPosition: the file to +0x40 + pos, the data chunk's pos'th byte
    srcPos_ = (uint32_t)(pos / a);
    fillDataBuffer();
    play(false);
}

}
