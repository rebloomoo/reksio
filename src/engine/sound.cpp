#include "engine/sound.h"

#include "audio/mixer.h"
#include "engine/game.h"
#include "engine/rvecstatics.h"
#include "engine/timers.h"
#include "objects/behaviour.h"
#include "objects/sequence.h"

#include <algorithm>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace bloomoo::engine {

// ---- BLOOMOO_SOUNDENDS (trace diffs only) ---------------------------------------

namespace {
uint64_t gTracePass = 0;
// CSoundManager::domodal 0x10003f08 of this pass has begun: a "wavend" line is that call's view
// of the buffer. DirectSound ended it at some real time before, so what ran earlier in the pass
// (CAnimationManager::domodal 0x10001f46 with CSequencedPlayable::next 0x10005376, a script's
// ISPLAYING) is taken to have seen it playing, as a next that found it over would have stopped
// the node without its ONFINISHED
bool gTraceSoundPhase = false;
bool gTraceHasWav = false;  // the trace lists wavend lines: only those are used
bool gTraceHasLoop = false;  // the trace has the music's loops
bool gTraceHasDraws = false;  // the trace has every rand()

// one listed finish: the pass, and what a playOnOf 0x100074dc earlier in that pass saw of it: it
// draws when it finds the sound playing and draws nothing when over. over when the node's own
// ONFINISHED^NODE came before the line in the pass (onPlayableFinished 0x10001ee2 -> playOnOf ->
// finish -> stop) or, in a trace with "rnd" lines, when no draw is left to come before it.
// followed: the ONFINISHED^NODE lines after it in the pass. a speaking node whose name is in
// neither list was not finished by this end: next 0x10005376 stopped it first (traceEndSilent)
struct TraceEnd {
    uint64_t pass = 0;
    std::vector<std::string> finished;
    uint64_t draws = 0;
    std::vector<std::string> followed;
};
using TraceEnds = std::deque<TraceEnd>;

// the listed finish SoundPlayer::onFinished is telling its notifiers about
const SoundPlayer* gEndingPlayer = nullptr;
TraceEnd gEnding;

// a sound file as both sides name it: the upper cased name after the last '\' or '/'
std::string wavKey(const std::string& path) {
    size_t i = path.find_last_of("\\/");
    std::string k = i == std::string::npos ? path : path.substr(i + 1);
    for (char& c : k)
        if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    return k;
}

std::map<std::string, TraceEnds>* soundEnds() {
    static std::map<std::string, TraceEnds>* ends = [] {
        const char* f = std::getenv("BLOOMOO_SOUNDENDS");
        if (!f || !*f) return (std::map<std::string, TraceEnds>*)nullptr;
        auto* m = new std::map<std::string, TraceEnds>();
        std::ifstream in(f, std::ios::binary);
        std::string l;
        uint64_t tick = 0;
        std::vector<std::string> finished;  // the pass's "sig NAME ONFINISHED^NODE" so far
        uint64_t draws = 0;
        std::vector<TraceEnd*> passEnds;  // the pass's wavend lines so far (a deque keeps them in place)
        while (std::getline(in, l)) {
            if (!l.empty() && l.back() == '\r') l.pop_back();
            if (l == "tick") {
                tick++;
                finished.clear();
                passEnds.clear();
                continue;
            }
            if (l.compare(0, 4, "rnd ") == 0) {
                draws++;
                gTraceHasDraws = true;
                continue;
            }
            // "wavend FILE": CSound4::OnWAVFinished 0x100064f1 of any CSound4 (patch_dll.py)
            if (l.compare(0, 7, "wavend ") == 0) {
                TraceEnds& q = (*m)["wav:" + wavKey(l.substr(7))];
                q.push_back({tick, finished, draws, {}});
                passEnds.push_back(&q.back());
                gTraceHasWav = true;
                continue;
            }
            if (l.compare(0, 4, "sig ") == 0) {
                const size_t at = l.find(" ONFINISHED^");
                if (at != std::string::npos) {
                    finished.push_back(l.substr(at + 12));
                    for (TraceEnd* e : passEnds) e->followed.push_back(finished.back());
                }
            }
            // "sig SCENE ONMUSICLOOPED": the music's loop, raised from the stream's real time
            // timer there (CSndStream TimeFunc 0x100ecb60 -> loopStarted)
            const std::string looped = " ONMUSICLOOPED";
            if (l.compare(0, 4, "sig ") == 0 && l.size() > looped.size() &&
                l.compare(l.size() - looped.size(), looped.size(), looped) == 0) {
                (*m)["loop"].push_back({tick, {}, 0, {}});
                gTraceHasLoop = true;
                continue;
            }
            const std::string tail = " ONFINISHED";
            if (l.compare(0, 4, "sig ") != 0 || l.size() <= 4 + tail.size()) continue;
            if (l.compare(l.size() - tail.size(), tail.size(), tail) != 0) continue;
            std::string name = l.substr(4, l.size() - 4 - tail.size());
            if (name.find(' ') != std::string::npos) continue;
            (*m)["sig:" + name].push_back({tick, {}, 0, {}});
        }
        return m;
    }();
    return ends;
}

std::map<std::string, TraceEnds>& soundEndsAll() {
    static std::map<std::string, TraceEnds> all = [] {
        auto* m = soundEnds();
        return m ? *m : std::map<std::string, TraceEnds>();
    }();
    return all;
}

TraceEnds* soundEndsKey(const std::string& key) {
    auto* m = soundEnds();
    if (!m) return nullptr;
    auto it = m->find(key);
    return it == m->end() || it->second.empty() ? nullptr : &it->second;
}

// the file's finishes when the trace has wavend lines for it (every CSound4: SOUND objects,
// SEQUENCE WAV and SPEAKING nodes, frame sounds), else the SOUND object's ONFINISHED lines
TraceEnds* soundEndsFor(const std::string& name, const audio::Pcm* pcm, bool& byFile) {
    byFile = false;
    if (!soundEnds()) return nullptr;
    if (pcm && !pcm->source.empty())
        if (auto* q = soundEndsKey("wav:" + wavKey(pcm->source))) {
            byFile = true;
            return q;
        }
    // a file whose listed ends ran out keeps its own length from there
    if (gTraceHasWav) return nullptr;
    return name.empty() ? nullptr : soundEndsKey("sig:" + name);
}
}

