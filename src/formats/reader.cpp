// formats::Reader over an open CFile (engine::VfsFile): the loaders of a game whose CFile::Read differs from the
// memory reader's read through engine::fileRead (game().fileRead: risp's CFile::Read 0x1001a730, fread with no
// count test)
#include "formats/reader.h"

#include "engine/filemisc.h"
#include "engine/game.h"
#include "objects/behaviour.h"

#include <algorithm>

namespace bloomoo::formats {

namespace {
const std::string kNone;
}

Reader::Reader(engine::VfsFile& f) : d_(f.data ? *f.data : kNone), f_(&f), pos_((size_t)f.pos) {}

int Reader::fileByte() {
    unsigned char c = 0;
    const int32_t got = engine::fileRead(*f_, &c, 1, 1);
    pos_ = (size_t)f_->pos;
    if (got < 1) over_ = true;
    return c;
}

std::vector<uint8_t> Reader::fileBytes(size_t n) {
    // a CFile::Read of n bytes into a buffer of n: fread stops at the end, the rest stays 0
    const size_t rest = pos_ < d_.size() ? d_.size() - pos_ : 0;
    std::vector<uint8_t> v(std::min(n, rest), 0);
    unsigned char none = 0;
    void* buf = v.empty() ? (void*)&none : (void*)v.data();
    const int32_t got = engine::fileRead(*f_, buf, (int32_t)std::min<size_t>(n, 0x7fffffff), v.size());
    pos_ = (size_t)f_->pos;
    if ((size_t)got < n) over_ = true;
    v.resize(n, 0);
    return v;
}

void Reader::fileSeek(size_t p) {
    engine::fileSeek(*f_, (int32_t)p, 0);
    pos_ = (size_t)f_->pos;
}

void Reader::fileSkip(size_t n) {
    // the loaders skip what a Read put in a buffer nothing reads
    (void)fileBytes(n);
}

std::vector<uint8_t> Reader::read(int32_t n, size_t cap, const char* fn) {
    std::vector<uint8_t> v(cap, 0);
    if (f_) {
        // fread past cap writes past the buffer: fileFread stops there (strict) or drops the bytes. a new of 0
        // bytes is still a block (not null)
        unsigned char none = 0;
        void* buf = v.empty() ? (void*)&none : (void*)v.data();
        const int32_t got = engine::fileRead(*f_, buf, n, cap);
        pos_ = (size_t)f_->pos;
        if (got < n) over_ = true;
        return v;
    }
    if (n < 1) return v;
    const size_t rest = pos_ < d_.size() ? d_.size() - pos_ : 0;
    const size_t got = std::min((size_t)n, rest);
    if (got > cap && objects::strictMode()) objects::strictCrash(fn);
    std::copy(d_.begin() + (std::ptrdiff_t)pos_, d_.begin() + (std::ptrdiff_t)(pos_ + std::min(got, cap)), v.begin());
    pos_ += got;
    if (got < (size_t)n) over_ = true;
    return v;
}

OpenReader::OpenReader(const std::string& data) {
    if (engine::game().fileRead) {
        // CFile::Open(name, 0x11 "rb"): binary
        f_ = std::make_unique<engine::VfsFile>();
        f_->data = data;
        r_ = std::make_unique<Reader>(*f_);
    } else {
        r_ = std::make_unique<Reader>(data);
    }
}

OpenReader::~OpenReader() = default;

}
