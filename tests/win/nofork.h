#pragma once
// windows has no fork: a check that runs a piece in a child process (a strict crash kills the process) throws at
// the fork, and tests/main.cpp counts the cases that fail by that alone apart from the failed ones. the rest of what the
// tests take from posix is here too. put in front of every test file by cmake/platform.cmake, windows only
#include <csignal>
#include <cstdlib>
#include <ctime>
#include <stdexcept>
#include <sys/types.h>
#include <unistd.h>

namespace bloomoo::tests {
inline const char* const kNoFork = "fork: not on windows";
}

inline pid_t fork() { throw std::runtime_error(bloomoo::tests::kNoFork); }
// never reached: fork threw
inline pid_t waitpid(pid_t, int*, int) { return -1; }
inline int pipe(int*) { return 0; }
inline int kill(pid_t, int) { return -1; }
inline unsigned alarm(unsigned) { return 0; }
#define WIFSIGNALED(s) false
#define WIFEXITED(s) false
#define WTERMSIG(s) 0
#define WEXITSTATUS(s) 0
#define WNOHANG 1
#ifndef SIGALRM
#define SIGALRM 14
#endif
#ifndef SIGKILL
#define SIGKILL 9
#endif

// the c runtime's own, under their posix names
inline int setenv(const char* name, const char* value, int) { return _putenv_s(name, value); }
inline int unsetenv(const char* name) { return _putenv_s(name, ""); }
inline time_t timegm(struct tm* t) { return _mkgmtime(t); }
inline struct tm* gmtime_r(const time_t* t, struct tm* out) { return gmtime_s(out, t) == 0 ? out : nullptr; }
