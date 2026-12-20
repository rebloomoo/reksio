#include "engine/folder.h"

#include "objects/behaviour.h"
#include "objects/object.h"
#include "objects/structure.h"

namespace bloomoo::engine {

namespace {
void refuse(const char* what) {
    if (objects::strictMode()) objects::strictCrash(what);
}

struct RefusedFolderOs : FolderOs {
    int chdir(const std::string&) override {
        refuse("_chdir (refused: CFile::chDir 0x100f5960 under CFolder)");
        return -1;
    }
    std::optional<std::string> getCurrentDirectoryA(uint32_t) override {
        refuse("GetCurrentDirectoryA (refused: CFolder / CFile::getCurrentDirectory 0x100f5a30)");
        return std::nullopt;
    }
    intptr_t findFirst(const std::string&, FindData&) override {
        refuse("_findfirst64i32 (refused: CFile::findFirst 0x100f5c10 under CFolder)");
        return -1;
    }
    int findNext(intptr_t, FindData&) override {
        refuse("_findnext64i32 (refused: CFile::findFirst 0x100f5c10 under CFolder)");
        return -1;
    }
};

// GetCurrentDirectoryA(0x100, buf) and operator=(char*) of the buffer
std::string currentDirectoryBuffer(FolderOs& os, const char* fn) {
    std::optional<std::string> d = os.getCurrentDirectoryA(0x100);
    if (!d) {
        if (objects::strictMode()) objects::strictCrash(fn);
        return "";
    }
    return *d;
}

// CXString::FindLast 0x10007563 with -1: backwards from the end
int findLast(const std::string& s, char ch) {
    for (int i = (int)s.size() - 1; i >= 0; i--)
        if (s[(size_t)i] == ch) return i;
    return -1;
}
}  // namespace

FolderOs& refusedFolderOs() {
    static RefusedFolderOs o;
    return o;
}

int fileChDir(const std::string& dir, FolderOs& os) { return os.chdir(dir); }

std::string fileGetCurrentDirectory(FolderOs& os) {
    std::string r = currentDirectoryBuffer(os, "CFile::getCurrentDirectory 0x100f5a30 (the stack buffer GetCurrentDirectoryA left)");
    // GetAt(length - 1): an empty text reads the byte before the buffer, which is no '\' here
    if (r.empty() || r.back() != '\\') r += '\\';
    return r;
}

intptr_t fileFindFirst(const std::string& mask, FindData& data, FolderOs& os) {
    return findFirstWith(
        mask, data, [&os](const std::string& m, FindData& d) { return os.findFirst(m, d); },
        [&os](intptr_t h, FindData& d) { return os.findNext(h, d); });
}

int fileFindNext(intptr_t handle, FindData& data, FolderOs& os) { return os.findNext(handle, data); }

Folder::Folder(void* w, FolderOs& o) : window(w), os(&o) {
    if (!window)
        path = currentDirectoryBuffer(o, "CFolder::CFolder 0x100f6c70 (the stack buffer GetCurrentDirectoryA left)");
    else
        path = fileGetCurrentDirectory(o);
}

void Folder::back() {
    if ((int)back_.size() > 0) fileChDir(back_, *os);
}

void Folder::GoStart() {
    current = path;
    fileChDir(current, *os);
}

script::XStr Folder::GoUp() {
    fileChDir("..", *os);
    current = script::xLeft(script::xOf(current), findLast(current, '\\')).text;
    return GetFolderType(script::xOf(current));
}

script::XStr Folder::GoTo(int32_t i) {
    current += '\\';
    // i + 0x41 <= 0x5a or not, the same call
    std::string l = FindFolder((uint8_t)(i + 0x41));
    script::XStr r = GetFolderType(script::xOf(l));
    current += l;
    last = l;
    fileChDir(last, *os);
    return r;
}

std::string Folder::FindFolder(uint8_t c) {
    // the inline CXString(char): +4 1, +8 c, a malloc(c) nothing writes
    objects::CxBuf t;
    t.len = 1;
    t.cap = c;
    t.block.assign((size_t)c, -1);
    objects::cxAppendCStr(t, ".*");
    std::string m = objects::cxText(t);
    if (t.foreign && objects::strictMode()) objects::strictCrash("CFolder::FindFolder 0x100f7440 (the mask starts with malloc's bytes)");
    return GetFolderName(m);
}

std::string Folder::GetFolderName(const std::string& m) {
    mask = m;
    FindData d;
    d.attrib = kFindDir;
    handle = fileFindFirst(mask, d, *os);
    if (handle != -1) return d.name;
    return "";
}

std::string Folder::GetFileName(const std::string& m) {
    mask = m;
    FindData d;
    d.attrib = 0;
    handle = fileFindFirst(mask, d, *os);
    if (handle != -1) return d.name;
    return "";
}

std::string Folder::GetNextFileName() {
    FindData d;
    d.attrib = 0;
    handle = fileFindNext(handle, d, *os);
    if (handle != -1) return d.name;
    return "";
}

script::XStr Folder::GetFolderType(const script::XStr& s) {
    script::XStr r = script::xOf("");
    int k = findLast(s.text, '.');
    if (k == -1) return r;
    // the buffer's byte at k + 1: the NUL when the '.' is the last letter
    char ch = (size_t)(k + 1) < s.text.size() ? s.text[(size_t)(k + 1)] : '\0';
    if (ch == '+' && k + 2 <= s.len) return script::xRight(s, k + 2);
    if (k + 1 <= s.len) {
        // operator=(char): one long whatever the byte
        r.text = ch ? std::string(1, ch) : std::string();
        r.len = 1;
    }
    return r;
}

uint32_t Folder::GetSize(const std::string& m) {
    if (objects::strictMode()) objects::strictCrash("CFolder::GetSize 0x100f7b40 (the attrib findFirst reads is the stack's)");
    FindData d;
    d.attrib = 0;
    if (fileFindFirst(m, d, *os) == -1) return 0;
    return d.size;
}

void Folder::releaseFilesList(std::vector<std::string*>* list) {
    if (!list) return;
    for (std::string* s : *list) delete s;
    delete list;
}

}
