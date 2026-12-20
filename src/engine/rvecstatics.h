#pragma once
// the .data that follows CXRandom::random_vector's static buffer, as the port keeps it. random_vector writes slot k of
// a call into buffer + 4 k (N 0x10467d20, W 0x10465d28, WC 0x10330a20, ric 0x103204a8), so the slots past the buffer
// (GameProfile::randomVectorBuffer) land on the statics after it. the block keeps every slot written there; the port's
// readers of the statics it models (GameProfile::randomVectorSlots) read the block first. a static the dll's own code
// writes afterwards is the dll's again (clear).
#include "engine/game.h"

#include <cstdint>
#include <string>

namespace bloomoo::engine::rvec {

// random_vector's write of slot k (k >= GameProfile::randomVectorBuffer)
void write(int slot, int32_t value);
// whether a slot holds what random_vector wrote, and that dword
bool written(int slot);
int32_t value(int slot);
// the dll's code wrote the static again: the block holds no value of random_vector's there
void clear(int slot);
// tests: the statics as the dll's load left them
void reset();
// any slot holds a value of random_vector's (a save state has no form for them yet)
bool anyWritten();

// CSndStream's TimeFunc (riwc 0x100d6dd0, ric 0x100ce950, timeSetEvent callbacks of CSndStream::Play): the busy byte
// first. nonzero skips the whole pass, whose exit clears the byte. true: this pass is skipped
bool timerBusy();

// CSound4::load (WC 0x100d8f60, ric 0x100cfcc0) and CStreamedWAV::Open (WC 0x100db5e0, ric 0x100d21a0) call IDirectSound
// vt 0xc (CreateSoundBuffer) through CSound4::m_pDirectSound with no null test. a written value is no IDirectSound:
// strict stops (an access violation in the dll), the guard takes it as the call's failure (false, no buffer).
// true: the call failed
bool directSoundCall(const char* fn);

// CSound4::CreatePrimarySoundBuffer (WC 0x100d8e40, ric 0x100cfb80) from every CSound4 and CSndStream ctor: a 0 byte
// m_bSoundBufferCreated and a nonzero m_pDirectSound call vt 0xc through it: strict stops, the guard takes the failure
// branch (m_pDirectSoundPrimaryBuffer returned as it is)
void createPrimarySoundBuffer();

// CSoundCodec::getCodec WC 0x100d9ac0 (from CSound4::load 0x100d8f60): codecs[i] through the static table pointer. a
// written pointer reads elsewhere: strict stops, the guard reads the table as it was. true: the read failed
bool codecTableRead(const char* fn);

// CSoundCodec_ADPCM::decode WC 0x100d9cb0: hModule decides whether initialize runs, then sf_open, sf_readf_short and
// sf_close are called through their statics. a written module handle that is not 0 skips initialize; a written
// function pointer is called: strict stops, the guard decodes as before. hModule 0 written: initialize runs again
// (its writes are the dll's: clear)
enum class AdpcmModule { Original, Zero, Garbage };
AdpcmModule adpcmModule();
void adpcmCall(const char* fn);
void adpcmInitialized();

// a CXString static as a copy reads it (CXString(CXString&), operator+): malloc(capacity), then "" for a length below 1,
// else strcpy from the buffer. written fields: a capacity over _HEAP_MAXREQ (0xffffffe0) gets no block and the copy
// writes through null; a length of 1 or more reads the written buffer (or, the buffer as it was, with a stored length
// that is not its text's, which the next += writes past): strict stops there, the guard copies the text as it was.
// a length below 1 copies "". base: the slot of its vtable, 0: not this game's
enum class Cx { Original, Empty };
Cx cxCopy(int base, const char* fn);
// a reader of the CXString's buffer itself (_chdir, SetCurrentDirectoryA): a written buffer pointer is read as a
// string: strict stops, the guard reads the text as it was
void cxBuffer(int base, const char* fn);

// riu's window pointer 0x102b55d0 (GameProfile RvecSlots::windowPtr), read by the window procedure 0x100a23d0 for every
// message: 0 takes the DefWindowProcA path (the message is not dispatched), any other written value is read through
// (strict stops, the guard dispatches as before)
enum class WindowPtr { Original, Null };
WindowPtr windowPointer(const char* fn);
// riu's CWindow::pLog 0x102b55d4: toLog 0x100a5a10 (write set) and destroyLog 0x100a59e0 read through it with no
// test of a written value: strict stops; createLog's write makes it the dll's again
void logPointer(const char* fn);
void logPointerWritten();
// riu's CWindow::pRealtimeLog 0x102b55d8 (send 0x100a5840): a written non zero value is called through: strict stops.
// true: the call was made
bool realtimeLogSet(const char* fn);
// riu's CWindow::s_bLock 0x102b55dc (low byte) and the frame byte 0x102b55dd (second byte) in one slot: the window
// procedure skips the mouse buttons while s_bLock is set; CSound4::load 0x10091370 writes it (1, then 0); the frame
// byte is the dll's own after CWindow::Tick or WM_LBUTTONDOWN wrote it
bool mouseLocked();
void mouseLockWritten();
bool frameByte(bool kept);
void frameByteWritten(bool on);

// CWindow::isPaused (N 0x10102550, W 0x10102dd0, WC 0x100eacf0, ric 0x100e21f0): the byte. the port keeps it with the
// runner's flag (Engine::scenePaused); random_vector's write wins until CWindow::pause / resume write it again
bool windowPaused(bool kept);
void windowPauseWritten();

// devil's image stack around 0x100c0dc0 (SMOOTH's iluScale, N; W the same at its addresses): ilGenImages, ilBindImage,
// the allocations through ialloc / ifree, ilDeleteImages, with the stack's statics as the block left them
// (rvecdevil.cpp). strict stops where the dll faults or leaves its heap blocks; the guard scales as before
void devilSmoothScale();
// tests: the stack as ilInit (the CWindow ctor) left it
void devilReset();
struct DevilState {
    uint32_t stackSize, lastUsed, curName, entries;
    bool stackValid, freeValid;
    size_t freeCount;
};
DevilState devilState();

// the slots per game (GameProfile::randomVectorSlots). the readers are listed in rvecstatics.cpp
inline constexpr RvecSlots kRvecSlotsRikn{.paused = 1201,
                                          .localPath = 1206,
                                          .musicPath = 1206,
                                          .resolveExPath = 1206,
                                          .cdPath = 1214,
                                          .adpcmPath = 1210,
                                          .adpcmChdir = true,
                                          .devil = 1223};
inline constexpr RvecSlots kRvecSlotsRikwa{.paused = 1201,
                                           .localPath = 1206,
                                           .musicPath = 1206,
                                           .resolveExPath = 1206,
                                           .cdPath = 1218,
                                           .adpcmPath = 1210,
                                           .rootPathScript = 1214,
                                           .adpcmChdir = true,
                                           .devil = 1228};
inline constexpr RvecSlots kRvecSlotsRiwc{.timerBusy = 1000,
                                          .directSound = 1008,
                                          .soundCreated = 1010,
                                          .codecs = 1013,
                                          .adpcm = 1014,
                                          .paused = 1044,
                                          .localPath = 1034,
                                          .musicPath = 1034,
                                          .resolveExPath = 1034,
                                          .cdPath = 1038,
                                          .adpcmPath = 1030};
// riu (riu-core-lw): the buffer 0x102b45c8 holds 1000 ints; 1000 the TimeFunc's busy byte 0x102b5568, 1001 / 1003
// CSound4::m_pDirectSound / m_bSoundBufferCreated, 1022 .. 1024 CWindow::exePath (a 0xc byte CXString: getLocalPath
// 0x1001c5a0, CPath::resolveFileName 0x10085e40's "$", StartMusic 0x100a47b0, resolveDLLs 0x100675a0 copy it), 1026
// the window, 1027 pLog, 1028 pRealtimeLog, 1029 s_bLock and the frame byte
inline constexpr RvecSlots kRvecSlotsRiu{.timerBusy = 1000,
                                         .directSound = 1001,
                                         .soundCreated = 1003,
                                         .localPath = 1022,
                                         .musicPath = 1022,
                                         .cdPath = 1022,
                                         .cxNoCapacity = true,
                                         .noSceneRootCopy = true,
                                         .dllsPath = 1022,
                                         .windowPtr = 1026,
                                         .logPtr = 1027,
                                         .realtimeLog = 1028,
                                         .mouseLock = 1029};
inline constexpr RvecSlots kRvecSlotsRic{.timerBusy = 1000,
                                         .directSound = 1001,
                                         .soundCreated = 1003,
                                         .paused = 1026,
                                         .localPath = 1020,
                                         .musicPath = 1020,
                                         .resolveExPath = 1020};

}
