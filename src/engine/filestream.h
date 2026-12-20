#pragma once
// CFile_Stream: a CFile over memory (N and W the same code). +0x2c the data, +0x30 the length,
// +0x34 the position. both ctors (CFile_Stream(char*, int) N 0x100d4bf0 / W 0x100d4c70 and the
// copy ctor N 0x100d4b00 / W 0x100d4b80, memberwise) are only in the export table: nothing in
// either dll or exe makes one
#include <cstdint>
#include <string>

namespace bloomoo::engine {

class FileStream {
public:
    // N 0x100d4bf0: CFile::CFile, then +0x2c the data and +0x30 the length. +0x34 is not
    // written: the position is what operator new's memory held, 0 here
    FileStream(const char* data, int32_t length) : data_(data), length_(length) {}

    // the CFile part (CFile() N 0x100f5080: +0x10 0, +0x14 the name CXString "", +0x24 0, +0x28
    // the window 0). CFile::getWindow N 0x100160e0 / W 0x10016190: +0x28; CFile::GetFileName N
    // 0x10016100 / W 0x100161a0: +0x20, the name's buffer. unreachable in RiKN/RiKwA: no
    // reference but the export table
    void* getWindow() const { return nullptr; }
    const char* GetFileName() const { return fileName_.c_str(); }

    // Length N 0x100d4ab0, Tell 0x100d4ac0
    int32_t Length() const { return length_; }
    int32_t Tell() const { return pos_; }
    // GetHandle 0x100d4ad0: null
    void* GetHandle() const { return nullptr; }
    // eof 0x100d4ae0: the position equals the length (not past it)
    bool eof() const { return pos_ == length_; }
    // Seek 0x100d4c30: 0 sets, 1 adds, 2 goes to the end, any other leaves it; the position
    int32_t Seek(int32_t off, int32_t from);
    // Read 0x100d4c80: when pos + n >= length, n becomes (length - pos) - n (0 for a read that
    // ends exactly at the end, negative past it); memcpy(buf, data + pos, n), pos += n, n back.
    // a negative n is a memcpy of near 4 GB: nothing copied, the position left, strictCrash
    int32_t Read(void* buf, int32_t n);
    // GetLine 0x100d4cd0 (`ret 8`): nothing; getLine 0x100d4ce0: ""
    void GetLine(char*, int32_t) {}
    std::string getLine() const { return ""; }

private:
    const char* data_;
    int32_t length_;
    int32_t pos_ = 0;
    std::string fileName_;
};

}
