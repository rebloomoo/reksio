#include "engine/oggglue.h"

#include "objects/behaviour.h"

#include <cstdio>
#include <cstring>
#include <vector>

namespace bloomoo::engine {

namespace {
void refuse(const char* what) {
    if (objects::strictMode()) objects::strictCrash(what);
}
// a crash of the dll: strict stops, the guard returns
void crash(const char* what) {
    if (objects::strictMode()) objects::strictCrash(what);
}

struct RefusedOgg : OggIo {
    void* fopen(const std::string&, const char*) override {
        refuse("fopen (refused: COgg)");
        return nullptr;
    }
    size_t fread(void*, size_t, size_t, void*) override {
        refuse("fread (refused: COgg)");
        return 0;
    }
    size_t fwrite(const void*, size_t, size_t, void*) override {
        refuse("fwrite (refused: COgg)");
        return 0;
    }
    int fseek(void*, long, int) override {
        refuse("fseek (refused: COgg)");
        return -1;
    }
    long ftell(void*) override {
        refuse("ftell (refused: COgg)");
        return -1;
    }
    int fclose(void*) override {
        refuse("fclose (refused: COgg)");
        return -1;
    }
    void eprint(const std::string&) override { refuse("fprintf(stderr) (refused: COgg)"); }
    void print(const std::string&) override { refuse("printf (refused: COgg)"); }
    int ovOpen(void*) override {
        refuse("ov_open 0x101321d0 (libvorbisfile, not ported)");
        return -1;
    }
    const VorbisCommentView* ovComment() override {
        refuse("ov_comment 0x101310e0 (libvorbisfile, not ported)");
        return nullptr;
    }
    const VorbisInfoView* ovInfo() override {
        refuse("ov_info 0x101310b0 (libvorbisfile, not ported)");
        return nullptr;
    }
    int64_t ovPcmTotal() override {
        refuse("ov_pcm_total 0x1012fe20 (libvorbisfile, not ported)");
        return -1;
    }
    long ovRead(uint8_t*, int, int, int, int, int*) override {
        refuse("ov_read 0x10131120 (libvorbisfile, not ported)");
        return 0;
    }
    int ovClear() override {
        refuse("ov_clear 0x1012fb40 (libvorbisfile, not ported)");
        return 0;
    }
    uint32_t moduleFileName(char* buf, uint32_t size) override {
        refuse("GetModuleFileNameA (refused: the oggenc launcher 0x100e9810)");
        if (size) buf[0] = 0;
        return 0;
    }
    intptr_t spawnl(int, const std::string&, const std::string&) override {
        refuse("_spawnl (refused: the oggenc launcher 0x100e9810)");
        return -1;
    }
};

std::string fmt(const char* f, const char* s) {
    char b[1100];
    std::snprintf(b, sizeof b, f, s ? s : "(null)");
    return b;
}
}  // namespace

OggIo& refusedOgg() {
    static RefusedOgg o;
    return o;
}

// fopen(src, "rb"), fopen(dst, "wb") (no null tests), the CWaveFile and the WAVEFORMATEX on the
// stack zeroed; ov_open below 0: "Input does not appear to be an Ogg bitstream.", the dtor, false
// (neither FILE closed). else each user comment to stderr, the source name to stdout, the
// channels and rate, the length (the low dword of ov_pcm_total, as %ld), the vendor; ov_read(0x1000
// into the buffer 0x1024b290, little endian, 16 bit, signed) until 0, holes (below 0) skipped,
// the rest written to dst; dst closed. the format: tag 1, the channels' word, the rate, channels *
// rate * 2, the word (channels * 2), 16 bits, cbSize 0. dst read back whole (fseek end, ftell,
// fseek 0, operator new, fread(buf, n, 1)) and closed, then CWaveFile::Open(dst, format, write),
// Write(n, buf, &written), Close; ov_clear, fclose(src) and fclose of the read-back FILE a second
// time; the buffer is not freed; the dtor, true
bool oggDecodeToWav(const std::string& src, const std::string& dst, OggIo& io, Mmio& mmio) {
    static uint8_t buffer[0x1000];  // 0x1024b290
    int section = 0;
    void* fin = io.fopen(src, "rb");
    void* fout = io.fopen(dst, "wb");
    WaveFile wave;
    uint8_t wfx[18]{};
    if (io.ovOpen(fin) < 0) {
        io.eprint("Input does not appear to be an Ogg bitstream.\n");
        wave.destroy(mmio);
        return false;
    }
    const VorbisCommentView* vc = io.ovComment();
    const VorbisInfoView* vi = io.ovInfo();
    if (!vc || !vi) {
        crash("COgg 0x100e9b5e (ov_comment / ov_info null)");
        return false;
    }
    for (const char* const* p = vc->userComments; p && *p; p++) io.eprint(fmt("%s\n", *p));
    io.print(fmt("%s\n", src.c_str()));
    char text[128];
    std::snprintf(text, sizeof text, "\nBitstream is %d channel, %ldHz\n", vi->channels, (long)vi->rate);
    io.eprint(text);
    std::snprintf(text, sizeof text, "\nDecoded length: %ld samples\n", (long)(int32_t)io.ovPcmTotal());
    io.eprint(text);
    vc = io.ovComment();
    if (!vc) {
        crash("COgg 0x100e9bf8 (ov_comment null)");
        return false;
    }
    io.eprint(fmt("Encoded by: %s\n\n", vc->vendor));
    for (;;) {
        long n = io.ovRead(buffer, 0x1000, 0, 2, 1, &section);
        if (n == 0) break;
        if (n < 0) continue;
        io.fwrite(buffer, 1, (size_t)n, fout);
    }
    io.fclose(fout);
    const uint16_t ch = (uint16_t)vi->channels;
    const uint32_t rate = (uint32_t)vi->rate;
    const uint32_t avg = (uint32_t)ch * rate * 2u;
    const uint16_t align = (uint16_t)(ch * 2u);
    const uint16_t tag = 1, bitsPer = 16;
    std::memcpy(wfx + 0, &tag, 2);
    std::memcpy(wfx + 2, &ch, 2);
    std::memcpy(wfx + 4, &rate, 4);
    std::memcpy(wfx + 8, &avg, 4);
    std::memcpy(wfx + 12, &align, 2);
    std::memcpy(wfx + 14, &bitsPer, 2);
    void* f = io.fopen(dst, "rb");
    io.fseek(f, 0, 2);
    long size = io.ftell(f);
    io.fseek(f, 0, 0);
    if (size < 0) {
        crash("COgg 0x100e9cc6 (operator new of ftell's -1)");
        return false;
    }
    std::vector<uint8_t> data((size_t)size);
    io.fread(data.data(), (size_t)size, 1, f);
    io.fclose(f);
    uint32_t written = 0;
    wave.open(dst.c_str(), wfx, 2, mmio);
    wave.write((uint32_t)size, data.data(), &written, mmio);
    wave.close(mmio);
    io.ovClear();
    io.fclose(fin);
    io.fclose(f);
    wave.destroy(mmio);
    return true;
}

// the module's path cut at its last backslash (none: the dll writes through null), "\oggenc.exe"
// appended; the command ` "` + src + `"` + ` -o ` + `"` + dst + `"` in a 0x400 byte buffer (longer
// runs off the stack); _spawnl(_P_WAIT, path, command, null), its result unread
void oggEncodeLaunch(const std::string& src, const std::string& dst, OggIo& io) {
    char path[0x400]{};
    io.moduleFileName(path, 0x104);
    char* slash = std::strrchr(path, '\\');
    if (!slash) {
        crash("the oggenc launcher 0x100e9893 (strrchr found no backslash: a write through null)");
        return;
    }
    *slash = 0;
    std::string exe = std::string(path) + "\\oggenc.exe";
    std::string cmd = " \"" + src + "\"" + " -o " + "\"" + dst + "\"";
    if (cmd.size() + 1 > 0x400) {
        crash("the oggenc launcher 0x100e9810 (the command past its 0x400 byte buffer)");
        return;
    }
    io.spawnl(0, exe, cmd);
}

}
