#pragma once
// CMemStorage: memory in blocks of a fixed size. N and W the same code. unreachable in
// RiKN/RiKwA: every function has no reference but the export table (put: Difference 8F)
#include <cstdint>
#include <vector>

namespace bloomoo::engine {

struct MemStorage {
    int32_t blockSize = 0x19000;              // +0
    std::vector<std::vector<uint8_t>> blocks; // +4: count block pointers
    std::vector<int32_t> used;                // +8: count used sizes
    int32_t count = 1;                        // +0xc
    int32_t total = 0;                        // +0x10

    // CMemStorage(n) N 0x100d6690 / W 0x100d6710: +4, +8, +0x10 0, +0xc 1, the block size n (-1:
    // 0x19000), init_buffers. the default-ctor closure N 0x100d6930 is MemStorage(-1)
    explicit MemStorage(int32_t n = -1);
    // CMemStorage::init_buffers N 0x100d6600 / W 0x100d6680
    void initBuffers();
    // CMemStorage::put N 0x100d6760 / W 0x100d67e0: the last used size slot
    int32_t* put(const void* data, int32_t n);
    // CMemStorage::getBuffer N 0x100d65b0 / getDataSize N 0x100d65c0: +4[i], +8[i], no bound
    uint8_t* getBuffer(int32_t i);
    int32_t getDataSize(int32_t i) const;
    // CMemStorage::getTotalSize N 0x100d68c0: +0x10
    int32_t getTotalSize() const { return total; }
    // CMemStorage::copy N 0x100d68d0 / W 0x100d6950
    void copy(uint8_t* dst) const;
};

}
