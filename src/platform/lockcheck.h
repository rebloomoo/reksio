// a mutex that says so when the thread holding it asks for it again. on the web's main thread that happens when a
// call is run nested inside one of its own waits (emscripten runs its system queue there, a malloc lock's wait too):
// std::mutex is not recursive, the page then spins for good (ric's warm start did, under Vfs::Cache's lock).
// checked in builds without NDEBUG and with BLOOMOO_LOCKCHECK (cmake -DBLOOMOO_LOCKCHECK=ON); else the plain mutex
#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <thread>

namespace bloomoo::platform {

class ReentryCheckedMutex {
public:
    // what a second lock by the holder does: by default it says so on stderr and aborts. a test sets its own (one
    // that throws, so the lock is never waited for)
    static inline void (*onReentry)() = nullptr;

    void lock() {
        if (owner_.load(std::memory_order_relaxed) == std::this_thread::get_id()) reentered();
        m_.lock();
        owner_.store(std::this_thread::get_id(), std::memory_order_relaxed);
    }
    bool try_lock() {
        if (!m_.try_lock()) return false;
        owner_.store(std::this_thread::get_id(), std::memory_order_relaxed);
        return true;
    }
    void unlock() {
        owner_.store(std::thread::id(), std::memory_order_relaxed);
        m_.unlock();
    }

private:
    static void reentered() {
        if (onReentry) return onReentry();
        std::fprintf(stderr, "lockcheck: a mutex taken again by the thread holding it (a call nested in a wait of "
                             "that thread's, emscripten's system queue on the main thread?)\n");
        std::abort();
    }
    std::mutex m_;
    std::atomic<std::thread::id> owner_{};
};

#if !defined(NDEBUG) || defined(BLOOMOO_LOCKCHECK)
using CheckedMutex = ReentryCheckedMutex;
using CheckedCondition = std::condition_variable_any;
#else
using CheckedMutex = std::mutex;
using CheckedCondition = std::condition_variable;
#endif

}
