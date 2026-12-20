#pragma once
// the small file classes of the dll's export surface that no code of either dll or exe calls:
// CFileResolver's log / load / release, CFileNameResolver (the ctor, resolve and the getters),
// CFile's getWindow / GetFileName and the static fSeek / fTell, CPath::SetExtension,
// CLanguageOSVer::getTextLocale and CStringTokenizer::isSeparator. N and W the same code
// (masked). unreachable in RiKN/RiKwA: no reference but the export table
// (port wave 5), the ctor and resolve of CFileNameResolver only through
// getPureFileName's callers (sequence.cpp `seqPureFileName`, which reads +0x50 only)
#include "engine/filestream.h"
#include "script/xstring.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace bloomoo::engine {

// CFileResolver: +4 the name, +0x14 loaded, +0x15 release after use (ctor N 0x10012520: "", 0, 0)
struct FileResolver {
    std::string name;
    bool loaded = false;
    bool release_ = false;
    // log(char*, bool) N 0x100126d0 / W 0x10012870: CWindow::toLog(the text, the bool), which a
    // release build leaves empty: nothing
    static void log(const char*, bool) {}
    // load N 0x10012700: +0x14 = 1; release N 0x10012710: +0x14 = 0
    void load() { loaded = true; }
    void release() { loaded = false; }
    // isLoaded N 0x100126a0 (+0x14), toRelease N 0x100126b0 / releaseAfterUse N 0x100126c0 (+0x15)
    bool isLoaded() const { return loaded; }
    void toRelease(bool v) { release_ = v; }
    bool releaseAfterUse() const { return release_; }
};

// CFileNameResolver(CXString) N 0x100d93c0 / W 0x100d9440: +0x10 the name, +0x20 / +0x30 /
// +0x40 / +0x50 "", +0x60 0, +0x64 a CXArray(0x65, 0.75); resolve when the name has a length
struct FileNameResolver {
    std::string name;                      // +0x10
    std::string path;                      // +0x20, set by nothing
    std::string extension;                 // +0x30
    std::string fileName;                  // +0x40
    std::string pureName;                  // +0x50
    uint8_t drive = 0;                     // +0x60
    std::vector<std::string> directories;  // +0x64

    explicit FileNameResolver(const std::string& n);
    // resolve N 0x100d9050 / W 0x100d90d0
    void resolve();
    std::string getFileName() const { return fileName; }    // N 0x100d8e40: +0x40
    std::string getExtension() const { return extension; } // N 0x100d8e70: +0x30
    std::string getPath() const { return path; }            // N 0x100d8ea0: +0x20
    std::string getPureFileName() const { return pureName; }  // N 0x100d8ed0: +0x50
    uint8_t getDrive() const { return drive; }              // N 0x100d8f00: +0x60
    // N 0x100d8f10: +0x64, the array itself
    std::vector<std::string>* getDirectories() { return &directories; }
};

// CFile::fSeek(CFile*, off, from) N 0x100f5d30 / fTell(CFile*) N 0x100f5d80: the static big file
// (0x1024d960) when its +0x10 is that file (CBigFile::Seek / Tell), else the file's vt 0x34 Seek
// / vt 0x2c Tell. the static is set only by CFile::openBigFile, whose open of a data.bf fails in
// both games (it is deleted again): the big file arm is never taken
int32_t fSeek(FileStream& f, int32_t off, int32_t from);
int32_t fTell(FileStream& f);
// CFile::getBigFileIfc N 0x100f60c0 / W 0x100f6390 (port-rikn): the static 0x1024d960, null in both games (see
// above); getBigFileHandle N 0x100f60a0 / W 0x100f6370: 0 without a big file, else its +0x10. reached through
// CStreamedWAV::Open 0x100ef190, which takes the plain file arm on the null
struct BigFile;
inline BigFile* getBigFileIfc() { return nullptr; }
inline void* getBigFileHandle() { return nullptr; }

// ric (filemisc_ric.cpp): PIKLIB8 has no CFile_Stream and its CFile (0x28, no +0x28 window) has Seek / Tell that
// are not virtual. what fSeek 0x10021370 / fTell 0x100213b0 see of a CFile: the FILE* at +0x10, here the bytes it
// reads and its position, null data when the file is not open
struct PlainFile {
    const std::string* data = nullptr;
    int32_t pos = 0;
};
int32_t fSeekRic(PlainFile& f, int32_t off, int32_t from);
int32_t fTellRic(const PlainFile& f);

