#pragma once
// CFolder's navigation (the window ctor, getPath, back, GoStart, GoUp, GoTo, GetSize,
// releaseFilesList, with FindFolder, GetFolderType, GetFolderName, GetFileName, GetNextFileName) and the CFile calls under it
// (chDir, getCurrentDirectory, findFirst). N and W the same code (masked). every OS call
// (_chdir, GetCurrentDirectoryA, _findfirst64i32, _findnext64i32) goes through FolderOs; the port's
// own (refusedFolderOs) refuses each one (strictCrash under BLOOMOO_STRICT=1, the guard takes the
// call's failure), so nothing touches a real folder. CFile's big file arm needs the static
// 0x1024d960, which no game sets (filemisc.h fSeek). unreachable in RiKN/RiKwA: no reference but the
// export table (port wave 8); the CFolder(window, path) / list pair
// that ARRAY DIR uses is collections.cpp's
#include "engine/findfile.h"
#include "script/xstring.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace bloomoo::engine {

struct FolderOs {
    virtual ~FolderOs() = default;
    // _chdir: 0, -1 on failure
    virtual int chdir(const std::string& dir) = 0;
    // GetCurrentDirectoryA(n, buf): the folder when it fits in n bytes with its NUL, nullopt when the
    // buffer is left as it was (a failure, or a folder too long)
    virtual std::optional<std::string> getCurrentDirectoryA(uint32_t n) = 0;
    // _findfirst64i32 / _findnext64i32
    virtual intptr_t findFirst(const std::string& mask, FindData& data) = 0;
    virtual int findNext(intptr_t handle, FindData& data) = 0;
};
FolderOs& refusedFolderOs();

// CFile::chDir(CXString) N 0x100f5960 / W 0x100f5cf0: _chdir(the text)
int fileChDir(const std::string& dir, FolderOs& os = refusedFolderOs());
// CFile::getCurrentDirectory() N 0x100f5a30 / W 0x100f5dc0: GetCurrentDirectoryA(0x100, 256 stack
// bytes), the result = those bytes, then '\' added when GetAt(length - 1) is not one. a buffer the
// call did not write is stack garbage: strict stop, the guard takes "" (whose GetAt(-1) is no '\')
std::string fileGetCurrentDirectory(FolderOs& os = refusedFolderOs());
// CFile::findFirst N 0x100f5c10 / W 0x100f5fa0: findfile.h's walk on the given calls
intptr_t fileFindFirst(const std::string& mask, FindData& data, FolderOs& os = refusedFolderOs());
// CFile::findNext N 0x100f5d00 / W 0x100f6090: _findnext64i32
int fileFindNext(intptr_t handle, FindData& data, FolderOs& os = refusedFolderOs());

struct Folder {
    void* window = nullptr;  // +0x10
    std::string path;        // +0x14
    std::string current;     // +0x24
    std::string last;        // +0x34
    // +0x44 the mask: CXString's inline empty form (+4 0, +8 0x20, a malloc(0x20) with only byte 1
    // set), read by nothing before GetFolderName writes it
    std::string mask;
    std::string back_;       // +0x54, written by nothing but the copy ctor and operator=
    intptr_t handle = 0;     // +0x64
    FolderOs* os;

    // CFolder(CWindow*) N 0x100f6c70 / W 0x100f73b0: the CXObject members 0, the strings "", +0x64
    // 0; no window: +0x14 = GetCurrentDirectoryA(0x100) (no '\' added; a buffer the call did not
    // write: strict stop, the guard ""), else +0x14 = CFile::getCurrentDirectory()
    explicit Folder(void* window, FolderOs& os = refusedFolderOs());
    // getPath N 0x100f7060 / W 0x100f77a0: a copy of +0x14
    std::string getPath() const { return path; }
    // back N 0x100f7090 / W 0x100f77d0: +0x54's length > 0: CFile::chDir(+0x54)
    void back();
    // GoStart N 0x100f76a0 / W 0x100f7de0: +0x24 = +0x14, CFile::chDir(+0x24)
    void GoStart();
    // GoUp N 0x100f76e0 / W 0x100f7e20: the result empty; CFile::chDir(".."); +0x24 =
    // Left(FindLast('\', -1)) of itself (no '\': Left(-1), strict stop, the guard ""); the result
    // = GetFolderType(a copy of +0x24)
    script::XStr GoUp();
    // GoTo(i) N 0x100f7840 / W 0x100f7f80: the result empty; +0x24 += '\'; L = FindFolder((uchar)(i
    // + 'A')) (the same call on both sides of the i + 0x41 <= 'Z' test); the result =
    // GetFolderType(a copy of L); +0x24 += L, +0x34 = L, CFile::chDir(+0x34)
    script::XStr GoTo(int32_t i);
    // FindFolder(uchar c) N 0x100f7440 / W 0x100f7b80: a CXString of length 1 and capacity c whose
    // buffer is malloc(c) left unwritten, += ".*" (operator+=(char*)), then vt 0x28 (GetFolderName)
    // with a copy. its first byte is the heap's: strict stop, the guard reads the text as far as
    // it is known (cxText: "")
    std::string FindFolder(uint8_t c);
    // GetFolderName(mask) N 0x100f70c0 / W 0x100f7800 (vt 0x28): the result ""; +0x44 = mask;
    // CFile::findFirst(+0x44, data with attrib 0x10); +0x64 = the handle; not -1: the result = the
    // name found
    std::string GetFolderName(const std::string& m);
    // GetFileName(mask) N 0x100f7200 / W 0x100f7940 (vt 0x2c): GetFolderName with attrib 0
    std::string GetFileName(const std::string& m);
    // GetNextFileName() N 0x100f7340 / W 0x100f7a80 (vt 0x30): the result ""; +0x64 =
    // CFile::findNext(+0x64, data) (N 0x100f5d00, _findnext64i32); not -1: the name found. findnext
    // answers 0 on success, so the next call asks handle 0 and gets -1: one more name at most
    std::string GetNextFileName();
    // GetFolderType(CXString s) N 0x100f7580 / W 0x100f7cc0: the result ""; k = FindLast('.', -1);
    // k != -1: the byte at k + 1 is '+' and k + 2 <= the length: the result = Right(k + 2); else
    // k + 1 <= the length: the result = operator=(char) of that byte (length 1, even for the NUL)
    static script::XStr GetFolderType(const script::XStr& s);
    // GetSize(mask) N 0x100f7b40 / W 0x100f8280: CFile::findFirst(mask, a finddata the stack held:
    // the attrib asked for is not known, strict stop, the guard asks 0); -1: 0, else its size (+0x20)
    uint32_t GetSize(const std::string& m);
    // static releaseFilesList(CXArray*) N 0x100f7de0 / W 0x100f8520: null: nothing; each non-null
    // element's vt 0 (1), then the array's vt 0 (1)
    static void releaseFilesList(std::vector<std::string*>* list);
};

}
