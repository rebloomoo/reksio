// risp's CRLECompression (PIKLib61.dll): the class has its own
// virtual Compress / Decompress and the non virtual Compress2 / Decompress2 (no other dll of the series has them; the
// statics __compress / __compresschar / __decompress / __decompresschar are the twins' and stay in compression.cpp).
// +0x18 is the size given to the ctor 0x10014790, +0x1c the buffer
//
// Decompress 0x10014f60 (vt 0x24): a new[n], then records until n bytes or more are written: a count below 0x80 is
// that many bytes copied (the count's bit 0 one byte, bit 1 two, then count >> 2 dwords: the same bytes in order), a
// count with bit 7 is (count & 0x7f) copies of the next byte (the same split, the byte doubled into a word and a
// dword). that is rleDecompress8 (__decompresschar's loop, which stops on the same test: written < n), so the port
// takes it. a last record that runs past n writes past the new[] in the dll
// Decompress2 0x100150d0: the same over 16 bit units (a count of units copied, or (count & 0x7f) copies of the next
// unit) into a new[n], until n bytes or more: rleDecompress16's loop. no caller in PIKLib61 (unreachable)
#include "formats/compression.h"

namespace bloomoo::formats {

// Compress 0x100147c0 (vt 0x20): into a new[+0x18 * 2], then copied to a new[] of the size written (the int&).
// __compresschar's records and runs, but a run is always counted from 2: the last byte, when a full literal of 0x7f
// sends it to the run branch, goes out as a literal of 2 with the byte past the buffer. reached from
// CImage::Save(CFile*, _compression) 0x10023e10 and Save3 0x10024080 with compression 1 (vt 0x20)
std::vector<uint8_t> rleCompressRisp(const std::vector<uint8_t>& in, int n) { return rleCompress8(in, n, false); }

// Compress2 0x10014d60: the same over 16 bit units of a buffer of `bytes` bytes (+0x18), as __compress without its
// run of 1 at the last unit. no caller in PIKLib61 (unreachable)
std::vector<uint8_t> rleCompress2Risp(const std::vector<uint8_t>& in, int bytes) { return rleCompress16(in, bytes, false); }

}