std::vector<std::pair<std::string, uint32_t>> traceEndsTaken() {
    std::vector<std::pair<std::string, uint32_t>> v;
    auto* m = soundEnds();
    if (!m) return v;
    for (auto& [key, all] : soundEndsAll()) {
        auto it = m->find(key);
        size_t left = it == m->end() ? 0 : it->second.size();
        if (left < all.size()) v.push_back({key, (uint32_t)(all.size() - left)});
    }
    return v;
}

bool traceEndsTake(const std::vector<std::pair<std::string, uint32_t>>& taken) {
    auto* m = soundEnds();
    if (!m) return false;
    std::map<std::string, uint32_t> n(taken.begin(), taken.end());
    for (auto& [key, all] : soundEndsAll()) {
        auto it = n.find(key);
        uint32_t k = it == n.end() ? 0 : it->second;
        if (k > all.size()) return false;
        (*m)[key] = TraceEnds(all.begin() + k, all.end());
    }
    return true;
}

void setTracePass(uint64_t pass) {
    gTracePass = pass;
    gTraceSoundPhase = false;
}

int traceMusicLoops(int own) {
    if (!soundEnds() || !gTraceHasLoop) return own;
    int n = 0;
    if (auto* q = soundEndsKey("loop"))
        while (!q->empty() && q->front().pass <= gTracePass) {
            q->pop_front();
            n++;
        }
    return n;
}

static std::set<const SoundPlayer*>& livePlayers() {
    static std::set<const SoundPlayer*> s;
    return s;
}

