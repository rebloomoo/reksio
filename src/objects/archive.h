#pragma once
// the part of CXArchive (0x101935e4) the serialize methods use; +0x15 is the storing flag
#include "gfx/surface.h"

#include <cstdint>
#include <string>
#include <vector>

namespace bloomoo::objects {

// operator<<(double) / operator>>(double*)'s conversion of the value, by the running game: rikn and
// rikwa fmul / fdiv by 10000.0, riwc's own through the game row (archive_riwc.cpp)
int32_t archiveDoubleOut(double v);
double archiveDoubleIn(int32_t v);

struct XArchive {
    bool storing = true;  // +0x15
    std::string data;
    size_t pos = 0;  // where a loading archive reads
    // operator<<(CXString) 0x10001c76: a u32 length and the bytes; risp's 0x1000e200 (GameProfile::archiveStringLenByte):
    // the strlen's low byte as one byte, then that many bytes
    void putString(const std::string& s);
    // operator<<(CXRect) 0x10005051: four i32
    void putRect(const gfx::Rect& r);
    // operator>>(CXRect*) N 0x100f06b0 (stub 0x1000673f, W 0x100f0730): four fread(tmp, 1, 4)
    // into +4, +8, +0xc, +0x10 through one int; tmp starts as the archive pointer, so a short
    // read keeps the bytes of the field before (the first one's: the pointer, strict stops)
    void getRect(gfx::Rect& r);
    // operator<<(bool) 0x1000679e: fwrite of the one byte
    void putBool(uint8_t b);
    // operator>>(bool*) 0x10005b5a: fread of one byte, kept past the end
    void getBool(uint8_t& b);
    // operator<<(int) 0x100047c3: fwrite of the four bytes
    void putInt(int32_t v);
    // operator>>(int*) 0x10007243: fread(p, 1, 4): past the end only the bytes left arrive, the
    // rest of the int stays
    void getInt(int32_t& v);
    // operator<<(double) N 0x100f0600 / W 0x100f0680: fmul by 10000.0 (0x1019dcb0), _ftol2, the four
    // bytes
    void putDouble(double v);
    // operator>>(double*) N 0x100f03b0 / W 0x100f0430: fread(tmp, 1, 4), tmp starting as the archive
    // pointer (a short read keeps its bytes, strict stops), fild, fdiv by 10000.0, fstp
    void getDouble(double& v);
    // CXArchive::CopyFileA N 0x100f0830 (stub 0x10006389, W stub 0x1000645b): new CFile(window 0,
    // name, 0x11 "rb"), no language object, so the name as it is; opened (vtable 0x30 GetHandle):
    // Length, new[], Read, the archive's file Write (vtable 0x40) of it all, delete[], the CFile
    // deleted. not opened: nothing (the CFile is not deleted). no caller in either dll or exe
    void copyFile(const std::string& name, const std::string& dir);
    // operator>>(CXString*) 0x100031e8: a u32 length (read over a slot that held the archive's
    // pointer), then above 0 that many bytes into new[length + 1], else ""
    void getString(std::string& s);
    // operator>>(char**) N 0x100f0490 / W 0x100f0510 (port-rikn): fread of a u32 length over a slot holding
    // the archive pointer, new[length + 1], fread of length bytes, a NUL at [length]; no check of either
    // read. its callers 0x100f2090 and 0x100f3010 (the files area) have no port caller. the block's bytes a
    // short read leaves are the heap's: strict stops, the guard keeps them 0
    void getCharArray(std::vector<char>& out);

    // the rest of the export surface, no reference but the export table (unreachable in
    // RiKN/RiKwA; N and W the same, masked). isStoring N 0x10019cc0: +0x15; GetFileHandle N
    // 0x10019cd0: +0x10, the CFile (none here); Separator(char) N 0x10019ce0: +0x14 = c, read by
    // nothing; Close N 0x100f00b0: the CFile's vt 0x44 Close when +0x10 is set (nothing here)
    uint8_t separator = 0;  // +0x14
    bool isStoring() const { return storing; }
    void* GetFileHandle() const { return nullptr; }
    void Separator(char c) { separator = (uint8_t)c; }
    void Close() {}
    // operator>>(char*) N 0x100f0430 / (uchar*) N 0x100f0460: fscanf(file, "%c", p): one byte, at
    // the end the byte is left
    void getChar(char& c);
    // operator<<(ulong) N 0x100f05d0: fwrite of the four bytes; operator>>(ulong*) N 0x100f0650:
    // fread(p, 1, 4), a short read leaves the rest
    void putULong(uint32_t v) { putInt((int32_t)v); }
    void getULong(uint32_t& v);
    // operator>>(__int64*) N 0x100f0400 / W 0x100f0480: fread(p, 1, 8), a short read leaves the rest
    void getInt64(int64_t& v);
    // FRead(CXString*) N 0x100f0770: fscanf(file, "%s") into a 1024 byte stack buffer (white
    // space skipped, a run of the rest; past 1023 bytes it overruns the stack: strict stop), then
    // operator=(char*); at the end nothing is read and the buffer is stack garbage (strict stop,
    // the guard gives "")
    void FRead(std::string& s);
    // FWrite(CXString) N 0x100f07f0: fprintf(file, "%s", the buffer): the text to its first NUL
    void FWrite(const std::string& s);
    // writeShortString(uchar n, CXString) N 0x100f0950: the byte n, then n bytes of the string's
    // buffer (past the text and its NUL: malloc leftovers, strict stop, the guard writes 0)
    void writeShortString(uint8_t n, const std::string& s);
    // readShortString(CXString*) N 0x100f0a00: one byte read over the this pointer's top byte (a
    // short read: strict stop, the guard gives ""), as a signed char L; L > 0: L bytes into new[L +
    // 1] (a short read leaves heap garbage: strict stop, the guard stops at the end), a NUL at L,
    // operator=(char*); else ""
    void readShortString(std::string& s);
};

}
