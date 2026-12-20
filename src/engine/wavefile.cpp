#include "engine/wavefile.h"

#include "objects/behaviour.h"

#include <cstring>

namespace bloomoo::engine {

namespace {
void refuse(const char* what) {
    if (objects::strictMode()) objects::strictCrash(what);
}

struct RefusedMmio : Mmio {
    uintptr_t open(const std::string&, uint32_t) override {
        refuse("mmioOpenA (refused: the mmio WAVE helpers)");
        return 0;
    }
    uint32_t createChunk(uintptr_t, MmChunk*, uint32_t) override {
        refuse("mmioCreateChunk (refused: the mmio WAVE helpers)");
        return 0x104;
    }
    uint32_t ascend(uintptr_t, MmChunk*, uint32_t) override {
        refuse("mmioAscend (refused: the mmio WAVE helpers)");
        return 0x104;
    }
    int32_t write(uintptr_t, const void*, int32_t) override {
        refuse("mmioWrite (refused: the mmio WAVE helpers)");
        return -1;
    }
    int32_t read(uintptr_t, void*, int32_t) override {
        refuse("mmioRead (refused: the mmio WAVE helpers)");
        return -1;
    }
    uint32_t getInfo(uintptr_t, MmInfo*) override {
        refuse("mmioGetInfo (refused: CWaveFile::Read 0x100e8d70)");
        return 0x104;
    }
    uint32_t advance(uintptr_t, MmInfo*) override {
        refuse("mmioAdvance (refused: CWaveFile::Read 0x100e8d70)");
        return 0x104;
    }
    uint32_t setInfo(uintptr_t, MmInfo*) override {
        refuse("mmioSetInfo (refused: CWaveFile::Read 0x100e8d70)");
        return 0x104;
    }
    uint8_t* globalAllocLock(uint32_t, uint32_t) override {
        refuse("GlobalAlloc / GlobalLock (refused: the chunk copy 0x100efc40)");
        return nullptr;
    }
    void globalUnlockFree(uint8_t*) override { refuse("GlobalUnlock / GlobalFree (refused: the chunk copy 0x100efc40)"); }
};
}

Mmio& refusedMmio() {
    static RefusedMmio m;
    return m;
}

// memory mode (+0x80 set): +0x88 null: 0x800401f0; else *read 0 (when given), n cut so that
// +0x88 + n stays within +0x84 + +0x8c (unsigned), memcpy from +0x88 (the pointer is not
// advanced), *read n, 0. file mode: +4 null: 0x800401f0; a null buffer or read pointer:
// 0x80070057; *read 0; mmioGetInfo; n capped by +0xc and +0xc -= n before the copy; byte by byte,
// mmioAdvance at the end of the I/O buffer (failing, or still at the end: 0x80004005, *read left
// 0); mmioSetInfo; *read n, 0. any failing mmio call: 0x80004005
uint32_t WaveFile::read(uint8_t* buffer, uint32_t n, uint32_t* got, Mmio& io) {
    if (memoryMode) {
        if (current < 0) return 0x800401f0;
        if (got) *got = 0;
        uint32_t cur = (uint32_t)current, size = (uint32_t)memory.size();
        if (cur + n > size) n = size - cur;
        if (n) {
            if (!buffer) {
                if (objects::strictMode()) objects::strictCrash("CWaveFile::Read 0x100e8d70 (memcpy into a null buffer)");
                return 0;
            }
            std::memcpy(buffer, memory.data() + cur, n);
        }
        if (got) *got = n;
        return 0;
    }
    if (!hmmio) return 0x800401f0;
    if (!buffer || !got) return 0x80070057;
    *got = 0;
    MmInfo info;
    if (io.getInfo(hmmio, &info) != 0) return 0x80004005;
    if (n > ck.cksize) n = ck.cksize;
    ck.cksize -= n;
    for (uint32_t i = 0; i < n; i++) {
        if (info.next == info.endRead) {
            if (io.advance(hmmio, &info) != 0) return 0x80004005;
            if (info.next == info.endRead) return 0x80004005;
        }
        buffer[i] = *info.next++;
    }
    if (io.setInfo(hmmio, &info) != 0) return 0x80004005;
    *got = n;
    return 0;
}

// mmioOpenA(name, 0, 0x11002) (MMIO_ALLOCBUF | MMIO_READWRITE | MMIO_CREATE) into *hmmio; null:
// 0xe104. the RIFF chunk: fccType 'WAVE', cksize 0, mmioCreateChunk 0x20 (MMIO_CREATERIFF); the
// "fmt " chunk of 0x10; the tag 1 writes 16 bytes, any other 0x12 + cbSize (the word at +0x10);
// a short write: 0xe104; ascend; the "fact" chunk (cksize 0) with the dword -1 (a short write:
// 0xe104), its ascend: failing 0xe104, else 0. any other failing mmio call: its result
uint32_t waveWriterOpen(const std::string& name, uintptr_t* hmmio, const uint8_t* format, MmChunk* fmt, MmChunk* riff,
                        Mmio& io) {
    const int32_t minus1 = -1;
    *hmmio = io.open(name, 0x11002);
    if (!*hmmio) return 0xe104;
    riff->fccType = 0x45564157;
    riff->cksize = 0;
    if (uint32_t r = io.createChunk(*hmmio, riff, 0x20)) return r;
    fmt->ckid = 0x20746d66;
    fmt->cksize = 0x10;
    if (uint32_t r = io.createChunk(*hmmio, fmt, 0)) return r;
    uint16_t tag, cb;
    std::memcpy(&tag, format, 2);
    if (tag == 1) {
        if (io.write(*hmmio, format, 0x10) != 0x10) return 0xe104;
    } else {
        std::memcpy(&cb, format + 0x10, 2);
        if (io.write(*hmmio, format, cb + 0x12) != cb + 0x12) return 0xe104;
    }
    if (uint32_t r = io.ascend(*hmmio, fmt, 0)) return r;
    MmChunk fact;
    fact.ckid = 0x74636166;
    fact.cksize = 0;
    if (uint32_t r = io.createChunk(*hmmio, &fact, 0)) return r;
    if (io.write(*hmmio, &minus1, 4) != 4) return 0xe104;
    if (io.ascend(*hmmio, &fact, 0) != 0) return 0xe104;
    return 0;
}

// GlobalAlloc(0x42 GHND, the size), GlobalLock: null: 0 (the block leaks); a chunk of the id and
// size made in dst, mmioRead of the size from src, mmioWrite to dst, mmioAscend: 1 when every one
// succeeds, else 0; the block unlocked and freed both ways
int chunkCopy(uintptr_t src, uintptr_t dst, const MmChunk* chunk, Mmio& io) {
    uint8_t* p = io.globalAllocLock(0x42, chunk->cksize);
    if (!p) return 0;
    MmChunk ck;
    ck.ckid = chunk->ckid;
    ck.cksize = chunk->cksize;
    int ok = 0;
    if (io.createChunk(dst, &ck, 0) == 0 && io.read(src, p, (int32_t)chunk->cksize) == (int32_t)chunk->cksize &&
        io.write(dst, p, (int32_t)chunk->cksize) == (int32_t)chunk->cksize && io.ascend(dst, &ck, 0) == 0)
        ok = 1;
    io.globalUnlockFree(p);
    return ok;
}

namespace {
constexpr uint32_t kRiffId = 0x46464952, kWaveId = 0x45564157, kFmtId = 0x20746d66, kDataId = 0x61746164,
                   kFactId = 0x74636166, kDispId = 0x50534944, kPlstId = 0x74736c70;
}

uint32_t waveOpenFile(const std::string& name, uintptr_t* hmmio, uint8_t** pwfx, MmChunk* riff, Mmio& io) {
    *pwfx = nullptr;
    uintptr_t h = io.open(name, 0x10000);
    uint32_t r = 0;
    auto fail = [&](uint32_t code) {
        if (*pwfx) {
            io.globalFree(*pwfx);
            *pwfx = nullptr;
        }
        if (h) io.close(h, 0);
        *hmmio = 0;
        return code;
    };
    if (!h) return fail(0xe100);
    if ((r = io.descend(h, riff, nullptr, 0)) != 0) return fail(r);
    if (riff->ckid != kRiffId || riff->fccType != kWaveId) return fail(0xe101);
    MmChunk fmt;
    fmt.ckid = kFmtId;
    if ((r = io.descend(h, &fmt, riff, 0x10)) != 0) return fail(r);
    if (fmt.cksize < 0x10) return fail(0xe101);
    uint8_t pcm[0x10];
    if (io.read(h, pcm, 0x10) != 0x10) return fail(0xe102);
    uint16_t tag, extra = 0;
    std::memcpy(&tag, pcm, 2);
    if (tag != 1) {
        uint8_t b[2];
        if (io.read(h, b, 2) != 2) return fail(0xe102);
        std::memcpy(&extra, b, 2);
    }
    *pwfx = io.globalAlloc(0, (uint32_t)extra + 0x12);
    if (!*pwfx) return fail(0xe000);
    std::memcpy(*pwfx, pcm, 0x10);
    std::memcpy(*pwfx + 0x10, &extra, 2);
    if (extra != 0 && (uint32_t)io.read(h, *pwfx + 0x12, extra) != extra) return fail(0xe101);
    if ((r = io.ascend(h, &fmt, 0)) != 0) return fail(r);
    *hmmio = h;
    return 0;
}

void waveStartDataRead(uintptr_t* hmmio, MmChunk* ck, const MmChunk* riff, Mmio& io) {
    io.seek(*hmmio, (int32_t)(riff->dataOffset + 4), 0);
    ck->ckid = kDataId;
    io.descend(*hmmio, ck, riff, 0x10);
}

uint32_t waveReadFile(uintptr_t hmmio, uint32_t n, uint8_t* dst, MmChunk* ck, uint32_t* got, Mmio& io) {
    MmInfo info;
    if (io.getInfo(hmmio, &info) != 0) {
        *got = 0;
        return 1;
    }
    if (ck->cksize < n) n = ck->cksize;
    ck->cksize -= n;
    for (uint32_t done = 0; done < n;) {
        if (info.next == info.endRead) {
            if (uint32_t r = io.advance(hmmio, &info)) {
                *got = 0;
                return r;
            }
            if (info.next == info.endRead) {
                *got = 0;
                return 0xe103;
            }
        }
        uint32_t k = (uint32_t)(info.endRead - info.next);
        if (n - done < k) k = n - done;
        std::memcpy(dst + done, info.next, k);
        done += k;
        info.next += k;
    }
    if (uint32_t r = io.setInfo(hmmio, &info)) {
        *got = 0;
        return r;
    }
    *got = n;
    return 0;
}

uint32_t waveCloseReadFile(uintptr_t* hmmio, uint8_t** pwfx, Mmio& io) {
    if (*pwfx) {
        io.globalFree(*pwfx);
        *pwfx = nullptr;
    }
    if (*hmmio) {
        io.close(*hmmio, 0);
        *hmmio = 0;
    }
    return 0;
}

void waveStartDataWrite(uintptr_t* hmmio, MmChunk* ck, MmInfo* info, Mmio& io) {
    ck->ckid = kDataId;
    ck->cksize = 0;
    if (io.createChunk(*hmmio, ck, 0) == 0) io.getInfo(*hmmio, info);
}

uint32_t waveWriteFile(uintptr_t hmmio, uint32_t n, const uint8_t* src, MmChunk*, uint32_t* wrote, MmInfo* info,
                       Mmio& io) {
    *wrote = 0;
    for (uint32_t i = 0; i < n; i++) {
        if (info->next == info->endWrite) {
            info->flags |= 0x10000000;
            if (uint32_t r = io.advanceFlags(hmmio, info, 1)) return r;
        }
        // the SDK's *((BYTE*)pchNext)++ as compiled: the byte is incremented, the pointer stays
        if (!info->next) {
            if (objects::strictMode()) objects::strictCrash("WaveWriteFile 0x100efab0 (a null pchNext)");
            return 0;
        }
        *info->next = src[i];
        *info->next = (uint8_t)(*info->next + 1);
        (*wrote)++;
    }
    return 0;
}

uint32_t waveCloseWriteFile(uintptr_t* hmmio, MmChunk* ck, MmChunk* riff, MmInfo* info, uint32_t samples, Mmio& io) {
    if (!*hmmio) return 0;
    info->flags |= 0x10000000;
    uint32_t r = io.setInfo(*hmmio, info);
    if (r == 0 && (r = io.ascend(*hmmio, ck, 0)) == 0 && (r = io.ascend(*hmmio, riff, 0)) == 0) {
        io.seek(*hmmio, 0, 0);
        r = io.descend(*hmmio, riff, nullptr, 0);
        if (r == 0) {
            ck->ckid = kFactId;
            if (io.descend(*hmmio, ck, riff, 0x10) == 0) {
                io.write(*hmmio, &samples, 4);
                io.ascend(*hmmio, ck, 0);
            }
            r = io.ascend(*hmmio, riff, 0);
        }
    }
    if (*hmmio) {
        io.close(*hmmio, 0);
        *hmmio = 0;
    }
    return r;
}

uint32_t waveLoadFile(const std::string& name, uint32_t* size, uint8_t** pwfx, uint8_t** data, Mmio& io) {
    *data = nullptr;
    *pwfx = nullptr;
    *size = 0;
    uintptr_t h = 0;
    MmChunk riff, ck;
    uint32_t r = waveOpenFile(name, &h, pwfx, &riff, io);
    if (r == 0) {
        io.seek(h, (int32_t)(riff.dataOffset + 4), 0);
        ck.ckid = kDataId;
        r = io.descend(h, &ck, &riff, 0x10);
        if (r == 0) {
            *data = io.globalAlloc(0, ck.cksize);
            if (!*data) {
                r = 0xe000;
            } else {
                uint32_t got = 0;
                r = waveReadFile(h, ck.cksize, *data, &ck, &got, io);
                if (r == 0) {
                    *size = got;
                    if (h) io.close(h, 0);
                    return 0;
                }
            }
        }
    }
    if (*data) {
        io.globalFree(*data);
        *data = nullptr;
    }
    if (*pwfx) {
        io.globalFree(*pwfx);
        *pwfx = nullptr;
    }
    if (h) io.close(h, 0);
    return r;
}

void waveSaveFile(const std::string& name, uint32_t n, uint32_t samples, const uint8_t* pwfx, const uint8_t* src,
                  Mmio& io) {
    uintptr_t h = 0;
    MmChunk ck, riff;
    if (waveWriterOpen(name, &h, pwfx, &ck, &riff, io) != 0) return;
    ck.ckid = kDataId;
    MmInfo info;
    uint32_t wrote = 0;
    if (io.createChunk(h, &ck, 0) == 0 && io.getInfo(h, &info) == 0 &&
        waveWriteFile(h, n, src, &ck, &wrote, &info, io) == 0)
        waveCloseWriteFile(&h, &ck, &riff, &info, samples, io);
}

uint32_t copyDispChunks(uintptr_t* src, MmChunk* ck, const MmChunk* parent, uintptr_t* dst, Mmio& io) {
    uint32_t r = 0;
    if (io.seek(*src, (int32_t)(parent->dataOffset + 4), 0) == -1) {
        r = 0xe102;
    } else {
        uint32_t d = io.descend(*src, ck, parent, 0);
        while (d == 0 && ck->cksize + ck->dataOffset <= parent->cksize + parent->dataOffset) {
            if (ck->ckid == kDispId || ck->ckid == kPlstId) chunkCopy(*src, *dst, ck, io);
            io.ascend(*src, ck, 0);
            d = io.descend(*src, ck, parent, 0);
        }
    }
    io.seek(*src, (int32_t)(parent->dataOffset + 4), 0);
    return r;
}

}
