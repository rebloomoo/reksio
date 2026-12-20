#pragma once
// CAnimationManager: steps every playing animation at its own fps
#include "engine/state/io.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace bloomoo::engine {

class Clock;

class Playable {
public:
    virtual ~Playable() = default;
    virtual bool isPlaying() const = 0;  // CPlayable vtable 0x64
    virtual int playableFps() const = 0; // vtable 0x7c
    virtual void step() = 0;             // next() / previous() by direction, vtable 0x78
    // vtable 0x4c / 0x50 / 0x68, used by the manager's pause and resume
    virtual void pausePlayable() {}
    virtual void resumePlayable() {}
    virtual bool isPausedPlayable() const { return false; }
};

class AnimationManager {
public:
    // one 0x10 byte entry per add: the playable, due flag (+0x8), last step tick (+0xc)
    struct Entry {
        Playable* playable;
        bool due = false;
        uint32_t tick = 0;
        // still in the list: the pass's "is it still there" without a search of the whole list
        // (scenes with hundreds of animations made that the frame's biggest cost)
        bool listed = true;
        // riu: the next entry when this one was unlinked (its +0x10 as remove 0x100010c0 left it in freed memory)
        Entry* nextWhenRemoved = nullptr;
    };

    explicit AnimationManager(Clock& c) : clock_(c) {}
    ~AnimationManager();
    // CAnimationManager::add 0x10003418: a new entry appended, the tick starts at "now"
    void add(Playable* p);
    // CAnimationManager::remove 0x1000259f: the first entry of p goes
    void remove(Playable* p);
    // any entry of p (helper, no dll counterpart)
    bool contains(const Playable* p) const;
    // CAnimationManager::domodal 0x10001f46
    void domodal();
    // CAnimationManager::pause 0x10003ac6: every playing entry paused
    void pause();
    // CAnimationManager::resume 0x1000265d: paused entries resumed, only those of the group
    // when one is given (contains 0x10002f5e)
    void resume(const std::vector<Playable*>* group = nullptr);
    const std::vector<Entry*>& entries() const { return list_; }
    // the playable of every entry, in list order (a playable added twice is here twice)
    std::vector<Playable*> list() const {
        std::vector<Playable*> v;
        v.reserve(list_.size());
        for (Entry* e : list_) v.push_back(e->playable);
        return v;
    }

private:
    template <class T>
    friend struct state::StateIo;
    // riu's domodal 0x10001140 over the live list (anim.cpp)
    void domodalLinked();
    Entry* nextOf(Entry* e, size_t& i) const;
    Clock& clock_;
    std::vector<Entry*> list_;
    // entries removed during a domodal pass stay allocated until it ends, so a stale pointer in
    // the pass's snapshot is never matched by a new entry at the same address
    std::vector<std::unique_ptr<Entry>> dead_;
    int passes_ = 0;
};

// riwc's and ric's tick (GetTickCount, 15.625 ms steps; anim.cpp). tickStepMsRiwc: BLOOMOO_TICKSTEP_MS's
// value (tests only), animTickRiwcStep: the tick for the port's ms at a step
uint32_t animTickRiwc(uint32_t ms);
double tickStepMsRiwc(const char* env);
uint32_t animTickRiwcStep(uint32_t ms, double stepMs);

}
