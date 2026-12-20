#pragma once
// risp (PIKLib61): CFolder 0x1000d260..0x1001c1c0 and CPath::DirExists 0x10047470 / chDir 0x100475d0 are the same code
// (risp-text, squashed compare: layout only; the window's +0x9c is PIKLIB71's +0x6c)
// riu's CFolder (RiU-piklib71/PIKLIB71.dll, 0x50) and CPath's folder tests: the rikn / rikwa / riwc / ric CFolder
// (engine/folder.h) asks CFile, riu's asks its CWindow (ChDir 0x100a4bb0, GetCurrentDirectoryA 0x100a4c90,
// FindFirst 0x100a4ea0, FindNext 0x100a4f60), which go to the C runtime when the window holds no CBigFile (+0x6c)
// and to the big file otherwise, and the folder falls back to the runtime's _findfirst / _findnext when the
// window's call fails. every OS call goes through engine::FolderOs (refused by default: strictCrash under
// BLOOMOO_STRICT=1, the guard takes the failure), the big file arms through FolderRiuBigFile (none by default).
// read with rea ghidra
#include "engine/folder.h"

#include <cstdint>
#include <string>
#include <vector>

namespace bloomoo::engine {

// the CBigFile calls of the window's arms (CBigFile::ChDir, GetCurrentDirectoryA, FindFirst, FindNext and
// CWindow::DirExists' own); riu's game makes no CBigFile, so the folder model only takes one from a test
struct FolderRiuBigFile {
    virtual ~FolderRiuBigFile() = default;
    virtual int chDir(const std::string& dir) = 0;
    virtual std::string getCurrentDirectory() = 0;
    virtual intptr_t findFirst(const std::string& mask, FindData& data) = 0;
    virtual int findNext(intptr_t handle, FindData& data) = 0;
    virtual bool dirExists(const std::string& dir) = 0;
};

// the window (+0xc of the folder, +0xc of a CPath) as these calls see it
struct FolderRiuWindow {
    FolderOs* os = &refusedFolderOs();
    FolderRiuBigFile* bigFile = nullptr;  // CWindow +0x6c

    // CWindow::ChDir(CXString) 0x100a4bb0: _chdir, or the big file's
    int chDir(const std::string& dir);
    // CWindow::GetCurrentDirectoryA() 0x100a4c90: "" then GetCurrentDirectoryA(0x100, 256 stack bytes) and
    // operator=(char*) of them (no '\' added, unlike rikn's CFile::getCurrentDirectory), or the big file's. a buffer
    // the call did not write is the stack's: strict stop, the guard ""
    std::string getCurrentDirectory();
    // CWindow::FindFirst(CXString, _finddata_t*) 0x100a4ea0: _findfirst, and with bit 0x10 of the attrib asked
    // _findnext until an entry has it (findfile.h's walk); or the big file's
    intptr_t findFirst(const std::string& mask, FindData& data);
    // CWindow::FindNext(int, _finddata_t*) 0x100a4f60: _findnext, or the big file's
    int findNext(intptr_t handle, FindData& data);
};

struct FolderRiu {
    FolderRiuWindow* window = nullptr;  // +0xc
    std::string path;                   // +0x10
    std::string current;                // +0x1c
    std::string last;                   // +0x28
    std::string mask;                   // +0x34, a CXString with no buffer (+0x38 / +0x3c 0) until a mask is set
    std::string back_;                  // +0x40, the folder the ctor found itself in
    intptr_t handle = 0;                // +0x4c

    // CFolder(CWindow*, CXString path) 0x1001db20: +0x1c = path, +0x28 "", +0x34 empty, +0x40 "", +0x4c 0; +0x40 =
    // the window's GetCurrentDirectoryA; the window's ChDir(+0x1c); +0x10 = +0x1c when its first byte is '\',
    // else the window's GetCurrentDirectoryA (after the ChDir). a null window is read through (strict stop)
    FolderRiu(FolderRiuWindow* w, const std::string& p);
    // the compiler's copy ctor 0x1000db50 and operator= 0x1000dd20: memberwise, the five strings deep
    FolderRiu(const FolderRiu&) = default;
    FolderRiu& operator=(const FolderRiu&) = default;
    // ~CFolder 0x1001ddd0: the five strings freed
    ~FolderRiu() = default;

