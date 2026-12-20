#pragma once
// riwc's sndDLL.dll (libsndfile 1.0.9 with the msvc crt start, sha256 aba9a9fc..) and riwc's own
// CSoundCodec_ADPCM::initialize.
// riwc loads the dll at every start (initialize from the CMC_Application ctor) and frees it at every
// exit (done from ~CMC_Application), so its crt start runs; its exports run only from
// CSoundCodec_ADPCM::decode, for a wave of format tag 2, and every riwc wave is tag 1.
// ported here: the crt start (entry 0x10024599, crt init 0x100244ee, dll main 0x1002463c, the
// _initterm jump 0x10024636), the loader that runs it, and initialize WC 0x100d9c10 (it differs from
// RiKN's and RiKwA's). done WC 0x100d9c90 and decode WC 0x100d9cb0 are the shared code
// (engine/adpcmglue). libsndfile itself is library, unused, not ported: the three
// exports resolve to engine's refusing stubs. the game loads it through engine/snddll_riwc.cpp.
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

#include "engine/adpcmglue.h"

namespace bloomoo::riwc::snddll {

struct Module;
using Hmodule = Module*;
using Pvfv = void (*)();  // an entry of the initializer and atexit tables
using RawDllMain = int (*)(Hmodule, int, void*);

// the reasons the loader passes
constexpr int kProcessDetach = 0, kProcessAttach = 1, kThreadAttach = 2, kThreadDetach = 3;

// what the dll's crt start takes from outside: msvcrt and kernel32
struct CrtHost {
    virtual ~CrtHost() = default;
    virtual int adjustFdiv() { return 0; }                     // msvcrt's _adjust_fdiv
    virtual void* malloc(size_t n);                            // msvcrt malloc
    virtual void free(void* p);                                // msvcrt free
    virtual void initterm(Pvfv* begin, Pvfv* end);             // msvcrt _initterm: each non-null entry
    virtual void disableThreadLibraryCalls(Hmodule) { threadCallsOff = true; }
    bool threadCallsOff = false;
};

// the dll's crt globals
struct Module {
    CrtHost* host = nullptr;
    int attachCount = 0;             // 0x1006352c
    int adjustFdiv = 0;              // 0x10063530, a copy of msvcrt's _adjust_fdiv
    Pvfv* atexitEnd = nullptr;       // 0x10063534
    Pvfv* atexitBegin = nullptr;     // 0x10063538, malloc(0x80)
    RawDllMain rawDllMain = nullptr; // 0x1006353c, nothing in the dll writes it
    Pvfv initTable[1] = {nullptr};   // 0x10026000..0x10026004, one null
};

// 0x10024636: the jump to msvcrt's _initterm
void initterm(Module& m, Pvfv* begin, Pvfv* end);
// 0x100244ee: the crt init
int crtInit(Module& m, Hmodule h, int reason);
// 0x1002463c: dll main
int dllMain(Module& m, Hmodule h, int reason);
// 0x10024599: the dll entry
int entry(Module& m, Hmodule h, int reason, void* reserved);

// the port's loader for riwc's sndDLL.dll: the windows loader's part this dll sees. a load of a
// missing file fails; the first load runs entry(attach, reserved null as for LoadLibrary), and when
// that returns 0 the loader runs entry(detach) and the load fails; later loads only count. the last
// free runs entry(detach). ordinals 1..3 are engine's refusing stubs, any other is null
struct SndDllLoader : engine::AdpcmHost {
    explicit SndDllLoader(std::function<bool(const std::string&)> exists, CrtHost* host = nullptr);
    engine::Hmodule loadLibrary(const std::string& path) override;
    void* getProcAddress(engine::Hmodule h, int ordinal) override;
    int freeLibrary(engine::Hmodule h) override;
    std::function<bool(const std::string&)> exists;
    CrtHost defaultHost;
    Module module;
    int refs = 0;
};

// CSoundCodec_ADPCM::initialize WC 0x100d9c10: LoadLibraryA(CWindow::exePath + "sndDLL.dll"), no
// change of the current directory; with a module GetProcAddress ordinals 2, 3, 1
void initialize(engine::AdpcmGlue& glue, const std::string& exePath, engine::AdpcmHost& host);

}
