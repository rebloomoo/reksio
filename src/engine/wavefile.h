#pragma once
// the mmio WAVE helpers the port has no caller for: CWaveFile::Read, a WAVE writer's open and a
// chunk copy. N and W the same code. every mmio and Global* call goes through Mmio; the port's
// own (refusedMmio) refuses each one (strictCrash under BLOOMOO_STRICT=1, the guard takes the
// call's failure), so nothing touches a file. unreachable in RiKN/RiKwA: N 0x100e8d70,
// 0x100ef8f0, 0x100efc40 (W 0x100e8df0, 0x100ef970, 0x100efcc0) have no reference at all
#include <cstdint>
#include <string>
#include <vector>

namespace bloomoo::engine {

// MMCKINFO: ckid, cksize, fccType, dwDataOffset, dwFlags
struct MmChunk {
    uint32_t ckid = 0, cksize = 0, fccType = 0, dataOffset = 0, flags = 0;
};

// the part of MMIOINFO the helpers use: dwFlags (+0), pchNext (+0x1c), pchEndRead (+0x20),
// pchEndWrite (+0x24)
struct MmInfo {
    uint32_t flags = 0;
    uint8_t* next = nullptr;
    const uint8_t* endRead = nullptr;
    const uint8_t* endWrite = nullptr;
};

// winmm's mmio and kernel32's Global* as the helpers call them; 0 is a null HMMIO
struct Mmio {
    virtual ~Mmio() = default;
    virtual uintptr_t open(const std::string& name, uint32_t flags) = 0;          // mmioOpenA(name, 0, flags)
    virtual uint32_t createChunk(uintptr_t h, MmChunk* ck, uint32_t flags) = 0;  // mmioCreateChunk
    virtual uint32_t ascend(uintptr_t h, MmChunk* ck, uint32_t flags) = 0;       // mmioAscend
    virtual int32_t write(uintptr_t h, const void* p, int32_t n) = 0;            // mmioWrite
    virtual int32_t read(uintptr_t h, void* p, int32_t n) = 0;                   // mmioRead
    virtual uint32_t getInfo(uintptr_t h, MmInfo* info) = 0;                     // mmioGetInfo(h, info, 0)
    virtual uint32_t advance(uintptr_t h, MmInfo* info) = 0;                     // mmioAdvance(h, info, 0)
    virtual uint32_t setInfo(uintptr_t h, MmInfo* info) = 0;                     // mmioSetInfo(h, info, 0)
    virtual uint8_t* globalAllocLock(uint32_t flags, uint32_t n) = 0;            // GlobalLock(GlobalAlloc(flags, n))
    virtual void globalUnlockFree(uint8_t* p) = 0;  // GlobalUnlock(GlobalHandle(p)), GlobalFree(GlobalHandle(p))
    // what CWaveFile's other functions call (wave 9e); each refuses unless overridden
    virtual uint32_t descend(uintptr_t h, MmChunk* ck, const MmChunk* parent, uint32_t flags);  // mmioDescend
    virtual int32_t seek(uintptr_t h, int32_t off, int origin);                                // mmioSeek
    virtual uint32_t close(uintptr_t h, uint32_t flags);                                       // mmioClose
    virtual uint32_t advanceFlags(uintptr_t h, MmInfo* info, uint32_t flags);                  // mmioAdvance(h, info, flags)
    // the DirectX SDK wave helpers (port-rikn): GlobalAlloc(flags, n) as a pointer (GMEM_FIXED) and GlobalFree
    virtual uint8_t* globalAlloc(uint32_t flags, uint32_t n);
    virtual void globalFree(uint8_t* p);
};
// every call refused: strict stops, the guard answers null / MMIOERR_CANNOTWRITE-like failures
Mmio& refusedMmio();

// CWaveFile, N and W the same code. the ctor N 0x100e8a40 / W 0x100e8ac0 clears +0, +4, +0x30,
// +0x80 and +0x90 (the defaults here); the rest of its functions in cwavefile.cpp (wave 9e)
struct WaveFile {
    std::vector<uint8_t> wfx;       // +0 m_pwfx, empty the null pointer
    uintptr_t hmmio = 0;            // +4
    MmChunk ck;                     // +8 (cksize +0xc: the bytes left to read)
    MmChunk riff;                   // +0x1c
    uint32_t size = 0;              // +0x30
    MmInfo infoOut;                 // +0x34
    uint32_t flags = 0;             // +0x7c 1 read, 2 write
    bool memoryMode = false;        // +0x80
    std::vector<uint8_t> memory;    // +0x84 the start, +0x8c the size
    int64_t current = -1;           // +0x88, an offset into memory; -1 the null pointer
    std::vector<uint8_t> resource;  // +0x90, only deleted here

