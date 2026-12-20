#pragma once
// CXTimer: fixed-schedule timer list polled once per main loop pass
#include "engine/state/io.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

namespace bloomoo::engine {

class Clock;

// the CUnit6 an entry of the unit form calls (CTimerObject +0x24): vt 0x4c and vt 0x34 are the
// check's two questions, vt 0x64 onTimer(id)
struct TimerUnit {
    std::function<bool()> vt4c;
    std::function<bool()> vt34;
    std::function<void(const void* id)> onTimer;
};

// CTimerObject (0x34 bytes, made by the three CXTimer::add forms)
struct TimerEntry {
    const void* id = nullptr;  // +0x10
    uint32_t elapse = 0;       // +0x14
    uint32_t count = 0;        // +0x18
    uint32_t start = 0;        // +0x1c
    uint32_t paused = 0;       // +0x20
    std::shared_ptr<TimerUnit> unit;                // +0x24 the CUnit6 form
    std::function<int(const void* id)> window;      // +0x28 the CWindow form: its vt 0x34 OnTimer(id)
    std::function<void()> fire;                     // +0x2c the CTimerNotificator form: vt 0 onTimer
    bool check = true;                              // +0x30
    bool removed = false;                           // +0x31
    // the notificator was deleted while this entry stayed (a CMC_Timer read back by serialize has
    // two entries and its dtor removes the first): the dll calls through freed memory
    bool dangling = false;
    // ric: CXTimer::remove 0x100dc720 deleted it while a domodal pass held it in its copy
    bool freed = false;
};

class TimerList {
public:
    explicit TimerList(Clock& c) : clock_(c) {}
    // CXTimer::add(int, uint, CTimerNotificator*) 0x10100400 (thunk 0x10006037)
    void add(const void* id, uint32_t elapse, std::function<void()> fire);
    // CXTimer::add(int, uint, CUnit6*, bool) 0x101002a0: +0x24 the unit, +0x30 the check
    void addUnit(const void* id, uint32_t elapse, std::shared_ptr<TimerUnit> unit, bool check);
    // CXTimer::add(int, uint, CWindow*) 0x10100350: +0x28 the window
    void addWindow(const void* id, uint32_t elapse, std::function<int(const void*)> window);
    // the object behind id is gone: every entry of it not flagged removed is dangling
    void orphan(const void* id);
    // CXTimer::remove 0x10001b54 / find 0x10004354 / reset 0x10006325: the first entry with the
    // id, also one already flagged as removed
    void remove(const void* id);
    TimerEntry* find(const void* id);
    void reset(const void* id);
    // CXTimer::pause 0x10003aa8 / resume 0x10004359 act on every entry
    void pauseAll();
    void resumeAll();
    // CXTimer::domodal 0x100029a5
    void poll();
    // CXTimer::enabled, set by CXTimer::enable 0x10003bb6
    static bool enabled;

private:
    template <class T>
    friend struct state::StateIo;
    void fireEntry(TimerEntry& e);
    // GetTickCount: the clock in its 15.625 ms steps (timers.cpp)
    uint32_t now() const;
    Clock& clock_;
    std::vector<std::shared_ptr<TimerEntry>> list_;
};

// millisecond tick source (GetTickCount)
class Clock {
public:
    virtual ~Clock() = default;
    virtual uint32_t now() const = 0;
};

// the game clock: another clock plus the time fast forward (F7) has skipped ahead
class AheadClock : public Clock {
public:
    explicit AheadClock(Clock& inner) : inner_(inner) {}
    uint32_t now() const override { return inner_.now() + ahead; }
    uint32_t ahead = 0;

private:
    Clock& inner_;
};

class ManualClock : public Clock {
public:
    uint32_t t = 1000;
    uint32_t now() const override { return t; }
};

// CXTimer::pause / resume of riwc and ric (riwc 0x100e4ff0 / 0x100e5030, ric 0x100dc890 / 0x100dc8d0, the same)
void timerPauseRiwc(TimerEntry& e, uint32_t now);
void timerResumeRiwc(TimerEntry& e, uint32_t now);

}
