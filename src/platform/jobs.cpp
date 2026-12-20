#include <algorithm>
#include <chrono>
#include <atomic>
#include "platform/jobs.h"
#include "platform/lockcheck.h"

#if defined(__EMSCRIPTEN__)
#include <emscripten.h>
#include <emscripten/stack.h>
#include <emscripten/threading.h>
#endif
#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
#include <deque>
#else
#include <condition_variable>
#include <cstdlib>
#include <deque>
#include <mutex>
#include <thread>
#endif

namespace bloomoo::platform {

#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
// no threads: jobs wait in a queue and the main loop gives them a slice of every frame
namespace {
std::deque<std::function<void()>>& queue() {
    static std::deque<std::function<void()>> q;
    return q;
}
// the sounds' decodes, first in line as urgent jobs were
std::deque<std::function<void()>>& sounds() {
    static std::deque<std::function<void()>> q;
    return q;
}
bool runFrom(std::deque<std::function<void()>>& q) {
    if (q.empty()) return false;
    auto job = std::move(q.front());
    q.pop_front();
    // the yield's time counts from the frame's start, not the job's: a job begun late in a frame gives it up
    // as soon as it is over, not a slice later
    job();
    return true;
}
}

void runInBackground(std::function<void()> job, bool urgent) {
    if (urgent) queue().push_front(std::move(job));
    else queue().push_back(std::move(job));
}
void runSoundInBackground(std::function<void()> job) { sounds().push_back(std::move(job)); }
bool backgroundJobs() { return true; }

bool jobsIdle() { return queue().empty() && sounds().empty(); }
void startJobs() {}
void stopJobs() {
    queue().clear();
    sounds().clear();
}

bool runOneJob() { return runFrom(sounds()) || runFrom(queue()); }

void pumpJobs(double budgetMs) {
    double end = emscripten_get_now() + budgetMs;
    while (emscripten_get_now() < end && runOneJob()) {
    }
}
void pumpSoundJobs(double budgetMs) {
    double end = emscripten_get_now() + budgetMs;
    while (emscripten_get_now() < end && runFrom(sounds())) {
    }
}
#else
namespace {
class Queue {
public:
    // both workers from the start: idle() counts them both asleep in their wait, and on the web they are two of the
    // page's prewarmed workers (PTHREAD_POOL_SIZE, CMakeLists.txt), taken with no wait for a worker to load. (the
    // page's memory snapshot, gone since 2026-11-17, also needed a thread set that never changes; nothing does now)
    Queue() {
        for (int i = 0; i < 2; i++) std::thread([this] { run(); }).detach();
    }
    void push(std::function<void()> job, bool urgent) {
        std::lock_guard<CheckedMutex> l(m_);
        if (urgent) jobs_.push_front(std::move(job));
        else jobs_.push_back(std::move(job));
        cv_.notify_one();
    }
    // the workers out of their waits and gone: a browser may leave a terminated thread in its wait, where it
    // would take the wakeups of whatever runs on the same memory next. a job that doesn't end is left behind
    void stop() {
        {
            std::lock_guard<CheckedMutex> l(m_);
            stop_ = true;
            jobs_.clear();
            cv_.notify_all();
        }
        for (int i = 0; i < 2000 && alive_.load() > 0; i++) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    // nothing queued and both workers asleep in their wait
    bool idle() {
        std::lock_guard<CheckedMutex> l(m_);
        return jobs_.empty() && waiting_ == 2;
    }

private:
    void run() {
        for (;;) {
            std::function<void()> job;
            {
                std::unique_lock<CheckedMutex> l(m_);
                waiting_++;
                cv_.wait(l, [this] { return stop_ || !jobs_.empty(); });
                waiting_--;
                if (stop_) {
                    alive_--;
                    return;
                }
                job = std::move(jobs_.front());
                jobs_.pop_front();
            }
            // BLOOMOO_SLOWJOBS=MS (checks): every background job waits that long first, a slow machine's
            // decodes (the tas tools' passes must come out the same)
            static const int slowMs = std::getenv("BLOOMOO_SLOWJOBS") ? std::atoi(std::getenv("BLOOMOO_SLOWJOBS")) : 0;
            if (slowMs > 0) std::this_thread::sleep_for(std::chrono::milliseconds(slowMs));
            job();
        }
    }
    CheckedMutex m_;
    CheckedCondition cv_;
    std::deque<std::function<void()>> jobs_;
    int waiting_ = 0;
    bool stop_ = false;
    std::atomic<int> alive_{2};
};

Queue& queue() {
    static Queue* q = new Queue;  // never destroyed: detached workers may still hold it at exit
    return *q;
}
}

#ifdef __EMSCRIPTEN__
// a test on a phone (?inlinejobs): the threaded build with its jobs on the main loop, as without threads
static bool inlineJobs() {
    static const bool on = std::getenv("BLOOMOO_INLINEJOBS") != nullptr;
    return on;
}
static std::deque<std::function<void()>>& inlineQueue() {
    static std::deque<std::function<void()>> q;
    return q;
}
#else
static bool inlineJobs() { return false; }
#endif

void runInBackground(std::function<void()> job, bool urgent) {
#ifdef __EMSCRIPTEN__
    if (inlineJobs()) {
        if (urgent) inlineQueue().push_front(std::move(job));
        else inlineQueue().push_back(std::move(job));
        return;
    }
#endif
    queue().push(std::move(job), urgent);
}
void runSoundInBackground(std::function<void()> job) { runInBackground(std::move(job), true); }
// the workers decode on through a load by themselves
void pumpSoundJobs(double) {}
bool backgroundJobs() { return true; }
bool jobsIdle() {
#ifdef __EMSCRIPTEN__
    if (inlineJobs()) return inlineQueue().empty();
#endif
    return queue().idle();
}
void startJobs() {
    if (!inlineJobs()) queue();
}
void stopJobs() {
#ifdef __EMSCRIPTEN__
    if (inlineJobs()) {
        inlineQueue().clear();
        return;
    }
#endif
    queue().stop();
}
bool runOneJob() {
#ifdef __EMSCRIPTEN__
    if (inlineJobs() && !inlineQueue().empty()) {
        auto job = std::move(inlineQueue().front());
        inlineQueue().pop_front();
        job();
        return true;
    }
#endif
    return false;
}
void pumpJobs(double budgetMs) {
#ifdef __EMSCRIPTEN__
    if (!inlineJobs()) return;
    double end = emscripten_get_now() + budgetMs;
    while (emscripten_get_now() < end && runOneJob()) {
    }
#else
    (void)budgetMs;
#endif
}
#endif

#ifdef __EMSCRIPTEN__
namespace {
std::function<void()>& yieldHandler() {
    static std::function<void()> h;
    return h;
}
double gLastYield = 0;
bool gInYield = false;
double gYieldMs = 8.0;
}

void setFrameMs(double ms) { gYieldMs = std::min(8.0, ms / 2); }

void setYieldHandler(std::function<void()> h) { yieldHandler() = std::move(h); }
void markFrameYielded() { gLastYield = emscripten_get_now(); }

void maybeYield() {
    if (gInYield || !yieldHandler() || !emscripten_is_main_runtime_thread()) return;
    // a yield saves the whole stack into asyncify's own buffer (4 mb): never one from deep down
    if (emscripten_stack_get_base() - emscripten_stack_get_current() > (1u << 20)) return;
    if (emscripten_get_now() - gLastYield < gYieldMs) return;
    gInYield = true;
    yieldHandler()();
    gInYield = false;
    gLastYield = emscripten_get_now();
}

#else
void maybeYield() {}
void setYieldHandler(std::function<void()>) {}
void setFrameMs(double) {}
void markFrameYielded() {}
#endif

}