    // getPath 0x1001de20: a copy of +0x10
    std::string getPath() const { return path; }
    // back 0x1001de90: +0x40's length > 0: the window's ChDir(+0x40)
    void back();
    // GetFolderName(mask) 0x1001df20 (vt 0x20): the result ""; +0x34 = mask; the attrib asked 0x10; with a window
    // its FindFirst(+0x34), and when that is -1 (or with no window) the runtime's _findfirst(+0x34); +0x4c the
    // handle; not -1: the result = the name found
    std::string GetFolderName(const std::string& m);
    // GetFileName(mask) 0x1001e0e0: the same with the attrib 0
    std::string GetFileName(const std::string& m);
    // GetNextFileName 0x1001e2a0: the window's FindNext(+0x4c) into +0x4c, and when that is -1 (or with
    // no window) _findnext(+0x4c) (so of -1); not -1: the name found
    std::string GetNextFileName();
    // FindFolder(uchar c) 0x1001e420: a proper one letter CXString (malloc(2), c, NUL) += ".*", then vt 0x20
    // (GetFolderName) of a copy; the result the name it found (rikn's CXString(char) leaves the letter unwritten)
    std::string FindFolder(uint8_t c);
    // GetFolderType(CXString) 0x1001e5c0: engine/folder.h's (the same code)
    static script::XStr GetFolderType(const script::XStr& s) { return Folder::GetFolderType(s); }
    // GoStart 0x1001e770: +0x1c = +0x10, the window's ChDir(+0x1c)
    void GoStart();
    // GoUp 0x1001e810: the result ""; ChDir(".." 0x100f2140); +0x1c = Left(FindLast('\')) of itself (no '\':
    // Left(-1), strict stop, the guard ""); the result = GetFolderType(a copy of +0x1c)
    script::XStr GoUp();
    // GoTo(i) 0x1001ea20: +0x1c += '\'; L = FindFolder((uchar)(i + 'A')) (one call on either side of the i + 0x41
    // < 0x5b test); the result = GetFolderType(a copy of L); +0x1c += L, +0x28 = L, ChDir(+0x28)
    script::XStr GoTo(int32_t i);
    // GetSize(mask) 0x1001ee30: the window's FindFirst(mask, a _finddata_t the stack held: its attrib byte is not
    // set, strict stop, the guard asks 0); -1: 0, else the size (+0x10 of the VC6 _finddata_t)
    uint32_t GetSize(const std::string& m);
    // IsDirectory(name) 0x1001ed90: the window's FindFirst(name, a _finddata_t the stack held, its attrib not set,
    // read as 0 in both modes); not -1: bit 4 of the attrib found, else false. no _findfirst after a failed
    // window call, the handle is not kept. unreachable in riu: no reference but the export table (0x100c5e18)
    bool IsDirectory(const std::string& name);
    // list(mask) 0x1001eec0: a CXArray(0x65, 0.75); the window's FindFirst(mask, attrib 0) into +0x4c, not -1: the
    // name added; then FindNext(+0x4c) until -1 (also after a failed FindFirst), each name added. +0x4c is not
    // updated by the FindNext calls
    std::vector<std::string> list(const std::string& m);
    // releaseFilesList 0x1001f0f0 (the body CMC_Behaviour_Runner::flushParams shares): engine/folder.h's
    static void releaseFilesList(std::vector<std::string*>* l) { Folder::releaseFilesList(l); }

private:
    FolderRiuWindow& win(const char* fn) const;
};

// CPath::DirExists(CXString) 0x10085b30 (window +0xc, riu only): without a big file GetCurrentDirectoryA(0x100,
// buf), _chdir(dir); 0: true and _chdir(buf) back. with one CWindow::DirExists. unreachable in riu: no reference
// but the export table
bool pathDirExistsRiu(FolderRiuWindow& w, const std::string& dir);
// CPath::chDir(CXString) 0x10085d50: without a big file _chdir(dir) == 0; with one the window's ChDir != 0.
// unreachable in riu: no reference but the export table
bool pathChDirRiu(FolderRiuWindow& w, const std::string& dir);

}  // namespace bloomoo::engine
