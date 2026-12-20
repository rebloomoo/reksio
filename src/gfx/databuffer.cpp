#include "gfx/databuffer.h"

#include "objects/behaviour.h"

#include <algorithm>
#include <cstring>

namespace bloomoo::gfx {

DataBuffer::DataBuffer(int n, int s) : count(n), size(s) {
    // new[count * size]: the bytes are the heap's (0 here)
    data.assign((size_t)std::max(0, n * s), 0);
}

DataBuffer::DataBuffer(const uint8_t* src, int n, int s) : DataBuffer(n, s) {
    if (src && !data.empty()) std::memcpy(data.data(), src, data.size());
}

std::unique_ptr<DataBuffer> DataBuffer::clone() const {
    auto r = std::make_unique<DataBuffer>(data.data(), count, size);
    r->cursor = cursor;
    if (backup) r->backup = *backup;
    return r;
}

DataBuffer2Dim::DataBuffer2Dim(int w_, int h_, int bpp) : DataBuffer(w_ * h_, bpp), w(w_), h(h_) {}

DataBuffer2Dim::DataBuffer2Dim(const uint8_t* src, int w_, int h_, int bpp)
    : DataBuffer(src, w_ * h_, bpp), w(w_), h(h_) {}

void DataBuffer2Dim::at(int x, int y) { cursor = (size_t)((w * y + x) * size); }
void DataBuffer2Dim::nextLine() { cursor += (size_t)(w * size); }
void DataBuffer2Dim::prevLine() { cursor -= (size_t)(w * size); }

std::unique_ptr<DataBuffer> DataBuffer2Dim::clone() const {
    // the two ints land past the 0x24 bytes CDataBuffer::clone allocated
    if (objects::strictMode()) objects::strictCrash("CDataBuffer2Dim::clone 0x1002a660 (writes past the CDataBuffer block)");
    return DataBuffer::clone();
}

}
