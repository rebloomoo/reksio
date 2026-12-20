#pragma once
// CSoundCodec_ADPCM: the engine glue to sndDLL.dll (libsndfile, loaded at run time). every game
// loads the dll at start and frees it at exit (wine's loaddll trace: "Loaded ...sndDLL.dll: native"
// in RiKN's MENUSLOTY trace and RiKwA's
// RTYPE trace), so its crt start runs; its exports never do:
// every game's waves have format tag 1. the dll's libsndfile is library, unused, not ported.
// the loader (LoadLibraryA, GetProcAddress, FreeLibrary, the current directory) comes
// through AdpcmHost; the port's stand-in (sndDllStandIn) finds the file in the game data and hands
// out stubs that refuse for the three exports.
// - initialize N 0x100ee790 / W 0x100ee810 (masked listings the same): dllPath + "sndDLL.dll", the
//   current directory set to the dll path for the load and put back. reached: the CMC_Application
//   ctor N 0x10036bc0 (call at 0x10036e18 through the jump 0x10002f2c) / W 0x10037010 (0x10037268,
//   jump 0x10002f54), every start. riwc's (WC 0x100d9c10) differs: exePath and no directory change,
//   it is in the riwc code
// - done N 0x100ee8b0 / W 0x100ee930 / WC 0x100d9c90: the same listing. reached: ~CMC_Application
//   N 0x10037bb0 (0x10037c06, jump 0x10005cf9) / W (0x10038056, jump 0x10005dc1), every exit
// - decode N 0x100ee8d0 / W 0x100ee950 / WC 0x100d9cb0: the same code (the listings differ only by
//   compiler: N and W have the stack cookie). unreachable in RiKN/RiKwA/RiWC: only vtable slot 2,
//   called by CSound4::load for a wave of format tag 2; the fmt chunk scans find none (3296 RiKN,
//   1044 RiKwA, 2433 RiWC, all tag 1)
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

#include "gfx/databuffer.h"

namespace bloomoo::engine {

// libsndfile's handle and SF_INFO as the glue reads them; libsndfile is not ported
struct Sndfile;
struct SfInfo {
    int64_t frames = 0;  // +0 (low) +4 (high)
    int samplerate = 0;  // +8
    int channels = 0;    // +0xc
    int format = 0, sections = 0, seekable = 0;
};
using SfOpen = Sndfile* (*)(const char* path, int mode, SfInfo* info);  // sndDLL ordinal 2
using SfReadfShort = int64_t (*)(Sndfile*, short* ptr, int64_t frames);  // ordinal 3
using SfClose = int (*)(Sndfile*);                                       // ordinal 1

using Hmodule = void*;

// kernel32 as the glue calls it
struct AdpcmHost {
    virtual ~AdpcmHost() = default;
    virtual Hmodule loadLibrary(const std::string& path) = 0;
    virtual void* getProcAddress(Hmodule h, int ordinal) = 0;
    virtual int freeLibrary(Hmodule h) = 0;
    // CFile::getCurrentDirectory and SetCurrentDirectoryA (N/W's initialize)
    virtual std::string getCurrentDirectory() { return cwd; }
    virtual void setCurrentDirectory(const std::string& dir) { cwd = dir; }
    std::string cwd;
};

// the port's stand-in loader for RiKN's and RiKwA's sndDLL.dll: a file the game data does not have
// fails the load (the glue's own failure path: a null module, the pointers left); one it has loads.
// that build's crt start (entry, ___DllMainCRTStartup, __CRT_INIT@12, DllMain, the /GS cookie) is
// library, same behaviour as nothing here: it initializes only the dll's own crt. ordinals 1, 2, 3
// are the refusing stubs, any other null; the free of a loaded module returns 1
AdpcmHost& sndDllStandIn();
// a loader that never finds the dll (tests)
AdpcmHost& noSndDll();

// libsndfile's exports, not ported: each refuses (strictCrash under BLOOMOO_STRICT=1, else the
// failure value)
Sndfile* refusedSfOpen(const char* path, int mode, SfInfo* info);
int64_t refusedSfReadfShort(Sndfile*, short* ptr, int64_t frames);
int refusedSfClose(Sndfile*);

// the one set of statics the engine has
struct AdpcmGlue;
AdpcmGlue& adpcmGlue();

// CSoundCodec_ADPCM's statics (N 0x1024d948.. / W 0x1024b950.. / WC 0x103319f8..)
struct AdpcmGlue {
    Hmodule hModule = nullptr;
    SfOpen sfOpen = nullptr;
    SfReadfShort sfReadfShort = nullptr;
    SfClose sfClose = nullptr;
    // N 0x100ee790 / W 0x100ee810: LoadLibraryA(dllPath + "sndDLL.dll") with the current directory
    // at dllPath, then put back; with a module GetProcAddress ordinals 2, 3, 1
    void initializeDllPath(const std::string& dllPath, AdpcmHost& host);
    // N 0x100ee8b0 / W 0x100ee930 / WC 0x100d9c90: FreeLibrary when hModule is set; hModule and the
    // three pointers stay as they were
    void done(AdpcmHost& host);
};

// the WAVEFORMATEX at CSoundCodec +8
struct WaveFormat {
    uint16_t formatTag = 0;       // +8
    uint16_t channels = 0;        // +0xa
    uint32_t samplesPerSec = 0;   // +0xc
    uint32_t avgBytesPerSec = 0;  // +0x10
    uint16_t blockAlign = 0;      // +0x14
    uint16_t bitsPerSample = 0;   // +0x16
    uint16_t cbSize = 0;          // +0x18
};

// a CSoundCodec_ADPCM (0x3c bytes)
struct AdpcmCodec {
    std::unique_ptr<gfx::DataBuffer> buffer;  // +4
    WaveFormat desc;                          // +8
    // decode N 0x100ee8d0 / W 0x100ee950 / WC 0x100d9cb0: without a module the game's initialize
    // (the file's window +0x28) and out when there is still none; then sf_open(path (the file +0x20),
    // 0x10, &info), a 16 bit PCM header from the channels and rate, a new CDataBuffer(frames *
    // channels * 2, 1) into +4 (the old one is not freed), sf_readf_short into it, sf_close
    void decode(const std::string& path, AdpcmGlue& glue, const std::function<void()>& initialize);
};

}
