#pragma once
// CBigFile's writer: Create and what it calls (prepareTOC, fillTOC, get_no_entries, save_entry,
// save_entry_contents, get_full_path2), with CBigFile(bool), close and release_entry to free the
// TOC. N and W are the same code (masked). unreachable in RiKN/RiKwA: Create has no reference but
// the export table, the others are called only from it and from each other (Difference 8C)
#include <cstdint>
#include <string>

#include "objects/archive.h"
#include "script/xstring.h"

namespace bloomoo::engine {

struct BigFileEntry;

// a file record, new(0x20): +0 the name, +4 never set, +8 an int64 0, +0x10 the size, +0x14 the
// offset save_entry gives it, +0x18 the entry it is in
struct BigFileRecord {
    std::string name;
    int64_t time = 0;
    int32_t size = 0;
    int32_t offset = 0;
    BigFileEntry* parent = nullptr;
};

// a folder entry, new(0x18): +0 the name, +4 the folder count, +8 the file count, +0xc the
// parent, +0x10 the folders, +0x14 the files (each new[](count * 4), only for a count above 0)
struct BigFileEntry {
    std::string name;
    int32_t dirs = 0;
    int32_t files = 0;
    BigFileEntry* parent = nullptr;
    BigFileEntry** sub = nullptr;
    BigFileRecord** rec = nullptr;
    int32_t subCap = 0, recCap = 0;  // the counts the arrays were sized by (get_no_entries)
};

// the TOC header, new(0x30): +0 the big file's name, +4 the folder text ("\" after Create), +8 the
// total size, +0x10 and +0x18 two int64 0, +0x20 the file count, +0x24 the folder count, +0x28 the
// root entry
struct BigFileToc {
    std::string name;
    std::string folder;
    int32_t totalSize = 0;
    int64_t a = 0, b = 0;
    int32_t files = 0;
    int32_t dirs = 0;
    BigFileEntry* root = nullptr;
};

// the open CFile at +0x10 as Seek and Tell call it (vt 0x34 / 0x2c, the arguments passed on)
struct BigFileStream {
    virtual ~BigFileStream() = default;
    virtual int32_t seek(int32_t offset, int32_t origin) = 0;  // vt 0x34
    virtual int32_t tell() = 0;                                // vt 0x2c
};

struct BigFile {
    BigFileStream* file = nullptr;  // +0x10, the reader's CFile (no reader opens one here)
    bool verbose = false;      // +0x24
    BigFileToc* toc = nullptr; // +0x2c
    int32_t x34 = 0;           // +0x34, set 0 by Create, read by nothing here
    int32_t contents = 0;      // +0x38: the bytes of file data save_entry has placed
    int32_t tocSize = 0;       // +0x3c
    BigFileEntry* cur = nullptr;  // +0x30, the current folder of the reader's TOC

    // CBigFile(bool) N 0x100f2390 / W 0x100f2410: the bool at +0x24, +0x28..+0x30 0 (+0x34..+0x3c
    // are not set)
    explicit BigFile(bool verbose_) : verbose(verbose_) {}
    // the default-ctor closure N 0x10016010 / W 0x100160a0: CBigFile(false, CXString(""))
    BigFile() : BigFile(false) {}
    // ~CBigFile N 0x100f23f0: close
    ~BigFile() { close(); }
    BigFile(const BigFile&) = delete;
    BigFile& operator=(const BigFile&) = delete;

    // CBigFile::Create N 0x100f2470 / W 0x100f24f0
    bool create(const std::string& folder, const std::string& name, const std::string& file);
    // CBigFile::prepareTOC N 0x100f1b30 / W 0x100f1bb0
    BigFileToc* prepareTOC(const std::string& folder);
    // CBigFile::fillTOC N 0x100f1300 / W 0x100f1380
    void fillTOC(const std::string& dir, BigFileToc* top, BigFileEntry* entry);
    // CBigFile::get_no_entries N 0x100f0ec0 / W 0x100f0f40: (files, folders)
    static void getNoEntries(const std::string& dir, int32_t& files, int32_t& dirs);
    // CBigFile::get_full_path2 N 0x100f1200 / W 0x100f1280
    static std::string getFullPath2(const BigFileEntry* e);
    // CBigFile::save_entry N 0x100f1ca0 / W 0x100f1d20
    void saveEntry(std::string& out, BigFileEntry* e);
    // CBigFile::save_entry_contents N 0x100f1e20 / W 0x100f1ea0
    void saveEntryContents(std::string& out, BigFileEntry* e);
    // CBigFile::release_entry N 0x100f21f0 / W 0x100f2270
    static void releaseEntry(BigFileEntry* e);
    // CBigFile::close N 0x100f22f0 / W 0x100f2370: the TOC released, the file at +0x10 deleted
    void close();

    // GetFile N 0x10015ef0 / W 0x10015f80: +0x10, the open CFile (none here: the reader that opens
    // one is not ported)
    void* GetFile() const { return nullptr; }
    // the stubs of the reader's export surface: GetCurrentDirectoryA(int, char*) N 0x100f2910
    // returns with nothing done (the buffer untouched); GetOffset(CXString) N 0x100f2ae0 frees the
    // name, 0; ExtractFile(CXString, CXString) N 0x100f2b00, Update(CXString) N 0x100f2b30,
    // UpdateFile(CXString, CXString) N 0x100f2b50 and UpdateFile(CXString) N 0x100f2b80 free their
    // names, 1 (W 0x100f2990, 0x100f2b60 .. 0x100f2c00, the same masked)
    void GetCurrentDirectoryA(int32_t, char*) const {}