// a CFile's FILE* over the bytes the vfs gave (CFile::Open's fopen): what Read / Write / Seek / Close / GetLine /
// getLine / eof / Tell see of it (N / W / WC / C +0x10, riu +0xc, risp +0x18). no data: the FILE* is null (not open,
// or closed: Close does not clear it in any dll, a closed FILE* is freed memory). text: fopen without 'b' (msvcrt's
// text mode: CR LF read as LF and LF written as CR LF, ^Z ends a read); err: the CError the open filled (2000 when
// every fopen failed), what Close hands back
struct VfsFile {
    std::optional<std::string> data;
    bool text = false;
    int32_t pos = 0;
    bool eofFlag = false;
    int32_t err = 0;
};
// msvcrt's fread(buf, 1, total, FILE*) and fwrite(buf, size, 1, FILE*) on it (fn names the caller for a strict stop):
// a null FILE* faults; fread reads until total or the end (the eof flag set) and hands back the bytes it read, bytes
// past cap (or any into a null buffer) are written past the buffer: a strict stop, otherwise dropped (a null buffer:
// nothing read); fwrite of size 0 is 0, else size bytes (a null buffer faults) and 1
int32_t fileFread(VfsFile& f, void* buf, uint32_t total, size_t cap, const char* fn);
int32_t fileFwrite(VfsFile& f, const void* buf, uint32_t size, const char* fn);
// CFile::Read(void*, int): riu 0x1001c3d0 = N 0x100f5170 = W / WC / C: a count below 1 reads nothing (0), else
// fread(buf, 1, n, FILE*). cap is the size of the caller's buffer (the port's bound; the dll's fread has none).
// game().fileRead (risp) has no count test
int32_t fileRead(VfsFile& f, void* buf, int32_t n, size_t cap);
// CFile::Write(void*, int): riu 0x1001c400 = N 0x100f51a0: a count below 1 writes nothing (0), else fwrite(buf, n, 1,
// FILE*), 1 back. game().fileWrite (risp) has no count test
int32_t fileWrite(VfsFile& f, const void* buf, int32_t n);
// CFile::Seek(int, int): riu 0x1001c3b0 = N 0x100f5150 = risp 0x1001a700 (its CXObject::Assert is the bare return
// 0x10062de0): fseek with no test. 0 sets, 1 adds, 2 from the end; another origin or a position before the start is
// -1 and the position stays; past the end is allowed; a good seek clears the eof flag
int32_t fileSeek(VfsFile& f, int32_t off, int32_t from);
// CFile::Close: riu 0x1001c430 (+8) = risp 0x1001a7b0 (CError::LastError 0x1001a210 of +0x10, its +0 the same int):
// fclose with no test, then the open's error, not fclose's answer. the FILE* is left as it was (freed)
int32_t fileClose(VfsFile& f);
// CFile::Tell riu 0x1001c390 / risp 0x1001a6e0 (ftell of an open file, else 0) and eof riu 0x1001c590 / risp
// 0x1001a910 (feof, no test)
int32_t fileTell(const VfsFile& f);
bool fileEof(const VfsFile& f);
// CFile::GetLine(char*, int) riu 0x1001c450 = risp 0x1001a7e0 = N 0x100f5200: an open file fgets(buf, n, FILE*),
// else nothing; false when fgets failed (the buffer left as it was)
bool fileGetLine(VfsFile& f, char* buf, int32_t n);
// CFile::getLine(): fgets(buf, 0x2800, FILE*) with no test into a stack buffer, a CXString(char*) of it. riu
// 0x1001c470 clears the buffer's first byte first, risp 0x1001a800 does not: when fgets fails (nothing left) risp's
// line is what the stack held there (unknowable bytes read as 0), so both give "" and the code is shared
std::string fileGetLineString(VfsFile& f);

// CPath: +0x14 the name, +0x24 the extension, +0x34 (the three CXStrings ~CPath frees)
struct Path {
    script::XStr name;
    // SetExtension(CXString) N 0x100fa950 / W 0x100fb1a0: +0x14 = Left(Find('.', 0)) (no '.':
    // Left(-1)), += ext; a copy of +0x14 back
    std::string SetExtension(const std::string& ext);
};

// CLanguageOSVer::getTextLocale(n) N 0x100f9620 / W 0x100f9df0 on the language id (+0): n 1 and
// 2 give the same text, any other n ""
std::string getTextLocale(int32_t language, int32_t n);

// CStringTokenizer::isSeparator(char) N 0x1002c2f0 / W 0x1002c640: c among the separator
// CXString's stored length (+0x18) bytes of its buffer (+0x20)
bool tokenizerIsSeparator(const script::XStr& seps, char c);

}
