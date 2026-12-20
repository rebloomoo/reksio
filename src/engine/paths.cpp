#include "engine/paths.h"

#include "engine/game.h"
#include "engine/rvecstatics.h"

#include "platform/vfs.h"
#include "script/xstring.h"

#include <vector>

namespace bloomoo::engine {

GameFolders& folders() {
    static GameFolders f;
    return f;
}

// CMC_Scene::initialize 0x10005407 changes into root + DATA_FOLDER + PATH; that directory is
// where relative names open (CFile::Open 0x1000618b prefixes GetCurrentDirectory)
std::string containerDir(const std::string& pathValue) {
    return platform::Vfs::normalize(folders().data + "/" + pathValue);
}

// CStringTokenizer with "?": empty tokens are skipped
static std::vector<std::string> questionTokens(const std::string& s) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) {
        if (c == '?') {
            if (!cur.empty()) out.push_back(cur);
            cur.clear();
        } else {
            cur += c;
        }
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

// the "?" part of CPath::resolveFileName 0x10006573 for a name relative to the current
// directory: getFullPath(cwd, a, b) 0x1000601e with a?b, or just b; tokens after the
// second are dropped
static std::string questionPath(const std::string& name, const std::string& dir) {
    auto t = questionTokens(name);
    std::string a, b;
    if (!t.empty()) b = t[0];
    if (t.size() > 1) {
        a = t[0];
        b = t[1];
    }
    std::string full = dir + "/";
    if (!a.empty()) full += a + "/";
    full += b;
    return platform::Vfs::normalize(full);
}

static bool rooted(const std::string& n) {
    // risp: PIKLib61 has no CPath::resolveFileName, "$" and "&" are plain letters
    if (game().noResolveFileName) return false;
    // riu's CPath::resolveFileName 0x10085e40 knows '$' only, a '&' name is a plain one
    if (game().resolveDollarExe) return !n.empty() && n[0] == '$';
    return !n.empty() && (n[0] == '$' || n[0] == '&');
}

// CWindow::getCDPath: what preinitializeApplication changed into. an intended exception
// the cd is always the game's data folder (the vfs root, or SUBDIR in it)
std::string& cdPath() {
    static std::string p;
    return p;
}

std::string& languageFolder() {
    static std::string f;
    return f;
}

bool isHdd(const std::string& name) { return !name.empty() && (name[0] == 'c' || name[0] == 'C'); }

// getLocalPath: CFolder::DATA_FOLDER "Dane" (0x1024d964, set from 0x1019deb4) and COMMON_FOLDER
// "COMMON" (0x1024d994, 0x1019ded0) are looked for in the name as it is, WAVS_FOLDER "WAVS"
// (0x1024d974, 0x1019debc) in the upper cased name; rootPath + the name from there (the "\"
// added after rootPath only when the byte at its length is one, which is its NUL: never). rootPath
// is the port's root
std::string localPath(const std::string& name, const std::string& dir) {
    // the copy of rootPath (ric: getEXEPath) at getLocalPath's start (N 0x100f5390, W 0x100f5410, WC 0x100211b0, ric
    // 0x10020b80): random_vector's length below 1 makes it "", the folder then the current one (rvecstatics.h)
    const bool emptyRoot = rvec::cxCopy(game().randomVectorSlots.localPath, "CFile::getLocalPath (the copy of rootPath "
                                        "random_vector wrote)") == rvec::Cx::Empty;
    size_t i = name.find("Dane");
    // riu 0x1001c5a0: CFolder::DATA_FOLDER ("Dane", 0x100f2350) alone, no COMMON / WAVS search
    if (!game().localPathDataOnly) {
        if (i == std::string::npos) i = name.find("COMMON");
        if (i == std::string::npos) i = script::upper(name).find("WAVS");
    }
    if (i != std::string::npos)
        return platform::Vfs::normalize(emptyRoot ? dir + "/" + name.substr(i) : name.substr(i));
    return platform::Vfs::normalize(dir + "/" + name);
}

// getLocalFileName: the folder empty, the name; a name without "\" folder + "\" + name unchecked
// (never from CFile::Open, which hands over the full name: a file of the root has the root's "\"
// before it); else Left(last "\" + 1) + folder + the rest from the last "\", when that opens "r"
std::string localFileName(const std::string& path) {
    const std::string& f = languageFolder();
    if (f.empty()) return path;
    size_t s = path.rfind('/');
    std::string cand = s == std::string::npos ? platform::Vfs::normalize(f + "/" + path)
                                              : platform::Vfs::normalize(path.substr(0, s + 1) + f + path.substr(s));
    return platform::vfs().has(cand) ? cand : path;
}

namespace {
// every name CFile::Open reads or writes goes through the language folder first
struct OpenHook {
    OpenHook() { platform::Vfs::openName = &openFileName; }
} openHook;
}

// CPath::resolveFileName 0x10006573 + CFile::Open 0x1000618b: "$X" / "&X" is the cd path
// (the game root) + X, a name with "?" goes through the tokenizer, anything else opens
// relative to the current directory (dir)
std::string resolveFile(const std::string& nameIn, const std::string& dir) {
    // CFile::Open W 0x100f68f0: resolveFileName first, so "~$X" is a plain name and a "~" name with
    // "?" is a full path that keeps its "~". a name that still starts with "~" takes no current
    // directory, the "~" is cut, and the rest opens as it is on a fixed drive (isHdd), else
    // through getLocalPath. CMC_Variable_Runner::copyFile 0x1009e610 cuts it on its own
    openTilde() = false;
    if (game().fileTilde && !nameIn.empty() && nameIn[0] == '~' && nameIn.find('?') == std::string::npos) {
        openTilde() = true;
        const std::string cut = nameIn.substr(1);
        if (isHdd(cut)) return platform::Vfs::normalize(dir + "/" + cut);
        return localPath(cut, dir);
    }
    return resolveName(nameIn, dir);
}

std::string resolveName(const std::string& name, const std::string& dir) {
    if (rooted(name)) {
        // the cd path is absolute, so a "?" after it builds cwd\<cd path>... which never opens
        if (name.find('?') != std::string::npos) return "";
        // riu 0x10085e40: CWindow::getEXEPath 0x100a5bb0 + Right(1), the port's root, not the cd path
        if (game().resolveDollarExe) return platform::Vfs::normalize(name.substr(1));
        // CWindow::getCDPath's copy (N 0x100fada0, W, WC): random_vector's length below 1 is "", the rest then opens
        // in the current folder (rvecstatics.h)
        if (rvec::cxCopy(game().randomVectorSlots.cdPath, "CPath::resolveFileName (getCDPath's copy of the cd path "
                                                           "random_vector wrote)") == rvec::Cx::Empty)
            return platform::Vfs::normalize(dir + "/" + name.substr(1));
        return platform::Vfs::normalize(cdPath() + "/" + name.substr(1));
    }
    // risp: no "?" split either (no resolveFileName in PIKLib61): cwd + "\" + the name as it is
    if (!game().noResolveFileName && name.find('?') != std::string::npos) return questionPath(name, dir);
    return platform::Vfs::normalize(dir + "/" + name);
}

std::string getPath(const std::string& name, const std::string& dir) {
    std::string r = name;
    if (!rooted(name) && name.find('?') == std::string::npos) {
        bool drive = name.size() > 1 && name[1] == ':';
        bool full = drive || (game().getPathColonAnywhere && name.find(':') != std::string::npos);
        if (drive) return "";
        if (full) {
            // getLocalPath of the full name, else the name relative to the process's folder
            std::string p = localPath(name, dir);
            for (const std::string& c : {localFileName(p), p})
                if (platform::vfs().has(c)) return c;
            return "";
        }
    }
    r = resolveFile(name, dir);
    for (const std::string& c : {localFileName(r), r})
        if (platform::vfs().has(c)) return c;
    return "";
}

std::string resolveFileEx(const std::string& name, const std::string& dir) {
    // CPath::resolveFileNameEx's "$" / "&" branch: rootPath + the rest (N 0x100fb0b0, W 0x100fb900, WC 0x100ca9d0;
    // ric 0x100c1a60 getEXEPath). random_vector's length below 1 is "": the rest opens in the current folder
    if (rooted(name) && rvec::cxCopy(game().randomVectorSlots.resolveExPath,
                                     "CPath::resolveFileNameEx (the copy of rootPath random_vector wrote)") == rvec::Cx::Empty)
        return platform::Vfs::normalize(dir + "/" + name.substr(1));
    if (cdPath().empty()) return resolveFile(name, dir);
    std::string keep = cdPath();
    cdPath().clear();
    std::string r = resolveFile(name, dir);
    cdPath() = keep;
    return r;
}

// CWindow::GetSoundFXFullPath 0x10004322 (through CApplication::getWAVPath 0x10003049): the
// Wavs folder + "\" + name. used for a SOUND's FILENAME (CMC_Sound::initSound 0x10005565),
// animation frame sounds (CAnimo::Load3) and sequence WAVs (createSimple 0x10001ab4). no "$"
std::string resolveSoundFX(const std::string& name) {
    return platform::Vfs::normalize(folders().wavs + "/" + name);
}

// CWindow::StartMusic 0x10006ee2 (body 0x10101ca0): rootPath + name, nothing else
std::string resolveMusic(const std::string& name) {
    // the copy of rootPath (ric: getEXEPath) StartMusic makes (N 0x10101ca0, W 0x10102520, WC 0x100ea540, ric
    // 0x100e1780): a crash stops here; an empty one opens the name in the current folder, which the port's music
    // call does not know (docs: open)
    (void)rvec::cxCopy(game().randomVectorSlots.musicPath, "CWindow::StartMusic (the copy of rootPath random_vector wrote)");
    return platform::Vfs::normalize(name);
}

}