    // Seek N 0x100f2920 / W 0x100f29a0, Tell N 0x100f2ba0 / W 0x100f2c20: a jump to +0x10's vt 0x34
    // / 0x2c. a null +0x10 is a read through null (strictCrash, the guard -1). unreachable in
    // RiKN/RiKwA: their callers CFile::fSeek / fTell N 0x100f5d30 / 0x100f5d80 take the big file
    // arm only with the static 0x1024d960 set, which no game does
    int32_t Seek(int32_t offset, int32_t origin);
    int32_t Tell();
    // chdir(CXString) N 0x100f0ac0 / W 0x100f0b40: "." 0; ".." the parent (+0xc of +0x30) when
    // there is one, then 0, else -1; any other: the argument lowered (CXString::Lower, in place on
    // the copy) against each folder of +0x30 (its +4 count, +0x10 array, each name lowered): the
    // first equal one becomes +0x30, 0. none: -1. a null +0x30 is a read through null
    int32_t chdir(std::string name);
    // FileExists(CXString) N 0x100f2e20 / W 0x100f2ea0 (read from the listing): +0x30 kept; a name
    // with a '\': a leading '\' sets +0x30 to the TOC's root (+0x2c's +0x28), then chdir(name) is
    // called again while it succeeds (the whole name, never split: a folder named so is entered
    // each time; one that names itself, as "." or "..", never stops); then the name lowered
    // against each file of +0x30 (+8 count, +0x14 array, each name lowered): found, 1. +0x30
    // restored. unreachable in RiKN/RiKwA: CFile::fileExists takes the big file branch only with
    // a big file (none)
    bool FileExists(std::string name);
    // the reader's TOC walk (port-rikn-2, engine/bigfile_reader.cpp; N and W the same code, masked). unreachable in
    // RiKN/RiKwA: a reader exists only after CFile::openBigFile, whose data.bf neither game ships (the CFile rows)
    // seek(dir, path, entry) N 0x100f0c50 / W 0x100f0cd0: dir (lowered in place) against each folder of the entry
    // (lowered); on a match a '\\' in path: dir = path.Left(it), then seek(dir, path.Right(it + 1), that folder), whose
    // result is returned when found or when path had a '\\'; else path (lowered) against each file: the record
    BigFileRecord* seek(std::string dir, std::string path, BigFileEntry* e);
    // get_full_path(entry) N 0x100f10e0 / W 0x100f1160: no entry or a root: the TOC's +4 (the folder text); else
    // the names up to the root joined by '\\' (the root's own name not in it)
    std::string getFullPath(const BigFileEntry* e) const;
    // load_entry(archive, entry) N 0x100f2090 / W 0x100f2110: >> the name (char**), the file count (+8), the folder
    // count (+4); new[] both arrays; each folder a new entry (parent this one) read the same way; each file a new
    // record: >> the name, the offset (+0x14), the int64 (+8), the size (+0x10), its entry (+0x18)
    void loadEntry(objects::XArchive& ar, BigFileEntry* e);
    // the TOC read of CFile::openBigFile N 0x100f5f80 (its CBigFile::open N 0x100f3010) and of 6.1's CBigFile::open
    // 0x1000f9b0 (the same reads): +0x10 a file over the bytes; a CXArchive over it: >> the name (char**), the folder
    // text (char**), the total size, two int64, the file and folder counts; the root entry (new 0x18, +0xc 0) and
    // load_entry of it; the archive deleted; +0x30 the root; Seek(0, 0)
    void loadToc(const std::string& bytes);
    // ChDir(CXString) N 0x100f27a0: the name freed, 0
    int32_t ChDir(const std::string&) const { return 0; }
    // GetCurrentDirectoryA() N 0x100f27c0 / W 0x100f2840: no file (+0x10): GetCurrentDirectoryA(0x100, buf) into a
    // CXString (the os call refused: strict stop, else the buffer's garbage taken as ""); else get_full_path(+0x30)
    // with a last '\\' made a nul (+4 kept)
    script::XStr GetCurrentDirectoryCx();
    // GetSize(CXString) N 0x100f2930 / W 0x100f29b0 and Seek(CXString) N 0x100f3320 / W 0x100f33a0: a leading '\\'
    // is dropped and the walk starts at the TOC's root, else at +0x30; the text before the next '\\' (when it is
    // past 0) the folder, the rest after it the path: seek. GetSize: the record's +0x10, else 0. Seek: the record's
    // offset (+0x14), the file Seek(offset - Tell(), 1); -1 when none
    int32_t GetSize(const std::string& name);
    int32_t SeekName(const std::string& name);
    // FindFirst(CXString filter, finddata*) N 0x100f2bb0 / W 0x100f2c30: the files of +0x30, then its folders; the
    // first whose name (a CXString of it; folders: not lowered) the filter's FilterFits takes: its lowered name
    // copied to finddata + 0x24, the index (folders after the files' count); -1 when none
    int32_t FindFirst(const std::string& filter, std::string& foundName);
    // FindNext N 0x100f2df0: -1. DirExists(CXString) N 0x100f2e00: the name freed, 1
    int32_t FindNext() const { return -1; }
    bool DirExists(const std::string&) const { return true; }
    int32_t GetOffset(const std::string&) const { return 0; }
    bool ExtractFile(const std::string&, const std::string&) const { return true; }
    bool Update(const std::string&) const { return true; }
    bool UpdateFile(const std::string&, const std::string&) const { return true; }
    bool UpdateFile(const std::string&) const { return true; }
};

// the dll's static file counter 0x1024d95c: save_entry_contents prints it + 1 and counts it up,
// never reset
int32_t& bigFileSavedCount();

}