bool SoundPlayer::alive(const SoundPlayer* p) { return livePlayers().count(p) != 0; }

SoundPlayer::SoundPlayer(Clock& clock, audio::Mixer* mixer, SoundManager* manager)
    : clock_(clock), mixer_(mixer), manager_(manager) {
    livePlayers().insert(this);
    // CSound4(CWindow, CXString, bool, bool) 0x100edfd0: CSoundManager::add(this, false)
    if (manager_) manager_->add(this, false);
    // ric's CSound4 ctors 0x100d0000 / 0x100d0140: CreatePrimarySoundBuffer 0x100cfb80 (rvecstatics.h)
    rvec::createPrimarySoundBuffer();
    notify = [this](int code) {
        auto list = notifiers_;
        for (auto& n : list)
            if (n.second) n.second(code);
    };
}

void SoundPlayer::addNotifier(const void* key, std::function<void(int)> fn) {
    if (hasNotifier(key)) return;
    notifiers_.push_back({key, std::move(fn)});
}

void SoundPlayer::setNotifier(const void* key, std::function<void(int)> fn) {
    notifiers_.clear();
    addNotifier(key, std::move(fn));
}

void SoundPlayer::removeNotifier(const void* key) {
    for (auto it = notifiers_.begin(); it != notifiers_.end(); ++it)
        if (it->first == key) {
            notifiers_.erase(it);
            return;
        }
}

bool SoundPlayer::hasNotifier(const void* key) const {
    for (auto& n : notifiers_)
        if (n.first == key) return true;
    return false;
}

SoundPlayer::~SoundPlayer() {
    livePlayers().erase(this);
    stopVoice();
    if (manager_) manager_->remove(this);
}

void SoundPlayer::markFreed() {
    stopVoice();
    if (manager_) manager_->remove(this);
    manager_ = nullptr;
    freed_ = true;
}

void SoundPlayer::checkFreed() const {
    if (freed_) objects::strictCrash("CSound4 used after CMC_Sound::~CMC_Sound 0x1008a9e0 deleted it");
}

void SoundPlayer::stopVoice() {
    if (mixer_ && voice_) mixer_->stop(voice_);
    voice_ = 0;
    bufPlaying_ = false;
    bufLooping_ = false;
}

// Release (vtable 8) on +0x88
void SoundPlayer::releaseBuffer() {
    stopVoice();
    buffer_ = false;
}

// a fresh CreateSoundBuffer: DSBVOLUME_MAX, centred, the format's rate. load 0x100edca0 makes
// none for a file that is not RIFF / WAVE (an empty one too)
void SoundPlayer::load() {
    checkFreed();
    // riu's CSound4::load(CXString) 0x10091370: CWindow::s_bLock = 1 first, 0 at the end, a file found or not
    rvec::mouseLockWritten();
    releaseBuffer();
    if (!pcm_ || !pcm_->loads) return;
    // riwc's load 0x100d8f60: CSoundCodec::getCodec 0x100d9ac0 (the fmt tag) through the static table first. then, as
    // ric's load(CFile*) 0x100cfcc0, CreateSoundBuffer through m_pDirectSound; failed, no buffer and false
    // (rvecstatics.h)
    if (rvec::codecTableRead("CSoundCodec::getCodec 0x100d9ac0 (CSoundCodec::codecs, written by CXRandom::random_vector)"))
        return;
    if (rvec::directSoundCall("CSound4::load (IDirectSound vt 0xc through m_pDirectSound, written by "
                              "CXRandom::random_vector)"))
        return;
    buffer_ = true;
    bufVol_ = bufPan_ = bufFreq_ = 0;
}

void SoundPlayer::setData(std::shared_ptr<const audio::Pcm> pcm) {
    checkFreed();
    releaseBuffer();
    pcm_ = std::move(pcm);
    load();
}

void SoundPlayer::setFile(std::shared_ptr<const audio::Pcm> pcm) { pcm_ = std::move(pcm); }

