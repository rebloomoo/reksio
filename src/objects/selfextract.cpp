#include "objects/selfextract.h"

#include "engine/oggglue.h"
#include "engine/paths.h"
#include "objects/behaviour.h"
#include "platform/vfs.h"

#include <zlib.h>

#include <cstring>

namespace bloomoo::objects {

namespace {
uint32_t rd32(const std::string& d, size_t o) {
    uint32_t v = 0;
    for (int i = 0; i < 4; i++) v |= (uint32_t)(uint8_t)(o + i < d.size() ? d[o + i] : 0) << (8 * i);
    return v;
}
void put32(std::string& s, uint32_t v) {
    for (int i = 0; i < 4; i++) s += (char)(v >> (8 * i) & 0xff);
}
// CFile::Open(null window, name, mode) resolves through CPath::resolveFileName
std::string path(const std::string& name) { return engine::resolveFile(name, ""); }

}

SelfExtractFinder& refusedSelfExtractFinder() {
    struct Refused : SelfExtractFinder {
        bool find(const std::string&, std::vector<Found>&) override {
            if (strictMode()) strictCrash("FindFirstFileA (refused: CSelfExtract::AddDirectory 0x100d7f10)");
            return false;
        }
    };
    static Refused r;
    return r;
}

void SelfExtract::addDirectory(std::string dir, SelfExtractFinder& find) {
    if (!dir.empty() && dir.back() != '\\') dir += '\\';
    std::vector<SelfExtractFinder::Found> found;
    if (!find.find(dir + "*.*", found)) return;
    for (const auto& f : found) {
        // GetAt(len - 1): an empty name reads the byte before its buffer
        if (f.name.empty()) {
            if (strictMode()) strictCrash("CSelfExtract::AddDirectory 0x100d7f10 (GetAt(-1) of an empty name)");
            continue;
        }
        if (f.name.back() == '.') continue;
        if (f.directory) {
            addDirectory(dir + f.name, find);
        } else {
            // CSelfExtractInfo() 0x10005ecf: +4, +8, +0xc 0, +0x10 the type 1, +0x14 ""
            SelfExtractInfo info;
            info.compressionType = 1;
            info.filename = dir + f.name;  // SetFilename 0x100037a6: +0x14
            toc_.push_back(info);
        }
    }
}

bool SelfExtract::readTOC() {
    // Open(0, file, 0x11) != 0: false, the CFile left behind
    auto data = platform::vfs().read(path(file_));
    if (!data) return false;
    const std::string& d = *data;
    // Length(), then five bytes against "SFX01" (6 compared, the sixth is the zeroed byte
    // after the buffer)
    if (d.size() < 5 || d.compare(0, 5, "SFX01") != 0) return false;
    size_t pos = 5;
    int count = (int)rd32(d, pos);
    pos += 4;
    for (int i = 0; i < count; i++) {
        SelfExtractInfo e;
        e.dataOffset = (uint32_t)pos;  // Tell() before the entry
        e.compressionType = pos < d.size() ? (uint8_t)d[pos] : 0;
        e.fileLength = rd32(d, pos + 1);
        e.compressionLength = rd32(d, pos + 5);
        pos += 9 + (size_t)e.compressionLength;  // Seek(packed length, SEEK_CUR)
        uint32_t n = rd32(d, pos);
        pos += 4;
        // read into a zeroed 0x104 byte buffer; a longer name runs over the stack
        if (n > 0x104) {
            if (strictMode()) strictCrash("CSelfExtract::ReadTOC 0x100d75a0");
            n = 0x104;
        }
        std::string name = pos < d.size() ? d.substr(pos, n) : "";
        pos += n;
        size_t z = name.find('\0');
        if (z != std::string::npos) name.resize(z);  // CXString(char*)
        e.filename = name;
        toc_.push_back(e);
    }
    return true;
}

bool SelfExtract::extractOne(int i, std::string dir) {
    if (i >= (int)toc_.size()) return false;
    const SelfExtractInfo& e = toc_[(size_t)i];
    if (dir.empty() || dir.back() != '\\') dir += '\\';
    std::string out = dir + e.filename;
    auto data = platform::vfs().read(path(file_));
    if (!data) return false;
    // MakeSureDirectoryPathExists on the target's folder
    {
        std::string t = path(out);
        size_t s = t.rfind('/');
        if (s != std::string::npos) platform::vfs().putDir(t.substr(0, s));
    }
    // Open(0, dir + name, 0x16): the target is created empty first
    if (!platform::vfs().write(path(out), "")) return false;
    const std::string& d = *data;
    size_t off = e.dataOffset;
    uint8_t type = off < d.size() ? (uint8_t)d[off] : 0;
    uLongf fileLength = rd32(d, off + 1);
    uint32_t packed = rd32(d, off + 5);
    std::string src = off + 9 < d.size() ? d.substr(off + 9, packed) : "";
    src.resize(packed);
    std::string body;
    if (type == 1) {
        // uncompress (zlib 1.2.3 0x10127910) into a buffer of the file length; the written
        // length is what it reports (unchanged when it fails)
        std::string buf(fileLength, '\0');
        uLongf got = fileLength;
        if (uncompress((Bytef*)buf.data(), &got, (const Bytef*)src.data(), packed) == Z_OK) fileLength = got;
        buf.resize(fileLength);
        body = buf;
    } else if (type == 2) {
        // stored: a copy of the packed bytes, written for the file length
        body = src;
        body.resize(fileLength);
    } else {
        // no buffer: fwrite from null for the file length
        if (fileLength > 0 && strictMode()) strictCrash("CSelfExtract::ExtractOne 0x100d78f0");
    }
    platform::vfs().write(path(out), body);
    // a ".wav" in the name is an ogg: decoded to dir\temp.wav, copied back over the file,
    // the temporary deleted
    if (e.filename.find(".wav") != std::string::npos) {
        std::string tmp = dir + "temp.wav";
        oggToWav(out, tmp);
        if (auto t = platform::vfs().read(path(tmp))) platform::vfs().write(path(out), *t);
        platform::vfs().remove(path(tmp));
    }
    return true;
}

void SelfExtract::extractFiles(const std::string& dir) {
    for (int i = 0; i < (int)toc_.size(); i++) extractOne(i, dir);
}

std::string SelfExtract::build(const std::vector<std::pair<std::string, std::string>>& files, uint8_t type) {
    std::string s = "SFX01";
    put32(s, (uint32_t)files.size());
    for (auto& [name, body] : files) {
        std::string packed = body;
        if (type == 1) {
            uLongf n = compressBound(body.size());
            packed.assign(n, '\0');
            compress((Bytef*)packed.data(), &n, (const Bytef*)body.data(), body.size());
            packed.resize(n);
        }
        s += (char)type;
        put32(s, (uint32_t)body.size());
        put32(s, (uint32_t)packed.size());
        s += packed;
        put32(s, (uint32_t)name.size());
        s += name;
    }
    return s;
}

// COgg 0x100e9a60 (engine/oggglue): its crt, vorbisfile and mmio calls refused
void oggToWav(const std::string& src, const std::string& dst) { engine::oggDecodeToWav(src, dst); }

}
