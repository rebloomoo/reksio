#include "engine/anim.h"

#include "engine/game.h"
#include "engine/timers.h"
#include "objects/behaviour.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace bloomoo::engine {

// the entries' tick: the clock, or what the game's dll reads instead (riwc: GetTickCount's step)
static uint32_t animNow(const Clock& c) {
    if (auto f = game().animTick) return f(c.now());
    return c.now();
}

AnimationManager::~AnimationManager() {
    for (Entry* e : list_) delete e;
}

// CAnimationManager::add 0x10003418
void AnimationManager::add(Playable* p) {
    auto* e = new Entry{p};
    e->due = false;
    e->tick = animNow(clock_);
    list_.push_back(e);
}

// CAnimationManager::remove 0x1000259f
void AnimationManager::remove(Playable* p) {
    for (size_t i = 0; i < list_.size(); i++) {
        if (list_[i]->playable != p) continue;
        Entry* e = list_[i];
        // riu 0x100010c0: unlinked from the singly linked list and deleted at once; a pass under way reads its next
        // pointer from the freed entry and goes on there
        if (game().animLinkedList) e->nextWhenRemoved = i + 1 < list_.size() ? list_[i + 1] : nullptr;
        list_.erase(list_.begin() + (long)i);
        e->listed = false;
        if (passes_ > 0) dead_.emplace_back(e);
        else delete e;
        return;
    }
}

bool AnimationManager::contains(const Playable* p) const {
    for (Entry* e : list_)
        if (e->playable == p) return true;
    return false;
}

// CAnimationManager::domodal 0x100a6540: "now" is read once, a due entry takes a fresh tick.
// two passes over copies of the list: who is due, then the steps of entries still in it.
// a step may start, stop or destroy other animations through script handlers
void AnimationManager::domodal() {
    if (game().animLinkedList) return domodalLinked();
    passes_++;
    auto snap = list_;
    uint32_t now = animNow(clock_);
    for (Entry* e : snap) {
        if (!e->playable->isPlaying()) continue;
        int fps = e->playable->playableFps();
        if (fps == 0) {
            // 1000 / 0: the dll dies here
            if (objects::guardsOn()) continue;
            objects::strictCrash("CAnimationManager::domodal 0x100a6540 (fps 0)");
        }
        // 1000 / (longlong)fps compared unsigned: a negative fps is never due
        if ((uint32_t)(int64_t)(1000 / (int64_t)fps) <= now - e->tick) {
            e->tick = animNow(clock_);
            e->due = true;
        }
    }
    snap = list_;
    for (Entry* e : snap) {
        if (!e->listed) continue;
        if (e->due) e->playable->step();
        // written even when the step removed the entry (freed memory in the dll)
        e->due = false;
    }
    if (--passes_ == 0) dead_.clear();
}

// the entry after e in the list as the dll walks it: its successor while it is listed (i is where e was seen, the
// list searched only when a step moved it), else what its next pointer held when it was unlinked
AnimationManager::Entry* AnimationManager::nextOf(Entry* e, size_t& i) const {
    if (!e->listed) {
        Entry* n = e->nextWhenRemoved;
        if (n) i = (size_t)(std::find(list_.begin(), list_.end(), n) - list_.begin());
        return n;
    }
    if (i >= list_.size() || list_[i] != e) i = (size_t)(std::find(list_.begin(), list_.end(), e) - list_.begin());
    if (++i >= list_.size()) return nullptr;
    return list_[i];
}

// riu's CAnimationManager (PIKLIB71): the entries (0x14 bytes: the playable, the due byte +8, the tick +0xc, the next
// +0x10) form a singly linked list from +0xc to +0x10, add 0x10001060 appends at the tail. domodal 0x10001140 reads
// GetTickCount once, then walks the list itself twice, no copy: who is playing (vt 0x4c) and due by its fps (vt 0x64,
// 1000 / fps as rikn's) takes a fresh tick and the due byte; then every entry with the due byte steps (vt 0x60) and the
// byte is cleared. an entry added by a step is reached in the same walk (its byte 0); an entry a step removed is left
// through its stale next pointer
void AnimationManager::domodalLinked() {
    passes_++;
    uint32_t now = animNow(clock_);
    size_t i = 0;
    for (Entry* e = list_.empty() ? nullptr : list_.front(); e; e = nextOf(e, i)) {
        if (!e->playable->isPlaying()) continue;
        int fps = e->playable->playableFps();
        if (fps == 0) {
            if (objects::guardsOn()) continue;
            objects::strictCrash("CAnimationManager::domodal 0x10001140 (fps 0)");
        }
        if ((uint32_t)(int64_t)(1000 / (int64_t)fps) <= now - e->tick) {
            e->tick = animNow(clock_);
            e->due = true;
        }
    }
    i = 0;
    for (Entry* e = list_.empty() ? nullptr : list_.front(); e; e = nextOf(e, i)) {
        if (e->due) e->playable->step();
        // written even when the step removed the entry (freed memory in the dll)
        e->due = false;
    }
    if (--passes_ == 0) dead_.clear();
}

// CAnimationManager::pause 0x10003ac6: the size is read again on every round
void AnimationManager::pause() {
    for (size_t i = 0; i < list_.size(); i++)
        if (list_[i]->playable->isPlaying()) list_[i]->playable->pausePlayable();
}

// CAnimationManager::resume 0x1000265d
void AnimationManager::resume(const std::vector<Playable*>* group) {
    for (size_t i = 0; i < list_.size(); i++) {
        Playable* p = list_[i]->playable;
        if (group && std::find(group->begin(), group->end(), p) == group->end()) continue;
        if (p->isPausedPlayable()) p->resumePlayable();
    }
}

// CAnimationManager::add 0x100010e0 and domodal 0x10001170 (riwc and ric, the same code) read Win32 GetTickCount (N
// CHiResTimer::GetTickCount). GetTickCount moves on with the system timer interrupt, 64 a second on
// the NT kernels riwc and ric run on (15.625 ms; timeBeginPeriod does not change it), so it holds
// floor(n * 15.625) after n interrupts. the port's clock is the ms since start: n = ms * 64 / 1000.
// BLOOMOO_TICKSTEP_MS=<ms> (tests only) sets another step: the riwc wine-trace compares
// set 1, since wine's GetTickCount moves on every ms. the shipped game never sets it
double tickStepMsRiwc(const char* env) {
    if (!env || !*env) return 0;
    char* end = nullptr;
    const double v = std::strtod(env, &end);
    if (end == env || *end || !(v > 0) || !std::isfinite(v)) return 0;
    return v;
}

uint32_t animTickRiwcStep(uint32_t ms, double stepMs) {
    if (stepMs <= 0) {
        const uint64_t n = (uint64_t)ms * 64 / 1000;
        return (uint32_t)(n * 1000 / 64);
    }
    return (uint32_t)(std::floor((double)ms / stepMs) * stepMs);
}

uint32_t animTickRiwc(uint32_t ms) {
    static const double step = tickStepMsRiwc(std::getenv("BLOOMOO_TICKSTEP_MS"));
    return animTickRiwcStep(ms, step);
}

}
