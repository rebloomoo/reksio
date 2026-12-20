#pragma once
// what Sekai.dll takes from windows and msvcrt, behind hooks the host or a test can replace: the clock
// (QueryPerformanceFrequency/Counter and winmm's timeGetTime: the dt is wall
// clock time), file reads (fopen "rb", fread, fseek, the _IOEOF flag), MessageBoxA, and msvcrt's atoi/atof
#include <cstdint>
#include <cstdio>

namespace bloomoo::riwc::sekai {

class Clock {
public:
    virtual ~Clock() = default;
    // QueryPerformanceFrequency: false when there is no counter
    virtual bool queryPerformanceFrequency(int64_t* f) = 0;
    virtual void queryPerformanceCounter(int64_t* c) = 0;
    virtual uint32_t timeGetTime() = 0;
};

// a steady clock in nanoseconds, the counter frequency 1e9
Clock& systemClock();
// the clock the timer 0x10006920 reads; systemClock() until set
Clock*& timeSource();

// fopen(path, "rb"); a test points it at a copy, the game (objects/world_riwc_ric.cpp) at the packed files
using OpenFile = std::FILE* (*)(const char* path);
OpenFile& openFile();
// the plain fopen(path, "rb") openFile() starts with
std::FILE* openRb(const char* path);

// MessageBoxA(NULL, text, caption, 0) of 0x10005d80
using MessageBox = void (*)(const char* text, const char* caption);
MessageBox& messageBox();

// msvcrt's atoi and atof: windows xp msvcrt's (engine::crtMsvcrtXp, src/crt) until a test sets others
using Atoi = int (*)(const char*);
using Atof = double (*)(const char*);
Atoi& crtAtoi();
Atof& crtAtof();

// where the original faults (a null pointer, a divide by zero) this reports the dll function and aborts
[[noreturn]] void crash(const char* dllFunction);

}