int SoundPlayer::bufferFrequency() const { return bufFreq_ ? bufFreq_ : pcm_ ? pcm_->rate : 0; }

uint32_t SoundPlayer::elapsed() const { return clock_.now() - start_; }

uint32_t SoundPlayer::blockAlign() const { return pcm_ && pcm_->channels > 0 ? (uint32_t)pcm_->channels * 2 : 2; }

uint64_t SoundPlayer::cursorFrames() const {
    int r = bufferFrequency();
    uint64_t f = startFrame_ + (r > 0 ? (uint64_t)elapsed() * (uint64_t)r / 1000 : 0);
    uint64_t n = pcm_ ? pcm_->frames() : 0;
    if (bufLooping_) return n ? f % n : 0;
    return std::min(f, n);
}

void SoundPlayer::play() {
    if (auto* r = game().soundOps) return (this->*r->play)();
    checkFreed();
    // ric's CSound4::play 0x100d0860 is only `jmp [vt + 0xc4]`: the kept position stays
    if (!game().soundPlayKeepsPosition) keptPos_ = 0;
    playFromKept();
}

void SoundPlayer::makeRandomized(std::vector<std::unique_ptr<SoundPlayer>> children) {
    randomized_ = true;
    randomChildren_ = std::move(children);
    randomCurrent_ = nullptr;
}

SoundPlayer* SoundPlayer::pickRandom() {
    if (randomChildren_.empty()) return nullptr;
    int r = objects::crtRand();
    randomCurrent_ = randomChildren_[(size_t)(r % (int)randomChildren_.size())].get();
    return randomCurrent_;
}

void SoundPlayer::playLooped(bool loop) {
    checkFreed();
    // CRandomizedSound::Play(bool) 0x100ec500: a child's vtable 0xc0
    if (randomized_) {
        if (SoundPlayer* c = pickRandom()) c->playLooped(loop);
        return;
    }
    if (!buffer_) load();
    if (!buffer_) return;
    // SetCurrentPosition(0), Play(0, 0, loop == 1)
    stopVoice();
    start_ = clock_.now();
    startFrame_ = 0;
    bufPlaying_ = true;
    bufLooping_ = loop;
    traceEnded_ = false;
    if (mixer_) {
        voice_ = mixer_->play(pcm_, bufVol_, bufPan_, loop, 0);
        if (voice_ && bufFreq_ > 0) mixer_->setRate(voice_, bufFreq_);
    }
    notifyStop_ = true;
    if (notify) notify(1);
}

void SoundPlayer::playFromKept() {
    checkFreed();
    // CRandomizedSound::Play 0x100ec4b0: a child's vtable 0xc4
    if (randomized_) {
        if (SoundPlayer* c = pickRandom()) c->playFromKept();
        return;
    }
    if (!buffer_) load();
    if (!buffer_) return;
    // SetCurrentPosition(+0x94) (Play N 0x100ee400: buffer vt 0x34), CSoundManager::play
    // 0x1000568c, Play(0, 0, 0): the cursor goes on from the frame of the kept byte position
    stopVoice();
    active = true;
    start_ = clock_.now();
    startFrame_ = keptPos_ / blockAlign();
    bufPlaying_ = true;
    bufLooping_ = false;
    traceEnded_ = false;
    if (mixer_) {
        voice_ = mixer_->playFrame(pcm_, bufVol_, bufPan_, false, startFrame_);
        if (voice_ && bufFreq_ > 0) mixer_->setRate(voice_, bufFreq_);
    }
    keptPos_ = 0;
    notifyStop_ = true;
    int was = state_;
    state_ = 1;
    if (notify) notify(was == 2 ? 4 : 1);
}

void SoundPlayer::stop(bool n) {
    checkFreed();
    notifyStop_ = n;
    halt();
}

void SoundPlayer::halt() {
    checkFreed();
    // CRandomizedSound::Stop 0x100ec550: the child last picked
    if (randomized_) {
        if (randomCurrent_) randomCurrent_->halt();
        return;
    }
    stopVoice();
    state_ = 0;
}

