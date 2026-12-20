#pragma once
// CSelfExtract: the "SFX01" package INTERNET^EXTRACT unpacks, and the COgg ".wav" fix-up
#include <cstdint>
#include <string>
#include <vector>

namespace bloomoo::objects {

// CSelfExtractInfo 0x10005ecf
struct SelfExtractInfo {
    std::string filename;
    uint32_t fileLength = 0, compressionLength = 0, dataOffset = 0;
    uint8_t compressionType = 0;  // 1 zlib, 2 stored
    // GetFileLength N 0x100d8a80 (+8), GetCompressionLength N 0x100d8a90 (+0xc), W 0x100d8b00 /
    // 0x100d8b10
    uint32_t getFileLength() const { return fileLength; }
    uint32_t getCompressionLength() const { return compressionLength; }
    // GetCompressionType N 0x100d8aa0 / W 0x100d8b20: the byte +0x10. unreachable in RiKN/RiKwA:
    // its caller CSelfExtract::CreateArchive N 0x100d81e0 is export only
    uint8_t getCompressionType() const { return compressionType; }
};

// FindFirstFileA / FindNextFileA / FindClose as AddDirectory calls them: each found name and
// whether its attribute has the directory bit (0x10)
struct SelfExtractFinder {
    virtual ~SelfExtractFinder() = default;
    struct Found {
        std::string name;
        bool directory = false;
    };
    // false: INVALID_HANDLE_VALUE
    virtual bool find(const std::string& pattern, std::vector<Found>& out) = 0;
};
// every search refused: strict stops, the guard is INVALID_HANDLE_VALUE
SelfExtractFinder& refusedSelfExtractFinder();

class SelfExtract {
public:
    // ctor 0x10001f7d: the package's file name
    explicit SelfExtract(std::string file) : file_(std::move(file)) {}
    // CSelfExtract() N 0x100d73c0 / W 0x100d7440: the vtable, +4 CXString(""), +0x14 a new
    // CXArray(0x65, 0.75) (0 when new fails)
    SelfExtract() = default;
    const std::string& fileName() const { return file_; }
    // ReadTOC 0x100077d9: "SFX01", u32 count, then per entry u8 type, u32 file length,
    // u32 packed length, the packed bytes, u32 name length, the name (the entry's start is
    // its data offset)
    bool readTOC();
    // ExtractOne 0x10002185 / ExtractFiles 0x10003021
    bool extractOne(int i, std::string dir);
    void extractFiles(const std::string& dir);
    const std::vector<SelfExtractInfo>& toc() const { return toc_; }
    // AddDirectory(CXString dir) N 0x100d7f10 / W 0x100d7f90: a dir of length above 0 whose last
    // character is not '\\' gets one appended; FindFirstFileA(dir + "*.*") (0x1019d1d8); each name
    // whose last character is not '.': a folder (attribute 0x10), AddDirectory(dir + name); a file,
    // a new CSelfExtractInfo with SetFilename(dir + name) appended to +0x14 (vt 0x2c). unreachable in
    // RiKN/RiKwA: its only callers are itself and CreateArchive (export only, the CSelfExtract
    // chain of run 4)
    void addDirectory(std::string dir, SelfExtractFinder& find = refusedSelfExtractFinder());

    // CreateArchive 0x100057b8 for tests: the same layout, every entry stored (type 2) or
    // zlib packed (type 1)
    static std::string build(const std::vector<std::pair<std::string, std::string>>& files, uint8_t type);

private:
    std::string file_;
    std::vector<SelfExtractInfo> toc_;  // +0x14
};

// COgg 0x100e9a60 (engine/oggglue.h): an ogg vorbis file decoded into a 16 bit pcm wav through
// CWaveFile; every crt, vorbisfile and mmio call refused, so nothing is written
void oggToWav(const std::string& src, const std::string& dst);

}
