#pragma once
// little endian byte reader, short reads give zeros
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace bloomoo::engine {
struct VfsFile;
}

namespace bloomoo::formats {

class Reader {
public:
    explicit Reader(const std::string& d) : d_(d) {}
    // over an open CFile (engine::VfsFile, its data the bytes): every read is engine::fileRead, the game's
    // CFile::Read (risp's 0x1001a730 has no count test), seek / skip the file's own place (reader.cpp)
    explicit Reader(engine::VfsFile& f);
    bool onFile() const { return f_ != nullptr; }
    size_t pos() const { return pos_; }
    size_t size() const { return d_.size(); }
    bool ok() const { return !over_; }
    void seek(size_t p) {
        if (f_) return fileSeek(p);
        pos_ = p;
    }
    void skip(size_t n) {
        if (f_) return fileSkip(n);
        pos_ += n;
        if (pos_ > d_.size()) over_ = true;
    }
    uint8_t u8() { return (uint8_t)byte(); }
    int16_t i16() { return (int16_t)(u8() | (u8() << 8)); }
    uint16_t u16() { return (uint16_t)(u8() | (u8() << 8)); }
    uint32_t u32() { uint32_t a = u16(); return a | ((uint32_t)u16() << 16); }
    int32_t i32() { return (int32_t)u32(); }
    std::vector<uint8_t> bytes(size_t n) {
        if (f_) return fileBytes(n);
        std::vector<uint8_t> v;
        if (pos_ < d_.size()) {
            size_t m = std::min(n, d_.size() - pos_);
            v.assign(d_.begin() + pos_, d_.begin() + pos_ + m);
        }
        skip(n);
        v.resize(n, 0);
        return v;
    }
    std::string str(size_t n) {
        auto v = bytes(n);
        return std::string(v.begin(), v.end());
    }
    // the dll's CFile::Read(buf, n) into a buffer of cap bytes (zero where nothing was written): on a file
    // engine::fileRead (risp: a count below 1 is fread's near 4 GB, the rest of the file, the bytes past cap
    // a strict stop); in memory riu's count test (below 1 nothing). a short read sets !ok()
    std::vector<uint8_t> read(int32_t n, size_t cap, const char* fn);

private:
    int byte() {
        if (f_) return fileByte();
        if (pos_ >= d_.size()) { over_ = true; pos_++; return 0; }
        return (unsigned char)d_[pos_++];
    }
    int fileByte();
    std::vector<uint8_t> fileBytes(size_t n);
    void fileSeek(size_t p);
    void fileSkip(size_t n);
    const std::string& d_;
    engine::VfsFile* f_ = nullptr;
    size_t pos_ = 0;
    bool over_ = false;
};

// the reader a loader takes over a file's bytes: on an open CFile through engine::fileRead when the game has its own
// CFile::Read (game().fileRead: risp), else in memory (reader.cpp)
class OpenReader {
public:
    explicit OpenReader(const std::string& data);
    ~OpenReader();
    OpenReader(const OpenReader&) = delete;
    OpenReader& operator=(const OpenReader&) = delete;
    Reader& r() { return *r_; }

private:
    std::unique_ptr<engine::VfsFile> f_;
    std::unique_ptr<Reader> r_;
};

// c string out of a fixed buffer
inline std::string cstr(const std::string& s) {
    size_t z = s.find('\0');
    return z == std::string::npos ? s : s.substr(0, z);
}

}
