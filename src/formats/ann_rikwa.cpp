// rikwa's CAnimo::Load3 W 0x100aa650 (RiKwA-Patched/BlooMooDLL.dll, listing read with rea ghidra): the frame
// record's +4 block. rikn (N 0x100a9e80) reads a u32 it drops and then 12 bytes into new(0xc) (ann.cpp). rikwa
// reads the u32 as a count: listing 0x100aa9b7..0x100aa9fc, fread(&n, 1, 4), new(0x14) into +4, then
// fread(+4, 1, n). a count above 0x14 writes past the block. reached: every .ann goes through Load3; no shipped
// RiKwA .ann has a frame record with +4 set (584 files, 46555 records), so no shipped file takes this path
#include "formats/ann_rikwa.h"

#include "formats/reader.h"
#include "objects/behaviour.h"

namespace bloomoo::formats {

// kept as the four count bytes, then the n bytes read. nothing of rikwa reads the block back (its frameExtra is
// null, Save3 W 0x100ab180 writes no +4). a count past the end of the file is a short read: the reader runs over
// and the load fails, as any short file does in the shared loader
std::vector<uint8_t> annLoadExtraRikwa(Reader& r) {
    const uint32_t n = r.u32();
    std::vector<uint8_t> v{(uint8_t)n, (uint8_t)(n >> 8), (uint8_t)(n >> 16), (uint8_t)(n >> 24)};
    // more than the 0x14 byte block: fread writes past it into the heap
    if (n > 0x14 && objects::strictMode())
        objects::strictCrash("CAnimo::Load3 W 0x100aa650 (the +4 block's count is past its new(0x14))");
    const size_t left = r.pos() < r.size() ? r.size() - r.pos() : 0;
    if (n > left) {
        r.skip(n);
        return v;
    }
    auto b = r.bytes(n);
    v.insert(v.end(), b.begin(), b.end());
    return v;
}

}
