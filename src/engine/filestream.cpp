#include "engine/filestream.h"

#include "objects/behaviour.h"

#include <cstring>

namespace bloomoo::engine {

int32_t FileStream::Seek(int32_t off, int32_t from) {
    if (from == 0) pos_ = off;
    else if (from == 1) pos_ = (int32_t)((uint32_t)pos_ + (uint32_t)off);
    else if (from == 2) pos_ = length_;
    return pos_;
}

int32_t FileStream::Read(void* buf, int32_t n) {
    // lst 0x100d4c8e..0x100d4c99: lea edx, [ecx + edi]; cmp edx, eax; jl; sub eax, ecx; sub eax, edi
    if (!((int32_t)((uint32_t)pos_ + (uint32_t)n) < length_)) n = (int32_t)((uint32_t)length_ - (uint32_t)pos_ - (uint32_t)n);
    if (n < 0 || pos_ < 0) {
        if (objects::strictMode()) objects::strictCrash("CFile_Stream::Read 0x100d4c80 (memcpy of a negative size)");
        return n;
    }
    std::memcpy(buf, data_ + pos_, (size_t)n);
    pos_ += n;
    return n;
}

}
