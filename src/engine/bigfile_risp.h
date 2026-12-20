#pragma once
// 6.1's CBigFile (PIKLib61, 0x58: a CXObject, +0x18 the open CFile, +0x1c the big file's name, +0x3c the verbose byte,
// +0x40 0, +0x44 the TOC, +0x48 the current folder, +0x4c / +0x50 / +0x54 Create's three counters). the members N's
// reader and writer share keep engine::BigFile's bodies (bigfile.cpp, bigfile_reader.cpp; the same code read from
// the decompiles: chdir 0x1000e6a0, seek 0x1000e7c0, get_no_entries 0x1000e9b0, get_full_path 0x1000ebd0,
// get_full_path2 0x1000ecc0, fillTOC 0x1000ed90, prepareTOC 0x1000f470, save_entry 0x1000f5d0, save_entry_contents
// 0x1000f6f0, Create 0x1000fde0, GetSize 0x10010340, Seek(CXString) 0x10010490, FindFirst 0x100106a0 (the name at
// the 32 bit finddata's +0x14), close 0x1000fbf0). here what 6.1 does its own way: the two ctors and open, ChDir,
// FileExists and GetCurrentDirectoryA.
// unreachable in risp: the only maker is CWindow::OpenResources 0x100614d0 (+0x9c), called by
// CApplication::preinitializeApplication 0x1000b8d0 only for a non empty resource name (+0x50); ReksioPiraci.exe's
// WinMain 0x401000 builds CApplication(window, "Template.ini", "", ...), so +0x50 is empty, +0x9c stays null and
// every window path into the big file (ChDir 0x10062fd0, GetCurrentDirectory 0x10063140, FindFirst 0x100631e0,
// FileExists 0x100633b0, Seek 0x10051ad0, GetSize 0x10053330) takes its no big file branch. RiSP ships no big file.
#include "engine/bigfile.h"

#include <string>

namespace bloomoo::engine {

struct BigFileRisp : BigFile {
    std::string fileName;  // +0x1c, set by open

    // CBigFile(CWindow*, bool, CXString) 0x1000fc50: the CXObject header ("CBigFile"), +0x18 0, +0x1c "", +0x3c the
    // bool, +0x40 .. +0x48 0 (the window and the last CXString are not kept)
    explicit BigFileRisp(bool verbose_) : BigFile(verbose_) {}
    // CBigFile(CWindow*, CXString, bool, CXString) 0x1000fcd0: the same, then open(name)
    BigFileRisp(const std::string& name, bool verbose_) : BigFile(verbose_) { open(name); }

    // open(CXString) 0x1000f9b0: +0x18 = new CFile(name, 0x11 "rb") (a null new is a read through null); the CFile's
    // FILE (+0x18) null: the CFile deleted, +0x18 0, no TOC; else +0x1c the name and the TOC read (loadToc). true
    // either way
    bool open(const std::string& name);
    // ChDir(CXString) 0x100100a0: +0x48 kept; a leading '\\' sets +0x48 to the TOC's root; the name's tokens
    // (CXString::GetToken("\\", true) then (.., false): strtok over a copy of the name; a first token of nothing
    // is the whole name) each go to chdir; one failing puts +0x48 back and gives -1; else 0. "\\" alone is a token
    // of itself and fails
    int32_t ChDir(const std::string& name);
    // FileExists(CXString) 0x10010860: +0x48 kept; a name with a '\\': a leading one sets +0x48 to the TOC's root,
    // its tokens (as ChDir) go to chdir until one fails, which becomes the name; then the name lowered against each
    // file of +0x48 (lowered); +0x48 restored
    bool FileExists(std::string name);
    // GetCurrentDirectoryA() 0x10010210: no file (+0x18): GetCurrentDirectoryA(0x100, buf) (refused: strict stops,
    // else ""); else get_full_path(+0x48) with a last '\\' made a nul. 6.1's CXString length is the strlen, so the
    // copy returned ends before it
    std::string GetCurrentDirectoryA();
};

}  // namespace bloomoo::engine
