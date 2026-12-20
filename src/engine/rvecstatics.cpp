#include "engine/rvecstatics.h"

#include "engine/game.h"

#include "objects/behaviour.h"

#include <map>

namespace bloomoo::engine::rvec {

namespace {
// slot -> the dword there now, for every slot random_vector wrote. a slot not in the map holds what the dll's own code
// put there
std::map<int, int32_t>& block() {
    static std::map<int, int32_t> b;
    return b;
}

bool modelled(int slot) { return slot > 0 && written(slot); }

void stop(const char* fn) {
    if (!objects::guardsOn()) objects::strictCrash(fn);
}
}

void write(int slot, int32_t v) { block()[slot] = v; }

bool written(int slot) { return block().count(slot) != 0; }

int32_t value(int slot) {
    auto it = block().find(slot);
    return it == block().end() ? 0 : it->second;
}

void clear(int slot) { block().erase(slot); }

bool anyWritten() { return !block().empty(); }

void reset() {
    block().clear();
    devilReset();
}

bool timerBusy() {
    const int s = game().randomVectorSlots.timerBusy;
    if (!modelled(s)) return false;
    int32_t v = value(s);
    if ((v & 0xff) == 0) return false;
    // MOV byte ptr [busy], 0 at the exit: the other three bytes keep what random_vector wrote
    write(s, (int32_t)((uint32_t)v & 0xffffff00u));
    return true;
}

bool directSoundCall(const char* fn) {
    if (!modelled(game().randomVectorSlots.directSound)) return false;
    // [m_pDirectSound] is read as a vtable and +0xc called: no written value is an IDirectSound
    stop(fn);
    return true;
}

void createPrimarySoundBuffer() {
    const RvecSlots& s = game().randomVectorSlots;
    // the slots go in order, so a written m_bSoundBufferCreated means m_pDirectSound was written too
    if (!modelled(s.soundCreated) || (value(s.soundCreated) & 0xff) != 0) return;
    if (value(s.directSound) == 0) return;
    stop("CSound4::CreatePrimarySoundBuffer (IDirectSound vt 0xc through m_pDirectSound, written by "
         "CXRandom::random_vector)");
}

bool codecTableRead(const char* fn) {
    if (!modelled(game().randomVectorSlots.codecs)) return false;
    // codecs[i]: a null table faults, any other written value is no table of the dll's heap
    stop(fn);
    return true;
}

AdpcmModule adpcmModule() {
    const int s = game().randomVectorSlots.adpcm;
    if (!modelled(s)) return AdpcmModule::Original;
    return value(s) == 0 ? AdpcmModule::Zero : AdpcmModule::Garbage;
}

void adpcmCall(const char* fn) {
    const int s = game().randomVectorSlots.adpcm;
    if (s <= 0) return;
    // sf_open (+1), sf_readf_short (+2), sf_close (+3): decode calls all three
    for (int k = 1; k <= 3; k++)
        if (written(s + k)) return stop(fn);
    // a module handle written that is not 0 keeps the pointers as they were: null when the library never loaded
}

void adpcmInitialized() {
    const int s = game().randomVectorSlots.adpcm;
    if (s <= 0) return;
    // LoadLibraryA's handle, then the three GetProcAddress results: initialize writes them all
    for (int k = 0; k <= 3; k++) clear(s + k);
}

Cx cxCopy(int base, const char* fn) {
    if (base <= 0) return Cx::Original;
    if (game().randomVectorSlots.cxNoCapacity) {
        // riu's CXString(CXString&) (0xc bytes): malloc(length + 1), "" when that is below 2, else strcpy from the buffer
        // (+8). a written length of 0xffffffe0 .. 0xfffffffe asks more than _HEAP_MAXREQ: a write through null
        if (!written(base + 1)) return Cx::Original;
        const uint32_t size = (uint32_t)value(base + 1) + 1u;
        if (size > 0xffffffe0u) {
            stop(fn);
            return Cx::Original;
        }
        if ((int32_t)size < 2) return Cx::Empty;
        stop(fn);
        return Cx::Original;
    }
    const int len = base + 1, cap = base + 2, buf = base + 3;
    // the slots go in order: a written capacity or buffer means a written length
    if (!written(len)) return Cx::Original;
    if (written(cap) && (uint32_t)value(cap) > 0xffffffe0u) {
        // malloc's _HEAP_MAXREQ: null, then *p = 0 or the strcpy into it
        stop(fn);
        return Cx::Original;
    }
    if (value(len) < 1) return Cx::Empty;
    (void)buf;
    stop(fn);
    return Cx::Original;
}

void cxBuffer(int base, const char* fn) {
    if (base <= 0) return;
    if (written(base + (game().randomVectorSlots.cxNoCapacity ? 2 : 3))) stop(fn);
}

WindowPtr windowPointer(const char* fn) {
    const int s = game().randomVectorSlots.windowPtr;
    if (!modelled(s)) return WindowPtr::Original;
    if (value(s) == 0) return WindowPtr::Null;
    stop(fn);
    return WindowPtr::Original;
}

void logPointer(const char* fn) {
    const int s = game().randomVectorSlots.logPtr;
    if (modelled(s)) stop(fn);
}

void logPointerWritten() {
    const int s = game().randomVectorSlots.logPtr;
    if (s > 0) clear(s);
}

bool realtimeLogSet(const char* fn) {
    const int s = game().randomVectorSlots.realtimeLog;
    if (!modelled(s) || value(s) == 0) return false;
    // FUN_10089750 with ECX the written value: +0xc read through it
    stop(fn);
    return true;
}

bool mouseLocked() {
    const int s = game().randomVectorSlots.mouseLock;
    return modelled(s) && (value(s) & 0xff) != 0;
}

void mouseLockWritten() {
    const int s = game().randomVectorSlots.mouseLock;
    if (!modelled(s)) return;
    // MOV byte ptr [s_bLock], 1 ... 0: the low byte the dll's again (0), the other three as random_vector left them
    write(s, (int32_t)((uint32_t)value(s) & 0xffffff00u));
}

bool frameByte(bool kept) {
    const int s = game().randomVectorSlots.mouseLock;
    if (!modelled(s)) return kept;
    // CMP byte ptr [0x102b55dd], 1
    return ((uint32_t)value(s) >> 8 & 0xff) == 1;
}

void frameByteWritten(bool on) {
    const int s = game().randomVectorSlots.mouseLock;
    if (!modelled(s)) return;
    write(s, (int32_t)(((uint32_t)value(s) & 0xffff00ffu) | (on ? 0x100u : 0u)));
}

bool windowPaused(bool kept) {
    const int s = game().randomVectorSlots.paused;
    if (!modelled(s)) return kept;
    // MOV AL, [paused]: the low byte
    return (value(s) & 0xff) != 0;
}

void windowPauseWritten() {
    const int s = game().randomVectorSlots.paused;
    if (s > 0) clear(s);
}

}