    // CWaveFile::Read N 0x100e8d70 / W 0x100e8df0 (buffer, n, &read)
    uint32_t read(uint8_t* buffer, uint32_t n, uint32_t* got, Mmio& io = refusedMmio());
    // ReadMMIO N 0x100e8ab0 / W 0x100e8b30
    uint32_t readMmio(Mmio& io = refusedMmio());
    // ResetFile N 0x100e8ca0 / W 0x100e8d20
    uint32_t resetFile(Mmio& io = refusedMmio());
    // Close N 0x100e8f30 / W 0x100e8fb0
    uint32_t close(Mmio& io = refusedMmio());
    // WriteMMIO N 0x100e9090 / W 0x100e9110 (the WAVEFORMATEX bytes)
    uint32_t writeMmio(const uint8_t* format, Mmio& io = refusedMmio());
    // Write N 0x100e91f0 / W 0x100e9270 (n, data, &wrote)
    uint32_t write(uint32_t n, const uint8_t* data, uint32_t* wrote, Mmio& io = refusedMmio());
    // the dtor's body N 0x100e92c0 / W 0x100e9340: Close, then m_pwfx deleted when not from memory
    void destroy(Mmio& io = refusedMmio());
    // Open N 0x100e92f0 / W 0x100e9370 (name or null, the WAVEFORMATEX bytes, 1 read / 2 write)
    uint32_t open(const char* name, const uint8_t* format, uint32_t mode, Mmio& io = refusedMmio());
};

// the writer's open N 0x100ef8f0 / W 0x100ef970 (name, &hmmio, format, &fmtChunk, &riffChunk);
// format is the WAVEFORMATEX bytes (the tag at +0, cbSize at +0x10)
uint32_t waveWriterOpen(const std::string& name, uintptr_t* hmmio, const uint8_t* format, MmChunk* fmt, MmChunk* riff,
                        Mmio& io = refusedMmio());

// the chunk copy N 0x100efc40 / W 0x100efcc0 (src, dst, &chunk)
int chunkCopy(uintptr_t src, uintptr_t dst, const MmChunk* chunk, Mmio& io = refusedMmio());

// port-rikn: the rest of the DirectX SDK wave helpers linked into the dll (N 0x100ef510 .. 0x100eff80, W 0x80 up,
// the same code), each from the REA decompile and the W listings of the rikwa ledger's seeded session. none has a
// caller in either dll (seeded gap code; 0x100ef510, 0x100ef780, 0x100efab0, 0x100efb30 only from the others)
// WaveOpenFile N 0x100ef510 (name, &hmmio, &pwfx, &riff): mmioOpenA(name, 0, MMIO_ALLOCBUF) (null: 0xe100); the
// RIFF descended (WAVE), "fmt " found (MMIO_FINDCHUNK), at least 16 bytes: the PCMWAVEFORMAT read (short: 0xe102);
// tag 1: cbExtra 0, else read 2 more bytes; pwfx = GlobalAlloc(0, cbExtra + 0x12) (null: 0xe000), the 16 bytes,
// cbExtra, its extra bytes (short: 0xe101); mmioAscend; 0 with the handle. every failure (0xe101 for a chunk not
// found or too short, else the call's code): pwfx freed and nulled, the file closed, the handle 0. the two seeds
// N 0x100ef603 and 0x100ef66f are its error tails
uint32_t waveOpenFile(const std::string& name, uintptr_t* hmmio, uint8_t** pwfx, MmChunk* riff,
                      Mmio& io = refusedMmio());
// WaveStartDataRead N 0x100ef730 (&hmmio, &ck, &riff): mmioSeek(riff +0xc + 4, SEEK_SET), "data" descended with
// MMIO_FINDCHUNK; nothing returned (void)
void waveStartDataRead(uintptr_t* hmmio, MmChunk* ck, const MmChunk* riff, Mmio& io = refusedMmio());
// WaveReadFile N 0x100ef780 (hmmio, n, dst, &ck, &got): mmioGetInfo failing: 1; n cut to ck +4, ck +4 -= n; the
// buffer walked with mmioAdvance (an error: its code, got 0; nothing more to read: 0xe103, got 0); mmioSetInfo:
// its code, got 0; else 0 and got = n
uint32_t waveReadFile(uintptr_t hmmio, uint32_t n, uint8_t* dst, MmChunk* ck, uint32_t* got, Mmio& io = refusedMmio());
// WaveCloseReadFile N 0x100ef8a0 (&hmmio, &pwfx): pwfx freed and nulled, the file closed and 0; returns 0
uint32_t waveCloseReadFile(uintptr_t* hmmio, uint8_t** pwfx, Mmio& io = refusedMmio());
// WaveStartDataWrite N 0x100efa60 (&hmmio, &ck, &info): ck "data", size 0, mmioCreateChunk, then mmioGetInfo
void waveStartDataWrite(uintptr_t* hmmio, MmChunk* ck, MmInfo* info, Mmio& io = refusedMmio());
// WaveWriteFile N 0x100efab0 (hmmio, n, src, &ck, &wrote, &info): wrote = 0; per byte: at pchEndWrite the dirty
// flag 0x10000000 and mmioAdvance(MMIO_WRITE) (an error: returned); then the byte stored at pchNext and that byte
// incremented, pchNext never moved (the listing W 0x100efb7a..0x100efb7f), wrote + 1. 0 at the end
uint32_t waveWriteFile(uintptr_t hmmio, uint32_t n, const uint8_t* src, MmChunk* ck, uint32_t* wrote, MmInfo* info,
                       Mmio& io = refusedMmio());
// WaveCloseWriteFile N 0x100efb30 (&hmmio, &ck, &riff, &info, samples): a null handle: 0. the dirty flag,
// mmioSetInfo, ascend ck, ascend riff, seek 0, riff descended again, "fact" found: the 4 sample bytes written and
// ascended; riff ascended; the first failing call's code (else the last ascend's); the file closed, the handle 0
uint32_t waveCloseWriteFile(uintptr_t* hmmio, MmChunk* ck, MmChunk* riff, MmInfo* info, uint32_t samples,
                            Mmio& io = refusedMmio());
// WaveLoadFile N 0x100efd50 (name, &size, (unused), &pwfx, &data): data = 0, pwfx = 0, size = 0; WaveOpenFile;
// the "data" chunk (as WaveStartDataRead); data = GlobalAlloc(0, its size) (null: 0xe000); WaveReadFile of all
// of it: size = what it read. a failure frees data and pwfx (nulled). the file closed when open
uint32_t waveLoadFile(const std::string& name, uint32_t* size, uint8_t** pwfx, uint8_t** data, Mmio& io = refusedMmio());
// WaveSaveFile N 0x100efe90 (name, n, samples, pwfx, src): the writer's open (waveWriterOpen); "data" made,
// mmioGetInfo, WaveWriteFile, WaveCloseWriteFile; nothing returned, the handle left open on a failure
void waveSaveFile(const std::string& name, uint32_t n, uint32_t samples, const uint8_t* pwfx, const uint8_t* src,
                  Mmio& io = refusedMmio());
// the chunk walk N 0x100eff80 (&src, &ck, &parent, &dst): seek parent +0xc + 4 (-1: 0xe102, else 0); each child
// chunk descended while inside the parent: "DISP" and "plst" copied (chunkCopy), ascended; then the seek again
uint32_t copyDispChunks(uintptr_t* src, MmChunk* ck, const MmChunk* parent, uintptr_t* dst, Mmio& io = refusedMmio());

}
