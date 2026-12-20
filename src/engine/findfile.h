#pragma once
// CFile::findFirst / findNext over the vfs: msvcr80's _findfirst64i32 / _findnext64i32 on the
// game's folders. a folder lists ".", ".." (the port's root is no drive root), its sub-folders and
// its files in name order (the vfs's names, lower case)
#include <cstdint>
#include <functional>
#include <string>

namespace bloomoo::engine {

// _A_SUBDIR, _A_ARCH
constexpr uint32_t kFindDir = 0x10;
constexpr uint32_t kFindArch = 0x20;

// the _finddata64i32_t fields the dll reads: attrib, name and (CFolder::GetSize) size at +0x20
struct FindData {
    uint32_t attrib = 0;
    std::string name;
    uint32_t size = 0;
};

// "*" and "?" without case, "*.*" is everything (FindFirstFileA's wildcards)
bool findMaskMatch(const std::string& mask, const std::string& name);

// _findfirst64i32(mask, data): the handle (never 0) and the first entry, -1 when nothing matches
intptr_t crtFindFirst(const std::string& mask, FindData& data);
// _findnext64i32(handle, data): 0 and the next entry, -1 at the end or for a handle that is no
// open search (0 among them)
int crtFindNext(intptr_t handle, FindData& data);
// _findclose
int crtFindClose(intptr_t handle);

// CFile::findFirst N 0x100f5c10 / W 0x100f5fa0 (the same code), no big file (CFile::openBigFile's
// data.bf ships in neither game, so its CBigFile::FindFirst branch has no input): the attrib asked
// for is data.attrib before the call; _findfirst64i32(mask, data); with 0x10 asked, while the entry
// found is no folder, handle = _findnext64i32(handle, data), stopping on -1. findnext answers 0
// on success, so the handle becomes 0 after the first step and the next round asks handle 0, which
// is -1: a folder is found only as the first entry or the second one (then the handle given back
// is 0)
intptr_t findFirst(const std::string& mask, FindData& data);
// the same walk over a given _findfirst64i32 / _findnext64i32 (CFolder's OS calls, engine/folder.h)
intptr_t findFirstWith(const std::string& mask, FindData& data, const std::function<intptr_t(const std::string&, FindData&)>& first,
                       const std::function<int(intptr_t, FindData&)>& next);
// CFile::findNext: _findnext64i32
int findNext(intptr_t handle, FindData& data);

}
