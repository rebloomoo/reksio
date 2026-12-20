// platform/lockcheck.h: a mutex taken again by the thread holding it says so (the web's main thread ran a request
// nested inside a malloc wait under Vfs::Cache's lock, and spun for good); another thread waits as with any mutex
#include "doctest.h"

#include "platform/lockcheck.h"

#include <atomic>
#include <chrono>
#include <mutex>
#include <stdexcept>
#include <thread>

using namespace bloomoo::platform;

namespace {
struct Reentered : std::runtime_error {
    Reentered() : std::runtime_error("reentered") {}
};
struct Handler {
    Handler() { ReentryCheckedMutex::onReentry = [] { throw Reentered(); }; }
    ~Handler() { ReentryCheckedMutex::onReentry = nullptr; }
};
}

TEST_CASE("lockcheck: the holder taking its mutex again is caught, before it waits") {
    Handler h;
    ReentryCheckedMutex m;
    std::lock_guard<ReentryCheckedMutex> l(m);
    CHECK_THROWS_AS(m.lock(), Reentered);
    // a try is no wait: it fails as on a held mutex
    CHECK_FALSE(m.try_lock());
}

TEST_CASE("lockcheck: taken again after its unlock, and by another thread while held, as any mutex") {
    Handler h;
    ReentryCheckedMutex m;
    m.lock();
    m.unlock();
    CHECK_NOTHROW(m.lock());
    std::atomic<bool> got{false};
    std::thread t([&] {
        std::lock_guard<ReentryCheckedMutex> l(m);
        got = true;
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    CHECK_FALSE(got.load());
    m.unlock();
    t.join();
    CHECK(got.load());
}

TEST_CASE("lockcheck: the condition variable that goes with it waits and wakes") {
    ReentryCheckedMutex m;
    std::condition_variable_any cv;
    bool ready = false;
    std::thread t([&] {
        std::lock_guard<ReentryCheckedMutex> l(m);
        ready = true;
        cv.notify_all();
    });
    std::unique_lock<ReentryCheckedMutex> l(m);
    CHECK(cv.wait_for(l, std::chrono::seconds(5), [&] { return ready; }));
    l.unlock();
    t.join();
}
