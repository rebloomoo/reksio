#include "engine/memstorage.h"

#include "objects/behaviour.h"

#include <algorithm>
#include <cstring>

namespace bloomoo::engine {

MemStorage::MemStorage(int32_t n) : blockSize(n == -1 ? 0x19000 : n) { initBuffers(); }

// init_buffers: +4 and +8 new[](+0xc * 4); every block new[](+0) (left as new gave it, zeros here),
// its used size 0
void MemStorage::initBuffers() {
    blocks.assign((size_t)count, std::vector<uint8_t>((size_t)std::max(blockSize, 0)));
    used.assign((size_t)count, 0);
}

// put(data, n): the last block's used size + n above the block size (signed): +0xc + 1, both
// arrays remade with the old entries copied, a new last block new[](+0) with 0 used, the old
// arrays deleted. then memcpy(the last block + its used size, data, n) with no bound: n above the
// room left (a put larger than a block) overruns the block (strict stops, the guard grows it);
// the used size and +0x10 += n; returns the used size's slot
int32_t* MemStorage::put(const void* data, int32_t n) {
    if (blockSize < used.back() + n) {
        count++;
        blocks.emplace_back((size_t)std::max(blockSize, 0));
        used.push_back(0);
    }
    auto& b = blocks.back();
    size_t at = (size_t)used.back();
    if ((int64_t)at + n > (int64_t)b.size()) {
        if (objects::strictMode()) objects::strictCrash("CMemStorage::put 0x100d6760 (n bytes past the block)");
        b.resize(at + (size_t)n);
    }
    if (n > 0) std::memcpy(b.data() + at, data, (size_t)n);
    used.back() += n;
    total += n;
    return &used.back();
}

// getBuffer / getDataSize: the arrays read at i with no bound (strict stops past them, the guard
// gives null / 0)
uint8_t* MemStorage::getBuffer(int32_t i) {
    if (i < 0 || i >= count) {
        if (objects::strictMode()) objects::strictCrash("CMemStorage::getBuffer 0x100d65b0 (past the block array)");
        return nullptr;
    }
    return blocks[(size_t)i].data();
}

int32_t MemStorage::getDataSize(int32_t i) const {
    if (i < 0 || i >= count) {
        if (objects::strictMode()) objects::strictCrash("CMemStorage::getDataSize 0x100d65c0 (past the size array)");
        return 0;
    }
    return used[(size_t)i];
}

// copy(dst): every block's used bytes to dst one after the other
void MemStorage::copy(uint8_t* dst) const {
    size_t off = 0;
    for (int32_t i = 0; i < count; i++) {
        std::memcpy(dst + off, blocks[(size_t)i].data(), (size_t)used[(size_t)i]);
        off += (size_t)used[(size_t)i];
    }
}

}
