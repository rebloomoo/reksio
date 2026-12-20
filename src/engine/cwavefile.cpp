// CWaveFile's mmio functions besides Read (wavefile.cpp): ReadMMIO, ResetFile, Close, WriteMMIO,
// Write, the dtor's body and Open. N and W the same code (listings masked equal). every mmio call
// goes through Mmio, whose port refuses each one (strictCrash under BLOOMOO_STRICT=1, the guard
// takes the call's failure). unreachable in RiKN/RiKwA: each is called only through its own ILT
// stub, and every caller is in this class or COgg's ogg to wav N 0x100e9a60, whose only caller is
// CSelfExtract::ExtractOne (no INTERNET element in either game)
#include "engine/wavefile.h"

#include "objects/behaviour.h"

#include <cstring>

namespace bloomoo::engine {

namespace {
constexpr uint32_t kFail = 0x80004005;       // E_FAIL
constexpr uint32_t kNotInit = 0x800401f0;    // CO_E_NOTINITIALIZED
constexpr uint32_t kInvalid = 0x80070057;    // E_INVALIDARG
constexpr uint32_t kNotImpl = 0x80004001;    // E_NOTIMPL
constexpr uint32_t kDirty = 0x10000000;      // MMIO_DIRTY
constexpr uint32_t kRiff = 0x46464952, kWave = 0x45564157, kFmt = 0x20746d66, kFact = 0x74636166,
                   kData = 0x61746164;
void refuse(const char* what) {
    if (objects::strictMode()) objects::strictCrash(what);
}
bool failed(uint32_t hr) { return (int32_t)hr < 0; }
}  // namespace

uint32_t Mmio::descend(uintptr_t, MmChunk*, const MmChunk*, uint32_t) {
    refuse("mmioDescend (refused: CWaveFile)");
    return 0x104;
}
int32_t Mmio::seek(uintptr_t, int32_t, int) {
    refuse("mmioSeek (refused: CWaveFile)");
    return -1;
}
uint32_t Mmio::close(uintptr_t, uint32_t) {
    refuse("mmioClose (refused: CWaveFile)");
    return 0x104;
}
uint32_t Mmio::advanceFlags(uintptr_t, MmInfo*, uint32_t) {
    refuse("mmioAdvance (refused: CWaveFile::Write 0x100e91f0)");
    return 0x104;
}
uint8_t* Mmio::globalAlloc(uint32_t, uint32_t) {
    refuse("GlobalAlloc (refused: the DirectX SDK wave helpers)");
    return nullptr;
}
void Mmio::globalFree(uint8_t*) { refuse("GlobalFree (refused: the DirectX SDK wave helpers)"); }

// +0 cleared; the RIFF chunk descended into (its id "RIFF", its type "WAVE"); the "fmt " chunk
// found inside (MMIO_FINDCHUNK), at least 16 bytes, its PCMWAVEFORMAT read; tag 1: a new 0x12
// byte format with cbSize 0; else the cbSize word read, a new cbSize + 0x12 bytes, the extra bytes
// read (short: the format deleted); the ascend out of "fmt " (failing: the format deleted)
uint32_t WaveFile::readMmio(Mmio& io) {
    wfx.clear();
    if (io.descend(hmmio, &riff, nullptr, 0) != 0) return kFail;
    if (riff.ckid != kRiff) return kFail;
    if (riff.fccType != kWave) return kFail;
    MmChunk in;
    in.ckid = kFmt;
    if (io.descend(hmmio, &in, &riff, 0x10) != 0) return kFail;
    if (in.cksize < 0x10) return kFail;
    uint8_t pcm[16];
    if (io.read(hmmio, pcm, 0x10) != 0x10) return kFail;
    uint16_t tag;
    std::memcpy(&tag, pcm, 2);
    if (tag == 1) {
        wfx.assign(0x12, 0);
        std::memcpy(wfx.data(), pcm, 16);
    } else {
        uint32_t extra = 0;
        if (io.read(hmmio, &extra, 2) != 2) return kFail;
        uint32_t cb = extra & 0xffff;
        wfx.assign(cb + 0x12, 0);
        std::memcpy(wfx.data(), pcm, 16);
        wfx[0x10] = (uint8_t)cb;
        wfx[0x11] = (uint8_t)(cb >> 8);
        if ((uint32_t)io.read(hmmio, wfx.data() + 0x12, (int32_t)cb) != cb) {
            wfx.clear();
            return kFail;
        }
    }
    if (io.ascend(hmmio, &in, 0) == 0) return 0;
    wfx.clear();
    return kFail;
}

// from memory: the read pointer back to the start. +4 null: CO_E_NOTINITIALIZED. read: the seek to
// the RIFF chunk's data offset + 4, the "data" chunk found inside it; write: a "data" chunk of
// size 0 made, mmioGetInfo into +0x34
uint32_t WaveFile::resetFile(Mmio& io) {
    if (memoryMode) {
        current = 0;
        return 0;
    }
    if (!hmmio) return kNotInit;
    if (flags == 1) {
        if (io.seek(hmmio, (int32_t)(riff.dataOffset + 4), 0) == -1) return kFail;
        ck.ckid = kData;
        if (io.descend(hmmio, &ck, &riff, 0x10) == 0) return 0;
        return kFail;
    }
    ck.ckid = kData;
    ck.cksize = 0;
    if (io.createChunk(hmmio, &ck, 0) != 0) return kFail;
    if (io.getInfo(hmmio, &infoOut) != 0) return kFail;
    return 0;
}

// read: mmioClose (no null test), +4 cleared, +0x90 deleted; write: MMIO_DIRTY set on +0x34
// before the null test; mmioSetInfo, the ascends out of the data and RIFF chunks, the seek to 0,
// the RIFF chunk again, a "fact" chunk found inside gets the dword 0 (its ascend unchecked), the
// RIFF ascend, mmioClose, +4 cleared
uint32_t WaveFile::close(Mmio& io) {
    if (flags == 1) {
        io.close(hmmio, 0);
        hmmio = 0;
        resource.clear();
        return 0;
    }
    infoOut.flags |= kDirty;
    if (!hmmio) return kNotInit;
    if (io.setInfo(hmmio, &infoOut) != 0) return kFail;
    if (io.ascend(hmmio, &ck, 0) != 0) return kFail;
    if (io.ascend(hmmio, &riff, 0) != 0) return kFail;
    io.seek(hmmio, 0, 0);
    if (io.descend(hmmio, &riff, nullptr, 0) != 0) return kFail;
    ck.ckid = kFact;
    if (io.descend(hmmio, &ck, &riff, 0x10) == 0) {
        uint32_t samples = 0;
        io.write(hmmio, &samples, 4);
        io.ascend(hmmio, &ck, 0);
    }
    if (io.ascend(hmmio, &riff, 0) != 0) return kFail;
    io.close(hmmio, 0);
    hmmio = 0;
    return 0;
}

// the RIFF chunk ("WAVE", size 0, MMIO_CREATERIFF), "fmt " of 16 into +8; tag 1 writes 16 bytes,
// any other cbSize + 0x12; the ascend's result becomes the fact chunk's size (0 when it got this
// far); "fact" with the dword -1. every failure E_FAIL
uint32_t WaveFile::writeMmio(const uint8_t* format, Mmio& io) {
    const int32_t minus1 = -1;
    riff.fccType = kWave;
    riff.cksize = 0;
    if (io.createChunk(hmmio, &riff, 0x20) != 0) return kFail;
    ck.ckid = kFmt;
    ck.cksize = 0x10;
    if (io.createChunk(hmmio, &ck, 0) != 0) return kFail;
    uint16_t tag, cb;
    std::memcpy(&tag, format, 2);
    if (tag == 1) {
        if (io.write(hmmio, format, 0x10) != 0x10) return kFail;
    } else {
        std::memcpy(&cb, format + 0x10, 2);
        if (io.write(hmmio, format, cb + 0x12) != cb + 0x12) return kFail;
    }
    MmChunk fact;
    fact.cksize = io.ascend(hmmio, &ck, 0);
    if (fact.cksize != 0) return kFail;
    fact.ckid = kFact;
    if (io.createChunk(hmmio, &fact, 0) != 0) return kFail;
    if (io.write(hmmio, &minus1, 4) != 4) return kFail;
    return io.ascend(hmmio, &fact, 0) != 0 ? kFail : 0;
}

// from memory: E_NOTIMPL; +4 null: CO_E_NOTINITIALIZED; a null count or data: E_INVALIDARG;
// byte by byte into +0x34's buffer, at its write end MMIO_DIRTY and mmioAdvance(MMIO_WRITE)
uint32_t WaveFile::write(uint32_t n, const uint8_t* data, uint32_t* wrote, Mmio& io) {
    if (memoryMode) return kNotImpl;
    if (!hmmio) return kNotInit;
    if (!wrote || !data) return kInvalid;
    *wrote = 0;
    for (uint32_t i = 0; i < n; i++) {
        if (infoOut.next == infoOut.endWrite) {
            infoOut.flags |= kDirty;
            if (io.advanceFlags(hmmio, &infoOut, 1) != 0) return kFail;
        }
        if (!infoOut.next) {
            if (objects::strictMode()) objects::strictCrash("CWaveFile::Write 0x100e9241 (a null I/O buffer)");
            return kFail;
        }
        *infoOut.next++ = data[i];
        ++*wrote;
    }
    return 0;
}

void WaveFile::destroy(Mmio& io) {
    close(io);
    if (!memoryMode) wfx.clear();
}

// +0x7c the mode, +0x80 cleared. read: a null name E_INVALIDARG; the format deleted;
// mmioOpenA(name, 0, MMIO_ALLOCBUF) (no null test); ReadMMIO failing: mmioClose, E_FAIL;
// ResetFile: its result, +0x30 = the data chunk's size. write: mmioOpenA(name, 0, 0x11002) (null
// E_FAIL), WriteMMIO failing: mmioClose, E_FAIL; ResetFile's result. ResetFile failing: E_FAIL
uint32_t WaveFile::open(const char* name, const uint8_t* format, uint32_t mode, Mmio& io) {
    flags = mode;
    memoryMode = false;
    if (mode == 1) {
        if (!name) return kInvalid;
        wfx.clear();
        hmmio = io.open(name, 0x10000);
        if (failed(readMmio(io))) {
            io.close(hmmio, 0);
            return kFail;
        }
        uint32_t r = resetFile(io);
        if (failed(r)) return kFail;
        size = ck.cksize;
        return r;
    }
    hmmio = io.open(name ? name : "", 0x11002);
    if (!hmmio) return kFail;
    if (failed(writeMmio(format, io))) {
        io.close(hmmio, 0);
        return kFail;
    }
    uint32_t r = resetFile(io);
    if (failed(r)) return kFail;
    return r;
}

}
