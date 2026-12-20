// W's CFile isNet branches (RiKWA): CFile::getNetPath, and the tries CFile::Open and CFile::fileExists
// make with it while CWindow::gameProductPath is set. RiKN's dll has none of them
#include "engine/game.h"
#include "engine/paths.h"
#include "engine/rvecstatics.h"

#include "objects/behaviour.h"
#include "platform/vfs.h"
#include "script/xstring.h"

#include <utility>

namespace bloomoo::engine {

std::string& gameProductPath() {
    static std::string p;
    return p;
}

bool& openTilde() {
    static bool t = false;
    return t;
}

// CFile::getNetPath W 0x100f5720: DATA_FOLDER, then COMMON_FOLDER in the name as it is, then
// WAVS_FOLDER in the upper cased one (as getLocalPath, localPath here); gameProductPath + the name
// from there. the "\" added after it only when the byte at its length is one (its NUL: never)
std::string netPath(const std::string& path) {
    size_t i = path.find(script::lower(folders().data));
    if (i == std::string::npos) i = path.find(script::lower(folders().common));
    if (i == std::string::npos) i = path.find(script::lower(folders().wavs));
    if (i == std::string::npos) return path;
    return gameProductPath() + path.substr(i);
}

// gameProductPath's length as W's readers take it (0x100f6440, CFile::Open 0x100f68f0, fileExists 0x100f7040) and the
// copy getNetPath makes of it: random_vector's length below 1 is no product path (rvecstatics.h)
static bool productPathSet() {
    if (gameProductPath().empty()) {
        // the length was 0: a written one of 1 or more takes the branch, whose copy reads the written fields (strict
        // stops there; the guard keeps the branch as it was)
        const int s = game().randomVectorSlots.rootPathScript;
        if (s > 0 && rvec::written(s + 1) && rvec::value(s + 1) >= 1)
            (void)rvec::cxCopy(s, "CFile::getNetPath (the copy of gameProductPath random_vector wrote)");
        return false;
    }
    return rvec::cxCopy(game().randomVectorSlots.rootPathScript, "CFile::getNetPath (the copy of gameProductPath "
                                                                 "random_vector wrote)") != rvec::Cx::Empty;
}

bool netOpen(const std::string& path, const char* dllFunction) {
    if (!game().fileNetPath || !productPathSet()) return false;
    // a name getNetPath leaves as it is opens the same file as the plain tries after it
    if (netPath(path) == path) return false;
    if (objects::strictMode()) objects::strictCrash(dllFunction);
    return true;
}

// CFile::Open W 0x100f68f0 with a language object: a name not starting with "~" and gameProductPath's
// length (0x10467024) > 0 takes p = getNetPath(full) in place of isHdd(full) ? full : getLocalPath(full),
// then fopen(getLocalFileName(p)), fopen(p); those fail outside the port's root and the cd path tries
// follow, which on the port's root are localFileName(path) and path. N 0x100f6600 has no such branch
std::string openFileName(const std::string& path) {
    const bool tilde = std::exchange(openTilde(), false);
    if (!tilde) netOpen(path, "CFile::Open W 0x100f68f0 (isNet: getNetPath's name, the ROOTPATH folder)");
    return localFileName(path);
}

// N 0x100f5ec0: fopen(name, "rb"), closed again; true when it opened. W 0x100f7040 (it takes the
// window): when that fails and gameProductPath's length > 0, resolveFileName(window, name), the full
// name cwd + "\" + it (left "" when the resolved name has ':' at [1]), getNetPath of that, fopen "rb"
bool cfileExists(const std::string& name, const std::string& dir) {
    if (platform::vfs().has(platform::Vfs::normalize(dir.empty() ? name : dir + "/" + name))) return true;
    if (!game().fileNetPath || !productPathSet()) return false;
    // a drive name keeps its ':' through resolveFileName; the port's logical names have none
    std::string full = name.size() > 1 && name[1] == ':' ? std::string() : resolveName(name, dir);
    if (netOpen(full, "CFile::fileExists W 0x100f7040 (isNet: getNetPath's name, the ROOTPATH folder)")) return false;
    return !full.empty() && platform::vfs().has(full);
}

}