void SoundPlayer::flush() { releaseBuffer(); }

void SoundPlayer::pause() {
    checkFreed();
    game().soundPause(*this);
}

void SoundPlayer::keepPosition(bool fromBuffer) {
    // GetCurrentPosition (buffer vt 0x10, N 0x100edb70) into +0x94: the play cursor in bytes
    if (!fromBuffer) keptPos_ = 0;
    else keptPos_ = buffer_ && bufPlaying_ ? (uint32_t)(cursorFrames() * blockAlign()) : 0;
}

void SoundPlayer::resume() {
    if (auto* r = game().soundOps) return (this->*r->resume)();
    checkFreed();
    if (state_ == 2) playFromKept();
}

bool SoundPlayer::playing(const std::string* node) const {
    checkFreed();
    // riu's CRandomizedSound has its own IsPlaying (vt 0xb8, 0x10088f80): the child last picked, none false
    if (randomized_ && game().randomSoundIsPlaying) return randomCurrent_ ? randomCurrent_->playing(node) : false;
    if (!buffer_ || !bufPlaying_ || !pcm_) return false;
    bool byFile;
    // an end already taken leaves the next play's end at the front, which says nothing about this one
    if (traceEnded_) return false;
    // a looping buffer plays until it is stopped
    if (bufLooping_) return true;
    if (auto* q = soundEndsFor(traceName, pcm_.get(), byFile)) {
        const TraceEnd& e = q->front();
        if (gTracePass != e.pass || gTraceSoundPhase) return gTracePass < e.pass;
        if (!node) return true;
        if (std::find(e.finished.begin(), e.finished.end(), *node) != e.finished.end()) return false;
        return !gTraceHasDraws || objects::crtDraws() < e.draws;
    }
    // CSound4::IsPlaying (N 0x100eda90, W 0x100edb10) is GetStatus & DSBSTATUS_PLAYING: the buffer plays until its
    // cursor, the start frame + elapsed * rate / 1000 frames, is at the last frame (after a resume the start
    // frame is that of +0x94, the whole frame the pause's cursor was on). the length in whole ms
    // (durationMs) is cut down, and ended a pass early when a pass fell on that ms (KRET_IN02.WAV:
    // 231921 frames at 22050 Hz are 10517.96 ms, still playing at 10517)
    int r = bufferFrequency();
    if (r <= 0) return false;
    return startFrame_ * 1000 + (uint64_t)elapsed() * (uint64_t)r < (uint64_t)pcm_->frames() * 1000;
}

bool SoundPlayer::isPlaying() const { return playing(nullptr); }

bool SoundPlayer::isPlayingBeforeDraw(const std::string& node) const { return playing(&node); }

void SoundPlayer::setVolume(int cb) {
    checkFreed();
    // CRandomizedSound 0x100ec5a0: every child
    if (randomized_) {
        for (auto& c : randomChildren_) c->setVolume(cb);
        return;
    }
    if (buffer_ && audio::dsVolumeOk(cb)) {
        bufVol_ = cb;
        if (mixer_ && voice_) mixer_->setVolume(voice_, cb);
    }
    volumeCb_ = cb;
}

void SoundPlayer::setPan(int cb) {
    checkFreed();
    // CRandomizedSound 0x100ec5f0: every child
    if (randomized_) {
        for (auto& c : randomChildren_) c->setPan(cb);
        return;
    }
    if (buffer_ && audio::dsPanOk(cb)) {
        bufPan_ = cb;
        if (mixer_ && voice_) mixer_->setPan(voice_, cb);
    }
    panCb_ = cb;
}

