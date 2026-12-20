#include "engine/timers.h"

#include "engine/anim.h"
#include "engine/game.h"
#include "objects/behaviour.h"

#include <algorithm>

namespace bloomoo::engine {

bool TimerList::enabled = true;

// every CXTimer clock read is Win32 GetTickCount in all six dlls: rikn add 0x101002a0 / 0x10100350 / 0x10100400, reset
// 0x10100550, domodal 0x101005b0 (CALL [0x10540ad4]), pause 0x101006e0, resume 0x10100730; rikwa 0x10100b20 / 0x10100bd0
// / 0x10100c80, 0x10100dd0, 0x10100e30, 0x10100f60, 0x10100fb0; riwc 0x100e4d30 / 0x100e4da0 / 0x100e4e00, reset
// 0x100e4ec0, domodal 0x100e4ee0, pause 0x100e4ff0, resume 0x100e5030; ric 0x100dc530 / 0x100dc5c0 / 0x100dc650, reset
// 0x100dc770, domodal 0x100dc7b0, pause 0x100dc890, resume 0x100dc8d0; riu 0x1009ccb0 / 0x1009cd20 / 0x1009cd80, reset
// 0x1009ce50, domodal 0x1009ce70; risp 0x1005b760 / 0x1005b800 / 0x1005b890, reset 0x1005b990, domodal 0x1005b9b0.
// GetTickCount moves on in the system timer's 15.625 ms steps (anim.cpp's animTickRiwc, the same tick the animation
// manager reads; BLOOMOO_TICKSTEP_MS for the wine compares), so an elapse of 100 fires after 109.375 ms
uint32_t TimerList::now() const { return animTickRiwc(clock_.now()); }

// CXTimer::add 0x10100400 (thunk 0x10006037, the CTimerNotificator form): fire stands for the
// notificator. +0x18 0, +0x1c GetTickCount, the other forms' fields 0, appended (vt 0x2c)
void TimerList::add(const void* id, uint32_t elapse, std::function<void()> fire) {
    auto e = std::make_shared<TimerEntry>();
    e->id = id;
    e->elapse = elapse;
    e->start = now();
    e->fire = std::move(fire);
    list_.push_back(std::move(e));
}

// CXTimer::add 0x101002a0 (the CUnit6 form): +0x30 the check as given (the CTimerObject ctor's 1
// overwritten), +0x24 the unit, +0x28 and +0x2c 0. its only caller is CWindow::SetTimer 0x10101e00
void TimerList::addUnit(const void* id, uint32_t elapse, std::shared_ptr<TimerUnit> unit, bool check) {
    auto e = std::make_shared<TimerEntry>();
    e->id = id;
    e->elapse = elapse;
    e->check = check;
    e->start = now();
    e->unit = std::move(unit);
    list_.push_back(std::move(e));
}

// CXTimer::add 0x10100350 (the CWindow form): +0x28 the window, +0x24 and +0x2c 0, the check 1
void TimerList::addWindow(const void* id, uint32_t elapse, std::function<int(const void*)> window) {
    auto e = std::make_shared<TimerEntry>();
    e->id = id;
    e->elapse = elapse;
    e->start = now();
    e->window = std::move(window);
    list_.push_back(std::move(e));
}

void TimerList::orphan(const void* id) {
    for (auto& e : list_)
        if (e->id == id && !e->removed) e->dangling = true;
}

// CXTimer::remove 0x10001b54: the first entry with the id is flagged, even one flagged
// already; domodal drops it from the list
void TimerList::remove(const void* id) {
    for (auto it = list_.begin(); it != list_.end(); ++it)
        if ((*it)->id == id) {
            // ric 0x100dc720: the first entry with the id is taken out of the list (vt 0x40) and deleted (its vt 0,
            // the deleting dtor) at once. a pass of domodal under way still holds it in its copy: freed
            if (game().timerRemoveErases) {
                (*it)->freed = true;
                list_.erase(it);
                return;
            }
            (*it)->removed = true;
            return;
        }
}

// CXTimer::find 0x10004354: the first entry with the id, flagged or not
TimerEntry* TimerList::find(const void* id) {
    for (auto& e : list_)
        if (e->id == id) return e.get();
    return nullptr;
}

// CXTimer::reset 0x10006325: the first entry with the id
void TimerList::reset(const void* id) {
    if (TimerEntry* e = find(id)) {
        e->start = now();
        // riwc's reset 0x100e4ec0 sets only +0x20, the start
        if (!game().timerRebase) e->count = 0;
    }
}

// CXTimer::pause riwc 0x100e4ff0 / ric 0x100dc890 (the same code): every entry, +0x24 = GetTickCount() - +0x20, how
// far into its period it was (the CTimerObject's +0x20 the start, +0x24 the paused time)
void timerPauseRiwc(TimerEntry& e, uint32_t now) { e.paused = now - e.start; }

// CXTimer::resume riwc 0x100e5030 / ric 0x100dc8d0: every entry, +0x20 = GetTickCount() - +0x24, the rest of the
// period kept; the count is not touched
void timerResumeRiwc(TimerEntry& e, uint32_t now) { e.start = now - e.paused; }

// CXTimer::pause, resume: the running game's (timers_<game>.cpp, riwc's and ric's above)
void TimerList::pauseAll() {
    for (auto& e : list_) game().timerPause(*e, now());
}

void TimerList::resumeAll() {
    for (auto& e : list_) game().timerResume(*e, now());
}

// CXTimer::domodal 0x100029a5: over a copy of the list, timers added now wait for the next
// pass. one firing per entry per pass, no catch up
void TimerList::poll() {
    if (!enabled) return;
    if (game().timerLiveWalk) {
        // risp's domodal 0x1005b9b0: the copy (vt 0x10) is made and deleted unused; the walk reads the list itself, its
        // count (vt 0x58) every round and entry i (vt 0x50): an entry removed in a call moves the later ones down a
        // place (the one after it is not looked at in this pass), an entry added in a call is looked at in this pass.
        // GetTickCount per entry; due when start + elapse <= now, the count, the call, the start GetTickCount again
        // (written into the entry even when the call removed and deleted it)
        for (size_t i = 0; i < list_.size(); i++) {
            const uint32_t t = now();
            std::shared_ptr<TimerEntry> e = list_[i];
            if (e->elapse + e->start <= t) {
                e->count++;
                fireEntry(*e);
                e->start = now();
            }
        }
        return;
    }
    auto snap = list_;
    for (auto& e : snap) {
        uint32_t t = now();
        // ric's domodal 0x100dc7b0 has no removed test: an entry remove deleted earlier in this pass is read from
        // freed memory (its due test, its count, its call)
        if (e->freed) {
            if (!objects::guardsOn()) objects::strictCrash("CXTimer::domodal 0x100dc7b0 (an entry CXTimer::remove deleted in this pass)");
            continue;
        }
        if (e->removed) {
            list_.erase(std::find(list_.begin(), list_.end(), e));
            continue;
        }
        // riwc's domodal 0x100e4ee0: due when elapse + start <= now (unsigned, JC), and start is GetTickCount again
        // after the call (0x100e4fb1): each period counts from the end of the last firing
        const bool rebase = game().timerRebase;
        if ((rebase ? e->elapse + e->start : e->elapse * (e->count + 1) + e->start) <= t) {
            e->count++;
            fireEntry(*e);
            if (rebase) e->start = now();
        }
    }
}

// the firing half of CXTimer::domodal
void TimerList::fireEntry(TimerEntry& entry) {
    TimerEntry* e = &entry;
    // N 0x10100636..: a unit with the check off, or with vt 0x4c and vt 0x34 both 1: its
    // vt 0x64(id). else no window: the notificator's vt 0 onTimer(id) when there is one;
    // a window: its vt 0x34 OnTimer(id) (riwc 0x100e4f5f.. the same)
    if (e->unit && (!e->check || (e->unit->vt4c() && e->unit->vt34()))) {
        auto u = e->unit;
        u->onTimer(e->id);
    } else if (!e->window) {
        if (e->dangling) {
            // vt 0 of a freed notificator: the dll's crash
            if (!objects::guardsOn())
                objects::strictCrash("CXTimer::domodal 0x101005b0 (a deleted notificator)");
            return;
        }
        auto f = e->fire;
        if (f) f();
    } else {
        auto w = e->window;
        w(e->id);
    }
}

}
