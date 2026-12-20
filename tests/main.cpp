#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest.h>

#include "engine/game.h"
#include "platform/tilemenu.h"
#include "saveroot.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <unistd.h>

namespace {
// the game row is process wide: a test that selects another game and does not put the first one
// back changes every test after it in a run of the whole binary. each test starts with the game
// the one before it found, and a test that leaves another one is named on stderr
struct GameLeakListener : doctest::IReporter {
    explicit GameLeakListener(const doctest::ContextOptions&) {}
    std::string before;
    const char* name = "";
    // windows (tests/win/nofork.h): the checks of this case that threw at a fork and the ones that failed otherwise;
    // the cases whose only failures are forks, and the others
    int forkChecks = 0, failedChecks = 0;
    bool otherThrow = false;
    static inline int casesAtFork = 0;
    static inline int failedCases = 0;
    void test_case_start(const doctest::TestCaseData& tc) override {
        before = bloomoo::engine::game().key;
        name = tc.m_name;
        forkChecks = failedChecks = 0;
        otherThrow = false;
    }
    void test_case_reenter(const doctest::TestCaseData&) override {}
    void test_case_end(const doctest::CurrentTestCaseStats& st) override {
#ifdef _WIN32
        if (!st.testCaseSuccess) {
            int other = st.failure_flags & ~(doctest::TestCaseFailureReason::AssertFailure | doctest::TestCaseFailureReason::Exception);
            if (!failedChecks && !otherThrow && !other) {
                std::fprintf(stderr, "test \"%s\": %d checks need a fork (not on windows)\n", name, forkChecks);
                casesAtFork++;
            } else {
                failedCases++;
            }
        }
#else
        (void)st;
#endif
        if (before == bloomoo::engine::game().key) return;
        std::fprintf(stderr, "test \"%s\" left the game %s selected (it found %s)\n", name, bloomoo::engine::game().key,
                     before.c_str());
        bloomoo::engine::setGame(before);
    }
    void test_case_exception(const doctest::TestCaseException& e) override {
#ifdef _WIN32
        if (std::strstr(e.error_string.c_str(), bloomoo::tests::kNoFork)) forkChecks++;
        else otherThrow = true;
#else
        (void)e;
#endif
    }
    void test_case_skipped(const doctest::TestCaseData&) override {}
    void subcase_start(const doctest::SubcaseSignature&) override {}
    void subcase_end() override {}
    void log_assert(const doctest::AssertData& ad) override {
#ifdef _WIN32
        if (!ad.m_failed) return;
        if (ad.m_threw && std::strstr(ad.m_exception.c_str(), bloomoo::tests::kNoFork)) forkChecks++;
        else failedChecks++;
#else
        (void)ad;
#endif
    }
    void log_message(const doctest::MessageData&) override {}
    void report_query(const doctest::QueryData&) override {}
    void test_run_start() override {}
    void test_run_end(const doctest::TestRunStats&) override {}
};
}
DOCTEST_REGISTER_LISTENER("gameleak", 1, GameLeakListener);

namespace bloomoo::tests {
const std::string& testSaveRoot() {
    static const std::string r = (std::filesystem::temp_directory_path() / ("bloomoo-tests-saveroot-" + std::to_string(::getpid()))).string();
    return r;
}
}

int main(int argc, char** argv) {
    // no test writes the user's application data: the save folders, the states and the settings file under a root of
    // the run's own (a test that sets another puts this one back)
    bloomoo::platform::setDesktopSaveRoot(bloomoo::tests::testSaveRoot());
    for (int i = 1; i < argc; i++)
        if (!std::strcmp(argv[i], "--help") || !std::strcmp(argv[i], "-h"))
            std::puts("usage: bloomoo_tests [doctest options]\n"
                      "the unit tests. ctest runs them one source file at a time, so they spread over the\n"
                      "cores; by hand with no options it runs them all in one process, one after the other.\n"
                      "the game folder and the packed data are compiled in (BLOOMOO_GAME_DIR, BLOOMOO_DATA_DIR\n"
                      "in cmake); what needs them is skipped when they are not there.\n"
                      "\n"
                      "examples:\n"
                      "  bloomoo_tests --source-file=*/test_gfx.cpp\n"
                      "  bloomoo_tests --test-case=\"redraw*\" --duration=1\n"
                      "\n"
                      "doctest's own options:");
    int rc = doctest::Context(argc, argv).run();
    {
        std::error_code ec;
        std::filesystem::remove_all(bloomoo::tests::testSaveRoot(), ec);
    }
    if (GameLeakListener::casesAtFork) {
        std::fprintf(stderr, "%d test cases have checks that need a fork (not on windows), %d failed\n", GameLeakListener::casesAtFork,
                     GameLeakListener::failedCases);
        if (!GameLeakListener::failedCases) rc = 0;
    }
    return rc;
}