void SoundPlayer::setFrequency(int hz) {
    checkFreed();
    // CRandomizedSound 0x100ec640: every child
    if (randomized_) {
        for (auto& c : randomChildren_) c->setFrequency(hz);
        return;
    }
    if (buffer_ && audio::dsFrequencyOk(hz)) {
        // the length on the game clock follows the new rate from here on
        int was = bufferFrequency();
        if (bufPlaying_ && pcm_ && was > 0) {
            startFrame_ = startFrame_ + (uint64_t)elapsed() * (uint32_t)was / 1000;
            start_ = clock_.now();
            bufFreq_ = hz;
        } else {
            bufFreq_ = hz;
        }
        if (mixer_ && voice_) mixer_->setRate(voice_, bufferFrequency());
    }
    freq_ = hz;
}

// the state stays "playing" after a natural end, like +0x1c in the dll; only the buffer stopped
void SoundPlayer::onFinished() {
    // OnWAVFinished runs for every finish, the ONFINISHED line only with the signal armed
    bool byFile;
    if (auto* q = soundEndsFor(traceName, pcm_.get(), byFile))
        if (byFile || notifyStop_) {
            if (byFile) {
                gEndingPlayer = this;
                gEnding = q->front();
            }
            q->pop_front();
            traceEnded_ = true;
        }
    if (notifyStop_ && notify) notify(3);
    gEndingPlayer = nullptr;
    notifyStop_ = true;
    if (flushAfterPlayed_ && buffer_) releaseBuffer();
}

bool SoundPlayer::traceEndSilent(const std::string& node) const {
    return gEndingPlayer == this && std::find(gEnding.finished.begin(), gEnding.finished.end(), node) == gEnding.finished.end() &&
           std::find(gEnding.followed.begin(), gEnding.followed.end(), node) == gEnding.followed.end();
}

void SoundManager::remove(SoundPlayer* p) {
    auto it = std::find(list_.begin(), list_.end(), p);
    if (it != list_.end()) {
        owned_.erase(owned_.begin() + (it - list_.begin()));
        list_.erase(it);
    }
}

void SoundManager::flush() {
    domodal();
    auto list = std::move(list_);
    auto owned = std::move(owned_);
    list_.clear();
    owned_.clear();
    for (size_t i = 0; i < list.size(); i++)
        if (owned[i] && list[i]) delete list[i];
}

void SoundManager::domodal() {
    gTraceSoundPhase = true;
    auto snap = list_;
    for (SoundPlayer* p : snap) {
        if (std::find(list_.begin(), list_.end(), p) == list_.end()) continue;
        if (!p->active || p->isPaused() || p->isPlaying()) continue;
        p->active = false;
        p->onFinished();
    }
}

void SoundManager::pause() {
    auto snap = list_;
    for (SoundPlayer* p : snap)
        if (std::find(list_.begin(), list_.end(), p) != list_.end() && p->isPlaying()) p->pause();
}

void SoundManager::resume() {
    auto snap = list_;
    for (SoundPlayer* p : snap)
        if (std::find(list_.begin(), list_.end(), p) != list_.end() && p->isPaused()) p->resume();
}

// CSound4::pause 0x100edb70 (RiKN): state 1 only; GetCurrentPosition into +0x94 on +0x88 without
// a check (gone after a FLUSHAFTERPLAYED finish), Stop (vtable 0xc8), state 2.
// built for every game, so a build of one game links it
void soundPauseRikn(SoundPlayer& p) {
    if (p.state() != 1) return;
    if (!p.hasBuffer()) {
        if (objects::strictMode()) objects::strictCrash("CSound4::pause 0x100edb70 (no buffer)");
        p.keepPosition(false);
    } else {
        p.keepPosition(true);
    }
    p.halt();
    p.setState(2);
}

void SoundPlayer::setPosition(uint32_t pos) {
    checkFreed();
    if (!buffer_) return;
    start_ = clock_.now();
    startFrame_ = pos / blockAlign();
    if (bufPlaying_ && mixer_ && pcm_) {
        stopVoice();
        voice_ = mixer_->playFrame(pcm_, bufVol_, bufPan_, bufLooping_, startFrame_);
        if (voice_ && bufFreq_ > 0) mixer_->setRate(voice_, bufFreq_);
    }
}

}
