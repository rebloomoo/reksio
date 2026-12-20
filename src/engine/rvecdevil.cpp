// devil's image stack as 0x100c0dc0 (SCALE's SMOOTH, gfx/ilu.cpp) drives it, kept so that random_vector's writes over
// its statics (N 0x1046903c.., W 0x10467058..) act as in the dll. read with rea ghidra (N; W is the same code at
// + 0x8a0): ilGenImages 0x10106f70, ilBindImage 0x10107080, the stack's growth 0x10106e40 / 0x10106a60,
// ilDeleteImages 0x10106b60, ilInit's 0x10106ea0 / 0x10106f00, ialloc 0x10109660 and ifree 0x10109690 through the
// statics 0x10469058 / 0x1046905c, ilTexImage 0x10107290, ilGetData 0x10107470. the port's scale itself makes no
// devil images; this keeps the names, the stack and the free list only
#include "engine/rvecstatics.h"

#include "objects/behaviour.h"

#include <vector>

namespace bloomoo::engine::rvec {

namespace {
// a pointer static: null, one of the dll's blocks, or a value random_vector wrote
enum class Ptr { Null, Valid, Garbage };

struct Devil {
    uint32_t stackSize = 0;     // +0  0x1046903c
    uint32_t lastUsed = 0;      // +1  0x10469040
    uint32_t curName = 0;       // +2  0x10469044
    Ptr stack = Ptr::Null;      // +3  0x10469048, entries: its block, a nonzero byte per image
    std::vector<uint8_t> entries;
    Ptr freeHead = Ptr::Null;   // +4  0x1046904c: nodes {name, next}, the head last; a written next at the end
    std::vector<uint32_t> freeNames;
    bool freeTailGarbage = false;
    uint8_t onExit = 0;         // +5  0x10469050
    bool iallocBad = false;     // +7  0x10469058
    bool ifreeBad = false;      // +8  0x1046905c
    Ptr curImage = Ptr::Null;   // +9  0x10469060
};

Devil& state() {
    static Devil d;
    static bool init = false;
    if (!init) {
        init = true;
        devilReset();
    }
    return d;
}

// where the dll faults or leaves a heap block: strict stops; the guard drops this call's bookkeeping
struct Abort {};
[[noreturn]] void fail(const char* what) {
    if (!objects::guardsOn()) objects::strictCrash(what);
    throw Abort{};
}

// the port keeps a stack block of at most this many entries; a bigger one is a malloc whose outcome is the
// machine's
constexpr uint32_t kMaxEntries = 1u << 24;

// ialloc: the statics' function (default malloc); null for more than _HEAP_MAXREQ
bool ialloc(Devil& d, uint32_t size) {
    if (d.iallocBad) fail("devil ialloc 0x10109660 (a call through 0x10469058, written by CXRandom::random_vector)");
    return size <= 0xffffffe0u;
}

void ifree(Devil& d, Ptr p) {
    if (d.ifreeBad) fail("devil ifree 0x10109690 (a call through 0x1046905c, written by CXRandom::random_vector)");
    if (p == Ptr::Garbage) fail("devil ifree 0x10109690 (free of a pointer random_vector wrote)");
}

uint8_t& entry(Devil& d, uint32_t i) {
    if (d.stack == Ptr::Null) fail("devil image stack 0x10469048 (null)");
    if (d.stack == Ptr::Garbage) fail("devil image stack 0x10469048 (a pointer random_vector wrote)");
    if (i >= d.entries.size()) fail("devil image stack 0x10469048 (an entry past its heap block)");
    return d.entries[i];
}

// ilNewImage 0x10107150: the ILimage (0x7c) and its data
void newImage(Devil& d) {
    if (!ialloc(d, 0x7c)) fail("devil ilNewImage 0x10107150 (no block)");
    (void)ialloc(d, 1);
}

// 0x10106e40: atexit once (OnExit), then 0x10106a60: a block of size * 4 + 0x1000 bytes, the old size * 4 copied,
// the rest zeroed, the old block freed; size += 0x400. no block: the static is null and false
bool grow(Devil& d) {
    if (d.onExit == 0) d.onExit = 1;
    const uint32_t oldBytes = d.stackSize * 4u, newBytes = d.stackSize * 4u + 0x1000u;
    if (!ialloc(d, newBytes)) {
        // FUN_10106a60 returns null into 0x10469048
        if (d.stack != Ptr::Null) d.stack = Ptr::Null, d.entries.clear();
        return false;
    }
    if (newBytes / 4 > kMaxEntries) fail("devil image stack 0x10106a60 (a block the port does not size)");
    std::vector<uint8_t> next(newBytes / 4, 0);
    if (d.stack != Ptr::Null) {
        const uint32_t copy = oldBytes < newBytes ? oldBytes : newBytes;
        if (d.stack == Ptr::Garbage) fail("devil image stack 0x10106a60 (memcpy from a pointer random_vector wrote)");
        if (copy / 4 > d.entries.size()) fail("devil image stack 0x10106a60 (memcpy past the old block)");
        for (uint32_t i = 0; i < copy / 4; i++) next[i] = d.entries[i];
        ifree(d, d.stack);
    }
    d.stack = Ptr::Valid;
    d.entries = std::move(next);
    d.stackSize += 0x400;
    return true;
}

// ilGenImages(1) 0x10106f70: false when it returns before it set the name
bool genImage(Devil& d, uint32_t& name) {
    if (d.stack == Ptr::Null && !grow(d)) return false;
    for (;;) {
        if (d.freeHead == Ptr::Null) {
            if (d.stackSize <= d.lastUsed && !grow(d)) return false;
            name = d.lastUsed;
            newImage(d);
            entry(d, d.lastUsed) = 1;
            d.lastUsed++;
            return true;
        }
        if (d.freeHead == Ptr::Garbage) fail("devil ilGenImages 0x10106f70 (a free-name node random_vector wrote)");
        const uint32_t n = d.freeNames.back();
        if (entry(d, n) != 0) {
            // the name is in use again: the node freed, on to the next
            ifree(d, Ptr::Valid);
            d.freeNames.pop_back();
            if (d.freeNames.empty()) d.freeHead = d.freeTailGarbage ? Ptr::Garbage : Ptr::Null;
            continue;
        }
        name = n;
        newImage(d);
        entry(d, n) = 1;
        ifree(d, Ptr::Valid);
        d.freeNames.pop_back();
        if (d.freeNames.empty()) d.freeHead = d.freeTailGarbage ? Ptr::Garbage : Ptr::Null;
        if (d.freeHead == Ptr::Null) {
            // the list ran out: LAB_10107014 takes another name for the same slot of the array (the first one leaks)
            if (d.stackSize <= d.lastUsed && !grow(d)) return true;
            name = d.lastUsed;
            newImage(d);
            entry(d, d.lastUsed) = 1;
            d.lastUsed++;
        }
        return true;
    }
}

// ilBindImage 0x10107080
void bindImage(Devil& d, uint32_t name) {
    if (d.stack == Ptr::Null || d.stackSize == 0) {
        if (!grow(d)) return;
    }
    while (name >= d.stackSize)
        if (!grow(d)) return;
    if (entry(d, name) == 0) {
        newImage(d);
        entry(d, name) = 1;
        if (d.lastUsed <= name) d.lastUsed = name + 1;
    }
    d.curName = name;
    d.curImage = Ptr::Valid;
}

// ilDeleteImages(1) 0x10106b60
void deleteImage(Devil& d, uint32_t name) {
    if (d.stackSize == 0) return;
    if (name == 0 || name >= d.lastUsed || entry(d, name) == 0) return;
    if (name == d.curName) {
        d.curImage = entry(d, 0) ? Ptr::Valid : Ptr::Null;
        d.curName = 0;
    }
    // ilCloseImage 0x101067a0: the data and the ILimage through ifree
    ifree(d, Ptr::Valid);
    entry(d, name) = 0;
    // the node {name, the old head}: a written head stays the end of the list
    if (!ialloc(d, 8)) return;
    d.freeNames.push_back(name);
    d.freeHead = Ptr::Valid;
}

// random_vector's writes over the stack's statics become the stack's state; the dll's code owns them from here
void absorb(Devil& d) {
    const int b = game().randomVectorSlots.devil;
    if (b <= 0) return;
    if (written(b + 0)) d.stackSize = (uint32_t)value(b + 0), clear(b + 0);
    if (written(b + 1)) d.lastUsed = (uint32_t)value(b + 1), clear(b + 1);
    if (written(b + 2)) d.curName = (uint32_t)value(b + 2), clear(b + 2);
    if (written(b + 3)) {
        d.stack = value(b + 3) == 0 ? Ptr::Null : Ptr::Garbage;
        d.entries.clear();
        clear(b + 3);
    }
    if (written(b + 4)) {
        d.freeHead = value(b + 4) == 0 ? Ptr::Null : Ptr::Garbage;
        d.freeNames.clear();
        d.freeTailGarbage = d.freeHead == Ptr::Garbage;
        clear(b + 4);
    }
    if (written(b + 5)) d.onExit = (uint8_t)value(b + 5), clear(b + 5);
    // +6, the clear colour: no reader on this path, the block keeps it
    if (written(b + 7)) d.iallocBad = true, clear(b + 7);
    if (written(b + 8)) d.ifreeBad = true, clear(b + 8);
    if (written(b + 9)) d.curImage = value(b + 9) == 0 ? Ptr::Null : Ptr::Garbage, clear(b + 9);
}
}

void devilReset() {
    Devil& d = state();
    d = Devil{};
    // ilInit 0x10107110: 0x10106ea0 grows the empty stack (0x400 entries), image 0; 0x10106f00 image 1, bound
    d.stack = Ptr::Valid;
    d.entries.assign(0x400, 0);
    d.stackSize = 0x400;
    d.onExit = 1;
    d.entries[0] = 1;
    d.entries[1] = 1;
    d.lastUsed = 2;
    d.curName = 1;
    d.curImage = Ptr::Valid;
}

DevilState devilState() {
    const Devil& d = state();
    return {d.stackSize, d.lastUsed, d.curName, (uint32_t)d.entries.size(), d.stack == Ptr::Valid,
            d.freeHead != Ptr::Garbage, d.freeNames.size()};
}

void devilSmoothScale() {
    if (game().randomVectorSlots.devil <= 0) return;
    Devil& d = state();
    // the guard, where the dll stopped: the stack as before this call (random_vector's values are gone with it)
    const Devil kept = d;
    try {
        absorb(d);
        // ilGenImages(1, &local_c): local_c is a stack slot nothing set when it returns early
        uint32_t name = 0;
        if (!genImage(d, name)) fail("devil ilBindImage 0x10107080 (the name ilGenImages left unset)");
        bindImage(d, name);
        // ilTexImage 0x101093c0 on iCurImage: null sets an error, ilGetData 0x10107470 then gives null and
        // 0x100c0dc0 writes through it
        if (d.curImage != Ptr::Valid) fail("devil ilTexImage / ilGetData (iCurImage 0x10469060 not an image)");
        ifree(d, Ptr::Valid);
        (void)ialloc(d, 1);
        // iluScale 0x1013f310: the scaled copy through ialloc, the old data through ifree
        (void)ialloc(d, 0x7c);
        ifree(d, Ptr::Valid);
        deleteImage(d, name);
    } catch (const Abort&) {
        d = kept;
    }
}

}
