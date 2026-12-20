// port-ric-2: ric's CWindow::postMessage 0x100e2090 / processMessages 0x100e20b0 (RiC-Patched/PIKLIB8.dll): the
// window's fifo of CMessages, each handed to its receiver's processMessage, the answer kept, the sender told when the
// message asks for it, then deleted
#include <doctest.h>

#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <functional>
#include <string>
#include <vector>

#include "objects/message_ric_riu.h"

using namespace bloomoo;

namespace {
bool strictStops(const std::function<void()>& fn) {
    std::fflush(nullptr);
    pid_t pid = fork();
    if (pid == 0) {
        std::freopen("/dev/null", "w", stderr);
        std::freopen("/dev/null", "w", stdout);
        objects::strictMode() = true;
        fn();
        _exit(0);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return WIFSIGNALED(st);
}

struct Target : objects::MessageTargetRic {
    std::vector<std::string>* log;
    std::string name;
    int answer;
    Target(std::vector<std::string>* l, std::string n, int a) : log(l), name(std::move(n)), answer(a) {}
    int processMessage(objects::MessageRic* m) override {
        log->push_back(name + " process " + std::to_string(m->getCode()));
        return answer;
    }
    void notifyMessageReceive(objects::MessageRic* m) override {
        log->push_back(name + " notified " + std::to_string(m->getCode()) + " result " + std::to_string(m->getResult()));
    }
};
}

TEST_CASE("ric CWindow::processMessages 0x100e20b0: fifo order, the receiver's answer, the sender told on notify") {
    std::vector<std::string> log;
    Target a(&log, "a", 7), b(&log, "b", 9);
    objects::MessageQueueRic q;
    q.postMessage(new objects::MessageRic(&a, &b, 1, 0, 0, true));
    q.postMessage(new objects::MessageRic(&b, &a, 2, 0, 0, false));
    CHECK(q.size() == 2);
    q.processMessages();
    CHECK(q.size() == 0);
    REQUIRE(log.size() == 3);
    CHECK(log[0] == "b process 1");
    CHECK(log[1] == "a notified 1 result 9");
    CHECK(log[2] == "a process 2");
}

TEST_CASE("ric CXObject's own message slots: processMessage 0 (0x100c10c0), notifyMessageReceive nothing (0x100c10b0)") {
    objects::MessageTargetRic plain;
    objects::MessageQueueRic q;
    auto* m = new objects::MessageRic(&plain, &plain, 3, 0, 0, true);
    m->setResult(5);
    q.postMessage(m);
    q.processMessages();
    CHECK(q.size() == 0);
}

TEST_CASE("ric CWindow::processMessages: a null receiver or sender is a call through null (strict stops)") {
    std::vector<std::string> log;
    Target a(&log, "a", 1);
    CHECK(strictStops([&] {
        objects::MessageQueueRic q;
        q.postMessage(new objects::MessageRic(&a, nullptr, 1, 0, 0, false));
        q.processMessages();
    }));
    CHECK(strictStops([&] {
        objects::MessageQueueRic q;
        q.postMessage(new objects::MessageRic(nullptr, &a, 1, 0, 0, true));
        q.processMessages();
    }));
    // the guard skips the calls and still deletes the message
    bool was = objects::strictMode();
    objects::strictMode() = false;
    objects::MessageQueueRic q;
    q.postMessage(new objects::MessageRic(nullptr, nullptr, 1, 0, 0, true));
    q.processMessages();
    CHECK(q.size() == 0);
    objects::strictMode() = was;
}
