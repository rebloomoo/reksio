// the rest's fixes, part 3: classes no script reaches (CFile_Stream, CStringArray)
#include <doctest.h>

#include "engine/filestream.h"
#include "engine/stringarray.h"
#include "objects/behaviour.h"

#include <csignal>
#include <cstdio>
#include <functional>
#include <string>

#ifndef _WIN32
#include <sys/wait.h>
#include <unistd.h>
#endif

using namespace bloomoo;

namespace {
#ifndef _WIN32
bool abortsStrict(const std::function<void()>& fn) {
    std::fflush(stdout);
    std::fflush(stderr);
    pid_t pid = fork();
    if (pid == 0) {
        std::signal(SIGABRT, SIG_DFL);
        std::freopen("/dev/null", "w", stderr);
        objects::strictMode() = true;
        fn();
        _exit(0);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return WIFSIGNALED(st) && WTERMSIG(st) == SIGABRT;
}
#endif
}

TEST_CASE("CFile_Stream::Read (0x100d4c80): at the end n becomes (length - pos) - n") {
    const char data[] = "abcdefghij";
    engine::FileStream f(data, 10);
    CHECK(f.Length() == 10);
    CHECK(f.Tell() == 0);
    CHECK(!f.eof());
    CHECK(f.GetHandle() == nullptr);
    CHECK(f.getLine().empty());
    char buf[16] = {};
    // inside: n bytes
    CHECK(f.Read(buf, 4) == 4);
    CHECK(std::string(buf, 4) == "abcd");
    CHECK(f.Tell() == 4);
    // pos 4 + 3 < 10: three
    CHECK(f.Read(buf, 3) == 3);
    // pos 7 + 2 = 9 < 10: two
    CHECK(f.Read(buf, 2) == 2);
    CHECK(f.Tell() == 9);
    // pos 9 + 1 = 10, not below the length: n = (10 - 9) - 1 = 0
    CHECK(f.Read(buf, 1) == 0);
    CHECK(f.Tell() == 9);
    // Seek: 0 sets, 1 adds, 2 the end, others leave it
    CHECK(f.Seek(2, 0) == 2);
    CHECK(f.Seek(3, 1) == 5);
    CHECK(f.Seek(1, 7) == 5);
    // pos 5, n 3: 8 < 10, three
    CHECK(f.Read(buf, 3) == 3);
    // pos 8, n 2: 10: (10 - 8) - 2 = 0
    CHECK(f.Read(buf, 2) == 0);
    // pos 8, n 1: 9 < 10, one
    CHECK(f.Read(buf, 1) == 1);
    CHECK(f.Seek(0, 2) == 10);
    CHECK(f.eof());
    // past the end
    engine::FileStream g(data, 5);
    g.Seek(4, 0);
    // pos 4 + 3 = 7 >= 5: n = (5 - 4) - 3 = -2 (guarded: nothing copied)
    CHECK(g.Read(buf, 3) == -2);
    CHECK(g.Tell() == 4);
#ifndef _WIN32
    CHECK(abortsStrict([&] {
        engine::FileStream h(data, 5);
        h.Seek(4, 0);
        h.Read(buf, 3);
    }));
#endif
}

TEST_CASE("CStringArray::remove (0x1002bd00): every equal element goes, the walk is on a clone") {
    engine::StringArray a(false);
    a.add("x");
    a.add("x");
    a.add("y");
    a.add("x");
    a.add("X");
    REQUIRE(a.getSize() == 5);
    // case sensitive: "X" stays; the two adjacent "x" both go (no skip)
    a.remove("x");
    REQUIRE(a.getSize() == 2);
    CHECK(a.at(0) == "y");
    CHECK(a.at(1) == "X");
    CHECK(a.leakedClones() == 1);
    // contains is case blind, so the no-duplicates add drops "x" after "X"
    engine::StringArray b(true);
    b.add("X");
    b.add("x");
    CHECK(b.getSize() == 1);
    CHECK(b.contains("x"));
    b.removeAll();
    CHECK(b.getSize() == 0);
}
