#pragma once
// COgg, the engine's glue over the statically linked libvorbisfile (N and W the same code, listings
// and decompiles masked equal): the ogg to wav decoder N 0x100e9a60 / W 0x100e9ae0 and the oggenc
// launcher N 0x100e9810 / W 0x100e9890. COgg's two vtable-only bodies (N 0x100e97f0 / 0x100e9800,
// W 0x100e9870 / 0x100e9880: the vtable 0x1019d61c stored, nothing else) have no port type. every
// crt, vorbisfile and Win32 call goes through OggIo, CWaveFile's mmio through Mmio; the ports of
// both refuse each call (strictCrash under BLOOMOO_STRICT=1, the guard takes the call's failure).
// unreachable in RiKN/RiKwA: the decoder's only caller is CSelfExtract::ExtractOne 0x100d7ca3
// (INTERNET^EXTRACT, no INTERNET element in either game), the launcher has no caller but its ILT
// stub, which nothing references
#include "engine/wavefile.h"

#include <cstdint>
#include <string>

namespace bloomoo::engine {

// vorbis_info as the glue reads it: channels (+4), rate (+8)
struct VorbisInfoView {
    int32_t channels = 0;
    int32_t rate = 0;
};
// vorbis_comment as the glue reads it: user_comments (+0, null ended), vendor (+0xc)
struct VorbisCommentView {
    const char* const* userComments = nullptr;
    const char* vendor = nullptr;
};

struct OggIo {
    virtual ~OggIo() = default;
    // the crt
    virtual void* fopen(const std::string& name, const char* mode) = 0;
    virtual size_t fread(void* p, size_t size, size_t n, void* f) = 0;
    virtual size_t fwrite(const void* p, size_t size, size_t n, void* f) = 0;
    virtual int fseek(void* f, long off, int whence) = 0;
    virtual long ftell(void* f) = 0;
    virtual int fclose(void* f) = 0;
    virtual void eprint(const std::string& text) = 0;  // fprintf(stderr, ...), the text formatted
    virtual void print(const std::string& text) = 0;   // printf(...), the text formatted
    // libvorbisfile on the decoder's OggVorbis_File
    virtual int ovOpen(void* f) = 0;                      // ov_open 0x101321d0 (f, &vf, null, 0)
    virtual const VorbisCommentView* ovComment() = 0;     // ov_comment 0x101310e0 (&vf, -1)
    virtual const VorbisInfoView* ovInfo() = 0;           // ov_info 0x101310b0 (&vf, -1)
    virtual int64_t ovPcmTotal() = 0;                     // ov_pcm_total 0x1012fe20 (&vf, -1)
    virtual long ovRead(uint8_t* buf, int len, int bigEndian, int word, int sgned, int* section) = 0;  // ov_read 0x10131120
    virtual int ovClear() = 0;                            // ov_clear 0x1012fb40
    // the launcher
    virtual uint32_t moduleFileName(char* buf, uint32_t size) = 0;  // GetModuleFileNameA(null, buf, size)
    virtual intptr_t spawnl(int mode, const std::string& path, const std::string& arg) = 0;  // _spawnl(mode, path, arg, null)
};
// every call refused: strict stops, the guard answers null, 0 or -1
OggIo& refusedOgg();

// the decoder (src, dst): true when the input was an ogg stream
bool oggDecodeToWav(const std::string& src, const std::string& dst, OggIo& io = refusedOgg(),
                    Mmio& mmio = refusedMmio());

// the launcher (src, dst): oggenc.exe next to the module, run with ` "src" -o "dst"`
void oggEncodeLaunch(const std::string& src, const std::string& dst, OggIo& io = refusedOgg());

}
