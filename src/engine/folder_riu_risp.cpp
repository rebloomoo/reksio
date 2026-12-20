// riu's CFolder and CPath folder tests (PIKLIB71), folder_riu_risp.h
#include "engine/folder_riu_risp.h"

#include "objects/behaviour.h"

namespace bloomoo::engine {

namespace {
int findLastOf(const std::string& s, char ch) {
    for (int i = (int)s.size() - 1; i >= 0; i--)
        if (s[(size_t)i] == ch) return i;
    return -1;
}
}  // namespace

// ---- the window's calls -------------------------------------------------------------------------------------

int FolderRiuWindow::chDir(const std::string& dir) {
    if (bigFile) return bigFile->chDir(dir);
    return os->chdir(dir);
}

std::string FolderRiuWindow::getCurrentDirectory() {
    if (bigFile) return bigFile->getCurrentDirectory();
    std::optional<std::string> d = os->getCurrentDirectoryA(0x100);
    if (!d) {
        if (objects::strictMode())
            objects::strictCrash("CWindow::GetCurrentDirectoryA 0x100a4c90 (the stack buffer GetCurrentDirectoryA left)");
        return "";
    }
    return *d;
}

intptr_t FolderRiuWindow::findFirst(const std::string& mask, FindData& data) {
    if (bigFile) return bigFile->findFirst(mask, data);
    FolderOs* o = os;
    return findFirstWith(
        mask, data, [o](const std::string& m, FindData& d) { return o->findFirst(m, d); },
        [o](intptr_t h, FindData& d) { return o->findNext(h, d); });
}

int FolderRiuWindow::findNext(intptr_t handle, FindData& data) {
    if (bigFile) return bigFile->findNext(handle, data);
    return os->findNext(handle, data);
}

// ---- CFolder ------------------------------------------------------------------------------------------------

FolderRiuWindow& FolderRiu::win(const char* fn) const {
    if (!window) {
        if (objects::strictMode()) objects::strictCrash(fn);
        static FolderRiuWindow refused;
        return refused;
    }
    return *window;
}

FolderRiu::FolderRiu(FolderRiuWindow* w, const std::string& p) : window(w), current(p) {
    FolderRiuWindow& wi = win("CFolder::CFolder 0x1001db20 (a null window)");
    back_ = wi.getCurrentDirectory();
    wi.chDir(current);
    // GetAt(0): the NUL of an empty text
    if (!current.empty() && current[0] == '\\') path = current;
    else path = wi.getCurrentDirectory();
}

void FolderRiu::back() {
    if ((int)back_.size() > 0) win("CFolder::back 0x1001de90 (a null window)").chDir(back_);
}

std::string FolderRiu::GetFolderName(const std::string& m) {
    mask = m;
    FindData d;
    d.attrib = kFindDir;
    if (window) {
        handle = window->findFirst(mask, d);
        if (handle != -1) return d.name;
    }
    handle = win("CFolder::GetFolderName 0x1001df20").os->findFirst(mask, d);
    if (handle != -1) return d.name;
    return "";
}

std::string FolderRiu::GetFileName(const std::string& m) {
    mask = m;
    FindData d;
    d.attrib = 0;
    if (window) {
        handle = window->findFirst(mask, d);
        if (handle != -1) return d.name;
    }
    handle = win("CFolder::GetFileName 0x1001e0e0").os->findFirst(mask, d);
    if (handle != -1) return d.name;
    return "";
}

std::string FolderRiu::GetNextFileName() {
    FindData d;
    d.attrib = 0;
    if (window) {
        handle = window->findNext(handle, d);
        if (handle != -1) return d.name;
    }
    handle = win("CFolder::GetNextFileName 0x1001e2a0").os->findNext(handle, d);
    if (handle != -1) return d.name;
    return "";
}

std::string FolderRiu::FindFolder(uint8_t c) {
    std::string m(1, (char)c);
    // CXString(char): one byte and a NUL, so a NUL letter is an empty text to the += that follows
    if (c == 0) m.clear();
    m += ".*";
    return GetFolderName(m);
}

void FolderRiu::GoStart() {
    current = path;
    win("CFolder::GoStart 0x1001e770 (a null window)").chDir(current);
}

script::XStr FolderRiu::GoUp() {
    win("CFolder::GoUp 0x1001e810 (a null window)").chDir("..");
    current = script::xLeft(script::xOf(current), findLastOf(current, '\\')).text;
    return GetFolderType(script::xOf(current));
}

script::XStr FolderRiu::GoTo(int32_t i) {
    current += '\\';
    // i + 0x41 < 0x5b or not, the same call
    std::string l = FindFolder((uint8_t)(i + 0x41));
    script::XStr r = GetFolderType(script::xOf(l));
    current += l;
    last = l;
    win("CFolder::GoTo 0x1001ea20 (a null window)").chDir(last);
    return r;
}

uint32_t FolderRiu::GetSize(const std::string& m) {
    if (objects::strictMode()) objects::strictCrash("CFolder::GetSize 0x1001ee30 (the attrib FindFirst reads is the stack's)");
    FindData d;
    d.attrib = 0;
    if (win("CFolder::GetSize 0x1001ee30 (a null window)").findFirst(m, d) == -1) return 0;
    return d.size;
}

bool FolderRiu::IsDirectory(const std::string& name) {
    // the attrib the window's FindFirst reads is the stack's (not set by this function): read as 0 in both modes
    FindData d;
    d.attrib = 0;
    if (win("CFolder::IsDirectory 0x1001ed90 (a null window)").findFirst(name, d) == -1) return false;
    return (d.attrib >> 4 & 1) != 0;
}

std::vector<std::string> FolderRiu::list(const std::string& m) {
    std::vector<std::string> out;
    FolderRiuWindow& wi = win("CFolder::list 0x1001eec0 (a null window)");
    FindData d;
    d.attrib = 0;
    handle = wi.findFirst(m, d);
    if (handle != -1) out.push_back(d.name);
    while (wi.findNext(handle, d) != -1) out.push_back(d.name);
    return out;
}

// ---- CPath --------------------------------------------------------------------------------------------------

bool pathDirExistsRiu(FolderRiuWindow& w, const std::string& dir) {
    if (w.bigFile) return w.bigFile->dirExists(dir);
    std::optional<std::string> back = w.os->getCurrentDirectoryA(0x100);
    if (w.os->chdir(dir) != 0) return false;
    if (!back) {
        // the stack bytes GetCurrentDirectoryA did not write go to _chdir
        if (objects::strictMode()) objects::strictCrash("CPath::DirExists 0x10085b30 (_chdir of the stack buffer GetCurrentDirectoryA left)");
        return true;
    }
    w.os->chdir(*back);
    return true;
}

bool pathChDirRiu(FolderRiuWindow& w, const std::string& dir) {
    if (w.bigFile) return w.chDir(dir) != 0;
    return w.os->chdir(dir) == 0;
}

}  // namespace bloomoo::engine
