#pragma once
// CDataBuffer (0x24 bytes) and CDataBuffer2Dim (0x2c bytes): a block
// of count elements of a size, with a cursor (+0x18) into it and an optional backup (+0x14).
// the one CDataBuffer2Dim the engine makes is a graphics object's +0x30, CGraphicsObject::addObject
// N 0x100bc720's copy of the pixels (+0x44) at the first DRAWONTO, read back by Redraw
// N 0x100be570 (memcpy of count * size bytes from the cursor)
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace bloomoo::gfx {

class DataBuffer {
public:
    // N 0x1002a040 / W 0x1002a390: count (+0x1c), size (+0x20), +0x10 = +0x18 = new[count * size]
    DataBuffer(int count, int size);
    // N 0x1002a0e0 / W 0x1002a430: the same, the data copied in
    DataBuffer(const uint8_t* src, int count, int size);
    virtual ~DataBuffer() = default;

    // clone N 0x1002a1d0 / W 0x1002a520: a new 0x24 byte CDataBuffer of the data, the cursor at the
    // same offset, the backup copied
    virtual std::unique_ptr<DataBuffer> clone() const;

    std::vector<uint8_t> data;                   // +0x10
    std::optional<std::vector<uint8_t>> backup;  // +0x14
    size_t cursor = 0;                           // +0x18, an offset into data
    int count = 0;                               // +0x1c
    int size = 0;                                // +0x20
};

class DataBuffer2Dim : public DataBuffer {
public:
    // N 0x1002a5d0 / W 0x1002a920: CDataBuffer(w * h, bpp), +0x24 w, +0x28 h (no engine caller)
    DataBuffer2Dim(int w, int h, int bpp);
    // N 0x1002a610 / W 0x1002a960: CDataBuffer(data, w * h, bpp), +0x24 w, +0x28 h
    DataBuffer2Dim(const uint8_t* src, int w, int h, int bpp);

    // the vt slots, no engine caller: getWidth N 0x10029f80 (+0x24), getHeight N 0x10029f90
    // (+0x28), at N 0x10029fa0 (cursor = (w * y + x) * size from the data), nextLine N 0x10029fc0 /
    // prevLine N 0x10029fd0 (cursor plus / minus w * size)
    int getWidth() const { return w; }
    int getHeight() const { return h; }
    void at(int x, int y);
    void nextLine();
    void prevLine();
    // clone N 0x1002a660 / W 0x1002a9b0: CDataBuffer::clone, then +0x24 and +0x28 written into the
    // 0x24 byte block it made: past its end (strict stops); the copy is a plain CDataBuffer
    std::unique_ptr<DataBuffer> clone() const override;

    int w = 0;  // +0x24
    int h = 0;  // +0x28
};

}
