#pragma once
// CFile's and CPath's members that no code of either dll or exe calls (port-rikn-2, the open rows of the rikn ledger;
// N and W the same code, masked, read from the decompiles and listings): unreachable in RiKN/RiKwA, no reference but
// the export table (the CFile, CPath and CLanguageOSVer table). the crt and os calls
// go through the refusing layer: nothing here opens a real file
#include <cstdint>
#include <string>

#include "engine/bigfile.h"

namespace bloomoo::engine {

// a CFile as these members see it (0x2c bytes): +0x10 the FILE*, +0x14 the name, +0x24, +0x28 the window. every
// fopen goes through the refusing layer, so +0x10 is null in the port
struct DllFile {
    void* stream = nullptr;  // +0x10
    std::string name;        // +0x14
    int32_t x24 = 0;         // +0x24
    void* window = nullptr;  // +0x28
    // CFile(const CFile&) N 0x10016110 / W 0x100161a0: memberwise (the FILE* shared, the name copied): the implicit
    // copy of this struct
    // Tell N 0x100f5130: open: ftell, else 0
    int32_t Tell() const { return 0; }
    // Seek(int, int) N 0x100f5150: fseek(+0x10, off, from) with no test: a null stream is msvcr80's invalid
    // parameter, the process ends
    void Seek(int32_t off, int32_t from);
    // GetLine(char*, int) N 0x100f5200 / W 0x100f5280: open: fgets(buf, n, +0x10); not open: nothing
    void GetLine(char* buf, int32_t n) const;
    // putLine(CXString) N 0x100f5340: fputs(the text, +0x10), no test, the copy freed
    void putLine(const std::string& text);
};

// CFile::getCDPath(CXString) N 0x100f56a0 / W 0x100f5a30: getLocalPath's three folder tests with CWindow::getCDPath()
// in place of rootPath: from the first DATA_FOLDER ("Dane", as written), COMMON_FOLDER ("COMMON", as written) or
// WAVS_FOLDER ("WAVS", in the upper cased name) the rest of the name on the cd path (the '\' test after it reads the
// nul: never), else the name as it is
std::string cfileGetCDPath(const std::string& name);
// CFile::getCurrentDirectory(int n, char* buf) N 0x100f5b90 / W 0x100f5f20: the big file static (null in both games)
// else GetCurrentDirectoryA(n, buf): refused (a strict stop), the buffer left
void cfileGetCurrentDirectory(int32_t n, char* buf);
// CFile::dirExists(CXString) N 0x100f5db0 / W 0x100f6140: no big file: getCurrentDirectory(0x100, buf), _chdir(path)
// == 0 and then _chdir(buf) back; with one: CBigFile::DirExists (1). the chdirs are crt file calls: refused (a strict
// stop), so false
bool cfileDirExists(const std::string& path);
// CFile::openBigFile(CXString) N 0x100f5f80 / W 0x100f6250: new CBigFile(name, false, ""), its open (CFile(name, 0)
// at +0x10) failing sets +8 = 2000 and the object is deleted, the static null; else the static is it. the port's
// reads: a name the vfs has opens and its TOC loads (the header's two strings, an int, two int64, two ints, then
// load_entry of the root, +0x30 the root)
BigFile* cfileOpenBigFile(const std::string& name);
// the static 0x1024d960
BigFile*& cfileBigFileStatic();

// CPath (0x44): +0x10 the window, +0x14 the name, +0x24 the extension, +0x34 the current path
struct DllPath {
    void* window = nullptr;
    std::string name, extension, current;
    // CPath(CWindow*) N 0x100fa750 / W 0x100fafa0: "" three times, then +0x34 = CFile::getCurrentDirectory()
    // (the caller's current folder here)
    DllPath(void* w, const std::string& currentDir) : window(w), current(currentDir) {}
    // CPath(CWindow*, CXString) N 0x100fac90 / W 0x100fb4e0: +0x14 the name, +0x24 "", +0x34 "", FillInfo
    DllPath(void* w, const std::string& n, int) : window(w), name(n) { FillInfo(); }
    // FillInfo N 0x100fa8b0 / W 0x100fb100: +0x24 = Right(FindLast('.', -1) + 1) of +0x14 (no '.': the whole name)
    void FillInfo();
    // isCD N 0x100fa870 / W 0x100fb0c0: +0x34 non-empty and GetDriveTypeA("X:\") == 5 (DRIVE_CDROM), X its first
    // byte. the port's machine has one fixed drive (CFile::isHdd): never a cd
    bool isCD() const;
    // getCurrentPath N 0x10014a50 / W 0x10014ae0: a copy of +0x34
    std::string getCurrentPath() const { return current; }
    // GetFullPath(CXString b) N 0x10014a80 and (a, b) N 0x10014b20 (W 0x10014b10 / 0x10014bb0): getFullPath(+0x34, b)
    // and getFullPath(+0x34, a, b)
    std::string GetFullPath(const std::string& b) const;
    std::string GetFullPath(const std::string& a, const std::string& b) const;
};
// CPath::getFullPath(a, b) N 0x100fab90: a, then a '\' when a's last byte is not one, then b; (a, b, c) N 0x100faa70:
// a (when non-empty), '\', b and '\' (when b is non-empty), c (when non-empty)
std::string pathGetFullPath(const std::string& a, const std::string& b);
std::string pathGetFullPath(const std::string& a, const std::string& b, const std::string& c);

}  // namespace bloomoo::engine
